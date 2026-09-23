/*********************************************************************************
 * Copyright (C) [2026] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the License holder; either version 2.1 of the
 * License, or (at your option) any later version.
 *********************************************************************************/
// input — the AOSP /system/bin/input role for CDROID: the argv fallback the
// ARTEMIS driver uses for taps and text (`input tap/swipe/keyevent/text`,
// the exact spellings in adb_driver.py). One injection route, platform
// generic: the framework's own VirtualTouchscreen / VirtualKeyboard over
// uinput — the kernel input subsystem is the cross-process channel, the
// app consumes the very same events through cdinput's evdev read loop
// (InputEventSource's inotify watch picks the fresh device up live).
// No window-system code here on purpose: X/Wayland specifics would make
// the tool per-desktop; boards and dev hosts share this one path.
#include <core/virtualinputdevice.h>
#include <view/keycodes.h>
#include <view/keyevent.h>
#include <view/motionevent.h>

#include <linux/fb.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

static void usage() {
    fprintf(stderr,
        "usage: input <command> [<args>]\n"
        "  input tap <x> <y>\n"
        "  input swipe <x1> <y1> <x2> <y2> [duration_ms]\n"
        "  input keyevent <code|KEYCODE_NAME>\n"
        "  input text <str>               (%%s escapes a space, like adb)\n"
        "injection: uinput (needs /dev/uinput write access)\n");
}

static std::chrono::nanoseconds nowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch());
}

// ---------------------------------------------------- helper bridge

// Prefer the in-process injection lane when the ARTEMIS helper responder is
// up: its tap/swipe/type are the same primitives the agent protocol drives.
// Plain loopback sockets — platform neutral. A dead helper (connect refused
// or timeout) falls through to the uinput kernel route below, which serves
// helper-less targets.
static int helperPort() {
    if (const char* env = getenv("CDROID_HELPER_PORT")) return atoi(env);
    return 18888;
}

static bool helperAction(const std::string& body) {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;
    timeval tv{0, 400000};
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((uint16_t)helperPort());
    if (connect(fd, (sockaddr*)&addr, sizeof(addr)) != 0) { close(fd); return false; }
    char req[1024];
    const int len = snprintf(req, sizeof(req),
        "POST /action HTTP/1.1\r\nHost: 127.0.0.1\r\n"
        "Content-Type: application/json\r\nContent-Length: %zu\r\n"
        "Connection: close\r\n\r\n%s", body.size(), body.c_str());
    if (send(fd, req, len, 0) != len) { close(fd); return false; }
    std::string resp;
    char buf[1024];
    ssize_t n;
    while ((n = recv(fd, buf, sizeof(buf), 0)) > 0) resp.append(buf, (size_t)n);
    close(fd);
    return resp.find("\"success\":true") != std::string::npos;
}

static std::string jsonEsc(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out;
}

static bool uinputAvailable() {
    const int fd = open("/dev/uinput", O_WRONLY);
    if (fd < 0) return false;
    close(fd);
    return true;
}

// Screen dims for the touchscreen's ABS ranges: fb0 when present, else the
// SCREEN_SIZE knob (same sources the wm shim answers from).
static void screenSize(int& w, int& h) {
    w = 1280;
    h = 720;
    const int fd = open("/dev/fb0", O_RDONLY);
    if (fd >= 0) {
        fb_var_screeninfo vinfo;
        if (ioctl(fd, FBIOGET_VSCREENINFO, &vinfo) == 0 && vinfo.xres && vinfo.yres) {
            w = (int)vinfo.xres;
            h = (int)vinfo.yres;
        }
        close(fd);
        return;
    }
    if (const char* env = getenv("SCREEN_SIZE")) sscanf(env, "%dx%d", &w, &h);
}

static int openKb() {
    return cdroid::openUinput("cdroid-virtual-kb", 0x18d1, 0x9001, "artemis/kb",
                              cdroid::DeviceType::KEYBOARD, 0, 0);
}

static int openTs() {
    int w, h;
    screenSize(w, h);
    return cdroid::openUinput("cdroid-virtual-ts", 0x18d1, 0x9002, "artemis/ts",
                              cdroid::DeviceType::TOUCHSCREEN, h, w);
}

// The freshly created uinput node must be picked up by the app first
// (inotify -> open takes ~100-400ms); events written before that are lost
// with the short-lived tool. Hold the device open a beat before writing.
static void settleDevice() {
    usleep(400 * 1000);
}

