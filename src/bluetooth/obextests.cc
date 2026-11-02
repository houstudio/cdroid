/*********************************************************************************
 * obextests — the javax.obex port suite: the ObexHelper wire codec round
 * trips and one full ClientSession <-> ServerSession session loopback over
 * the in-process PipeTransport (a socketpair with the blocking stream
 * semantics of the Bluetooth transports). No radio, no bus, no daemon.
 *
 * The wire expectations are hand-encoded (independent of the code under
 * test, like the SDP builders in bluetoothtests.cc): HeaderSet ->
 * createHeader bytes -> updateHeaderSet -> HeaderSet must return the
 * original values through the exact byte layout the AOSP codec writes.
 *********************************************************************************/
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <mutex>
#include <string>
#include <map>
#include <unistd.h>
#include <vector>

#include <obex/applicationparameter.h>
#include <obex/basestream.h>
#include <obex/clientsession.h>
#include <obex/headerset.h>
#include <obex/obexhelper.h>
#include <obex/operation.h>
#include <obex/pipetransport.h>
#include <obex/responsecodes.h>
#include <obex/serverrequesthandler.h>
#include <obex/serversession.h>

using cdroid::ApplicationParameter;
using cdroid::HeaderSet;
using cdroid::ObexCalendar;
using cdroid::ObexHelper;
using cdroid::Operation;
using cdroid::ResponseCodes;

static int gFailures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); gFailures++; } } while (0)

/* initializer_list -> vector, so expected byte blobs read as literals */
static std::vector<uint8_t> V(const std::initializer_list<uint8_t>& l) {
    return std::vector<uint8_t>(l);
}

static std::vector<uint8_t> VOfStr(const std::string& s) {
    return std::vector<uint8_t>(s.begin(), s.end());
}

/* ------------------------------------------------------------------ */
/* HeaderSet / ObexHelper codec round trips                            */
/* ------------------------------------------------------------------ */

/* The header set of the codec test: unicode NAME (non-ASCII to exercise
 * the UTF-8 <-> UTF-16BE seam), ASCII TYPE with its trailing null, a 4
 * byte LENGTH and a PBAP-shaped APPLICATION_PARAMETER block. */
static std::vector<uint8_t> makeCodecWire(HeaderSet& out) {
    out.setHeader(HeaderSet::NAME, std::string("\xE8\x93\x9D\xE7\x89\x99opp.txt"));
    out.setHeader(HeaderSet::TYPE, std::string("text/x-vCard"));
    out.setHeader(HeaderSet::LENGTH, (int64_t)0x12345678);

    ApplicationParameter ap;
    ap.addAPPHeader(ApplicationParameter::TRIPLET_TAGID::MAXLISTCOUNT_TAGID,
            ApplicationParameter::TRIPLET_LENGTH::MAXLISTCOUNT_LENGTH,
            V({0x01, 0x00}));
    ap.addAPPHeader(ApplicationParameter::TRIPLET_TAGID::FORMAT_TAGID,
            ApplicationParameter::TRIPLET_LENGTH::FORMAT_LENGTH,
            V({ApplicationParameter::TRIPLET_VALUE::FORMAT::VCARD_VERSION_30}));
    out.setHeader(HeaderSet::APPLICATION_PARAMETER, ap.getAPPparam());

    return ObexHelper::createHeader(out, false);
}

