/*********************************************************************************
 * Copyright (C) [2026] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the License holder; either version 2.1 of the
 * License, or (at your option) any later version.
 *********************************************************************************/
// input — the AOSP /system/bin/input role for CDROID: the argv fallback the
// ARTEMIS driver uses when the helper responder is not answering
// (`input tap/swipe/keyevent`, the exact spellings in adb_driver.py).
// Injection rides the kernel/device path the app already watches:
//   uinput  — boards (root): the framework's own VirtualTouchscreen /
//             VirtualKeyboard (AOSP keycode mapping + MT protocol built in);
//             InputEventSource's inotify watch picks the new device up live
//   $DISPLAY — desktop/dev: XTEST fake events; the xlib backend translates
//             X events into the same in-process inject pipe (graph_xlib)
#include <core/virtualinputdevice.h>
#include <view/keycodes.h>
#include <view/keyevent.h>
#include <view/motionevent.h>

#include <fcntl.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

#ifdef HAVE_X11
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/XF86keysym.h>
#include <X11/extensions/XTest.h>
#include <cctype>
#endif

static void usage() {
    fprintf(stderr,
        "usage: input <command> [<args>]\n"
        "  input tap <x> <y>\n"
        "  input swipe <x1> <y1> <x2> <y2> [duration_ms]\n"
        "  input keyevent <code|KEYCODE_NAME>\n"
        "  input text <str>               (%%s escapes a space, like adb)\n"
        "injection: /dev/uinput when writable, else $DISPLAY via XTEST\n");
}

static std::chrono::nanoseconds nowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch());
}

// ---------------------------------------------------------- uinput route

static bool uinputAvailable() {
    const int fd = open("/dev/uinput", O_WRONLY);
    if (fd < 0) return false;
    close(fd);
    return true;
}

static void uinputTap(int x, int y) {
    cdroid::VirtualTouchscreen ts(open("/dev/uinput", O_WRONLY));
    ts.writeTouchEvent(0, cdroid::MotionEvent::TOOL_TYPE_FINGER,
                       cdroid::MotionEvent::ACTION_DOWN,
                       (float)x, (float)y, 1.0f, 1.0f, nowNs());
    usleep(60 * 1000);
    ts.writeTouchEvent(0, cdroid::MotionEvent::TOOL_TYPE_FINGER,
                       cdroid::MotionEvent::ACTION_UP,
                       (float)x, (float)y, 0.0f, 1.0f, nowNs());
}

static void uinputSwipe(int x1, int y1, int x2, int y2, int durationMs) {
    cdroid::VirtualTouchscreen ts(open("/dev/uinput", O_WRONLY));
    ts.writeTouchEvent(0, cdroid::MotionEvent::TOOL_TYPE_FINGER,
                       cdroid::MotionEvent::ACTION_DOWN,
                       (float)x1, (float)y1, 1.0f, 1.0f, nowNs());
    const int steps = durationMs > 0 ? std::max(2, durationMs / 16) : 2;
    for (int i = 1; i <= steps; i++) {
        usleep((durationMs * 1000) / steps);
        ts.writeTouchEvent(0, cdroid::MotionEvent::TOOL_TYPE_FINGER,
                           cdroid::MotionEvent::ACTION_MOVE,
                           (float)(x1 + (x2 - x1) * i / steps),
                           (float)(y1 + (y2 - y1) * i / steps), 1.0f, 1.0f, nowNs());
    }
    usleep(60 * 1000);
    ts.writeTouchEvent(0, cdroid::MotionEvent::TOOL_TYPE_FINGER,
                       cdroid::MotionEvent::ACTION_UP,
                       (float)x2, (float)y2, 0.0f, 1.0f, nowNs());
}

static void uinputKey(int keyCode) {
    cdroid::VirtualKeyboard kb(open("/dev/uinput", O_WRONLY));
    kb.writeKeyEvent(keyCode, cdroid::KeyEvent::ACTION_DOWN, nowNs());
    usleep(50 * 1000);
    kb.writeKeyEvent(keyCode, cdroid::KeyEvent::ACTION_UP, nowNs());
}

static void uinputText(const std::string& text) {
    cdroid::VirtualKeyboard kb(open("/dev/uinput", O_WRONLY));
    for (char c : text) {
        int keyCode = 0;
        bool shift = false;
        if (c >= 'a' && c <= 'z') keyCode = AKEYCODE_A + (c - 'a');
        else if (c >= 'A' && c <= 'Z') { keyCode = AKEYCODE_A + (c - 'A'); shift = true; }
        else if (c >= '1' && c <= '9') keyCode = AKEYCODE_1 + (c - '1');
        else if (c == '0') keyCode = AKEYCODE_0;
        else if (c == ' ') keyCode = AKEYCODE_SPACE;
        else if (c == '.') keyCode = AKEYCODE_PERIOD;
        else if (c == '\n') keyCode = AKEYCODE_ENTER;
        else continue;
        if (shift) {
            kb.writeKeyEvent(AKEYCODE_SHIFT_LEFT,
                             cdroid::KeyEvent::ACTION_DOWN, nowNs());
        }
        kb.writeKeyEvent(keyCode, cdroid::KeyEvent::ACTION_DOWN, nowNs());
        usleep(20 * 1000);
        kb.writeKeyEvent(keyCode, cdroid::KeyEvent::ACTION_UP, nowNs());
        if (shift) {
            kb.writeKeyEvent(AKEYCODE_SHIFT_LEFT,
                             cdroid::KeyEvent::ACTION_UP, nowNs());
        }
        usleep(20 * 1000);
    }
}

