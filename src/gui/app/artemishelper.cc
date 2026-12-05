/*********************************************************************************
 * Copyright (C) [2026] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the License holder; either version 2.1 of the
 * License, or (at your option) any later version.
 *********************************************************************************/
// The ARTEMIS helper responder, implemented (see artemishelper.h for the
// protocol story). Wire shapes are byte-compatible with the Java
// CommandServer/HierarchyDumper in artemis's packages/: field names, the
// uiautomator XML attribute order, "Connection: close" one-request-per-
// connection, and the JSON-RPC line mode. auth_required is answered false,
// which makes the host skip the token dance entirely.
#include <app/artemishelper.h>
#include <app/uiautomation.h>
#include <accessibilityservice/accessibilityservice.h>
#include <core/app.h>
#include <core/graphdevice.h>
#include <core/handler.h>
#include <core/inputeventsource.h>
#include <core/inputmethodmanager.h>
#include <core/looper.h>
#include <core/systemclock.h>
#include <core/windowmanager.h>
#include <view/accessibility/accessibilitynodeinfo.h>
#include <view/keyevent.h>
#include <view/motionevent.h>
#include <view/view.h>
#include <widget/cdwindow.h>
#include <widget/textview.h>
#include <text/selection.h>
#include <text/editable.h>
#include <cairomm/surface.h>
#include <imageencoder.h>
#include <porting/cdlog.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace cdroid {

// ---- payload types (cdroid scope so the private method declarations in
// artemishelper.h can name them; nothing outside this TU uses them) ----

// Minimal JSON reader payload for /action bodies: objects, arrays, strings
// (with \uXXXX → UTF-8), numbers, booleans, null. The bodies are flat, but
// the parser is general enough not to care.
struct Json {
    enum Type { NUL, BOOL, NUM, STR, OBJ, ARR } type = NUL;
    bool boolean = false;
    double num = 0;
    std::string str;
    std::map<std::string, Json> obj;
    std::vector<Json> arr;

    const Json& at(const std::string& key) const {
        static const Json kNull;
        const auto it = obj.find(key);
        return it == obj.end() ? kNull : it->second;
    }
};

struct NodeData {
    int index = 0;
    std::string text, resId, cls, desc, state;
    int l = 0, t = 0, r = 0, b = 0;
    bool checkable = false, checked = false, clickable = false, enabled = true,
         focusable = false, focused = false, scrollable = false,
         longClickable = false, password = false, selected = false,
         visible = true, editable = false, windowRoot = false;
    std::vector<NodeData> children;
};

struct TreeData {
    bool ok = false;
    std::string error;
    std::string pkg;
    int width = 0, height = 0, rotation = 0;
    int nodeCount = 0, skippedInvisible = 0;
    bool truncated = false;
    bool hasShot = false;
    std::string png;
    std::string shotError;
    std::vector<NodeData> roots;
    int64_t elapsedMs = 0;
};

struct DumpOptions {
    bool xml = false, elements = false, tree = false, includeInvisible = false;
    bool wantShot = true;   // shot=0 skips the image (tree-only consumers)
    // forSnapshot(): xml only. forDump(): everything.
    static DumpOptions snapshotDefaults() { return DumpOptions{true, false, false, false}; }
    static DumpOptions dumpDefaults() { return DumpOptions{true, true, true, false}; }

    void applyQuery(const std::map<std::string, std::string>& query) {
        const auto fields = query.find("fields");
        if (fields != query.end()) {
            xml = elements = tree = false;
            std::string rest = fields->second;
            size_t pos = 0;
            while (pos <= rest.size()) {
                size_t comma = rest.find(',', pos);
                std::string token = rest.substr(pos,
                        comma == std::string::npos ? std::string::npos : comma - pos);
                while (!token.empty() && token.back() == ' ') token.pop_back();
                if (token == "xml") xml = true;
                else if (token == "elements") elements = true;
                else if (token == "tree") tree = true;
                if (comma == std::string::npos) break;
                pos = comma + 1;
            }
        }
        const auto inv = query.find("include_invisible");
        if (inv != query.end())
            includeInvisible = inv->second == "1" || inv->second == "true";
        const auto shot = query.find("shot");
        if (shot != query.end() && (shot->second == "0" || shot->second == "false"))
            wantShot = false;
    }
};

struct HttpRequest {
    std::string method, path;
    std::map<std::string, std::string> query;
    std::map<std::string, std::string> headers;   // lowercase names
    std::string body;
};

namespace {

// MotionEvent flag marking our injections — autotest's recorder-suppression
// marker (UiAutoTest::FLAG_INJECTED_BY_TEST). Same value, so a concurrent
// --auto-test-record session does not echo agent actions into its script.
constexpr int32_t kInjectedFlag = 0x20000000;

constexpr int kMaxDepth = 75;     // HierarchyDumper.MAX_DEPTH
constexpr int kMaxNodes = 8000;   // HierarchyDumper.MAX_NODES
constexpr size_t kMaxHeaderBytes = 16 * 1024;
constexpr size_t kMaxBodyBytes = 4 * 1024 * 1024;
constexpr int kMaxConnections = 8;      // parked keep-alive threads cap

// ---------------------------------------------------------------- json out

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            } else {
                out += (char)c;   // UTF-8 passes through
            }
        }
    }
    return out;
}

std::string jsonString(const std::string& s) { return "\"" + jsonEscape(s) + "\""; }

std::string base64Encode(const std::string& raw) {
    static const char kTable[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((raw.size() + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < raw.size(); i += 3) {
        const uint32_t v = (uint8_t)raw[i] << 16 | (uint8_t)raw[i + 1] << 8 | (uint8_t)raw[i + 2];
        out += kTable[(v >> 18) & 63]; out += kTable[(v >> 12) & 63];
        out += kTable[(v >> 6) & 63];  out += kTable[v & 63];
    }
    const size_t rem = raw.size() - i;
    if (rem == 1) {
        const uint32_t v = (uint8_t)raw[i] << 16;
        out += kTable[(v >> 18) & 63]; out += kTable[(v >> 12) & 63]; out += "==";
    } else if (rem == 2) {
        const uint32_t v = (uint8_t)raw[i] << 16 | (uint8_t)raw[i + 1] << 8;
        out += kTable[(v >> 18) & 63]; out += kTable[(v >> 12) & 63];
        out += kTable[(v >> 6) & 63];  out += '=';
    }
    return out;   // NO_WRAP: no line breaks, exactly like Base64.NO_WRAP
}

// ----------------------------------------------------------------- xml out

// XmlUtils.escape: the five named entities plus TAB/LF/CR numerics; the
// remaining control chars are dropped silently (invalid in XML 1.0).
std::string xmlEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
        case '&': out += "&amp;"; break;
        case '<': out += "&lt;"; break;
        case '>': out += "&gt;"; break;
        case '"': out += "&quot;"; break;
        case '\'': out += "&apos;"; break;
        case '\t': out += "&#9;"; break;
        case '\n': out += "&#10;"; break;
        case '\r': out += "&#13;"; break;
        default:
            if (c >= 0x20 || c >= 0x80) out += (char)c;   // keep printable + UTF-8
        }
    }
    return out;
}