static void testHeaderSetCodecRoundTrip() {
    HeaderSet out;
    const std::vector<uint8_t> wire = makeCodecWire(out);

    /* createHeader's fixed order (COUNT absent here): NAME, TYPE, LENGTH,
     * ..., APPLICATION_PARAMETER. Every field is length-prefixed exactly as
     * the OBEX spec table in ObexHelper.updateHeaderSet describes. */
    const std::vector<uint8_t> expected = {
        /* NAME 0x01, len 0x0017: UTF-16BE units + trailing null */
        0x01, 0x00, 0x17,
            0x84, 0xDD,                                   /* U+84DD */
            0x72, 0x59,                                   /* U+7259 */
            0x00, 0x6F, 0x00, 0x70, 0x00, 0x70,           /* o p p */
            0x00, 0x2E,                                   /* . */
            0x00, 0x74, 0x00, 0x78, 0x00, 0x74,           /* t x t */
            0x00, 0x00,                                   /* unicode null */
        /* TYPE 0x42, len 0x0010: ISO-8859-1 bytes + one null */
        0x42, 0x00, 0x10,
            't', 'e', 'x', 't', '/', 'x', '-', 'v', 'C', 'a', 'r', 'd', 0x00,
        /* LENGTH 0xC3: 4 byte big endian */
        0xC3, 0x12, 0x34, 0x56, 0x78,
        /* APPLICATION_PARAMETER 0x4C, len 0x000A: TLV triplets */
        0x4C, 0x00, 0x0A,
            0x04, 0x02, 0x01, 0x00,
            0x07, 0x01, 0x01,
    };
    CHECK(wire == expected);

    /* nullOut=true must null the headers out again (the Java setHeader(id,
     * null) removal), leaving nothing to encode the second time. */
    HeaderSet nullOutSet;
    makeCodecWire(nullOutSet);
    ObexHelper::createHeader(nullOutSet, true);
    CHECK(nullOutSet.getHeaderList().empty());
    CHECK(ObexHelper::createHeader(nullOutSet, false).empty());

    HeaderSet in;
    const std::vector<uint8_t> body = ObexHelper::updateHeaderSet(in, wire);
    CHECK(body.empty());   /* no body header on this wire */

    std::string str;
    CHECK(in.getHeader(HeaderSet::NAME, str)
          && str == "\xE8\x93\x9D\xE7\x89\x99opp.txt");
    CHECK(in.getHeader(HeaderSet::TYPE, str) && str == "text/x-vCard");
    int64_t number = 0;
    CHECK(in.getHeader(HeaderSet::LENGTH, number) && number == 0x12345678);
    std::vector<uint8_t> apBytes;
    CHECK(in.getHeader(HeaderSet::APPLICATION_PARAMETER, apBytes));
    CHECK(apBytes == V({0x04, 0x02, 0x01, 0x00, 0x07, 0x01, 0x01}));
    /* the TLV lookup the PBAP/PBAP server code reads the block with */
    CHECK(ObexHelper::getTagValue(0x04, apBytes) == V({0x01, 0x00}));
    CHECK(ObexHelper::getTagValue(0x07, apBytes) == V({0x01}));
    CHECK(ObexHelper::getTagValue(0x02, apBytes).empty());   /* absent tag */
    CHECK(in.getHeaderList() == std::vector<int>({HeaderSet::NAME,
          HeaderSet::TYPE, HeaderSet::LENGTH, HeaderSet::APPLICATION_PARAMETER}));
    /* An absent header reads back false, not an error. */
    CHECK(!in.getHeader(HeaderSet::DESCRIPTION, str));

    /* findHeaderEnd splits on header boundaries with the original's exact
     * behavior, including the quirk that a block of two or more fitting
     * headers returns the boundary before the FINAL header (the client
     * operation's send loop is written against it). */
    CHECK(ObexHelper::findHeaderEnd(wire, 0, 1000) == 44);   /* before APP param */
    CHECK(ObexHelper::findHeaderEnd(wire, 44, 1000) == 54);  /* the rest fits */
    CHECK(ObexHelper::findHeaderEnd(wire, 0, 30) == 23);     /* NAME only */
    CHECK(ObexHelper::findHeaderEnd(wire, 0, 5) == -1);      /* NAME cannot fit */
}