// ------------------------------------------------------------- X11 route

#ifdef HAVE_X11

static Display* x11Open() {
    if (getenv("DISPLAY") == nullptr) return nullptr;
    return XOpenDisplay(nullptr);
}

static void x11Tap(Display* dpy, int x, int y) {
    XTestFakeMotionEvent(dpy, -1, x, y, CurrentTime);
    XSync(dpy, False);
    XTestFakeButtonEvent(dpy, 1, True, CurrentTime);
    usleep(60 * 1000);
    XTestFakeButtonEvent(dpy, 1, False, CurrentTime);
    XSync(dpy, False);
}

static void x11Swipe(Display* dpy, int x1, int y1, int x2, int y2, int durationMs) {
    XTestFakeMotionEvent(dpy, -1, x1, y1, CurrentTime);
    XSync(dpy, False);
    XTestFakeButtonEvent(dpy, 1, True, CurrentTime);
    const int steps = durationMs > 0 ? std::max(2, durationMs / 16) : 2;
    for (int i = 1; i <= steps; i++) {
        usleep((durationMs * 1000) / steps);
        XTestFakeMotionEvent(dpy, -1,
                x1 + (x2 - x1) * i / steps, y1 + (y2 - y1) * i / steps, CurrentTime);
        XSync(dpy, False);
    }
    usleep(60 * 1000);
    XTestFakeButtonEvent(dpy, 1, False, CurrentTime);
    XSync(dpy, False);
}

static void x11KeySym(Display* dpy, KeySym sym) {
    const KeyCode code = XKeysymToKeycode(dpy, sym);
    if (code == 0) return;
    XTestFakeKeyEvent(dpy, code, True, CurrentTime);
    usleep(50 * 1000);
    XTestFakeKeyEvent(dpy, code, False, CurrentTime);
    XSync(dpy, False);
}

static void x11Text(Display* dpy, const std::string& text) {
    for (char c : text) {
        const char lower = (char)tolower((unsigned char)c);
        const bool upper = lower != c;
        const char name[2] = {lower, 0};
        const KeySym sym = XStringToKeysym(name);
        if (sym == NoSymbol) continue;
        const KeyCode code = XKeysymToKeycode(dpy, sym);
        if (code == 0) continue;
        if (upper) {
            XTestFakeKeyEvent(dpy, XKeysymToKeycode(dpy, XK_Shift_L), True, CurrentTime);
        }
        XTestFakeKeyEvent(dpy, code, True, CurrentTime);
        usleep(20 * 1000);
        XTestFakeKeyEvent(dpy, code, False, CurrentTime);
        if (upper) {
            XTestFakeKeyEvent(dpy, XKeysymToKeycode(dpy, XK_Shift_L), False, CurrentTime);
        }
        XSync(dpy, False);
    }
}

#endif // HAVE_X11

// ---------------------------------------------------------- key naming

// The subset ARTEMIS/adb actually sends by name; everything else arrives
// as a raw int (which passes through unchanged).
static int keyCodeFromName(const std::string& name) {
    static const std::map<std::string, int> kNames = {
        {"KEYCODE_BACK", AKEYCODE_BACK},
        {"KEYCODE_HOME", AKEYCODE_HOME},
        {"KEYCODE_MENU", AKEYCODE_MENU},
        {"KEYCODE_ENTER", AKEYCODE_ENTER},
        {"KEYCODE_DEL", AKEYCODE_DEL},
        {"KEYCODE_TAB", AKEYCODE_TAB},
        {"KEYCODE_ESCAPE", AKEYCODE_ESCAPE},
        {"KEYCODE_DPAD_UP", AKEYCODE_DPAD_UP},
        {"KEYCODE_DPAD_DOWN", AKEYCODE_DPAD_DOWN},
        {"KEYCODE_DPAD_LEFT", AKEYCODE_DPAD_LEFT},
        {"KEYCODE_DPAD_RIGHT", AKEYCODE_DPAD_RIGHT},
        {"KEYCODE_DPAD_CENTER", AKEYCODE_DPAD_CENTER},
        {"KEYCODE_VOLUME_UP", AKEYCODE_VOLUME_UP},
        {"KEYCODE_VOLUME_DOWN", AKEYCODE_VOLUME_DOWN},
        {"KEYCODE_POWER", AKEYCODE_POWER},
        {"KEYCODE_WAKEUP", AKEYCODE_WAKEUP},
        {"KEYCODE_PASTE", AKEYCODE_PASTE},
        {"KEYCODE_MOVE_END", AKEYCODE_MOVE_END},
        {"KEYCODE_SPACE", AKEYCODE_SPACE},
        {"KEYCODE_UNKNOWN", AKEYCODE_UNKNOWN},
    };
    const auto it = kNames.find(name);
    return it != kNames.end() ? it->second : -1;
}

