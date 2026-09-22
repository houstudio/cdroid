/*********************************************************************************
 * Copyright (C) [2026] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the License holder; either version 2.1 of the
 * License, or (at your option) any later version.
 *********************************************************************************/
#ifndef __ARTEMIS_HELPER_H__
#define __ARTEMIS_HELPER_H__
#include <atomic>
#include <string>
#include <thread>

namespace cdroid {

// The ARTEMIS accessibility-helper responder, in-process.
//
// ARTEMIS (github.com/google/artemis) drives an Android device by installing
// com.artemis.helper — an accessibility service that answers a tiny HTTP
// protocol on device-loopback 127.0.0.1:18888 (reached through
// `adb forward tcp:N tcp:18888`): /ping /snapshot /dump /dump_xml /action,
// protocol version 2. The handshake that surrounds it (pm install,
// dumpsys package, settings put secure, am broadcast) is answered by the
// src/cmds shims; this class IS the other end — the semantic half.
//
// Everything the protocol needs only exists inside the process that owns
// the View tree, so the responder lives here rather than in a CLI tool:
//   /snapshot  — the active window's a11y tree as uiautomator-compatible
//                XML (the host's primary parse path) + a screenshot taken
//                off the primary surface
//   /action    — tap/swipe (InputEventSource's inject queue, thread-safe),
//                type/clear (focused TextView), global keys
//
// auth is reported as not required: the host then never pushes a session
// token (helper_manager only provisions one when auth_required is true),
// so the 401 dance never happens. The socket is loopback-only, matching
// the real helper.
//
// Started by the --artemis-helper app flag; a detached thread, one request
// per connection (Connection: close), exactly like the Java CommandServer.
class ArtemisHelper {
public:
    static constexpr int DEFAULT_PORT = 18888;

    static ArtemisHelper& getInstance();

    // Binds 127.0.0.1:<port> and starts serving (idempotent). Safe to call
    // from the App constructor: the server thread only bridges onto the
    // main looper, which is prepared before any app flag is applied.
    //
    // The port is PER-APP: a server host runs many CDROID apps side by side
    // and only one listener can own a port — default 18888 fits the single-
    // app device; multi-app hosts must assign each app its own (the ARTEMIS
    // host side reaches it through `adb forward tcp:N tcp:<port>`, so the
    // assignment lives in deployment config, not here).
    void start(int port = DEFAULT_PORT);
    void stop();
    bool isRunning() const { return mRunning; }
    int port() const { return mPort; }

private:
    ArtemisHelper() = default;
    ~ArtemisHelper() = default;
    ArtemisHelper(const ArtemisHelper&) = delete;
    ArtemisHelper& operator=(const ArtemisHelper&) = delete;

    void serverLoop(int port);

    std::atomic<bool> mRunning{false};
    int mListenFd = -1;
    int mPort = DEFAULT_PORT;
};

} // namespace cdroid
#endif /*__ARTEMIS_HELPER_H__*/