static void testHeaderSetTimeAndSpecialHeaders() {
    /* The two OBEX time forms round-trip through ObexCalendar: the ISO form
     * moves the raw Calendar fields (month zero-based, 'Z' from the UTC
     * zone), the 4 byte form moves epoch seconds via timeMillis. */
    HeaderSet t;
    ObexCalendar iso;
    iso.year = 2026;
    iso.month = 10;      /* November, Calendar.MONTH is zero-based */
    iso.dayOfMonth = 2;
    iso.hourOfDay = 13;
    iso.minute = 45;
    iso.second = 21;
    iso.utc = true;
    t.setHeader(HeaderSet::TIME_ISO_8601, iso);
    ObexCalendar b4;
    b4.timeMillis = 1234567890000LL;
    t.setHeader(HeaderSet::TIME_4_BYTE, b4);

    const std::vector<uint8_t> twire = ObexHelper::createHeader(t, false);
    CHECK(twire == V({
        0x44, 0x00, 0x13,
            '2', '0', '2', '6', '1', '0', '0', '2', 'T', '1', '3', '4', '5', '2', '1', 'Z',
        0xC4, 0x49, 0x96, 0x02, 0xD2,       /* 1234567890 s */
    }));

    HeaderSet tin;
    CHECK(ObexHelper::updateHeaderSet(tin, twire).empty());
    ObexCalendar rt;
    CHECK(tin.getHeader(HeaderSet::TIME_ISO_8601, rt));
    CHECK(rt.year == 2026 && rt.month == 10 && rt.dayOfMonth == 2 && rt.hourOfDay == 13
          && rt.minute == 45 && rt.second == 21 && rt.utc);
    CHECK(tin.getHeader(HeaderSet::TIME_4_BYTE, rt));
    CHECK(rt.timeMillis == 1234567890000LL);

    /* A connection id is captured into mConnectionID directly (not through
     * the header slots), a body header is returned, not stored, and neither
     * shows up in getHeaderList(). Note the 0xC0 band carries no length
     * prefix: id + 4 raw bytes; only the 0x00/0x40 bands are length
     * prefixed. */
    HeaderSet c;
    const std::vector<uint8_t> body = ObexHelper::updateHeaderSet(c, V({
        0xCB, 0x11, 0x22, 0x33, 0x44,
        0x48, 0x00, 0x05, 'A', 'B',
    }));
    CHECK(c.mConnectionID == V({0x11, 0x22, 0x33, 0x44}));
    CHECK(body == V({0x48, 'A', 'B'}));
    CHECK(c.getHeaderList().empty());
    CHECK(ObexHelper::convertToLong(c.mConnectionID) == 0x11223344);

    /* The special 3 byte empty NAME header (setEmptyNameHeader, not the
     * empty string, which would encode as 5 bytes). */
    HeaderSet e;
    e.setEmptyNameHeader();
    CHECK(ObexHelper::createHeader(e, false) == V({0x01, 0x00, 0x03}));
    CHECK(e.getEmptyNameHeader());
}

static void testObexHelperPrimitives() {
    /* MD5 RFC 1321 vectors — the digest the OBEX authentication exchange
     * signs; a broken self-contained MD5 would break auth silently. */
    CHECK(ObexHelper::computeMd5Hash(V({})) == V({0xD4, 0x1D, 0x8C, 0xD9, 0x8F, 0x00,
          0xB2, 0x04, 0xE9, 0x80, 0x09, 0x98, 0xEC, 0xF8, 0x42, 0x7E}));
    CHECK(ObexHelper::computeMd5Hash(VOfStr("abc")) == V({0x90, 0x01, 0x50, 0x98,
          0x3C, 0xD2, 0x4F, 0xB0, 0xD6, 0x96, 0x3F, 0x7D, 0x28, 0xE1, 0x7F, 0x72}));

    /* computeAuthenticationChallenge's tag-length-value layout: nonce tag
     * 0x00/0x10, options tag 0x01/0x01 (bit0 user id, bit1 read-only) and
     * the optional realm tag 0x02 with charset ISO 8859-1. */
    std::vector<uint8_t> nonce(16);
    for (int i = 0; i < 16; i++) {
        nonce[(size_t)i] = (uint8_t)i;
    }
    const std::string realm = "OBEX test";
    const std::vector<uint8_t> chall =
            ObexHelper::computeAuthenticationChallenge(nonce, &realm, true, true);
    std::vector<uint8_t> expectedChall(33);
    expectedChall[0] = 0x00;
    expectedChall[1] = 0x10;
    std::copy(nonce.begin(), nonce.end(), expectedChall.begin() + 2);
    expectedChall[18] = 0x01;
    expectedChall[19] = 0x01;
    expectedChall[20] = 0x01;   /* user id required, full access */
    expectedChall[21] = 0x02;
    expectedChall[22] = 0x0A;   /* realm length + charset byte */
    expectedChall[23] = 0x01;   /* ISO 8859-1 */
    std::copy(realm.begin(), realm.end(), expectedChall.begin() + 24);
    CHECK(chall == expectedChall);

    /* no realm: 21 bytes, read-only access sets bit 1 of the options */
    const std::vector<uint8_t> chall2 =
            ObexHelper::computeAuthenticationChallenge(nonce, nullptr, false, false);
    CHECK(chall2.size() == 21 && chall2[18] == 0x01 && chall2[19] == 0x01
          && chall2[20] == 0x02);
    /* the nonce must be 16 bytes (IllegalArgumentException) */
    bool threw = false;
    try {
        ObexHelper::computeAuthenticationChallenge(V({1, 2, 3}), nullptr, true, false);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);

    /* unicode conversion semantics: trailing null stripped when announced,
     * an embedded unicode null ends the string, odd lengths rejected */
    CHECK(ObexHelper::convertToUnicode(V({0x00, 'h', 0x00, 'i', 0x00, 0x00}), true) == "hi");
    CHECK(ObexHelper::convertToUnicode(V({0x00, 'h', 0x00, 'i'}), false) == "hi");
    CHECK(ObexHelper::convertToUnicode(V({0x00, 'h', 0x00, 0x00, 0x00, 'x'}), true) == "h");
    CHECK(ObexHelper::convertToUnicodeByteArray("hi")
          == V({0x00, 'h', 0x00, 'i', 0x00, 0x00}));
    threw = false;
    try {
        ObexHelper::convertToUnicode(V({1, 2, 3}), false);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);

    /* the big-endian long/byte[] pair */
    CHECK(ObexHelper::convertToLong(V({0x12, 0x34, 0x56, 0x78})) == 0x12345678);
    CHECK(ObexHelper::convertToByteArray(0x12345678) == V({0x12, 0x34, 0x56, 0x78}));
}