/* After the final write the process must NOT exit immediately: closing the
 * uinput fd destroys the device and the kernel FLUSHES every client's
 * unread buffer — the app's 20ms poll loses the tail (a tap's UP frame)
 * within the ~200us lifecycle. Linger so the poll drains us first. */
static void lingerDevice() {
    usleep(300 * 1000);
}

static void uinputTap(int x, int y) {
    cdroid::VirtualTouchscreen ts(openTs());
    settleDevice();
    ts.writeTouchEvent(0, cdroid::MotionEvent::TOOL_TYPE_FINGER,
                       cdroid::MotionEvent::ACTION_DOWN,
                       (float)x, (float)y, 1.0f, 1.0f, nowNs());
    usleep(60 * 1000);
    ts.writeTouchEvent(0, cdroid::MotionEvent::TOOL_TYPE_FINGER,
                       cdroid::MotionEvent::ACTION_UP,
                       (float)x, (float)y, 0.0f, 1.0f, nowNs());
    lingerDevice();
}

static void uinputSwipe(int x1, int y1, int x2, int y2, int durationMs) {
    cdroid::VirtualTouchscreen ts(openTs());
    settleDevice();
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
    lingerDevice();
}

static void uinputKey(int keyCode) {
    cdroid::VirtualKeyboard kb(openKb());
    settleDevice();
    kb.writeKeyEvent(keyCode, cdroid::KeyEvent::ACTION_DOWN, nowNs());
    usleep(50 * 1000);
    kb.writeKeyEvent(keyCode, cdroid::KeyEvent::ACTION_UP, nowNs());
    lingerDevice();
}

static void uinputText(const std::string& text) {
    cdroid::VirtualKeyboard kb(openKb());
    settleDevice();
    usleep(100 * 1000);   // first-char grace: focus handoff after a tap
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
    lingerDevice();
}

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

    if (cmd == "tap" && nrest >= 2) {
        char body[96];
        snprintf(body, sizeof(body), "{\"cmd\":\"tap\",\"x\":%d,\"y\":%d}",
                 atoi(rest[0]), atoi(rest[1]));
        if (helperAction(body)) return 0;
        if (!uinputAvailable()) { fprintf(stderr, "Error: no helper and /dev/uinput not writable\n"); return 1; }
        uinputTap(atoi(rest[0]), atoi(rest[1]));
        return 0;
    }
    if (cmd == "swipe" && nrest >= 4) {
        const int dur = nrest >= 5 ? atoi(rest[4]) : 300;
        char body[128];
        snprintf(body, sizeof(body),
                 "{\"cmd\":\"swipe\",\"x1\":%d,\"y1\":%d,\"x2\":%d,\"y2\":%d,\"duration\":%d}",
                 atoi(rest[0]), atoi(rest[1]), atoi(rest[2]), atoi(rest[3]), dur);
        if (helperAction(body)) return 0;
        if (!uinputAvailable()) { fprintf(stderr, "Error: no helper and /dev/uinput not writable\n"); return 1; }
        uinputSwipe(atoi(rest[0]), atoi(rest[1]), atoi(rest[2]), atoi(rest[3]), dur);
        return 0;
    }
    if (cmd == "keyevent" && nrest >= 1) {
        // adb sends flags too ("--meta 1 122" for the select-all clear combo,
        // "--longpress N"): skip flags and their values, take the first bare
        // token as the key.
        std::string name;
        for (int i = 0; i < nrest && name.empty(); i++) {
            if (!strcmp(rest[i], "--meta") || !strcmp(rest[i], "--longpress")) {
                i++;   // consumes the flag's value
                continue;
            }
            if (rest[i][0] != '-') name = rest[i];
        }
        int keyCode = atoi(name.c_str());
        if (keyCode <= 0) keyCode = keyCodeFromName(name);
        if (keyCode < 0) {
            fprintf(stderr, "Error: unknown keyevent %s\n", name.c_str());
            return 1;
        }
        char body[64];
        snprintf(body, sizeof(body), "{\"cmd\":\"keyevent\",\"code\":%d}", keyCode);
        if (helperAction(body)) return 0;
        if (!uinputAvailable()) { fprintf(stderr, "Error: no helper and /dev/uinput not writable\n"); return 1; }
        uinputKey(keyCode);
        return 0;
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
        std::string body = "{\"cmd\":\"type\",\"text\":\"" + jsonEsc(unescaped) + "\",\"append\":false}";
        if (helperAction(body)) return 0;
        if (!uinputAvailable()) { fprintf(stderr, "Error: no helper and /dev/uinput not writable\n"); return 1; }
        uinputText(unescaped);
        return 0;
    }
    usage();
    return 1;
}