// ---------------------------------------------------------------- json in

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7f) out += (char)cp;
    else if (cp <= 0x7ff) { out += (char)(0xc0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3f)); }
    else if (cp <= 0xffff) { out += (char)(0xe0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3f)); out += (char)(0x80 | (cp & 0x3f)); }
    else { out += (char)(0xf0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3f)); out += (char)(0x80 | ((cp >> 6) & 0x3f)); out += (char)(0x80 | (cp & 0x3f)); }
}

struct JsonParser {
    const char* p;
    const char* end;
    bool ok = true;

    void ws() { while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++; }
    bool lit(const char* s) {
        const size_t n = strlen(s);
        if ((size_t)(end - p) < n || strncmp(p, s, n) != 0) return false;
        p += n;
        return true;
    }

    Json value() {
        Json j;
        ws();
        if (p >= end) { ok = false; return j; }
        if (*p == '{') return object();
        if (*p == '[') return array();
        if (*p == '"') { j.type = Json::STR; j.str = string(); return j; }
        if (lit("true")) { j.type = Json::BOOL; j.boolean = true; return j; }
        if (lit("false")) { j.type = Json::BOOL; j.boolean = false; return j; }
        if (lit("null")) return j;
        return number();
    }

    Json object() {
        Json j;
        j.type = Json::OBJ;
        p++;   // '{'
        ws();
        if (p < end && *p == '}') { p++; return j; }
        while (ok) {
            ws();
            if (p >= end || *p != '"') { ok = false; break; }
            std::string key = string();
            ws();
            if (p >= end || *p != ':') { ok = false; break; }
            p++;
            j.obj[key] = value();
            ws();
            if (p < end && *p == ',') { p++; continue; }
            if (p < end && *p == '}') { p++; break; }
            ok = false;
        }
        return j;
    }

    Json array() {
        Json j;
        j.type = Json::ARR;
        p++;   // '['
        ws();
        if (p < end && *p == ']') { p++; return j; }
        while (ok) {
            j.arr.push_back(value());
            ws();
            if (p < end && *p == ',') { p++; continue; }
            if (p < end && *p == ']') { p++; break; }
            ok = false;
        }
        return j;
    }