/* ------------------------------------------------------------------ */
/* Full session loopback over the pipe transport                       */
/* ------------------------------------------------------------------ */

/* The ServerRequestHandler under test: captures the CONNECT target, the
 * request headers and the full body of every PUT, and answers by file
 * name ("denied.txt" -> OBEX_HTTP_FORBIDDEN). The mutex orders the
 * handler's writes (server thread) against the test's reads (main
 * thread); the final reply the client waits for is sent only after each
 * on*() callback returned. */
class LoopbackHandler : public cdroid::ServerRequestHandler {
public:
    int onConnect(HeaderSet& request, HeaderSet& reply) override {
        (void)reply;
        std::lock_guard<std::mutex> lock(mMu);
        mConnectCalled = true;
        request.getHeader(HeaderSet::TARGET, mConnectTarget);
        return ResponseCodes::OBEX_HTTP_OK;
    }

    void onDisconnect(HeaderSet& request, HeaderSet& reply) override {
        (void)request;
        (void)reply;
        std::lock_guard<std::mutex> lock(mMu);
        mDisconnectCalled = true;
    }

    int onPut(Operation& operation) override {
        std::lock_guard<std::mutex> lock(mMu);
        mPutCalls++;
        HeaderSet received = operation.getReceivedHeader();
        received.getHeader(HeaderSet::NAME, mPutName);
        received.getHeader(HeaderSet::TYPE, mPutType);
        int64_t length = -1;
        if (received.getHeader(HeaderSet::LENGTH, length)) {
            mPutLength = length;
        }
        received.getHeader(HeaderSet::APPLICATION_PARAMETER, mPutAppParam);
        mPutConnectionId = received.mConnectionID;

        /* Drain the body exactly the way a push receiver does: read to
         * end of stream; the reads drive the 0x90 continue replies. */
        cdroid::InputStream* in = operation.openInputStream();
        mPutBody.clear();
        std::vector<uint8_t> buf(512);
        int n;
        while ((n = in->read(buf)) != -1) {
            if (n > 0) {
                mPutBody.insert(mPutBody.end(), buf.begin(), buf.begin() + n);
            }
        }
        if (mPutName == "denied.txt") {
            return ResponseCodes::OBEX_HTTP_FORBIDDEN;
        }
        return ResponseCodes::OBEX_HTTP_OK;
    }

    void onClose() override {
        mClosed.store(true);
    }

    /* GET service: the named object is served from mStore; "denied.txt" is
     * refused so the error arm has a case too. */
    int onGet(cdroid::Operation& operation) override {
        std::string name;
        HeaderSet received = operation.getReceivedHeader();
        received.getHeader(HeaderSet::NAME, name);
        {
            std::lock_guard<std::mutex> lock(mMu);
            mGetCalls++;
            mGetName = name;
        }
        const auto it = mStore.find(name);
        if (it == mStore.end()) {
            return ResponseCodes::OBEX_HTTP_NOT_FOUND;
        }
        if (name == "denied.txt") {
            return ResponseCodes::OBEX_HTTP_FORBIDDEN;
        }
        cdroid::OutputStream* out = operation.openOutputStream();
        out->write(it->second);
        out->close();
        return ResponseCodes::OBEX_HTTP_OK;
    }

    void store(const std::string& name, const std::vector<uint8_t>& body) {
        mStore[name] = body;
    }
    int getCalls() { std::lock_guard<std::mutex> lock(mMu); return mGetCalls; }
    std::string getName() { std::lock_guard<std::mutex> lock(mMu); return mGetName; }