int main(int argc, char** argv) {
    if (argc < 2) { usage(); return 1; }
    const std::string cmd = argv[1];
    char** rest = argv + 2;
    const int nrest = argc - 2;

    const bool useUinput = uinputAvailable();
#ifdef HAVE_X11
    Display* dpy = useUinput ? nullptr : x11Open();
    if (!useUinput && dpy == nullptr) {
        fprintf(stderr, "Error: no /dev/uinput (writable) and no $DISPLAY\n");
        return 1;
    }
#else
    if (!useUinput) {
        fprintf(stderr, "Error: /dev/uinput not available\n");
        return 1;
    }
#endif

    if (cmd == "tap" && nrest >= 2) {
        const int x = atoi(rest[0]), y = atoi(rest[1]);
        if (useUinput) uinputTap(x, y);
#ifdef HAVE_X11
        else x11Tap(dpy, x, y);
#endif
        return 0;
    }
    if (cmd == "swipe" && nrest >= 4) {
        const int x1 = atoi(rest[0]), y1 = atoi(rest[1]);
        const int x2 = atoi(rest[2]), y2 = atoi(rest[3]);
        const int dur = nrest >= 5 ? atoi(rest[4]) : 300;
        if (useUinput) uinputSwipe(x1, y1, x2, y2, dur);
#ifdef HAVE_X11
        else x11Swipe(dpy, x1, y1, x2, y2, dur);
#endif
        return 0;
    }
    if (cmd == "keyevent" && nrest >= 1) {
        const std::string name = rest[0];
        int keyCode = atoi(name.c_str());
        if (keyCode <= 0) keyCode = keyCodeFromName(name);
        if (keyCode < 0) {
            fprintf(stderr, "Error: unknown keyevent %s\n", name.c_str());
            return 1;
        }
        if (useUinput) {
            uinputKey(keyCode);
            return 0;
        }
#ifdef HAVE_X11
        // AOSP keycode -> X keysym for the common ones the degraded path
        // sends (WAKEUP is a no-op wake on a desktop; BACK reads as Backspace).
        KeySym sym = NoSymbol;
        switch (keyCode) {
        case AKEYCODE_BACK: sym = XK_BackSpace; break;
        case AKEYCODE_HOME: sym = XK_Home; break;
        case AKEYCODE_MENU: sym = XK_Menu; break;
        case AKEYCODE_ENTER: sym = XK_Return; break;
        case AKEYCODE_DEL: sym = XK_BackSpace; break;
        case AKEYCODE_TAB: sym = XK_Tab; break;
        case AKEYCODE_ESCAPE: sym = XK_Escape; break;
        case AKEYCODE_DPAD_UP: sym = XK_Up; break;
        case AKEYCODE_DPAD_DOWN: sym = XK_Down; break;
        case AKEYCODE_DPAD_LEFT: sym = XK_Left; break;
        case AKEYCODE_DPAD_RIGHT: sym = XK_Right; break;
        case AKEYCODE_DPAD_CENTER: sym = XK_Return; break;
        case AKEYCODE_VOLUME_UP: sym = XF86XK_AudioRaiseVolume; break;
        case AKEYCODE_VOLUME_DOWN: sym = XF86XK_AudioLowerVolume; break;
        case AKEYCODE_MOVE_END: sym = XK_End; break;
        default: break;   // WAKEUP and friends: accepted, nothing to wake
        }
        if (sym != NoSymbol) x11KeySym(dpy, sym);
        return 0;
#endif
    }
    if (cmd == "text" && nrest >= 1) {
        std::string text;
        for (int i = 0; i < nrest; i++) {
            if (i) text += ' ';
            text += rest[i];
        }
        // adb's %s escape for spaces
        std::string unescaped;
        for (size_t i = 0; i < text.size(); i++) {
            if (text[i] == '%' && i + 1 < text.size() && text[i + 1] == 's') {
                unescaped += ' ';
                i++;
            } else {
                unescaped += text[i];
            }
        }
        if (useUinput) uinputText(unescaped);
#ifdef HAVE_X11
        else x11Text(dpy, unescaped);
#endif
        return 0;
    }
    usage();
    return 1;
}
