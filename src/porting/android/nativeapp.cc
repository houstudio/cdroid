/* NativeActivity host for CDROID payload apps.
 *
 * The APK ships libcdroid.so + libtvhal.so (this host) + one payload .so
 * (e.g. libdeskclock.so) built from a CDROID app whose main() was renamed to
 * cdroid_app_main at preprocess time and re-exported as the C symbol
 * cdroid_payload_main by apps/android_payload_entry.cc.
 *
 * Threading contract:
 *  - android_main / EGL / AChoreographer vsync run on the glue's Android main
 *    thread — the ONLY thread with a current EGL context. graph_egl's
 *    GFXPresent() uploads the composition buffer there each vsync.
 *  - the payload (CDROID App::exec loop, Cairo composition) runs on its own
 *    thread started at APP_CMD_INIT_WINDOW; it only memcpys into the buffer
 *    and widens the dirty rect (see GFXBlit in graph_egl.c).
 *  - input never touches /dev/input (untrusted apps are denied by DAC group
 *    + SELinux): AInputQueue events are re-synthesized as evdev sequences and
 *    pushed through InputInjectEvents, the same seam the X11 backend uses. */
#include <errno.h>
#include <memory>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <GLES3/gl3ext.h>
#include <cdlog.h>
#include <jni.h>
#include <time.h>
#include <unistd.h>
#include <string.h>
#include <dlfcn.h>
#include <pthread.h>
#include <linux/input.h>
#include <cdinput.h>
#include <android/choreographer.h>
#include <android/asset_manager.h>
#include <sys/stat.h>
#include <cstdio>
#include <string>
#include "android_native_app_glue.h"

/* Payload .so to load: overridable at package time via CDROID_PAYLOAD, else
 * the flagship app. Must live in the APK's lib/<abi>/ next to libtvhal. */
#define CDROID_PAYLOAD_DEFAULT "libdeskclock.so"

extern "C" {
    /* graph_egl.c: uploads the dirty composition buffer; vsync thread only */
    int32_t GFXPresent();
    /* opaque GL texture of the primary (hw) surface, for drawTexture() */
    extern GLuint primarySurfaceTexture;
}

struct engine {
    struct android_app *app;
    AChoreographer *choreographer;

    EGLDisplay display;
    EGLSurface surface;
    EGLContext context;
    int32_t width;
    int32_t height;
    EGLint shaderProgram;

    pthread_t payloadThread;
    bool payloadStarted;
    void *payloadHandle;
    /* optional, exported by apps/android_payload_entry.cc */
    void (*payloadQuit)();
    /* optional runtime zone-change hook (cdroid_notify_timezone_changed);
     * the glue refreshes TZ and pokes this so the payload re-derives. */
    void (*notifyTimeZone)(const char*) = nullptr;
};

/* written by the payload thread itself: stopPayload only pokes payloadQuit
 * while the CDROID App is still alive (quit on a destructed App would UAF) */
static volatile bool sPayloadAlive = false;

/* -------- process-wide JNI anchors for payloads -----------------------------
 * Payload libraries (cdblue's JNI Bluetooth backend, future WifiManager /
 * clipboard bridges) need the JavaVM and an app Context, and pure NDK code
 * has no way to obtain either on its own (no JNI_OnLoad for dlopen'd
 * payloads, no getJavaVM API). The host stashes both at android_main and
 * exports default-visibility getters; payloads declare them __attribute__
 * ((weak)) so the same .so also loads against hosts/mocks without them. */
static JavaVM *gJavaVm = nullptr;
static jobject gActivity = nullptr;   /* framework-held ref to the NativeActivity */

extern "C" __attribute__((visibility("default"))) JavaVM *cdroid_android_java_vm() {
    return gJavaVm;
}

extern "C" __attribute__((visibility("default"))) jobject cdroid_android_context() {
    return gActivity;
}

/* -------- resources: APK assets -> filesDir --------------------------------
 * CDROID's pak discovery is file-based (CDROID_PAK_PATH for the shared paks,
 * --data for the app's own pak + prefs), so on first launch the host copies
 * every *.pak asset into the activity's filesDir and points the payload
 * there. Extraction runs every launch: filesDir survives reinstall-over,
 * and a stale pak must never outlive its APK. */
static std::string gFilesDir;

/* android_main runs on the glue's own pthread; state->activity->env is the
 * Java thread's JNIEnv and MUST NOT be used from here — attach first. */
static JNIEnv *attachJniEnv(struct android_app *state, bool &attached) {
    JNIEnv *env = nullptr;
    attached = false;
    if (state->activity->vm->GetEnv((void **)&env, JNI_VERSION_1_6) == JNI_OK)
        return env;
    state->activity->vm->AttachCurrentThread(&env, nullptr);
    attached = true;
    return env;
}