    /* snapshot accessors for the main thread */
    int putCalls() { std::lock_guard<std::mutex> lock(mMu); return mPutCalls; }
    std::string putName() { std::lock_guard<std::mutex> lock(mMu); return mPutName; }
    std::string putType() { std::lock_guard<std::mutex> lock(mMu); return mPutType; }
    int64_t putLength() { std::lock_guard<std::mutex> lock(mMu); return mPutLength; }
    std::vector<uint8_t> putAppParam() { std::lock_guard<std::mutex> lock(mMu); return mPutAppParam; }
    std::vector<uint8_t> putConnectionId() { std::lock_guard<std::mutex> lock(mMu); return mPutConnectionId; }
    std::vector<uint8_t> putBody() { std::lock_guard<std::mutex> lock(mMu); return mPutBody; }
    std::vector<uint8_t> connectTarget() { std::lock_guard<std::mutex> lock(mMu); return mConnectTarget; }
    bool connectCalled() { std::lock_guard<std::mutex> lock(mMu); return mConnectCalled; }
    bool disconnectCalled() { std::lock_guard<std::mutex> lock(mMu); return mDisconnectCalled; }

    std::atomic<bool> mClosed{false};

private:
    std::mutex mMu;
    int mPutCalls = 0;
    std::string mPutName;
    std::string mPutType;
    int64_t mPutLength = -1;
    std::vector<uint8_t> mPutAppParam;
    std::vector<uint8_t> mPutConnectionId;
    std::vector<uint8_t> mPutBody;
    std::vector<uint8_t> mConnectTarget;
    bool mConnectCalled = false;
    bool mDisconnectCalled = false;
    int mGetCalls = 0;
    std::string mGetName;
    std::map<std::string, std::vector<uint8_t>> mStore;
};

/* One client PUT of payload under fileName, returning the response code
 * the client ends up with. */
static int clientPut(cdroid::ClientSession& session, const std::string& fileName,
        const std::string& type, const std::vector<uint8_t>& payload) {
    HeaderSet headers;
    headers.setHeader(HeaderSet::NAME, fileName);
    if (!type.empty()) {
        headers.setHeader(HeaderSet::TYPE, type);
    }
    headers.setHeader(HeaderSet::LENGTH, (int64_t)payload.size());

    Operation* op = session.put(&headers);
    cdroid::OutputStream* os = op->openOutputStream();
    /* chunked like a real OPP push (the stream flushes full packets) */
    for (size_t off = 0; off < payload.size(); off += 1024) {
        const size_t n = std::min(payload.size() - off, (size_t)1024);
        os->write(std::vector<uint8_t>(payload.begin() + off, payload.begin() + off + n));
    }
    if (payload.empty()) {
        op->noBodyHeader();
    }
    os->close();   /* sends the End-Of-Body header with the final bit */
    const int code = op->getResponseCode();
    op->close();
    delete op;
    return code;
}