    std::string string() {
        std::string out;
        p++;   // '"'
        while (p < end) {
            const char c = *p;
            if (c == '"') { p++; return out; }
            if (c == '\\') {
                p++;
                if (p >= end) break;
                switch (*p) {
                case '"': out += '"'; p++; break;
                case '\\': out += '\\'; p++; break;
                case '/': out += '/'; p++; break;
                case 'b': out += '\b'; p++; break;
                case 'f': out += '\f'; p++; break;
                case 'n': out += '\n'; p++; break;
                case 'r': out += '\r'; p++; break;
                case 't': out += '\t'; p++; break;
                case 'u': {
                    if (end - p < 5) { ok = false; return out; }
                    uint32_t cp = 0;
                    for (int i = 1; i <= 4; i++) {
                        const char h = p[i];
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= h - '0';
                        else if (h >= 'a' && h <= 'f') cp |= h - 'a' + 10;
                        else if (h >= 'A' && h <= 'F') cp |= h - 'A' + 10;
                        else { ok = false; return out; }
                    }
                    p += 5;
                    if (cp >= 0xd800 && cp <= 0xdbff && end - p >= 6
                            && p[0] == '\\' && p[1] == 'u') {
                        uint32_t lo = 0;
                        bool loOk = true;
                        for (int i = 2; i <= 5; i++) {
                            const char h = p[i];
                            lo <<= 4;
                            if (h >= '0' && h <= '9') lo |= h - '0';
                            else if (h >= 'a' && h <= 'f') lo |= h - 'a' + 10;
                            else if (h >= 'A' && h <= 'F') lo |= h - 'A' + 10;
                            else { loOk = false; break; }
                        }
                        if (loOk && lo >= 0xdc00 && lo <= 0xdfff) {
                            cp = 0x10000 + ((cp - 0xd800) << 10) + (lo - 0xdc00);
                            p += 6;
                        }
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: ok = false; return out;
                }
            } else {
                out += c;
                p++;
            }
        }
        ok = false;
        return out;
    }

    Json number() {
        Json j;
        j.type = Json::NUM;
        char* endp = nullptr;
        j.num = strtod(p, &endp);
        if (endp == p) { ok = false; return j; }
        p = endp;
        return j;
    }
};

bool parseJson(const std::string& text, Json& out) {
    JsonParser parser{text.data(), text.data() + text.size()};
    out = parser.value();
    parser.ws();
    return parser.ok && parser.p == parser.end;
}

// ---------------------------------------------------- tree data (UI thread)

// Screenshot sink, straight at the cairo C API: vendored cairomm's
// write_to_png_stream slot machinery passes a garbage closure on the second
// call (slot stored per-surface, deleted as "old" then re-registered — the
// heap slot ends up dangling by the time cairo invokes it) and SEGVs, so
// this bypasses the wrapper entirely. The closure carries the destination.
cairo_status_t pngWrite(void* closure, const unsigned char* data, unsigned int length) {
    static_cast<std::string*>(closure)->append((const char*)data, length);
    return CAIRO_STATUS_SUCCESS;
}

} // namespace

void ArtemisHelper::collectNode(AccessibilityNodeInfo* n, int depth, int index,
                                 NodeData& out, TreeData& t) {
    // n is pool-owned (obtain/recycle): extract the data, walk the children
    // (fresh obtains of their own), then recycle — the autotest dump rule.
    out.index = index;
    out.text = n->getText();
    out.resId = n->getViewIdResourceName();
    out.cls = n->getClassName();
    out.desc = n->getContentDescription();
    out.state = n->getStateDescription();
    Rect b;
    n->getBoundsInScreen(b);
    out.l = b.left; out.t = b.top;
    out.r = b.right(); out.b = b.bottom();
    out.checkable = n->isCheckable();   out.checked = n->isChecked();
    out.clickable = n->isClickable();   out.enabled = n->isEnabled();
    out.focusable = n->isFocusable();   out.focused = n->isFocused();
    out.scrollable = n->isScrollable(); out.longClickable = n->isLongClickable();
    out.password = n->isPassword();     out.selected = n->isSelected();
    out.visible = n->isVisibleToUser();
    out.editable = out.cls.find("EditText") != std::string::npos;
    t.nodeCount++;
    if (depth >= kMaxDepth || t.nodeCount >= kMaxNodes) {
        t.truncated = true;
        n->recycle();
        return;
    }
    for (int i = 0; i < n->getChildCount(); i++) {
        AccessibilityNodeInfo* c = n->getChild(i);
        if (c == nullptr) continue;
        if (!c->isVisibleToUser()) {   // invisible subtrees are skipped, root aside
            t.skippedInvisible++;
            c->recycle();
            continue;
        }
        NodeData cd;
        collectNode(c, depth + 1, i, cd, t);
        out.children.push_back(std::move(cd));
    }
    n->recycle();
}

// The screenshot reads the primary canvas's target — the ImageSurface the
// compositor blits into — so it stays backend-neutral: whatever cdgraph
// backend owns the screen keeps that surface current (graph_xlib presents
// it to X itself; see GFXBlit's main-surface path). Must run on the UI
// thread (composition owns the surface).
//
// Encoding is JPEG q80 (Java-helper parity — HierarchyDumper returns JPEG
// quality 80): the host re-encodes to JPEG q80 anyway before the model call,
// so a lossless PNG only ever lived on the loopback hop, while the model's
// vision-token bill scales with pixel count. Quality/scale are the
// --shot-quality/--shot-scale knobs (mShot* members).
void ArtemisHelper::captureScreen(TreeData& t) {
    Canvas* primary = GraphDevice::getInstance().getPrimaryContext();
    if (primary == nullptr) {
        t.shotError = "takeScreenshot failed: no primary context";
        return;
    }
    Cairo::RefPtr<Cairo::Surface> target = primary->get_target();
    if (target == nullptr) {
        t.shotError = "takeScreenshot failed: no target surface";
        return;
    }
    // The primary target IS the on-screen ImageSurface — its size is the
    // screen size (GraphDevice exposes no getters of its own).
    if (auto img = std::dynamic_pointer_cast<Cairo::ImageSurface>(target)) {
        t.width = img->get_width();
        t.height = img->get_height();
    }
    // Downscale per --shot-scale before encoding: the vision-token bill (and
    // payload) drops with the pixels. t.width/t.height keep reporting the
    // SCREEN size regardless: the host normalizes element bounds (always in
    // screen pixels) and pixel taps against these dims, so reporting the
    // downscaled bitmap size would silently halve every injected coordinate
    // whenever the scale changes (it also has to match the shot=0 path,
    // readScreenSize).
    const int w = t.width, h = t.height;
    const int denom = mShotScaleDenom > 1 ? mShotScaleDenom : 1;
    Cairo::RefPtr<Cairo::ImageSurface> frame;
    if (denom > 1 && w > 0 && h > 0) {
        frame = Cairo::ImageSurface::create(
                Cairo::ImageSurface::Format::ARGB32, w / denom, h / denom);
        Cairo::RefPtr<Cairo::Context> ctx = Cairo::Context::create(frame);
        ctx->scale(1.0 / denom, 1.0 / denom);
        ctx->set_source(target, 0, 0);
        ctx->paint();
    } else {
        frame = std::dynamic_pointer_cast<Cairo::ImageSurface>(target);
    }
    if (frame == nullptr) {
        t.shotError = "takeScreenshot failed: no image surface";
        return;
    }
    // Frame -> JPEG/PNG (format/quality/scale = the --shot-* knobs) through
    // the codec library's Bitmap.compress face (Java-helper parity: JPEG q80;
    // --shot-format png serves text UIs, where lossless beats q80 on both
    // size and 1px-caret legibility).
    frame->flush();
    const CompressFormat fmt = mShotPng ? CompressFormat::PNG : CompressFormat::JPEG;
    if (!compress(frame.get(), fmt, mShotQuality, t.png)) {
        t.shotError = mShotPng ? "takeScreenshot failed: png encode error"
                                : "takeScreenshot failed: jpeg encode error";
        return;
    }
    t.hasShot = true;
}

void ArtemisHelper::readScreenSize(TreeData& t) {
    Canvas* primary = GraphDevice::getInstance().getPrimaryContext();
    if (primary == nullptr) return;
    Cairo::RefPtr<Cairo::Surface> target = primary->get_target();
    if (target == nullptr) return;
    if (auto img = std::dynamic_pointer_cast<Cairo::ImageSurface>(target)) {
        t.width = img->get_width();
        t.height = img->get_height();
    }
}

void ArtemisHelper::collectTree(TreeData& t, bool wantShot) {
    const auto t0 = std::chrono::steady_clock::now();
    t.pkg = App::getInstance().getPackageName();
    // Deterministic post-injection reads: within one Looper iteration posted
    // runnables run BEFORE the event-handler drain, so a tap enqueued just
    // before this snapshot (same wake cycle, any connection) would still be
    // pending — deliver pending injections first, then walk the tree.
    InputEventSource::getInstance().flushInjectedEvents();
    // Dump EVERY window, like the Java helper: an active window alone hides
    // the rest of the screen (a PopupWindow or IME on top collapses the
    // snapshot onto its own 3-node tree and the agent goes blind). Each
    // window contributes one root node; window_count reports how many.
    WindowManager::getInstance().enumWindows([&](Window* w) -> bool {
        WindowManager::getInstance().setAccessibilityFetchFlags(
                w, AccessibilityNodeInfo::FLAG_REPORT_VIEW_IDS);
        AccessibilityNodeInfo* root = w->createAccessibilityNodeInfo();
        if (root != nullptr) {
            root->setSealed(true);   // the service boundary seals roots; getters enforce it
            NodeData rd;
            rd.windowRoot = true;
            collectNode(root, 0, 0, rd, t);
            t.roots.push_back(std::move(rd));
        }
        return true;   // keep enumerating
    });
    if (t.roots.empty()) {
        t.error = "No active window or root node found";
        return;
    }
    if (wantShot) captureScreen(t); else readScreenSize(t);
    const auto t1 = std::chrono::steady_clock::now();
    t.elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
    t.ok = true;
}

// ------------------------------------------------------ tree serialization

// A11yNode.writeXml's fixed attribute order.
void ArtemisHelper::writeXmlNode(const NodeData& n, const std::string& pkg,
                                  std::string& out, int& nodeSeq) {
    char buf[256];
    out += "<node index=\"";
    snprintf(buf, sizeof(buf), "%d", n.index);
    out += buf;
    out += "\" text=\"" + xmlEscape(n.text);
    out += "\" resource-id=\"" + xmlEscape(n.resId);
    out += "\" class=\"" + xmlEscape(n.cls);
    out += "\" package=\"" + xmlEscape(pkg);
    out += "\" content-desc=\"" + xmlEscape(n.desc);
    const char* bools[] = {"checkable", "checked", "clickable", "enabled", "focusable",
                           "focused", "scrollable", "long-clickable", "password",
                           "selected", "visible-to-user"};
    const bool vals[] = {n.checkable, n.checked, n.clickable, n.enabled, n.focusable,
                         n.focused, n.scrollable, n.longClickable, n.password,
                         n.selected, n.visible};
    for (size_t i = 0; i < sizeof(bools) / sizeof(bools[0]); i++) {
        out += "\" ";   // closing quote of the previous attr + separator
        out += bools[i];
        out += "=\"";
        out += vals[i] ? "true" : "false";
    }
    out += "\" bounds=\"";
    snprintf(buf, sizeof(buf), "[%d,%d][%d,%d]", n.l, n.t, n.r, n.b);
    out += buf;
    out += "\" drawing-order=\"";
    snprintf(buf, sizeof(buf), "%d", n.index);
    out += buf;
    out += "\"";
    if (!n.state.empty()) out += " state-description=\"" + xmlEscape(n.state) + "\"";
    if (n.editable) out += " editable=\"true\"";
    if (n.windowRoot) {
        out += " window-id=\"1\" window-type=\"application\" window-layer=\"0\""
               " window-active=\"true\" window-focused=\"true\"";
    }
    nodeSeq++;
    if (n.children.empty()) {
        out += " />";
        return;
    }
    out += ">";
    for (const NodeData& c : n.children) writeXmlNode(c, pkg, out, nodeSeq);
    out += "</node>";
}

std::string ArtemisHelper::treeToXml(const TreeData& t) {
    std::string out = "<?xml version='1.0' encoding='UTF-8' standalone='yes' ?>\n";
    char head[64];
    snprintf(head, sizeof(head), "<hierarchy rotation=\"%d\"", t.rotation);
    out += head;
    if (t.roots.empty()) {
        out += " />\n";
        return out;
    }
    out += ">";
    int seq = 0;
    for (const NodeData& r : t.roots) writeXmlNode(r, t.pkg, out, seq);
    out += "</hierarchy>\n";
    return out;
}

// A11yNode.toBaseJson field set. "Interesting" nodes only — the flat list
// carries content or interactivity, exactly like collectFlatElements.
namespace {
// A11yNode "interesting" predicate for the flat elements list.
bool nodeInteresting(const NodeData& n) {
    return !n.text.empty() || !n.desc.empty() || !n.resId.empty() || !n.state.empty()
        || n.clickable || n.scrollable || n.checkable || n.focusable || n.longClickable;
}
} // namespace

void ArtemisHelper::nodeToJsonArray(const NodeData& n, const std::string& pkg,
                                     std::string& out, bool& first) {
    if (nodeInteresting(n)) {
        char buf[256];
        if (!first) out += ",";
        first = false;
        out += "{\"class\":" + jsonString(n.cls);
        out += ",\"package\":" + jsonString(pkg);
        out += ",\"resource-id\":" + jsonString(n.resId);
        out += ",\"text\":" + jsonString(n.text);
        out += ",\"content-desc\":" + jsonString(n.desc);
        snprintf(buf, sizeof(buf), "[%d,%d][%d,%d]", n.l, n.t, n.r, n.b);
        out += ",\"bounds\":" + jsonString(buf);
        snprintf(buf, sizeof(buf),
                 "{\"left\":%d,\"top\":%d,\"right\":%d,\"bottom\":%d}", n.l, n.t, n.r, n.b);
        out += ",\"parsed_bounds\":" + std::string(buf);
        out += ",\"clickable\":"; out += n.clickable ? "true" : "false";
        out += ",\"scrollable\":"; out += n.scrollable ? "true" : "false";
        out += ",\"checkable\":"; out += n.checkable ? "true" : "false";
        out += ",\"checked\":"; out += n.checked ? "true" : "false";
        out += ",\"enabled\":"; out += n.enabled ? "true" : "false";
        out += ",\"focusable\":"; out += n.focusable ? "true" : "false";
        out += ",\"focused\":"; out += n.focused ? "true" : "false";
        out += ",\"selected\":"; out += n.selected ? "true" : "false";
        out += ",\"password\":"; out += n.password ? "true" : "false";
        out += ",\"long-clickable\":"; out += n.longClickable ? "true" : "false";
        out += ",\"visible-to-user\":"; out += n.visible ? "true" : "false";
        if (n.editable) out += ",\"editable\":true";
        snprintf(buf, sizeof(buf), "%d", n.index);
        out += ",\"drawing-order\":" + std::string(buf);
        if (!n.state.empty()) out += ",\"state_description\":" + jsonString(n.state);
        if (n.windowRoot) {
            out += ",\"window_id\":1,\"window_type\":\"application\",\"window_layer\":0"
                   ",\"window_active\":true,\"window_focused\":true";
        }
        out += "}";
    }
    for (const NodeData& c : n.children) nodeToJsonArray(c, pkg, out, first);
}

std::string ArtemisHelper::treeToElements(const TreeData& t) {
    std::string out = "[";
    bool first = true;
    for (const NodeData& r : t.roots) nodeToJsonArray(r, t.pkg, out, first);
    out += "]";
    return out;
}

void ArtemisHelper::nodeToTreeJson(const NodeData& n, const std::string& pkg,
                                    std::string& out) {
    // Reuse the flat serializer for the node itself (it emits the braces),
    // then nest the children under "children" — toTreeJson's shape. A node
    // the flat filter drops is still a tree node.
    char buf[256];
    out += "{\"class\":" + jsonString(n.cls);
    out += ",\"package\":" + jsonString(pkg);
    out += ",\"resource-id\":" + jsonString(n.resId);
    out += ",\"text\":" + jsonString(n.text);
    out += ",\"content-desc\":" + jsonString(n.desc);
    snprintf(buf, sizeof(buf), "[%d,%d][%d,%d]", n.l, n.t, n.r, n.b);
    out += ",\"bounds\":" + jsonString(buf);
    out += ",\"clickable\":"; out += n.clickable ? "true" : "false";
    out += ",\"enabled\":"; out += n.enabled ? "true" : "false";
    out += ",\"visible-to-user\":"; out += n.visible ? "true" : "false";
    out += ",\"children\":[";
    bool first = true;
    for (const NodeData& c : n.children) {
        if (!first) out += ",";
        first = false;
        nodeToTreeJson(c, pkg, out);
    }
    out += "]}";
}

std::string ArtemisHelper::treeToJson(const TreeData& t) {
    std::string out = "[";
    bool first = true;
    for (const NodeData& r : t.roots) {
        if (!first) out += ",";
        first = false;
        nodeToTreeJson(r, t.pkg, out);
    }
    out += "]";
    return out;
}

// ------------------------------------------------------------- ui bridge

// Post work to the main looper and wait. The state is shared_ptr-held so a
// timeout abandons safely — the runnable completes into dead state without
// touching anyone's stack.
bool ArtemisHelper::postToUi(const std::function<void()>& fn, int timeoutMs) {
    struct Bridge {
        std::mutex m;
        std::condition_variable cv;
        bool done = false;
    };
    auto st = std::make_shared<Bridge>();
    const bool posted = mUiHandler.post([st, fn]() {
        fn();
        {
            std::lock_guard<std::mutex> lock(st->m);
            st->done = true;
        }
        st->cv.notify_all();
    });
    if (!posted) return false;
    std::unique_lock<std::mutex> lock(st->m);
    return st->cv.wait_for(lock, std::chrono::milliseconds(timeoutMs), [&] { return st->done; });
}

// ------------------------------------------------------------ responders

std::string ArtemisHelper::buildPing() {
    char head[256];
    snprintf(head, sizeof(head),
             "{\"success\":true,\"service\":\"ArtemisAccessibilityService\""
             ",\"version_code\":6,\"version_name\":\"1.2.0\""
             ",\"protocol_version\":2,\"port\":%d"
             ",\"auth_required\":false,\"token_set\":false,\"authenticated\":true",
             port());
    return std::string(head) + ",\"package\":"
        + jsonString(App::getInstance().getPackageName()) + ",\"activity\":\"\"}";
}

TreeData ArtemisHelper::buildTreeOnUi(bool wantShot) {
    TreeData t;
    const bool done = postToUi([&]() { collectTree(t, wantShot); });
    if (!done && !t.ok) t.error = "UI thread bridge timed out";
    return t;
}

std::string ArtemisHelper::buildSnapshotJson(const DumpOptions& opts) {
    TreeData t = buildTreeOnUi(opts.wantShot);
    std::string out = "{";
    char buf[256];
    snprintf(buf, sizeof(buf), "\"rotation\":%d,\"width\":%d,\"height\":%d",
             t.rotation, t.width, t.height);
    out += buf;
    if (opts.xml) out += ",\"xml\":" + jsonString(t.ok ? treeToXml(t) : "");
    if (opts.elements) out += ",\"elements\":" + (t.ok ? treeToElements(t) : std::string("[]"));
    if (opts.tree) out += ",\"tree\":" + (t.ok ? treeToJson(t) : std::string("[]"));
    if (t.ok) {
        snprintf(buf, sizeof(buf),
                 ",\"success\":true,\"node_count\":%d,\"skipped_invisible\":%d"
                 ",\"truncated\":%s,\"window_count\":%zu,\"elapsed_ms\":%lld",
                 t.nodeCount, t.skippedInvisible, t.truncated ? "true" : "false",
                 t.roots.size(), (long long)t.elapsedMs);
        out += buf;
    } else {
        out += ",\"success\":false,\"error\":" + jsonString(t.error) + ",\"xml\":\"\""
               + (opts.elements ? ",\"elements\":[]" : "");
    }
    out += ",\"package\":" + jsonString(t.pkg) + ",\"activity\":\"\"";
    if (t.hasShot) {
        out += ",\"screenshot_base64\":\"" + base64Encode(t.png) + "\"";
        out += ",\"has_screenshot\":true";
        snprintf(buf, sizeof(buf), ",\"atomic_elapsed_ms\":%lld", (long long)t.elapsedMs);
        out += buf;
    } else {
        out += ",\"has_screenshot\":false,\"screenshot_error_code\":1"
               ",\"screenshot_error\":" + jsonString(
                   t.shotError.empty() ? "takeScreenshot not supported" : t.shotError);
    }
    out += "}";
    return out;
}

std::string ArtemisHelper::buildDumpXml(const DumpOptions& opts) {
    TreeData t = buildTreeOnUi();
    return t.ok ? treeToXml(t) :
        "<?xml version='1.0' encoding='UTF-8' standalone='yes' ?>\n<hierarchy rotation=\"0\" />\n";
}

// ------------------------------------------------------------- injection

void ArtemisHelper::injectMotion(int action, float x, float y,
                                  int64_t downTime, int64_t eventTime) {
    MotionEvent* e = MotionEvent::obtain(downTime, eventTime, action, x, y, 0);
    e->setSource(InputDevice::SOURCE_TOUCHSCREEN);
    e->setFlags(e->getFlags() | kInjectedFlag);
    UiAutomation::getInstance().injectInputEvent(*e, true);
    e->recycle();
}

bool ArtemisHelper::injectTap(double x, double y) {
    if (x < 0 || y < 0) return false;
    const int64_t now = SystemClock::uptimeMillis();
    injectMotion(MotionEvent::ACTION_DOWN, (float)x, (float)y, now, now);
    injectMotion(MotionEvent::ACTION_UP, (float)x, (float)y, now, now + 60);
    // An agent never needs the on-screen keyboard: text entry rides
    // ACTION_SET_TEXT (the type command). But focusing an editable pops the
    // IME, which resizes the window and desynchronizes every on-screen
    // coordinate from the tree — the classic agent-hosting pitfall. Fold
    // the keyboard back down immediately; focus stays, geometry stays.
    postToUi([]() {
        Window* w = WindowManager::getInstance().getFocusedWindow();
        View* focus = w != nullptr ? w->findFocus() : nullptr;
        InputMethodManager* imm = InputMethodManager::peekInstance();
        if (focus != nullptr && imm != nullptr) {
            imm->hideSoftInputFromView(focus, 0);
        }
    });
    return true;
}

bool ArtemisHelper::injectLongPress(double x, double y, long duration) {
    if (x < 0 || y < 0) return false;
    if (duration < 500) duration = 500;
    if (duration > 5000) duration = 5000;
    const int64_t now = SystemClock::uptimeMillis();
    injectMotion(MotionEvent::ACTION_DOWN, (float)x, (float)y, now, now);
    // The press paces on this connection's thread while the gesture mutex
    // holds the global stream — other connections queue behind, exactly as
    // the old serial wire did.
    usleep(1000 * duration);
    injectMotion(MotionEvent::ACTION_UP, (float)x, (float)y, now, now + duration);
    return true;
}

bool ArtemisHelper::injectSwipe(double x1, double y1, double x2, double y2, long duration) {
    if (duration < 50) duration = 50;
    if (duration > 5000) duration = 5000;
    const int64_t now = SystemClock::uptimeMillis();
    const int steps = (int)std::max(2L, duration / 16);
    injectMotion(MotionEvent::ACTION_DOWN, (float)x1, (float)y1, now, now);
    const long stepUs = (duration * 1000L) / steps;
    for (int i = 1; i <= steps; i++) {
        const float f = (float)i / steps;
        const float mx = (float)(x1 + (x2 - x1) * f);
        const float my = (float)(y1 + (y2 - y1) * f);
        usleep(stepUs);
        injectMotion(MotionEvent::ACTION_MOVE, mx, my, now, now + (duration * i) / steps);
    }
    injectMotion(MotionEvent::ACTION_UP, (float)x2, (float)y2, now, now + duration);
    return true;
}

// ACTION_SET_TEXT, collapsed: the focused editable is a TextView, and
// ACTION_SET_TEXT on a TextView is setText — run it on the UI thread.
bool ArtemisHelper::injectTypeText(const std::string& text, bool append) {
    bool ok = false;
    const bool done = postToUi([&]() {
        Window* w = WindowManager::getInstance().getActiveApplicationWindow();
        if (w == nullptr) w = WindowManager::getInstance().getFocusedWindow();
        View* focus = w != nullptr ? w->findFocus() : nullptr;
        TextView* tv = dynamic_cast<TextView*>(focus);
        if (tv == nullptr) return;
        std::string s = text;
        if (append) s = tv->getText().toUTF8() + text;
        tv->setText(s);
        ok = true;
    });
    return done && ok;
}

bool ArtemisHelper::performGlobal(const std::string& name) {
    // Unary + on each in-class static constexpr: the map initializer would
    // otherwise odr-use them, and C++14 (no implicit inline) has no
    // out-of-class definitions to satisfy the linker with.
    static const std::map<std::string, int> kActions = {
        {"back", +AccessibilityService::GLOBAL_ACTION_BACK},
        {"home", +AccessibilityService::GLOBAL_ACTION_HOME},
        {"recents", +AccessibilityService::GLOBAL_ACTION_RECENTS},
        {"notifications", +AccessibilityService::GLOBAL_ACTION_NOTIFICATIONS},
        {"quick_settings", +AccessibilityService::GLOBAL_ACTION_QUICK_SETTINGS},
        {"power_dialog", +AccessibilityService::GLOBAL_ACTION_POWER_DIALOG},
        {"toggle_split_screen", +AccessibilityService::GLOBAL_ACTION_TOGGLE_SPLIT_SCREEN},
        {"lock_screen", +AccessibilityService::GLOBAL_ACTION_LOCK_SCREEN},
        {"take_screenshot", +AccessibilityService::GLOBAL_ACTION_TAKE_SCREENSHOT},
    };
    const auto it = kActions.find(name);
    if (it == kActions.end()) return false;
    bool ok = false;
    const bool done = postToUi([&]() {
        ok = UiAutomation::getInstance().performGlobalAction(it->second);
    });
    return done && ok;
}

// -------------------------------------------------------------- dispatch

// Returns the response body for a command (all success/error shapes).
std::string ArtemisHelper::executeCommand(const Json& cmd) {
    const std::string name = cmd.at("cmd").type == Json::STR ? cmd.at("cmd").str : "";
    if (name == "ping") return buildPing();

    if (name == "tap" || name == "double_tap" || name == "long_press") {
        std::lock_guard<std::mutex> gesture(mGestureMutex);
        const double x = cmd.at("x").type == Json::NUM ? cmd.at("x").num : -1;
        const double y = cmd.at("y").type == Json::NUM ? cmd.at("y").num : -1;
        if (x < 0 || y < 0) return "{\"success\":false,\"error\":\"Invalid coordinates\"}";
        bool ok = false;
        if (name == "tap") ok = injectTap(x, y);
        else if (name == "double_tap") {
            ok = injectTap(x, y);
            if (ok) { usleep(100 * 1000); ok = injectTap(x, y); }
        } else {
            long duration = 1000;
            if (cmd.at("duration").type == Json::NUM) duration = (long)cmd.at("duration").num;
            ok = injectLongPress(x, y, duration);
        }
        return ok ? "{\"success\":true}" : "{\"success\":false}";
    }
    if (name == "swipe") {
        std::lock_guard<std::mutex> gesture(mGestureMutex);
        const double x1 = cmd.at("x1").num, y1 = cmd.at("y1").num;
        const double x2 = cmd.at("x2").num, y2 = cmd.at("y2").num;
        long duration = 300;
        if (cmd.at("duration").type == Json::NUM) duration = (long)cmd.at("duration").num;
        return injectSwipe(x1, y1, x2, y2, duration) ? "{\"success\":true}"
                                                      : "{\"success\":false}";
    }
    if (name == "type") {
        const std::string text = cmd.at("text").type == Json::STR ? cmd.at("text").str : "";
        const bool append = cmd.at("append").type == Json::BOOL && cmd.at("append").boolean;
        return injectTypeText(text, append) ? "{\"success\":true}" : "{\"success\":false}";
    }
    if (name == "clear") return injectTypeText("", false) ? "{\"success\":true}"
                                                          : "{\"success\":false}";
    if (name == "keyevent") {
        std::lock_guard<std::mutex> gesture(mGestureMutex);
        // Raw key injection (the adb `input keyevent` bridge): AOSP keycode
        // through the same inject queue taps/swipe ride. "action" splits the
        // press: "down"/"up" hold a key across requests (modifiers for
        // select-all style combos), default = the classic atomic down+up.
        const int code = cmd.at("code").type == Json::NUM ? (int)cmd.at("code").num : -1;
        if (code < 0) return "{\"success\":false,\"error\":\"Invalid keycode\"}";
        std::string action = "press";
        if (cmd.at("action").type == Json::STR) action = cmd.at("action").str;
        // Modifier-aware selection semantics: CDROID's TextView does not bind
        // shift+HOME/END or ctrl+A (only lists/grids handle MOVE_HOME), yet
        // every adb clear recipe rides exactly those. Track held modifiers
        // here (we ARE the injection point) and realize the selection ops on
        // the focused editor directly — AOSP TextView behavior, agent domain.
        // AOSP `input keyevent --meta N` / `keycombination` inject ONE event
        // whose metaState carries the modifier bits — the native
        // MetaKeyKeyListener/ArrowKeyMovementMethod chain (isSelecting reads
        // the merged buffer+event meta) handles shift+HOME/END, ctrl+A (via
        // TextView.onKeyShortcut) exactly as a real keyboard would. Passthrough
        // only; no synthetic modifier presses, no intercepts.
        const int metaState = cmd.at("meta").type == Json::NUM ? (int)cmd.at("meta").num : 0;
        // MOVE_HOME/END(122/123): consume for a focused TextView and NEVER
        // let them bubble. Once a field is emptied its movement method stops
        // handling them, the event bubbles to the ScrollView, and every
        // clear-chain scroll-jumps the page (agent loses the field it was
        // working on). Cursor/selection ops run straight on the Editable.
        if (code == 122 || code == 123) {
            const bool toStart = (code == 122);
            const bool withShift = (metaState & 0x1) != 0;
            bool isEditor = false;
            postToUi([&isEditor, toStart, withShift]() {
                Window* w = WindowManager::getInstance().getFocusedWindow();
                View* v = w != nullptr ? w->findFocus() : nullptr;
                TextView* tv = dynamic_cast<TextView*>(v);
                Editable* e = tv != nullptr ? tv->getEditableText() : nullptr;
                if (e != nullptr) {
                    const int edge = toStart ? 0 : (int)e->length();
                    if (withShift) Selection::extendSelection(e, edge);
                    else Selection::setSelection(e, edge);
                    isEditor = true;
                }
            });
            if (isEditor) return "{\"success\":true}";
            // no focused editor: fall through (ScrollView nav is the intent)
        }
        const int64_t now = SystemClock::uptimeMillis();
        KeyEvent ev;
        if (action == "down" || action == "press") {
            ev.initialize(0, InputDevice::SOURCE_KEYBOARD, 0, KeyEvent::ACTION_DOWN,
                          kInjectedFlag, code, 0, metaState, 0, now, now);
            UiAutomation::getInstance().injectInputEvent(ev, true);
        }
        if (action == "up" || action == "press") {
            ev.initialize(0, InputDevice::SOURCE_KEYBOARD, 0, KeyEvent::ACTION_UP,
                          kInjectedFlag, code, 0, metaState, 0, now, now + 50);
            UiAutomation::getInstance().injectInputEvent(ev, true);
        }
        return "{\"success\":true}";
    }
    if (name == "clipboard") {
        // CDROID has no ClipboardManager; the host logs the failure and its
        // text-entry path falls back to ADBKeyboard / input text.
        return "{\"success\":false,\"error\":\"no clipboard service\"}";
    }
    if (name == "global") {
        const std::string action = cmd.at("action").type == Json::STR ? cmd.at("action").str : "";
        return performGlobal(action) ? "{\"success\":true}" : "{\"success\":false}";
    }
    if (name == "dump" || name == "dump_ui") {
        DumpOptions opts = DumpOptions::dumpDefaults();
        return buildSnapshotJson(opts);
    }
    if (name == "snapshot") return buildSnapshotJson(DumpOptions::snapshotDefaults());
    if (name == "dump_xml")
        return "{\"success\":true,\"xml\":" + jsonString(buildDumpXml(DumpOptions::snapshotDefaults())) + "}";
    return "{\"success\":false,\"error\":\"Unknown command: " + jsonEscape(name) + "\"}";
}

// ----------------------------------------------------------------- http

bool ArtemisHelper::readAll(int fd, std::string& out, size_t want, size_t cap) {
    char buf[16 * 1024];
    while (out.size() < want) {
        const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) return false;
        out.append(buf, (size_t)n);
        if (out.size() > cap) return false;
    }
    return true;
}