static std::string getFilesDir(struct android_app *state) {
    bool attached = false;
    JNIEnv *env = attachJniEnv(state, attached);
    jobject activity = state->activity->clazz;
    jclass activityClass = env->GetObjectClass(activity);
    jmethodID getFilesDirMethod = env->GetMethodID(activityClass, "getFilesDir",
                                                   "()Ljava/io/File;");
    jobject file = env->CallObjectMethod(activity, getFilesDirMethod);
    jclass fileClass = env->GetObjectClass(file);
    jmethodID getPathMethod = env->GetMethodID(fileClass, "getAbsolutePath",
                                               "()Ljava/lang/String;");
    jstring jpath = (jstring)env->CallObjectMethod(file, getPathMethod);
    const char *chars = env->GetStringUTFChars(jpath, nullptr);
    std::string path(chars);
    env->ReleaseStringUTFChars(jpath, chars);
    env->DeleteLocalRef(jpath);
    env->DeleteLocalRef(fileClass);
    env->DeleteLocalRef(file);
    env->DeleteLocalRef(activityClass);
    if (attached) state->activity->vm->DetachCurrentThread();
    return path;
}

static void extractPayloadAssets(struct android_app *state) {
    AAssetManager *am = state->activity->assetManager;
    AAssetDir *dir = AAssetManager_openDir(am, "");
    if (dir == nullptr) return;
    const char *name;
    while ((name = AAssetDir_getNextFileName(dir)) != nullptr) {
        AAsset *asset = AAssetManager_open(am, name, AASSET_MODE_BUFFER);
        if (asset == nullptr) continue;
        const std::string out = gFilesDir + "/" + name;
        FILE *f = fopen(out.c_str(), "wb");
        if (f != nullptr) {
            char buf[65536];
            ssize_t n;
            while ((n = AAsset_read(asset, buf, sizeof(buf))) > 0)
                fwrite(buf, 1, n, f);
            fclose(f);
            LOGI("assets: %s -> %s (%zd bytes)", name, out.c_str(), AAsset_getLength(asset));
        }
        AAsset_close(asset);
    }
    AAssetDir_close(dir);
    setenv("CDROID_PAK_PATH", gFilesDir.c_str(), 1);
    /* fonts.xml maps CDROID onto the device's own system fonts */
    const std::string fontsXml = gFilesDir + "/fonts.xml";
    if (access(fontsXml.c_str(), F_OK) == 0)
        setenv("CDROID_FONTS_XML", fontsXml.c_str(), 1);
}

/* Flavor selector: assets/payload.txt carries the payload .so name so one
 * libtvhal hosts any app. An existing CDROID_PAYLOAD env still wins. */
static void pickPayloadFromAssets(struct android_app *state) {
    AAssetManager *am = state->activity->assetManager;
    AAsset *asset = AAssetManager_open(am, "payload.txt", AASSET_MODE_BUFFER);
    if (asset == nullptr) return;
    char buf[128] = {0};
    const ssize_t n = AAsset_read(asset, buf, sizeof(buf) - 1);
    AAsset_close(asset);
    if (n <= 0) return;
    char *nl = strpbrk(buf, "\r\n");
    if (nl != nullptr) *nl = '\0';
    if (buf[0] != '\0') {
        setenv("CDROID_PAYLOAD", buf, 0 /* don't clobber an explicit env */);
        LOGI("payload from assets: %s", buf);
    }
}

static GLuint createShaderProgram();
/* java.util.TimeZone.getDefault().getID() as a UTF-8 string; empty on any
 * failure (the callers treat that as "keep what we have"). Shared by the
 * boot seam (readDeviceConfig) and the runtime zone-change handler. */
static std::string readDeviceTimeZoneId(JNIEnv *env) {
    std::string result;
    jclass tzClass = env->FindClass("java/util/TimeZone");
    jmethodID getDefTZMethod = tzClass ? env->GetStaticMethodID(tzClass, "getDefault",
                                                                "()Ljava/util/TimeZone;") : nullptr;
    jobject tzobj = getDefTZMethod ? env->CallStaticObjectMethod(tzClass, getDefTZMethod) : nullptr;
    jstring jtzid = nullptr;
    if (tzobj != nullptr) {
        jmethodID getIDMethod = env->GetMethodID(tzClass, "getID", "()Ljava/lang/String;");
        if (getIDMethod != nullptr)
            jtzid = (jstring)env->CallObjectMethod(tzobj, getIDMethod);
    }
    if (jtzid != nullptr) {
        const char *tzid = env->GetStringUTFChars(jtzid, nullptr);
        if (tzid != nullptr && tzid[0] != '\0') result = tzid;
        env->ReleaseStringUTFChars(jtzid, tzid);
        env->DeleteLocalRef(jtzid);
    }
    if (env->ExceptionCheck()) { /* timezone is a nicety — never abort the host */
        env->ExceptionClear();
        LOGW("device timezone read failed; CDROID falls back to GMT");
    }
    if (tzobj != nullptr) env->DeleteLocalRef(tzobj);
    if (tzClass != nullptr) env->DeleteLocalRef(tzClass);
    return result;
}