static void testSessionLoopback() {
    std::pair<cdroid::PipeTransport*, cdroid::PipeTransport*> pair =
            cdroid::PipeTransport::createPair();
    cdroid::PipeTransport* const serverEnd = pair.first;
    cdroid::PipeTransport* const clientEnd = pair.second;

    LoopbackHandler handler;
    cdroid::ServerSession server(*serverEnd, handler, nullptr);
    cdroid::ClientSession client(*clientEnd);   /* pipe transport: no SRM */

    /* CONNECT carrying a TARGET header (the PBAP shape): the reply must be
     * OBEX_HTTP_OK with the server-assigned connection id 1. */
    HeaderSet connectHeaders;
    connectHeaders.setHeader(HeaderSet::TARGET,
            V({0x79, 0x61, 0x6E, 0x67}));   /* "yang" as an opaque target */
    HeaderSet connectResult = client.connect(&connectHeaders);
    CHECK(connectResult.getResponseCode() == ResponseCodes::OBEX_HTTP_OK);
    CHECK(handler.connectCalled());
    CHECK(handler.connectTarget() == V({0x79, 0x61, 0x6E, 0x67}));
    CHECK(connectResult.mConnectionID == V({0x00, 0x00, 0x00, 0x01}));

    /* PUT a small payload with the full header set: the server's onPut
     * must fire once, see every header and the exact bytes, and the client
     * must see OBEX_HTTP_OK. */
    const std::vector<uint8_t> small = VOfStr("OBEX loopback payload");
    HeaderSet putHeaders;
    putHeaders.setHeader(HeaderSet::NAME, std::string("hello.txt"));
    putHeaders.setHeader(HeaderSet::TYPE, std::string("text/plain"));
    putHeaders.setHeader(HeaderSet::LENGTH, (int64_t)small.size());
    ApplicationParameter ap;
    ap.addAPPHeader(ApplicationParameter::TRIPLET_TAGID::ORDER_TAGID,
            ApplicationParameter::TRIPLET_LENGTH::ORDER_LENGTH,
            V({ApplicationParameter::TRIPLET_VALUE::ORDER::ORDER_BY_INDEX}));
    putHeaders.setHeader(HeaderSet::APPLICATION_PARAMETER, ap.getAPPparam());

    Operation* op = client.put(&putHeaders);
    cdroid::OutputStream* os = op->openOutputStream();
    os->write(small);
    os->close();
    CHECK(op->getResponseCode() == ResponseCodes::OBEX_HTTP_OK);
    op->close();
    delete op;

    CHECK(handler.putCalls() == 1);
    CHECK(handler.putName() == "hello.txt");
    CHECK(handler.putType() == "text/plain");
    CHECK(handler.putLength() == (int64_t)small.size());
    CHECK(handler.putAppParam() == ap.getAPPparam());
    CHECK(handler.putBody() == small);
    /* the connection id negotiated at CONNECT rode on every request */
    CHECK(handler.putConnectionId() == V({0x00, 0x00, 0x00, 0x01}));

    /* PUT a payload far larger than one packet: 70 KB must be chunked into
     * BODY packets by the client and reassembled byte-exactly by the
     * server through the continue-reply flow. */
    std::vector<uint8_t> big(70000);
    for (size_t i = 0; i < big.size(); i++) {
        big[i] = (uint8_t)(i * 7 + 3);
    }
    CHECK(clientPut(client, "big.bin", "application/octet-stream", big)
          == ResponseCodes::OBEX_HTTP_OK);
    CHECK(handler.putCalls() == 2);
    CHECK(handler.putName() == "big.bin");
    CHECK(handler.putBody() == big);

    /* A PUT the handler refuses: the client must see the handler's error
     * response code, not a success. */
    CHECK(clientPut(client, "denied.txt", "", VOfStr("no way"))
          == ResponseCodes::OBEX_HTTP_FORBIDDEN);
    CHECK(handler.putCalls() == 3);
    CHECK(handler.putBody() == VOfStr("no way"));

    /* DISCONNECT: the handler's onDisconnect fires and the reply is a
     * success response. */
    HeaderSet disconnectResult = client.disconnect(nullptr);
    CHECK(handler.disconnectCalled());
    CHECK(disconnectResult.getResponseCode() == ResponseCodes::OBEX_HTTP_OK);

    /* Teardown: close the client's end so the server's read loop hits end
     * of stream, wait for the processing thread to enter close() (which
     * fires onClose), then free everything. Note close()'s order is the
     * original's — onClose() runs BEFORE the stream and transport closes —
     * so the flag alone does not mean the detached thread is done touching
     * the transport; the grace period covers that tail (Java had the GC to
     * keep the objects alive there). */
    client.close();
    clientEnd->close();
    bool exited = false;
    for (int i = 0; i < 1000 && !exited; i++) {
        exited = handler.mClosed.load();
        if (!exited) {
            usleep(10000);
        }
    }
    CHECK(exited);
    usleep(100000);

    delete serverEnd;
    delete clientEnd;
}

/* ------------------------------------------------------------------ */

/* GET direction (the review's coverage gap #1): client.get drives
 * ClientOperation's GET arms — startProcessing loop, BODY chunking from
 * the server side, GET_FINAL on stream end. Small, 70 KB chunked, refused
 * and missing objects. */