bool ArtemisHelper::recvRequest(int fd, HttpRequest& req) {
    std::string raw;
    // headers until CRLFCRLF
    while (true) {
        const size_t sep = raw.find("\r\n\r\n");
        if (sep != std::string::npos) {
            raw.resize(sep);   // header block; body read separately below
            break;
        }
        if (raw.size() > kMaxHeaderBytes) return false;
        char buf[4 * 1024];
        const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) return false;
        raw.append(buf, (size_t)n);
        const size_t sepNow = raw.find("\r\n\r\n");
        if (sepNow != std::string::npos) {
            req.body = raw.substr(sepNow + 4);
            raw.resize(sepNow);
            break;
        }
    }
    // request line
    size_t eol = raw.find("\r\n");
    if (eol == std::string::npos) return false;
    {
        std::string line = raw.substr(0, eol);
        const size_t sp1 = line.find(' ');
        const size_t sp2 = line.rfind(' ');
        if (sp1 == std::string::npos || sp2 == sp1) return false;
        req.method = line.substr(0, sp1);
        std::string target = line.substr(sp1 + 1, sp2 - sp1 - 1);
        const size_t qm = target.find('?');
        req.path = qm == std::string::npos ? target : target.substr(0, qm);
        if (qm != std::string::npos) {
            std::string rest = target.substr(qm + 1);
            size_t pos = 0;
            while (pos <= rest.size()) {
                const size_t amp = rest.find('&', pos);
                std::string pair = rest.substr(pos,
                        amp == std::string::npos ? std::string::npos : amp - pos);
                const size_t eq = pair.find('=');
                if (eq == std::string::npos) {
                    if (!pair.empty()) req.query[pair] = "";
                } else {
                    req.query[pair.substr(0, eq)] = pair.substr(eq + 1);
                }
                if (amp == std::string::npos) break;
                pos = amp + 1;
            }
        }
    }
    // headers
    size_t pos = eol + 2;
    while (pos < raw.size()) {
        const size_t nl = raw.find("\r\n", pos);
        const std::string line = raw.substr(pos,
                nl == std::string::npos ? std::string::npos : nl - pos);
        const size_t colon = line.find(':');
        if (colon != std::string::npos) {
            std::string name = line.substr(0, colon);
            std::string value = line.substr(colon + 1);
            while (!value.empty() && value.front() == ' ') value.erase(0, 1);
            for (auto& c : name) c = (char)tolower((unsigned char)c);
            req.headers[name] = value;
        }
        if (nl == std::string::npos) break;
        pos = nl + 2;
    }
    // body
    size_t contentLength = 0;
    const auto cl = req.headers.find("content-length");
    if (cl != req.headers.end()) contentLength = (size_t)atoll(cl->second.c_str());
    if (contentLength > kMaxBodyBytes) return false;   // caller answers 413
    return readAll(fd, req.body, contentLength, kMaxBodyBytes);
}