static void readDeviceConfig(struct android_app *state);
static void drawTexture(GLuint shaderProgram, GLuint textureId);

/* -------- payload lifecycle -------------------------------------------- */

static void *payloadMain(void *arg) {
    struct engine *engine = (struct engine *)arg;
    const char *name = getenv("CDROID_PAYLOAD");
    if (name == nullptr || name[0] == '\0') name = CDROID_PAYLOAD_DEFAULT;

    engine->payloadHandle = dlopen(name, RTLD_NOW);
    if (engine->payloadHandle == nullptr) {
        LOGE("payload %s: dlopen failed: %s", name, dlerror());
        ANativeActivity_finish(engine->app->activity);
        return nullptr;
    }
    typedef int (*entry_t)(int, const char **);
    entry_t entry = (entry_t)dlsym(engine->payloadHandle, "cdroid_payload_main");
    if (entry == nullptr) {
        LOGE("payload %s: no cdroid_payload_main: %s", name, dlerror());
        dlclose(engine->payloadHandle);
        engine->payloadHandle = nullptr;
        ANativeActivity_finish(engine->app->activity);
        return nullptr;
    }
    engine->payloadQuit = (void (*)())dlsym(engine->payloadHandle, "cdroid_payload_quit");
    engine->notifyTimeZone = (void (*)(const char*))dlsym(
            engine->payloadHandle, "cdroid_notify_timezone_changed");

    /* argv[0] is the app identity: App derives the pak name from
     * basename(argv[0]) + ".pak" and the data dir from its dirname (desktop
     * semantics — AT_EXECFN is app_process on Android). Passing the full
     * extracted-assets path covers both; argv[1] pins --data explicitly. */
    std::string appname = name;
    if (appname.rfind("lib", 0) == 0) appname = appname.substr(3);
    const size_t dotso = appname.rfind(".so");
    if (dotso != std::string::npos) appname = appname.substr(0, dotso);
    const std::string argv0 = gFilesDir + "/" + appname;
    const std::string dataArg = "--data=" + gFilesDir + "/";
    const char *argv[] = { argv0.c_str(), dataArg.c_str(), nullptr };
    LOGI("payload %s: entering cdroid_payload_main as '%s' (%s)",
         name, argv0.c_str(), dataArg.c_str());
    sPayloadAlive = true;
    const int rc = entry(2, argv);
    sPayloadAlive = false;
    LOGI("payload %s: returned %d", name, rc);
    ANativeActivity_finish(engine->app->activity);
    return nullptr;
}

static void startPayload(struct engine *engine) {
    if (engine->payloadStarted) return;
    engine->payloadStarted = true;
    if (pthread_create(&engine->payloadThread, nullptr, payloadMain, engine) != 0) {
        LOGE("pthread_create(payload) failed: %s", strerror(errno));
    }
}

static void stopPayload(struct engine *engine) {
    if (!engine->payloadStarted) return;
    if (engine->payloadQuit && sPayloadAlive)
        engine->payloadQuit(); /* App::exit() -> exec() returns -> entry returns */
    pthread_join(engine->payloadThread, nullptr);
    /* no dlclose: the .so's static teardown after a full CDROID session is
     * not worth the risk while the process is on its way out anyway */
    engine->payloadHandle = nullptr;
    engine->payloadStarted = false;
    engine->payloadQuit = nullptr;
}

/* -------- input injection (AInputQueue -> evdev) ------------------------ */

static void inject(int device, int type, int code, int value) {
    INPUTEVENT i = {};
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    i.tv_sec = ts.tv_sec;
    i.tv_usec = ts.tv_nsec / 1000;
    i.type = type;
    i.code = code;
    i.value = value;
    i.device = device;
    InputInjectEvents(&i, 1, 1);
}

/* AKEYCODE_* are Android keycodes; CDROID's KeyDevice expects the LINUX scan
 * code side of the keylayout map. Reverse of the relevant Generic.kl lines. */