static void testSessionGet() {
    std::pair<cdroid::PipeTransport*, cdroid::PipeTransport*> pair =
            cdroid::PipeTransport::createPair();
    cdroid::PipeTransport* const serverEnd = pair.first;
    cdroid::PipeTransport* const clientEnd = pair.second;

    LoopbackHandler handler;
    cdroid::ServerSession server(*serverEnd, handler, nullptr);
    cdroid::ClientSession client(*clientEnd);

    HeaderSet connectResult = client.connect(nullptr);
    CHECK(connectResult.getResponseCode() == ResponseCodes::OBEX_HTTP_OK);

    const std::vector<uint8_t> small = VOfStr("served over OBEX GET");
    std::vector<uint8_t> big(70000);
    for (size_t i = 0; i < big.size(); i++) big[i] = (uint8_t)(i * 13 + 5);
    handler.store("hello.txt", small);
    handler.store("big.bin", big);
    handler.store("denied.txt", VOfStr("no way"));

    const auto clientGet = [&client](const std::string& name,
                                     std::vector<uint8_t>* bodyOut) {
        HeaderSet headers;
        headers.setHeader(HeaderSet::NAME, name);
        cdroid::Operation* op = client.get(&headers);
        cdroid::InputStream* in = op->openInputStream();
        if (bodyOut != nullptr) {
            bodyOut->clear();
            std::vector<uint8_t> buf(512);
            int n;
            while ((n = in->read(buf)) != -1) {
                if (n > 0) bodyOut->insert(bodyOut->end(), buf.begin(), buf.begin() + n);
            }
        }
        const int code = op->getResponseCode();
        op->close();
        delete op;
        return code;
    };

    std::vector<uint8_t> body;
    CHECK(clientGet("hello.txt", &body) == ResponseCodes::OBEX_HTTP_OK);
    CHECK(handler.getCalls() == 1);
    CHECK(handler.getName() == "hello.txt");
    CHECK(body == small);

    /* 70 KB from the server: chunked BODY + GET_FINAL reassembly. */
    CHECK(clientGet("big.bin", &body) == ResponseCodes::OBEX_HTTP_OK);
    CHECK(handler.getCalls() == 2);
    CHECK(body == big);

    /* Refused: the handler's error code must surface on the client. */
    CHECK(clientGet("denied.txt", nullptr) == ResponseCodes::OBEX_HTTP_FORBIDDEN);
    /* Unknown object: NOT_FOUND. */
    CHECK(clientGet("absent.bin", nullptr)
          == ResponseCodes::OBEX_HTTP_NOT_FOUND);

    client.disconnect(nullptr);
    client.close();
    clientEnd->close();
    bool exited = false;
    for (int i = 0; i < 1000 && !exited; i++) {
        exited = handler.mClosed.load();
        if (!exited) usleep(10000);
    }
    CHECK(exited);
    usleep(100000);
    delete serverEnd;
    delete clientEnd;
}

/* Authentication end-to-end (coverage gap #2): a server with an
 * authenticator challenges the CONNECT; the client's authenticator answers
 * and the digest round trip completes the session. A client with the wrong
 * password must land on OBEX_HTTP_UNAUTHORIZED. */
class FixedAuthenticator : public cdroid::Authenticator {
public:
    /* client side: answer the challenge with the configured credentials */
    cdroid::PasswordAuthentication* onAuthenticationChallenge(
            const std::string& description, bool isUserIdRequired,
            bool isFullAccess) override {
        (void)description; (void)isUserIdRequired; (void)isFullAccess;
        mChallenges++;
        return new cdroid::PasswordAuthentication(&mUser, mPassword);
    }
    /* server side: hand back the password the digest is verified against */
    std::vector<uint8_t>* onAuthenticationResponse(
            const std::vector<uint8_t>* userName) override {
        mResponses++;
        if (userName != nullptr && *userName == mUser) {
            return new std::vector<uint8_t>(mPassword);
        }
        return new std::vector<uint8_t>(mPassword);   /* same realm for all */
    }
    void setCredentials(const std::vector<uint8_t>& user,
                        const std::vector<uint8_t>& password) {
        mUser = user;
        mPassword = password;
    }
    int challenges() const { return mChallenges; }
    int responses() const { return mResponses; }
private:
    std::vector<uint8_t> mUser;
    std::vector<uint8_t> mPassword;
    std::atomic<int> mChallenges{0};
    std::atomic<int> mResponses{0};
};

/* Server handler that DEMANDS authentication (the AOSP shape: the app's
 * onConnect issues the challenge — a 401 with a nonce on the reply — and
 * accepts once the server authenticator has validated a response). */
class AuthRequiredHandler : public cdroid::ServerRequestHandler {
public:
    explicit AuthRequiredHandler(FixedAuthenticator* serverAuth)
        : mServerAuth(serverAuth) {}

    int onConnect(HeaderSet& request, HeaderSet& reply) override {
        if (mServerAuth->responses() == 0) {
            /* First contact: challenge (nonce -> WWW-Authenticate). */
            static const std::string kRealm = "obextests";
            reply.createAuthenticationChallenge(&kRealm, true, true);
            return ResponseCodes::OBEX_HTTP_UNAUTHORIZED;
        }
        mAccepted = true;
        return ResponseCodes::OBEX_HTTP_OK;
    }
    void onDisconnect(HeaderSet&, HeaderSet&) override {}
    int onPut(cdroid::Operation& operation) override {
        cdroid::InputStream* in = operation.openInputStream();
        mPutBody.clear();
        std::vector<uint8_t> buf(512);
        int n;
        while ((n = in->read(buf)) != -1) {
            if (n > 0) mPutBody.insert(mPutBody.end(), buf.begin(), buf.begin() + n);
        }
        return ResponseCodes::OBEX_HTTP_OK;
    }
    void onClose() override { mClosed.store(true); }
    bool accepted() const { return mAccepted; }
    const std::vector<uint8_t>& putBody() const { return mPutBody; }
    std::atomic<bool> mClosed{false};
private:
    FixedAuthenticator* mServerAuth;
    bool mAccepted = false;
    std::vector<uint8_t> mPutBody;
};

