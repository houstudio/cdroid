/*********************************************************************************
 * Copyright (C) [2026] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the License holder; either version 2.1 of
 * the License, or (at your option) any later version.
 *********************************************************************************/
#ifndef __ARTEMIS_HELPER_H__
#define __ARTEMIS_HELPER_H__
#include <core/cdroidefs.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <core/handler.h>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace cdroid {

class AccessibilityNodeInfo;
struct Json;
struct NodeData;
struct TreeData;
struct DumpOptions;
struct HttpRequest;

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
// Started by the --artemis-helper app flag; a detached accept thread with one
// detached thread per keep-alive connection (a serial accept loop let one
// held session starve every other client). ~App calls stop(), which kicks
// live connections out of their parked recv and waits for their threads
// BEFORE the GUI singletons die.
class CDROID_PUBLIC_API ArtemisHelper {
public:
    static constexpr int DEFAULT_PORT = 18888;
    // postToUi()'s default wait; the host allows 6s (8s for /snapshot).
    static constexpr int kBridgeTimeoutMs = 5000;

    static ArtemisHelper& getInstance();

    // Binds <bind-all ? 0.0.0.0 : 127.0.0.1>:<port> and starts serving
    // (idempotent). Safe to call from the App constructor: the server thread
    // only bridges onto the main looper, which is prepared before any app
    // flag is applied.
    //
    // The port is PER-APP: a server host runs many CDROID apps side by side
    // and only one listener can own a port — default 18888 fits the single-
    // app device; multi-app hosts hand each app its own port and may bind
    // all interfaces (--helper-bind all) so agents reach
    // http://<server-ip>:<port> directly, no adb forward tunnel at all
    // (trusted intranet only: the control port is unauthenticated).
    void start(int port = DEFAULT_PORT, bool bindAll = false);

    /** --shot-quality/--shot-scale: JPEG quality (1-100, default 80, the
     *  Java-helper value) and downscale denominator (default 2 = half).
     *  --shot-format png switches the codec to lossless PNG (text UIs:
     *  smaller than q80 AND keeps 1px carets legible for the vision model). */
    static void setShotParams(int quality, int scaleDenom);
    static void setShotFormatPng(bool png);
    // Idempotent: closes the listener, kicks live connections out of their
    // parked recv, and waits (bounded) for the connection threads — called
    // by ~App before the GUI singletons are destroyed.
    void stop();
    bool isRunning() const { return mRunning; }
    int port() const { return mPort; }
    // The in-file postToUi bridge posts through this (see artemishelper.cc).
    Handler& uiHandler() { return mUiHandler; }

private:
    ArtemisHelper();
    ~ArtemisHelper() = default;
    ArtemisHelper(const ArtemisHelper&) = delete;
    ArtemisHelper& operator=(const ArtemisHelper&) = delete;

    // ---- protocol internals. Definitions live in artemishelper.cc; they are
    // grouped as class members so no mutable state lives at file scope (the
    // pure text/json/xml utilities and payload structs stay in the .cc). ----

    // a11y tree collection + screen capture — run on the UI thread via
    // postToUi (composition owns the surface).
    void collectTree(TreeData& t, bool wantShot);
    static void collectNode(AccessibilityNodeInfo* n, int depth, int index,
                            NodeData& out, TreeData& t);
    void captureScreen(TreeData& t);
    static void readScreenSize(TreeData& t);

    // tree serialization (pure, static).
    static void writeXmlNode(const NodeData& n, const std::string& pkg,
                             std::string& out, int& nodeSeq);
    static std::string treeToXml(const TreeData& t);
    static void nodeToJsonArray(const NodeData& n, const std::string& pkg,
                                std::string& out, bool& first);
    static std::string treeToElements(const TreeData& t);
    static void nodeToTreeJson(const NodeData& n, const std::string& pkg,
                               std::string& out);
    static std::string treeToJson(const TreeData& t);

    // UI-thread bridge + protocol responders.
    bool postToUi(const std::function<void()>& fn,
                  int timeoutMs = kBridgeTimeoutMs);
    TreeData buildTreeOnUi(bool wantShot = true);
    std::string buildPing();
    std::string buildSnapshotJson(const DumpOptions& opts);
    std::string buildDumpXml(const DumpOptions& opts);

    // injection — executed on the connection threads; pacing sleeps run
    // there too, never on the UI thread.
    void injectMotion(int action, float x, float y,
                      int64_t downTime, int64_t eventTime);
    bool injectTap(double x, double y);
    bool injectLongPress(double x, double y, long duration);
    bool injectSwipe(double x1, double y1, double x2, double y2, long duration);
    bool injectTypeText(const std::string& text, bool append);
    bool performGlobal(const std::string& name);
    std::string executeCommand(const Json& cmd);

    // http plumbing (connection threads).
    static bool readAll(int fd, std::string& out, size_t want, size_t cap);
    static bool recvRequest(int fd, HttpRequest& req);
    static bool sendAll(int fd, const std::string& data);
    static void respond(int fd, int code, const char* contentType,
                        const std::string& body, bool keepAlive = false);
    void handleConnection(int fd);
    static int tryListen(int port, bool bindAll);
    void serverLoop(int fd);
    void connectionMain(int client);
    void unregisterConnection(int client);

    std::atomic<bool> mRunning{false};
    int mListenFd = -1;
    int mPort = DEFAULT_PORT;
    // The main-looper bridge every responder posts through. A member (not a
    // function-local static): its destruction rides the singleton's, and
    // stop() has already drained every connection thread by then, so nobody
    // posts into a dying Handler.
    Handler mUiHandler;
    // One gesture stream process-wide: with thread-per-connection serving,
    // two clients interleaving their DOWN/MOVE/UP sequences into the single
    // injection queue would leave both gestures mangled (a DOWN without its
    // UP). Whole gestures serialize here; pacing sleeps stay on the
    // connection thread, so a waiter only parks its own connection — the
    // same global ordering the old serial accept loop produced.
    std::mutex mGestureMutex;
    // The --shot-* knobs (formerly file-scope globals; set through the
    // static setters, read on the UI thread inside captureScreen).
    int mShotQuality = 80;
    int mShotScaleDenom = 2;
    int mShotPng = 0;
    // Connection-thread governance (stop() must not race live threads):
    // count + fd registry under mConnMutex; mConnCv signals exits so stop()
    // can wait for a drained server. mActiveConns doubles as the cap token.
    std::mutex mConnMutex;
    std::condition_variable mConnCv;
    int mActiveConns = 0;
    std::vector<int> mConnFds;
};

} // namespace cdroid
#endif /*__ARTEMIS_HELPER_H__*/