static int akeyToScanCode(int32_t akey) {
    switch (akey) {
    case 4:  return KEY_BACK;        /* AKEYCODE_BACK */
    case 82: return KEY_MENU;        /* AKEYCODE_MENU */
    case 3:  return KEY_HOME;        /* AKEYCODE_HOME */
    case 66: return KEY_ENTER;       /* AKEYCODE_ENTER */
    case 67: return KEY_BACKSPACE;   /* AKEYCODE_DEL (forward-delete is 112) */
    case 19: return KEY_UP;          /* AKEYCODE_DPAD_UP */
    case 20: return KEY_DOWN;        /* AKEYCODE_DPAD_DOWN */
    case 21: return KEY_LEFT;        /* AKEYCODE_DPAD_LEFT */
    case 22: return KEY_RIGHT;       /* AKEYCODE_DPAD_RIGHT */
    case 23: return KEY_OK;          /* AKEYCODE_DPAD_CENTER (Generic.kl 352) */
    case 24: return KEY_VOLUMEUP;    /* AKEYCODE_VOLUME_UP */
    case 25: return KEY_VOLUMEDOWN;  /* AKEYCODE_VOLUME_DOWN */
    default: return 0;               /* unmapped: drop */
    }
}

static int32_t engine_handle_input(struct android_app *app, AInputEvent *event) {
    if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_MOTION) {
        const int32_t action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
        const int x = (int)AMotionEvent_getX(event, 0);
        const int y = (int)AMotionEvent_getY(event, 0);
        switch (action) {
        case AMOTION_EVENT_ACTION_DOWN:
            inject(INJECTDEV_TOUCH, EV_KEY, BTN_TOUCH, 1);
            inject(INJECTDEV_TOUCH, EV_ABS, ABS_X, x);
            inject(INJECTDEV_TOUCH, EV_ABS, ABS_Y, y);
            inject(INJECTDEV_TOUCH, EV_SYN, SYN_REPORT, 0);
            return 1;
        case AMOTION_EVENT_ACTION_MOVE:
        case AMOTION_EVENT_ACTION_HOVER_MOVE:
            inject(INJECTDEV_TOUCH, EV_ABS, ABS_X, x);
            inject(INJECTDEV_TOUCH, EV_ABS, ABS_Y, y);
            inject(INJECTDEV_TOUCH, EV_SYN, SYN_REPORT, 0);
            return 1;
        case AMOTION_EVENT_ACTION_UP:
        case AMOTION_EVENT_ACTION_CANCEL:
            inject(INJECTDEV_TOUCH, EV_ABS, ABS_X, x);
            inject(INJECTDEV_TOUCH, EV_ABS, ABS_Y, y);
            inject(INJECTDEV_TOUCH, EV_KEY, BTN_TOUCH, 0);
            inject(INJECTDEV_TOUCH, EV_SYN, SYN_REPORT, 0);
            return 1;
        }
        return 0;
    }
    if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_KEY) {
        const int scan = akeyToScanCode(AKeyEvent_getKeyCode(event));
        if (scan == 0) return 0;
        const int32_t action = AKeyEvent_getAction(event);
        if (action == AKEY_EVENT_ACTION_DOWN || action == AKEY_EVENT_ACTION_UP) {
            inject(INJECTDEV_KEY, EV_KEY, scan, action == AKEY_EVENT_ACTION_DOWN ? 1 : 0);
            inject(INJECTDEV_KEY, EV_SYN, SYN_REPORT, 0);
            return 1;
        }
    }
    return 0;
}

/* -------- EGL / frame ---------------------------------------------------- */

static int engine_init_display(struct engine *engine) {
    LOGI("engine_init_display");
    const EGLint attribs[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
                              EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR,
                              EGL_BLUE_SIZE, 8,
                              EGL_GREEN_SIZE, 8,
                              EGL_RED_SIZE, 8,
                              EGL_NONE};

    EGLint w, h, format, numConfigs = 0;
    EGLConfig config = nullptr;

    EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (eglInitialize(display, nullptr, nullptr) != EGL_TRUE)
        LOGE("eglInitialize failed: 0x%x", eglGetError());
    if (eglChooseConfig(display, attribs, &config, 1, &numConfigs) != EGL_TRUE || numConfigs < 1)
        LOGE("eglChooseConfig failed: 0x%x num=%d", eglGetError(), numConfigs);
    eglGetConfigAttrib(display, config, EGL_NATIVE_VISUAL_ID, &format);

    ANativeWindow_setBuffersGeometry(engine->app->window, 0, 0, format);
    EGLSurface surface = eglCreateWindowSurface(display, config, engine->app->window, nullptr);
    /* EGL_CONTEXT_CLIENT_VERSION is mandatory: the default is an ES1 context,
     * whose dispatch table has no glCreateShader — the call jumps to NULL */
    const EGLint ctxAttribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLContext context = eglCreateContext(display, config, nullptr, ctxAttribs);
    LOGI("EGL config=%p num=%d surface=%p context=%p", config, numConfigs, surface, context);

    if (EGL_FALSE == eglMakeCurrent(display, surface, surface, context)) {
        LOGW("Unable to eglMakeCurrent: 0x%x", eglGetError());
        return -1;
    }

    eglQuerySurface(display, surface, EGL_WIDTH, &w);
    eglQuerySurface(display, surface, EGL_HEIGHT, &h);

    engine->display = display;
    engine->context = context;
    engine->surface = surface;
    engine->width = w;
    engine->height = h;
    engine->shaderProgram = createShaderProgram();
    glDisable(GL_DEPTH_TEST);
    return 0;
}