bool ArtemisHelper::sendAll(int fd, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
        const ssize_t n = ::send(fd, data.data() + sent, data.size() - sent, MSG_NOSIGNAL);
        if (n <= 0) return false;
        sent += (size_t)n;
    }
    return true;
}

void ArtemisHelper::respond(int fd, int code, const char* contentType,
                             const std::string& body, bool keepAlive) {
    const char* reason = code == 200 ? "OK"
        : code == 400 ? "Bad Request"
        : code == 401 ? "Unauthorized"
        : code == 404 ? "Not Found"
        : code == 413 ? "Payload Too Large"
        : "Internal Server Error";
    char head[256];
    snprintf(head, sizeof(head),
             "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
             "Connection: %s\r\n\r\n",
             code, reason, contentType, body.size(), keepAlive ? "keep-alive" : "close");
    const std::string full = std::string(head) + body;
    sendAll(fd, full);
}

void ArtemisHelper::handleConnection(int fd) {
    // Peek the first byte: '{' means the JSON-RPC line mode (one line of
    // JSON + '\n', same command dispatcher) instead of an HTTP request.
    {
        std::string line;
        char c = 0;
        bool sawAny = false;
        while (true) {
            const ssize_t n = ::recv(fd, &c, 1, MSG_PEEK);
            if (n <= 0) return;
            if (!sawAny && (c == ' ' || c == '\r' || c == '\n')) {
                ::recv(fd, &c, 1, 0);   // skip leading blanking
                continue;
            }
            sawAny = true;
            break;
        }
        if (c == '{') {
            while (line.size() < kMaxBodyBytes) {
                const ssize_t n = ::recv(fd, &c, 1, 0);
                if (n <= 0) break;
                if (c == '\n') break;
                if (c != '\r') line += c;
            }
            Json cmd;
            const std::string body = parseJson(line, cmd)
                ? executeCommand(cmd)
                : std::string("{\"success\":false,\"error\":\"JSON parse error\"}");
            sendAll(fd, body + "\n");   // bare line, no HTTP framing
            return;
        }
    }

    // Keep-alive: HTTP/1.1 defaults to persistent connections, and the
    // ARTEMIS client HOLDS the connection it probed with (probe-and-occupy:
    // the ping that verified this port is the same socket every later
    // request rides, so the port cannot go ambiguous or stale underneath a
    // session). Serve requests until the peer hangs up or asks to close.
    while (true) {
        HttpRequest req;
        if (!recvRequest(fd, req)) return;   // hung up or idle past the timeout
        auto conn = req.headers.find("connection");
        const bool keepAlive = conn == req.headers.end()
                || conn->second.find("close") == std::string::npos;

        if ((req.path == "/ping" || req.path == "/") && req.method == "GET") {
            respond(fd, 200, "application/json; charset=utf-8", buildPing(), keepAlive);
        } else if (req.path == "/screenshot" && req.method == "GET") {
            // On-demand single frame: raw image bytes (the checkpoint /
            // verification path — the tree polls don't need it).
            TreeData t = buildTreeOnUi(true);
            if (t.hasShot) {
                respond(fd, 200, mShotPng ? "image/png" : "image/jpeg", t.png, keepAlive);
            } else {
                respond(fd, 500, "application/json; charset=utf-8",
                        "{\"success\":false,\"error\":" + jsonString(
                            t.shotError.empty() ? "capture failed" : t.shotError) + "}", false);
            }
        } else if (req.path == "/snapshot" && req.method == "GET") {
            DumpOptions opts = DumpOptions::snapshotDefaults();
            opts.applyQuery(req.query);
            respond(fd, 200, "application/json; charset=utf-8", buildSnapshotJson(opts), keepAlive);
        } else if ((req.path == "/dump_xml" || req.path == "/hierarchy.xml"
                || (req.path == "/dump" && req.query.count("format")
                    && req.query.at("format") == "xml")) && req.method == "GET") {
            DumpOptions opts = DumpOptions::snapshotDefaults();
            opts.applyQuery(req.query);
            respond(fd, 200, "application/xml; charset=utf-8", buildDumpXml(opts), keepAlive);
        } else if ((req.path == "/dump" || req.path == "/hierarchy") && req.method == "GET") {
            DumpOptions opts = DumpOptions::dumpDefaults();
            opts.applyQuery(req.query);
            respond(fd, 200, "application/json; charset=utf-8", buildSnapshotJson(opts), keepAlive);
        } else if ((req.path == "/action" || req.path == "/rpc") && req.method == "POST") {
            if (!req.body.empty() && req.body[0] != '{') {
                respond(fd, 400, "application/json; charset=utf-8",
                        "{\"success\":false,\"error\":\"Bad request\"}", false);
                return;
            }
            Json cmd;
            if (!parseJson(req.body, cmd)) {
                respond(fd, 400, "application/json; charset=utf-8",
                        "{\"success\":false,\"error\":\"JSON parse error\"}", false);
                return;
            }
            respond(fd, 200, "application/json; charset=utf-8", executeCommand(cmd), keepAlive);
        } else {
            respond(fd, 404, "application/json; charset=utf-8",
                    "{\"success\":false,\"error\":\"Not found\"}", false);
            return;
        }
        if (!keepAlive) return;
    }
}