static void testSessionAuthentication() {
    const std::vector<uint8_t> user = VOfStr("cdroid");
    const std::vector<uint8_t> good = VOfStr("hunter2");
    const std::vector<uint8_t> bad = VOfStr("hunter3");

    /* Correct credentials: CONNECT completes after the challenge. */
    {
        std::pair<cdroid::PipeTransport*, cdroid::PipeTransport*> pair =
                cdroid::PipeTransport::createPair();
        FixedAuthenticator serverAuth;
        serverAuth.setCredentials(user, good);
        AuthRequiredHandler handler(&serverAuth);
        cdroid::ServerSession server(*pair.first, handler, &serverAuth);
        cdroid::ClientSession client(*pair.second);
        FixedAuthenticator clientAuth;
        clientAuth.setCredentials(user, good);
        client.setAuthenticator(&clientAuth);

        HeaderSet result = client.connect(nullptr);
        CHECK(result.getResponseCode() == ResponseCodes::OBEX_HTTP_OK);
        CHECK(handler.accepted());
        CHECK(clientAuth.challenges() >= 1);   /* the client answered a 401 */
        CHECK(serverAuth.responses() >= 1);    /* the server validated it */

        /* The authenticated session must still carry a working PUT. */
        CHECK(clientPut(client, "after-auth.txt", "", VOfStr("payload"))
              == ResponseCodes::OBEX_HTTP_OK);
        CHECK(handler.putBody() == VOfStr("payload"));

        client.disconnect(nullptr);
        client.close();
        pair.second->close();
        for (int i = 0; i < 1000 && !handler.mClosed.load(); i++) usleep(10000);
        CHECK(handler.mClosed.load());
        usleep(100000);
        delete pair.first;
        delete pair.second;
    }

    /* Wrong password: the digest mismatches; the retry carries no new
     * challenge and the client surfaces OBEX_HTTP_UNAUTHORIZED. */
    {
        std::pair<cdroid::PipeTransport*, cdroid::PipeTransport*> pair =
                cdroid::PipeTransport::createPair();
        FixedAuthenticator serverAuth;
        serverAuth.setCredentials(user, good);
        AuthRequiredHandler handler(&serverAuth);
        cdroid::ServerSession server(*pair.first, handler, &serverAuth);
        cdroid::ClientSession client(*pair.second);
        FixedAuthenticator clientAuth;
        clientAuth.setCredentials(user, bad);
        client.setAuthenticator(&clientAuth);

        HeaderSet result = client.connect(nullptr);
        CHECK(result.getResponseCode()
              == ResponseCodes::OBEX_HTTP_UNAUTHORIZED);
        CHECK(!handler.accepted());
        client.close();
        pair.second->close();
        for (int i = 0; i < 1000 && !handler.mClosed.load(); i++) usleep(10000);
        usleep(100000);
        delete pair.first;
        delete pair.second;
    }
}


/* A deadlock in the blocking session exchange would hang the suite; bail
 * out loudly instead of parking the test run. */
static void hangGuard(int) {
    fprintf(stderr, "obextests: timed out (session deadlock?)\n");
    _exit(42);
}

int main() {
    std::signal(SIGALRM, hangGuard);
    alarm(120);

    fprintf(stderr, "== testHeaderSetCodecRoundTrip\n");
    testHeaderSetCodecRoundTrip();
    fprintf(stderr, "== testHeaderSetTimeAndSpecialHeaders\n");
    testHeaderSetTimeAndSpecialHeaders();
    fprintf(stderr, "== testObexHelperPrimitives\n");
    testObexHelperPrimitives();
    fprintf(stderr, "== testSessionLoopback\n");
    testSessionLoopback();
    fprintf(stderr, "== testSessionGet\n");
    testSessionGet();
    fprintf(stderr, "== testSessionAuthentication\n");
    testSessionAuthentication();

    alarm(0);
    printf(gFailures == 0 ? "ALL PASS\n" : "%d FAILURES\n", gFailures);
    return gFailures == 0 ? 0 : 1;
}