static void engine_term_display(struct engine *engine) {
    if (engine->display != EGL_NO_DISPLAY) {
        eglMakeCurrent(engine->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (engine->context != EGL_NO_CONTEXT) eglDestroyContext(engine->display, engine->context);
        if (engine->surface != EGL_NO_SURFACE) eglDestroySurface(engine->display, engine->surface);
        eglTerminate(engine->display);
    }
    engine->display = EGL_NO_DISPLAY;
    engine->context = EGL_NO_CONTEXT;
    engine->surface = EGL_NO_SURFACE;
}

/* vsync: pull the composition buffer up to the GL texture and present it.
 * Frames without a dirty region are skipped entirely (no draw, no swap). */
static void onVsyncCallback(long /*frameTimeNanos*/, void *data) {
    struct android_app *app = (struct android_app *)data;
    struct engine *eng = (struct engine *)app->userData;
    if (eng->display != EGL_NO_DISPLAY && GFXPresent()) {
        glClear(GL_COLOR_BUFFER_BIT);
        if (eng->shaderProgram != 0 && primarySurfaceTexture != 0)
            drawTexture(eng->shaderProgram, primarySurfaceTexture);
        eglSwapBuffers(eng->display, eng->surface);
    }
    AChoreographer_postFrameCallback(eng->choreographer, onVsyncCallback, app);
}

/* Lifecycle seam: re-read java.util.TimeZone.getDefault() and, when it
 * moved, push it into the environment and the payload (see the
 * APP_CMD_START/RESUME/CONFIG_CHANGED comment). AttachCurrentThread on an
 * already-attached thread returns the same env — never detach here. */
static void refreshDeviceTimeZone(struct engine *engine) {
    JNIEnv *env = nullptr;
    JavaVM *vm = engine->app->activity->vm;
    if (vm == nullptr || vm->AttachCurrentThread(&env, nullptr) != JNI_OK || env == nullptr) {
        return;
    }
    const std::string tzid = readDeviceTimeZoneId(env);
    const char *cur = getenv("TZ");
    if (!tzid.empty() && (cur == nullptr || tzid != cur)) {
        setenv("TZ", tzid.c_str(), 1 /* the device zone is the truth now */);
        tzset();
        LOGI("device timezone changed=%s", tzid.c_str());
        if (engine->notifyTimeZone != nullptr)
            engine->notifyTimeZone(tzid.c_str());
    }
}

static void engine_handle_cmd(struct android_app *app, int32_t cmd) {
    struct engine *engine = (struct engine *)app->userData;
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            LOGI("APP_CMD_INIT_WINDOW");
            if (engine->app->window != nullptr) {
                engine_init_display(engine);
                startPayload(engine);
            }
            break;
        case APP_CMD_TERM_WINDOW:
            LOGI("APP_CMD_TERM_WINDOW");
            /* EGL context stays: the CDROID thread keeps marking dirty rects
             * and GFXPresent must not run without a context. Nothing swaps
             * while the window is gone (display check in onVsyncCallback). */
            break;
        case APP_CMD_DESTROY:
            LOGI("APP_CMD_DESTROY");
            stopPayload(engine);
            break;
        case APP_CMD_START:
        case APP_CMD_RESUME:
        case APP_CMD_CONFIG_CHANGED:
            /* Timezone moves carry no ActivityInfo CONFIG_ bit (aapt2 rejects
             * "timezone" in android:configChanges) — the only system signal
             * is ACTION_TIMEZONE_CHANGED, which a native activity cannot
             * receive. This is the compensating seam: re-read the device
             * zone on lifecycle/config events (START/RESUME covers "changed
             * in Settings, back to the clock" — the dominant flow), and when
             * it moved: refresh TZ (overwrite: the device zone is the truth
             * now) and poke the payload so it moves its default zone and
             * broadcasts ACTION_TIMEZONE_CHANGED to the attached clocks. */
            refreshDeviceTimeZone(engine);
            break;
    }
}

/* HostBridge.nativeTimeZoneChanged: the ACTION_TIMEZONE_CHANGED delivery
 * (main thread). Same seam body as refreshDeviceTimeZone: move TZ to the
 * device truth and let the payload re-derive + broadcast to its clocks. */
