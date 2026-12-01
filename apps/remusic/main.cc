/*********************************************************************************
 * CDROID port of com.wm.remusic — a 2016 NetEase-Cloud-Music-styled local music
 * player (originally Baidu-ting-backed; online path trimmed offline here).
 * UI-fidelity port: original layouts/drawables/strings, in-process playback
 * service (queue/shuffle/repeat/history persisted via SharedPreferences).
 *********************************************************************************/
#include <cdroid.h>
#include <csignal>
#include <unistd.h>
#include <cdlog.h>

/* Only glibc provides backtrace(3); bionic and musl (OpenWrt toolchains,
 * e.g. tinat113) do not - unwind by hand there instead. */
#if !defined(__ANDROID__) && defined(__GLIBC__)
#include <execinfo.h>
#else
#include <unwind.h>
#include <dlfcn.h>
#endif

#if defined(__ANDROID__) || !defined(__GLIBC__)
/* bionic/musl have no backtrace(3); unwind by hand and log module+offset
 * per frame (addr2line offline). */
static _Unwind_Reason_Code unwindFrame(struct _Unwind_Context *ctx, void *data) {
    int *n = (int *)data;
    const uintptr_t pc = _Unwind_GetIP(ctx);
    Dl_info info = {};
    if (dladdr((void *)pc, &info) && info.dli_fname) {
        const char *base = strrchr(info.dli_fname, '/');
        LOGE("frame #%d %s+%p", (*n)++, base ? base + 1 : info.dli_fname,
             (void *)(pc - (uintptr_t)info.dli_fbase));
    } else {
        LOGE("frame #%d pc=%p", (*n)++, (void *)pc);
    }
    return _URC_NO_REASON;
}
#endif

// apport eats core dumps; print the crash backtrace straight to stderr.
static void segvTrace(int sig) {
#if defined(__ANDROID__) || !defined(__GLIBC__)
    int n = 0;
    _Unwind_Backtrace(unwindFrame, &n);
#else
    void* frames[40];
    const int n = backtrace(frames, 40);
    backtrace_symbols_fd(frames, n, STDERR_FILENO);
#endif
    _exit(128 + sig);
}

#include <R.h>
#include <core/cxxopts.h>
#include <content/intent.h>

#include "src/musicplayer.h"
#include "src/playliststore.h"
#include "src/themestore.h"

// Registered at static init, before App's ctor parses argv (deskclock pattern).
// Dev/test hook: skip the library and land on the now-playing screen directly.
static const bool sAppOptionsRegistered = cdroid::App::addAppOptions("remusic",
        [](cxxopts::OptionAdder& add){
            add("open-playing","launch straight into the now-playing screen",
                cxxopts::value<bool>()->implicit_value("1"));
        });

int main(int argc, const char* argv[]) {
    signal(SIGSEGV, segvTrace);
    signal(SIGABRT, segvTrace);
    cdroid::App app(argc, argv);

    // MainApplication.onCreate equivalent: wire the playback singleton.
    remusic::MusicPlayer::init(app);
    remusic::PlaylistStore::get().init(&app);
    remusic::ThemeStore::get().init(&app);

    // Launch through the ActivityFactory registry (REGISTER_ACTIVITY keys),
    // the same path the manifest launcher intent resolves to.
    cdroid::Intent intent;
    intent.setClassName("cdroid.remusic",
            app.hasSwitch("open-playing") ? "PlayingActivity" : "MainActivity")
          .setAction(cdroid::Intent::ACTION_MAIN);
    app.startActivity(intent);

    return app.exec();
}