// ------------------------------------------------------------ lifecycle

ArtemisHelper& ArtemisHelper::getInstance() {
    static ArtemisHelper sInstance;
    return sInstance;
}

ArtemisHelper::ArtemisHelper()
    // The main looper is prepared before app flags apply (App ctor order),
    // and getInstance() is first called from there — see start()'s comment.
    : mUiHandler(Looper::getMainLooper()) {
}

// Create, bind and listen on one port; -1 when it is taken (or otherwise
// unusable) — the probe token for the X11-style allocation below. Loopback
// by default (the real helper's shape); bindAll opens 0.0.0.0 for direct
// agent access on a trusted intranet.
int ArtemisHelper::tryListen(int port, bool bindAll) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(bindAll ? INADDR_ANY : INADDR_LOOPBACK);
    addr.sin_port = htons((uint16_t)port);
    if (bind(fd, (sockaddr*)&addr, sizeof(addr)) != 0 || listen(fd, 50) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

void ArtemisHelper::setShotParams(int quality, int scaleDenom) {
    ArtemisHelper& h = getInstance();
    if (quality >= 1 && quality <= 100) h.mShotQuality = quality;
    if (scaleDenom >= 1 && scaleDenom <= 8) h.mShotScaleDenom = scaleDenom;
}

void ArtemisHelper::setShotFormatPng(bool png) {
    getInstance().mShotPng = png ? 1 : 0;
}

void ArtemisHelper::start(int port, bool bindAll) {
    if (mRunning.exchange(true)) return;

    // The semantic half needs the a11y pipeline live (getRootInActiveWindow
    // walks through the registered backing service).
    UiAutomation::getInstance().connect();

    // First-free-slot allocation inside the protocol's scan window: the
    // sequence leads with the requested port (18888 for a bare flag — the
    // default every client tries first), then walks 18000..18999 ascending.
    // The `input` CLI mirrors this exact order when auto-detecting, and
    // `input port` reports the winner so agents can forward/speak HTTP on
    // the right port. The port actually held is logged and /ping reports it.
    int fd = tryListen(port, bindAll);
    int bound = port;
    if (fd < 0) {
        for (int p = 18000; p <= 18999; p++) {
            if (p == port) continue;
            fd = tryListen(p, bindAll);
            if (fd >= 0) {
                bound = p;
                break;
            }
        }
    }
    if (fd < 0) {
        LOGE("artemis-helper: no free port (tried %d then 18000..18999)", port);
        mRunning = false;
        return;
    }
    mPort = bound;
    mListenFd = fd;
    if (bound != port)
        LOGW("artemis-helper: port %d busy, serving on 127.0.0.1:%d instead", port, bound);
    LOGI("artemis-helper: serving protocol v2 on 127.0.0.1:%d", bound);

    // Detached: a daemon thread that dies with the process — teardown-time
    // requests cannot be served anyway (the looper they bridge onto is gone).
    std::thread(&ArtemisHelper::serverLoop, this, fd).detach();
}

void ArtemisHelper::stop() {
    mRunning = false;
    if (mListenFd >= 0) {
        ::shutdown(mListenFd, SHUT_RDWR);
        ::close(mListenFd);
        mListenFd = -1;
    }
    // Kick every live connection out of its (up to 300s) parked recv so the
    // threads exit now, then wait for them — bounded by the postToUi bridge
    // timeout plus slack: ~App calls this BEFORE the GUI singletons die, so
    // a request still being served must not touch WindowManager/Looper/
    // GraphDevice after their destructors ran (the old detached-thread exit
    // raced exactly there).
    std::vector<int> fds;
    {
        std::lock_guard<std::mutex> lock(mConnMutex);
        fds = mConnFds;
    }
    for (int cfd : fds) ::shutdown(cfd, SHUT_RDWR);
    std::unique_lock<std::mutex> lock(mConnMutex);
    mConnCv.wait_for(lock, std::chrono::milliseconds(kBridgeTimeoutMs + 1000),
                     [this]() { return mActiveConns == 0; });
}

void ArtemisHelper::connectionMain(int client) {
    handleConnection(client);
    ::shutdown(client, SHUT_RDWR);
    ::close(client);   // keep-alive loop ended: peer closed or asked to
    unregisterConnection(client);
}

void ArtemisHelper::unregisterConnection(int client) {
    {
        std::lock_guard<std::mutex> lock(mConnMutex);
        for (size_t i = 0; i < mConnFds.size(); i++) {
            if (mConnFds[i] == client) {
                mConnFds.erase(mConnFds.begin() + i);
                break;
            }
        }
    }
    mActiveConns--;
    mConnCv.notify_all();
}

void ArtemisHelper::serverLoop(int fd) {
    while (mRunning) {
        sockaddr_in peer{};
        socklen_t len = sizeof(peer);
        const int client = ::accept(fd, (sockaddr*)&peer, &len);
        if (client < 0) {
            if (!mRunning) break;   // stop() closed the listener
            continue;
        }
        // The receive window doubles as the keep-alive idle cap: a held
        // session parks between requests (agent think-time), so 10s would
        // rip the probe-and-occupy connection out from under it. 300s
        // bounds a parked thread while outliving any agent pause.
        timeval tv{300, 0};
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        // Cap concurrent connections: each parked keep-alive thread holds
        // resources for up to the 300s receive window, so an unbounded
        // stream of probe connections would accumulate them without limit.
        {
            std::lock_guard<std::mutex> lock(mConnMutex);
            if (mActiveConns >= kMaxConnections) {
                ::close(client);
                continue;
            }
            mActiveConns++;
            mConnFds.push_back(client);
        }
        // One detached thread per connection: a serial accept loop let one
        // held session (the console's live-screen frame poller) starve every
        // other client — agent actions queued behind it and never landed.
        // Cross-connection safety is the gesture mutex (whole-gesture
        // serialization) plus the event pool's internal lock; thread
        // construction itself can throw (resource exhaustion) and must not
        // escape into std::terminate — close and keep serving instead.
        try {
            std::thread(&ArtemisHelper::connectionMain, this, client).detach();
        } catch (const std::system_error& e) {
            LOGE("artemis-helper: connection thread spawn failed: %s", e.what());
            ::shutdown(client, SHUT_RDWR);
            ::close(client);
            unregisterConnection(client);
        }
    }
}

} // namespace cdroid