static struct engine *sEngine = nullptr;

static void hostNativeTimeZoneChanged(JNIEnv * /*env*/, jclass /*clazz*/, jstring jzone) {
    if (sEngine == nullptr) return;
    JNIEnv *env = nullptr;
    if (sEngine->app->activity->vm == nullptr) return;
    /* the receiver thread is attached (it is the Java thread calling us) */
    env = sEngine->app->activity->vm->GetEnv((void **)&env, JNI_VERSION_1_6) == JNI_OK ? env : nullptr;
    if (env == nullptr || jzone == nullptr) return;
    const char *zone = env->GetStringUTFChars(jzone, nullptr);
    if (zone == nullptr || zone[0] == '\0') {
        if (zone != nullptr) env->ReleaseStringUTFChars(jzone, zone);
        return;
    }
    setenv("TZ", zone, 1 /* the device zone is the truth now */);
    tzset();
    LOGI("device timezone changed=%s", zone);
    if (sEngine->notifyTimeZone != nullptr)
        sEngine->notifyTimeZone(zone);
    env->ReleaseStringUTFChars(jzone, zone);
}

void android_main(struct android_app *state) {
    LOGI("android_main: CDROID payload host starting");
    gJavaVm = state->activity->vm;
    gActivity = state->activity->clazz;

    /* HostBridge (apk/java/org/cdroid/host/HostBridge.java): the ACTION_
     * TIMEZONE_CHANGED receiver. Loaded through the app class loader
     * (attach-thread FindClass walks the system loader and cannot see the
     * app dex — the BtBridge lesson); its nativeTimeZoneChanged is bound
     * with RegisterNatives below (the payload dlopen never enters a
     * classloader's lib list, so name-based binding would not resolve). */
    {
        JNIEnv *env = nullptr;
        if (state->activity->vm != nullptr
                && state->activity->vm->AttachCurrentThread(&env, nullptr) == JNI_OK
                && env != nullptr) {
            jclass activityClass = env->GetObjectClass(gActivity);
            jmethodID getClassLoader = activityClass
                    ? env->GetMethodID(activityClass, "getClassLoader", "()Ljava/lang/ClassLoader;")
                    : nullptr;
            jobject classLoader = getClassLoader
                    ? env->CallObjectMethod(gActivity, getClassLoader) : nullptr;
            jclass loaderClass = classLoader
                    ? env->GetObjectClass(classLoader) : nullptr;
            jmethodID loadClass = loaderClass
                    ? env->GetMethodID(loaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;")
                    : nullptr;
            jstring bridgeName = loadClass
                    ? env->NewStringUTF("org.cdroid.host.HostBridge") : nullptr;
            jclass bridgeClass = bridgeName
                    ? (jclass)env->CallObjectMethod(classLoader, loadClass, bridgeName) : nullptr;
            if (env->ExceptionCheck()) {
                env->ExceptionClear();
                LOGW("HostBridge load failed — live timezone changes stay "
                     "boot-only for this run");
            }
            if (bridgeClass != nullptr) {
                JNINativeMethod methods[] = {
                    { "nativeTimeZoneChanged", "(Ljava/lang/String;)V",
                      (void *)&hostNativeTimeZoneChanged },
                };
                if (env->RegisterNatives(bridgeClass, methods, 1) == JNI_OK) {
                    jmethodID startMethod = env->GetStaticMethodID(
                            bridgeClass, "start", "(Landroid/content/Context;)V");
                    if (startMethod != nullptr) {
                        env->CallStaticVoidMethod(bridgeClass, startMethod, gActivity);
                        LOGI("HostBridge started (ACTION_TIMEZONE_CHANGED receiver)");
                    }
                } else {
                    LOGW("HostBridge RegisterNatives failed");
                    if (env->ExceptionCheck()) env->ExceptionClear();
                }
            }
            /* references are locals; the bridge keeps its own globals — no
             * DetachCurrentThread: android_main's thread stays for the
             * process lifetime. */
        }
    }
    struct engine engine;
    sEngine = &engine;   // HostBridge timezone callback target
    memset(&engine, 0, sizeof(engine));
    engine.display = EGL_NO_DISPLAY;
    engine.context = EGL_NO_CONTEXT;
    engine.surface = EGL_NO_SURFACE;

    readDeviceConfig(state); /* SCREEN_SIZE / LCD_DENSITY / LANG env seams */
    gFilesDir = getFilesDir(state);
    // Host data dir (AOSP ContextImpl.getDataDir() == filesDir's parent).
    // The payload's LOGICAL package name (e.g. cdroid.deskclock) is not a
    // writable directory inside the host APK's sandbox — CDROID's
    // Context::getDataDir() prefers this seam when set (TZ-seam defensive
    // style; only the glue ever sets it, so x64 behavior is unchanged).
    if (!gFilesDir.empty()) {
        std::string dataDir = gFilesDir;
        static const std::string filesSuffix = "/files";
        if (dataDir.size() > filesSuffix.size()
                && dataDir.compare(dataDir.size() - filesSuffix.size(),
                                   filesSuffix.size(), filesSuffix) == 0) {
            dataDir.erase(dataDir.size() - filesSuffix.size());
        } else {
            const size_t slash = dataDir.rfind('/');
            if (slash != std::string::npos && slash > 0) dataDir.erase(slash);
        }
        if (!dataDir.empty()) setenv("CDROID_DATA_DIR", dataDir.c_str(), 1);
    }
    extractPayloadAssets(state);
    pickPayloadFromAssets(state);
    app_dummy();
    state->userData = &engine;
    state->onAppCmd = engine_handle_cmd;
    state->onInputEvent = engine_handle_input;
    engine.app = state;

    engine.choreographer = AChoreographer_getInstance();
    AChoreographer_postFrameCallback(engine.choreographer, onVsyncCallback, state);

    while (1) {
        int events;
        struct android_poll_source *source;
        /* block: choreographer/input wake us; the old 0-timeout spin pegged a core */
        const int ident = ALooper_pollOnce(-1, nullptr, &events, (void **)&source);
        if (ident >= 0 && source != nullptr) source->process(state, source);
        if (state->destroyRequested != 0) {
            LOGI("destroyRequested: shutting down");
            stopPayload(&engine);
            engine_term_display(&engine);
            return;
        }
    }
}

/* -------- GL helpers ----------------------------------------------------- */

static GLuint createShaderProgram() {
    const char *vertexShaderSource =
        "#version 300 es\n"
        "in vec4 a_position;\n"
        "in vec2 a_texCoord;\n"
        "out vec2 v_texCoord;\n"
        "void main() {\n"
        "    gl_Position = a_position;\n"
        "    v_texCoord = a_texCoord;\n"
        "}\n";
    /* cairo ARGB32 little-endian lands as B,G,R,A bytes; GFXPresent uploads
     * them verbatim as GL_RGBA, so swizzle here */
    const char *fragmentShaderSource =
        "#version 300 es\n"
        "precision mediump float;\n"
        "in vec2 v_texCoord;\n"
        "uniform sampler2D u_texture;\n"
        "out vec4 fragColor;\n"
        "void main() {\n"
        "    fragColor = texture(u_texture, v_texCoord).bgra;\n"
        "}\n";
    GLuint vertexShader = glCreateShader(GL_VERTEX_SHADER);
    glShaderSource(vertexShader, 1, &vertexShaderSource, nullptr);
    glCompileShader(vertexShader);
    GLuint fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(fragmentShader, 1, &fragmentShaderSource, nullptr);
    glCompileShader(fragmentShader);
    GLuint shaderProgram = glCreateProgram();
    glAttachShader(shaderProgram, vertexShader);
    glAttachShader(shaderProgram, fragmentShader);
    glLinkProgram(shaderProgram);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);
    return shaderProgram;
}

static void drawTexture(GLuint shaderProgram, GLuint textureId) {
    const GLfloat vertices[] = {
        -1.0f, -1.0f,   1.0f, -1.0f,
         1.0f,  1.0f,  -1.0f,  1.0f
    };
    /* v flipped: cairo's row 0 is the screen top, GL's v=0 is the bottom —
     * without this the UI renders upside down and taps land mirrored */
    const GLfloat texCoords[] = {
        0.0f, 1.0f,  1.0f, 1.0f,
        1.0f, 0.0f,  0.0f, 0.0f
    };
    glUseProgram(shaderProgram);

    GLint positionHandle = glGetAttribLocation(shaderProgram, "a_position");
    GLint texCoordHandle = glGetAttribLocation(shaderProgram, "a_texCoord");
    GLint textureHandle = glGetUniformLocation(shaderProgram, "u_texture");

    glEnableVertexAttribArray(positionHandle);
    glVertexAttribPointer(positionHandle, 2, GL_FLOAT, GL_FALSE, 0, vertices);
    glEnableVertexAttribArray(texCoordHandle);
    glVertexAttribPointer(texCoordHandle, 2, GL_FLOAT, GL_FALSE, 0, texCoords);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, textureId);
    glUniform1i(textureHandle, 0);

    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);

    glDisableVertexAttribArray(positionHandle);
    glDisableVertexAttribArray(texCoordHandle);
}

/* Screen size, density, locale and timezone feed CDROID's env seams:
 * SCREEN_SIZE (GFXGetDisplaySize), LCD_DENSITY (DisplayMetrics — the 160
 * default makes the UI tiny on modern screens), LANG (Locale::getDefault
 * parses LC_ALL/LC_MESSAGES/LANG, both "zh_CN" and "en-US" spellings) and
 * TZ (cdroid::TimeZone::getDefault resolves TZ, then /etc/localtime, then
 * GMT — Android has no /etc/localtime, so without this seam every zone
 * query falls back to GMT). */
static void readDeviceConfig(struct android_app *state) {
    bool attached = false;
    JNIEnv *env = attachJniEnv(state, attached);

    jobject activity = state->activity->clazz;
    jclass activityClass = env->GetObjectClass(activity);
    jmethodID getResourcesMethod = env->GetMethodID(activityClass, "getResources",
                                                    "()Landroid/content/res/Resources;");
    jobject resources = env->CallObjectMethod(activity, getResourcesMethod);
    jclass resourcesClass = env->GetObjectClass(resources);
    /* returns the metrics object — the old "()V" spelling threw NoSuchMethodError */
    jmethodID getDisplayMetricsMethod = env->GetMethodID(resourcesClass, "getDisplayMetrics",
                                                         "()Landroid/util/DisplayMetrics;");
    jobject displayMetrics = env->CallObjectMethod(resources, getDisplayMetricsMethod);
    jclass displayMetricsClass = env->GetObjectClass(displayMetrics);

    jfieldID widthPixelsField = env->GetFieldID(displayMetricsClass, "widthPixels", "I");
    jfieldID heightPixelsField = env->GetFieldID(displayMetricsClass, "heightPixels", "I");
    jfieldID densityDpiField = env->GetFieldID(displayMetricsClass, "densityDpi", "I");

    const int widthPixelSize = env->GetIntField(displayMetrics, widthPixelsField);
    const int heightPixelSize = env->GetIntField(displayMetrics, heightPixelsField);
    const int densityDpi = env->GetIntField(displayMetrics, densityDpiField);
    char sizevalue[128];
    sprintf(sizevalue, "%dx%d", widthPixelSize, heightPixelSize);
    setenv("SCREEN_SIZE", sizevalue, 1);
    sprintf(sizevalue, "%d", densityDpi);
    setenv("LCD_DENSITY", sizevalue, 1);
    LOGI("Screen=%dx%d density=%ddpi", widthPixelSize, heightPixelSize, densityDpi);

    /* device locale -> CDROID resource/config locale (values-XX selection).
     * Locale.getDefault() is STATIC — the instance-call spelling leaves a
     * pending NoSuchMethodError that aborts on the next JNI call. */
    jclass localeClass = env->FindClass("java/util/Locale");
    jmethodID getDefaultMethod = env->GetStaticMethodID(localeClass, "getDefault",
                                                        "()Ljava/util/Locale;");
    jobject locale = getDefaultMethod ? env->CallStaticObjectMethod(localeClass, getDefaultMethod) : nullptr;
    jstring jtag = nullptr;
    if (locale != nullptr) {
        jmethodID toStringMethod = env->GetMethodID(localeClass, "toString", "()Ljava/lang/String;");
        if (toStringMethod != nullptr)
            jtag = (jstring)env->CallObjectMethod(locale, toStringMethod);
    }
    if (jtag != nullptr) {
        const char *tag = env->GetStringUTFChars(jtag, nullptr);
        if (tag != nullptr && tag[0] != '\0') {
            setenv("LANG", tag, 0 /* don't clobber an explicit env */);
            LOGI("device locale=%s", tag);
        }
        env->ReleaseStringUTFChars(jtag, tag);
        env->DeleteLocalRef(jtag);
    }
    if (env->ExceptionCheck()) { /* locale is a nicety — never abort the host */
        env->ExceptionClear();
        LOGW("device locale read failed; CDROID keeps its default");
    }
    env->DeleteLocalRef(locale);
    env->DeleteLocalRef(localeClass);

    /* device timezone -> CDROID zone default (boot policy: don't clobber
     * an explicit env). TimeZone.getDefault() is STATIC, same as
     * Locale.getDefault() above. */
    {
        const std::string tzid = readDeviceTimeZoneId(env);
        if (!tzid.empty()) {
            setenv("TZ", tzid.c_str(), 0 /* don't clobber an explicit env */);
            tzset();
            LOGI("device timezone=%s", tzid.c_str());
        }
    }

    env->DeleteLocalRef(displayMetricsClass);
    env->DeleteLocalRef(displayMetrics);
    env->DeleteLocalRef(activityClass);
    env->DeleteLocalRef(resources);
    env->DeleteLocalRef(resourcesClass);
    if (attached) state->activity->vm->DetachCurrentThread();
}
