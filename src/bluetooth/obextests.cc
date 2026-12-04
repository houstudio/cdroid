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
#include <obex/obexpacket.h>
#include <obex/obexsession.h>
#include <obex/obextransport.h>
#include <bluetoothopp.h>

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



/* ================================================================== */
/* Wave 2: SRM / abort & teardown / malformed input / OPP send path.  */
/* Each family surveyed against the frozen android-12 reference at   */
/* ~/../home/git/android_12.0_mid_rkr13/.../javax/obex (see the      */
/* per-block comments for the AOSP line anchors).                   */
/* ================================================================== */

/* ------------------------------------------------------------------ */
/* Single Response Mode (SRM)                                          */
/* ------------------------------------------------------------------ */

/* PipeTransport reports isSrmSupported() == false and its constructor is
 * private, so a pair cannot be subclassed into SRM-capable ends. The server
 * side gates SRM on the TRANSPORT's flag (ServerOperation::
 * updateRequestHeaders), so the granted-arm tests wrap the server end of the
 * pipe in this forwarding transport that only lies about SRM support. Every
 * other call forwards to the pipe end (open*Stream() returns the same stream
 * objects each call, so stream identity is preserved; the packet size caps
 * stay "don't care"). The wrapper borrows the pipe end — the test still owns
 * and deletes the pair. */
class SrmPipeTransport : public cdroid::ObexTransport {
public:
    explicit SrmPipeTransport(cdroid::PipeTransport& inner) : mInner(inner) {}
    void create() override { mInner.create(); }
    void listen() override { mInner.listen(); }
    void close() override { mInner.close(); }
    void connect() override { mInner.connect(); }
    void disconnect() override { mInner.disconnect(); }
    cdroid::InputStream* openInputStream() override { return mInner.openInputStream(); }
    cdroid::OutputStream* openOutputStream() override { return mInner.openOutputStream(); }
    cdroid::DataInputStream* openDataInputStream() override {
        return mInner.openDataInputStream();
    }
    cdroid::DataOutputStream* openDataOutputStream() override {
        return mInner.openDataOutputStream();
    }
    int getMaxTransmitPacketSize() const override { return mInner.getMaxTransmitPacketSize(); }
    int getMaxReceivePacketSize() const override { return mInner.getMaxReceivePacketSize(); }
    /* the only lie: this end speaks SRM */
    bool isSrmSupported() const override { return true; }
private:
    cdroid::PipeTransport& mInner;
};

/* The SRM headers are 1-byte-value family (0x90-0x9F band: tag + one value
 * byte, no length prefix) and are emitted at the TAIL of createHeader's
 * output — after every app header, deliberately, per the AOSP TODO (SRM +
 * SRMP must share a packet; putting them last minimizes the chance of the
 * state activating too early). The wire bytes below are the full encoding. */
static void testSrmHeaderCodec() {
    HeaderSet s;
    s.setHeader(HeaderSet::NAME, std::string("a.txt"));
    s.setHeader(HeaderSet::SINGLE_RESPONSE_MODE, ObexHelper::OBEX_SRM_ENABLE);
    s.setHeader(HeaderSet::SINGLE_RESPONSE_MODE_PARAMETER, ObexHelper::OBEX_SRMP_WAIT);

    const std::vector<uint8_t> wire = ObexHelper::createHeader(s, false);
    CHECK(wire == V({
        /* NAME 0x01, len 0x000F: UTF-16BE "a.txt" + unicode null */
        0x01, 0x00, 0x0F,
            0x00, 'a', 0x00, '.', 0x00, 't', 0x00, 'x', 0x00, 't', 0x00, 0x00,
        /* SRM 0x97: 1 byte, no length prefix — enable */
        0x97, 0x01,
        /* SRMP 0x98: 1 byte, no length prefix — wait */
        0x98, 0x01,
    }));

    /* round trip through the 0x80 band parser (case 0x80 in updateHeaderSet) */
    HeaderSet in;
    CHECK(ObexHelper::updateHeaderSet(in, wire).empty());
    uint8_t v = 0;
    CHECK(in.getHeader(HeaderSet::SINGLE_RESPONSE_MODE, v)
          && v == ObexHelper::OBEX_SRM_ENABLE);
    CHECK(in.getHeader(HeaderSet::SINGLE_RESPONSE_MODE_PARAMETER, v)
          && v == ObexHelper::OBEX_SRMP_WAIT);
    CHECK(in.getHeaderList() == std::vector<int>({HeaderSet::NAME,
          HeaderSet::SINGLE_RESPONSE_MODE, HeaderSet::SINGLE_RESPONSE_MODE_PARAMETER}));

    /* nullOut=true clears the SRM slots like any other header */
    ObexHelper::createHeader(s, true);
    CHECK(!s.getHeader(HeaderSet::SINGLE_RESPONSE_MODE, v));
    CHECK(!s.getHeader(HeaderSet::SINGLE_RESPONSE_MODE_PARAMETER, v));
    CHECK(ObexHelper::createHeader(s, false).empty());

    /* an absent SRM header reads back false, not an error */
    HeaderSet bare;
    CHECK(!bare.getHeader(HeaderSet::SINGLE_RESPONSE_MODE, v));
    CHECK(!bare.getHeader(HeaderSet::SINGLE_RESPONSE_MODE_PARAMETER, v));
}

/* Server GRANTS SRM (wrapper transport) and the client requests it
 * (two-arg ClientSession ctor). The grant rides the first 0x90 reply as the
 * 0x97 header; after the client latches it (ClientOperation::checkForSrm),
 * body packets are fired WITHOUT waiting for per-packet 0x90 continues
 * (ClientSession::sendRequest skipReceive), and the server consumes them
 * from its blocked read without replying (ServerOperation::sendReply
 * skipSend). If either side failed to latch, the 70 KB transfer would
 * deadlock or misparse a stray 0x90 as the final response. */
static void testSessionSrmPut() {
    std::pair<cdroid::PipeTransport*, cdroid::PipeTransport*> pair =
            cdroid::PipeTransport::createPair();
    SrmPipeTransport serverEnd(*pair.first);

    LoopbackHandler handler;
    cdroid::ServerSession server(serverEnd, handler, nullptr);
    cdroid::ClientSession client(*pair.second, true);   /* request SRM */

    CHECK(client.isSrmSupported());
    CHECK(client.connect(nullptr).getResponseCode() == ResponseCodes::OBEX_HTTP_OK);

    /* PUT + grant observable: the response headers the client kept must
     * carry the server's SRM enable grant. */
    const auto srmPut = [&client](const std::string& fileName,
                                  const std::vector<uint8_t>& payload,
                                  bool* grantedOut) {
        HeaderSet headers;
        headers.setHeader(HeaderSet::NAME, fileName);
        headers.setHeader(HeaderSet::LENGTH, (int64_t)payload.size());
        Operation* op = client.put(&headers);
        cdroid::OutputStream* os = op->openOutputStream();
        for (size_t off = 0; off < payload.size(); off += 1024) {
            const size_t n = std::min(payload.size() - off, (size_t)1024);
            os->write(std::vector<uint8_t>(payload.begin() + off,
                                           payload.begin() + off + n));
        }
        os->close();
        const int code = op->getResponseCode();
        HeaderSet got = op->getReceivedHeader();
        uint8_t srm = 0;
        if (grantedOut != nullptr) {
            *grantedOut = got.getHeader(HeaderSet::SINGLE_RESPONSE_MODE, srm)
                    && srm == ObexHelper::OBEX_SRM_ENABLE;
        }
        op->close();
        delete op;
        return code;
    };

    /* small payload: single request packet, final PUT_FINAL carries the
     * empty end-of-body — SRM active but never skipping anything. */
    const std::vector<uint8_t> small = VOfStr("SRM loopback payload");
    bool granted = false;
    CHECK(srmPut("hello.txt", small, &granted) == ResponseCodes::OBEX_HTTP_OK);
    CHECK(granted);
    CHECK(handler.putCalls() == 1);
    CHECK(handler.putName() == "hello.txt");
    CHECK(handler.putBody() == small);

    /* 70 KB: chunked over many packets with the continue flow suspended on
     * both sides — the behavioral proof SRM is actually active. */
    std::vector<uint8_t> big(70000);
    for (size_t i = 0; i < big.size(); i++) {
        big[i] = (uint8_t)(i * 11 + 7);
    }
    granted = false;
    CHECK(srmPut("big.bin", big, &granted) == ResponseCodes::OBEX_HTTP_OK);
    CHECK(granted);
    CHECK(handler.putCalls() == 2);
    CHECK(handler.putName() == "big.bin");
    CHECK(handler.putBody() == big);

    /* SRM combined with an error final: the handler's FORBIDDEN reply is a
     * non-continue response, never skipped, and must surface on the client. */
    CHECK(srmPut("denied.txt", VOfStr("no way"), nullptr)
          == ResponseCodes::OBEX_HTTP_FORBIDDEN);
    CHECK(handler.putCalls() == 3);

    client.disconnect(nullptr);
    client.close();
    pair.second->close();
    for (int i = 0; i < 1000 && !handler.mClosed.load(); i++) usleep(10000);
    CHECK(handler.mClosed.load());
    usleep(100000);
    delete pair.first;
    delete pair.second;
}

/* SRM GET with the grant, in the shape that works: the initial request
 * packet already carries the final bit (op->noBodyHeader() makes
 * ClientOperation::sendRequest OR in 0x80, so the server's ServerOperation
 * is born finished and never enters the blocked request-intake loop). The
 * server then streams the reply body with skipReceive — no client 0x83
 * continues — and the client reads chunk after chunk through its
 * PrivateInputStream without sending any.
 *
 * Deliberately NOT tested: the standard 0x03-then-0x83 GET shape under a
 * granted SRM. There the client skips sending the 0x83 GET_FINAL
 * (ClientSession::sendRequest: GET_FINAL -> skipSend) while the server's
 * intake loop (ServerOperation ctor: while (mGetOperation &&
 * !mRequestFinished) sendReply) blocks reading exactly that packet — a
 * mutual deadlock that is FAITHFUL to the frozen AOSP code (verified by
 * probe: both sides block until the hang guard fires). Adding that case
 * would kill the whole suite. */
static void testSessionSrmGetFinalFirst() {
    std::pair<cdroid::PipeTransport*, cdroid::PipeTransport*> pair =
            cdroid::PipeTransport::createPair();
    SrmPipeTransport serverEnd(*pair.first);

    LoopbackHandler handler;
    cdroid::ServerSession server(serverEnd, handler, nullptr);
    cdroid::ClientSession client(*pair.second, true);

    CHECK(client.connect(nullptr).getResponseCode() == ResponseCodes::OBEX_HTTP_OK);

    const std::vector<uint8_t> small = VOfStr("served over SRM GET");
    std::vector<uint8_t> big(70000);
    for (size_t i = 0; i < big.size(); i++) big[i] = (uint8_t)(i * 13 + 5);
    handler.store("hello.txt", small);
    handler.store("big.bin", big);

    const auto srmGet = [&client](const std::string& name,
                                  std::vector<uint8_t>* bodyOut, bool* grantedOut) {
        HeaderSet headers;
        headers.setHeader(HeaderSet::NAME, name);
        Operation* op = client.get(&headers);
        op->noBodyHeader();   /* the request goes out as GET_FINAL (0x83) */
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
        HeaderSet got = op->getReceivedHeader();
        uint8_t srm = 0;
        if (grantedOut != nullptr) {
            *grantedOut = got.getHeader(HeaderSet::SINGLE_RESPONSE_MODE, srm)
                    && srm == ObexHelper::OBEX_SRM_ENABLE;
        }
        op->close();
        delete op;
        return code;
    };

    bool granted = false;
    std::vector<uint8_t> body;
    CHECK(srmGet("hello.txt", &body, &granted) == ResponseCodes::OBEX_HTTP_OK);
    CHECK(granted);
    CHECK(handler.getCalls() == 1);
    CHECK(handler.getName() == "hello.txt");
    CHECK(body == small);

    /* 70 KB streamed back in BODY chunks without a single client continue */
    granted = false;
    CHECK(srmGet("big.bin", &body, &granted) == ResponseCodes::OBEX_HTTP_OK);
    CHECK(granted);
    CHECK(handler.getCalls() == 2);
    CHECK(body == big);

    client.disconnect(nullptr);
    client.close();
    pair.second->close();
    for (int i = 0; i < 1000 && !handler.mClosed.load(); i++) usleep(10000);
    CHECK(handler.mClosed.load());
    usleep(100000);
    delete pair.first;
    delete pair.second;
}

/* Client requests SRM but the plain pipe server never grants (its transport
 * reports no SRM support, so ServerOperation::updateRequestHeaders drops
 * the request header): every exchange must stay classic request-response —
 * the request's extra 0x97 0x01 tail bytes corrupt nothing, the client
 * never latches SRM, and the 0x90 continue flow carries the transfer. */
static void testSessionSrmRequestedNotGranted() {
    std::pair<cdroid::PipeTransport*, cdroid::PipeTransport*> pair =
            cdroid::PipeTransport::createPair();

    LoopbackHandler handler;
    cdroid::ServerSession server(*pair.first, handler, nullptr);
    cdroid::ClientSession client(*pair.second, true);   /* requests anyway */

    CHECK(pair.first->isSrmSupported() == false);   /* the gate that matters */
    CHECK(client.isSrmSupported() == true);
    CHECK(client.connect(nullptr).getResponseCode() == ResponseCodes::OBEX_HTTP_OK);

    /* 70 KB PUT through the unchanged continue flow; no grant may appear */
    std::vector<uint8_t> big(70000);
    for (size_t i = 0; i < big.size(); i++) {
        big[i] = (uint8_t)(i * 5 + 1);
    }
    HeaderSet putHeaders;
    putHeaders.setHeader(HeaderSet::NAME, std::string("big.bin"));
    putHeaders.setHeader(HeaderSet::LENGTH, (int64_t)big.size());
    Operation* op = client.put(&putHeaders);
    cdroid::OutputStream* os = op->openOutputStream();
    for (size_t off = 0; off < big.size(); off += 1024) {
        const size_t n = std::min(big.size() - off, (size_t)1024);
        os->write(std::vector<uint8_t>(big.begin() + off, big.begin() + off + n));
    }
    os->close();
    CHECK(op->getResponseCode() == ResponseCodes::OBEX_HTTP_OK);
    HeaderSet got = op->getReceivedHeader();
    uint8_t srm = 0xFF;
    CHECK(!got.getHeader(HeaderSet::SINGLE_RESPONSE_MODE, srm));
    CHECK(!got.getHeader(HeaderSet::SINGLE_RESPONSE_MODE_PARAMETER, srm));
    op->close();
    delete op;
    CHECK(handler.putCalls() == 1);
    CHECK(handler.putBody() == big);

    /* GET path likewise stays request-response */
    handler.store("hello.txt", VOfStr("plain continue flow"));
    HeaderSet getHeaders;
    getHeaders.setHeader(HeaderSet::NAME, std::string("hello.txt"));
    Operation* gop = client.get(&getHeaders);
    cdroid::InputStream* in = gop->openInputStream();
    std::vector<uint8_t> body;
    std::vector<uint8_t> buf(512);
    int n;
    while ((n = in->read(buf)) != -1) {
        if (n > 0) body.insert(body.end(), buf.begin(), buf.begin() + n);
    }
    CHECK(gop->getResponseCode() == ResponseCodes::OBEX_HTTP_OK);
    HeaderSet ggot = gop->getReceivedHeader();
    CHECK(!ggot.getHeader(HeaderSet::SINGLE_RESPONSE_MODE, srm));
    gop->close();
    delete gop;
    CHECK(handler.getCalls() == 1);
    CHECK(body == VOfStr("plain continue flow"));

    client.disconnect(nullptr);
    client.close();
    pair.second->close();
    for (int i = 0; i < 1000 && !handler.mClosed.load(); i++) usleep(10000);
    CHECK(handler.mClosed.load());
    usleep(100000);
    delete pair.first;
    delete pair.second;
}


/* ------------------------------------------------------------------ */
/* Abort and teardown paths: abort mid-PUT and mid-GET, server error
 * mid-operation, disconnect/session close under an open operation,
 * stream use after close, and the between-operations ABORT the
 * loopback can only reach by injecting the raw frame. */
/* ------------------------------------------------------------------ */

/* GET service that fails mid-operation: it emits the first 10 KB of the
 * object and then refuses the request — the client must receive the
 * partial body under the error reply, see end of stream, and surface
 * the handler's response code. */
class PartialGetHandler : public cdroid::ServerRequestHandler {
public:
    int onGet(cdroid::Operation& operation) override {
        mGetCalls++;
        cdroid::OutputStream* out = operation.openOutputStream();
        out->write(std::vector<uint8_t>(mBody.begin(), mBody.begin() + 10000));
        out->close();
        return ResponseCodes::OBEX_HTTP_FORBIDDEN;
    }
    void onClose() override { mClosed.store(true); }

    std::vector<uint8_t> mBody;
    std::atomic<int> mGetCalls{0};
    std::atomic<bool> mClosed{false};
};

/* Handler whose onAbort() reply the test controls, so the session's
 * between-operations ABORT intake can be driven from raw wire bytes. */
class RawAbortHandler : public cdroid::ServerRequestHandler {
public:
    int onAbort(HeaderSet&, HeaderSet&) override {
        mAborts++;
        return mAbortReply;
    }
    void onClose() override { mClosed.store(true); }

    std::atomic<int> mAborts{0};
    std::atomic<int> mAbortReply{ResponseCodes::OBEX_HTTP_OK};
    std::atomic<bool> mClosed{false};
};

static void testAbortMidPut() {
    std::pair<cdroid::PipeTransport*, cdroid::PipeTransport*> pair =
            cdroid::PipeTransport::createPair();
    cdroid::PipeTransport* const serverEnd = pair.first;
    cdroid::PipeTransport* const clientEnd = pair.second;

    LoopbackHandler handler;
    cdroid::ServerSession server(*serverEnd, handler, nullptr);
    cdroid::ClientSession client(*clientEnd);

    HeaderSet connectResult = client.connect(nullptr);
    CHECK(connectResult.getResponseCode() == ResponseCodes::OBEX_HTTP_OK);

    /* Aborting before anything hit the wire: no packet was ever sent, so
     * the abort is local only — the operation latches the "Operation
     * aborted" exception message and every later use of the operation
     * fails with it, exactly where Java threw IOException. */
    {
        HeaderSet headers;
        headers.setHeader(HeaderSet::NAME, std::string("never-started.txt"));
        headers.setHeader(HeaderSet::LENGTH, (int64_t)100);
        cdroid::Operation* op = client.put(&headers);
        op->abort();
        CHECK(handler.putCalls() == 0);   /* the server never saw a request */

        bool threw = false;
        std::string what;
        try {
            op->getResponseCode();
        } catch (const std::runtime_error& e) {
            threw = true;
            what = e.what();
        }
        CHECK(threw);
        CHECK(what.find("Operation aborted") != std::string::npos);

        threw = false;
        try {
            op->abort();
        } catch (const std::runtime_error&) {
            threw = true;
        }
        CHECK(threw);
        op->close();
        delete op;
    }

    /* Aborting mid-PUT: 70 KB is more than one negotiated body packet
     * (0xFC00 minus headers over the pipe), so the first BODY packet was
     * exchanged and the last reply was a 0x90 CONTINUE when abort() runs
     * — the case that must send the wire ABORT and demand an OK. */
    {
        std::vector<uint8_t> big(70000);
        for (size_t i = 0; i < big.size(); i++) {
            big[i] = (uint8_t)(i * 11 + 7);
        }
        HeaderSet headers;
        headers.setHeader(HeaderSet::NAME, std::string("abort-mid-put.bin"));
        headers.setHeader(HeaderSet::LENGTH, (int64_t)big.size());
        cdroid::Operation* op = client.put(&headers);
        cdroid::OutputStream* os = op->openOutputStream();
        os->write(big);   /* flushes the first BODY packet, gets the 0x90 */

        bool abortThrew = false;
        try {
            op->abort();
        } catch (const std::runtime_error&) {
            abortThrew = true;
        }
        CHECK(!abortThrew);
        /* The ABORT reply is the operation's final response code. */
        CHECK(op->getResponseCode() == ResponseCodes::OBEX_HTTP_OK);
        /* onPut ran once, got the name, and saw only the first packet's
         * body: the "Abort Received" throw unwound its read loop, and
         * isAborted suppressed the INTERNAL_ERROR reply (otherwise the
         * abort above would have thrown instead of returning). */
        CHECK(handler.putCalls() == 1);
        CHECK(handler.putName() == "abort-mid-put.bin");
        const std::vector<uint8_t> partial = handler.putBody();
        CHECK(!partial.empty());
        CHECK(partial.size() < big.size());

        /* Writing after the abort fails in the defined way: the parent
         * operation is closed ("Operation has already ended"), and a
         * second abort and sendHeaders are refused the same way. */
        bool threw = false;
        std::string what;
        try {
            os->write(VOfStr("late"));
        } catch (const std::runtime_error& e) {
            threw = true;
            what = e.what();
        }
        CHECK(threw);
        CHECK(what.find("Operation has already ended") != std::string::npos);

        threw = false;
        try {
            op->abort();
        } catch (const std::runtime_error&) {
            threw = true;
        }
        CHECK(threw);
        threw = false;
        try {
            HeaderSet extra;
            op->sendHeaders(extra);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        CHECK(threw);
        op->close();
        delete op;

        /* The request latch must be free again (abort()'s close() called
         * setRequestInactive): the next PUT on the same session works. */
        CHECK(clientPut(client, "after-abort.txt", "", VOfStr("payload"))
              == ResponseCodes::OBEX_HTTP_OK);
        CHECK(handler.putCalls() == 2);
    }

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

static void testAbortMidGet() {
    std::pair<cdroid::PipeTransport*, cdroid::PipeTransport*> pair =
            cdroid::PipeTransport::createPair();
    cdroid::PipeTransport* const serverEnd = pair.first;
    cdroid::PipeTransport* const clientEnd = pair.second;

    LoopbackHandler handler;
    cdroid::ServerSession server(*serverEnd, handler, nullptr);
    cdroid::ClientSession client(*clientEnd);

    HeaderSet connectResult = client.connect(nullptr);
    CHECK(connectResult.getResponseCode() == ResponseCodes::OBEX_HTTP_OK);

    std::vector<uint8_t> big(200000);
    for (size_t i = 0; i < big.size(); i++) {
        big[i] = (uint8_t)(i * 5 + 1);
    }
    handler.store("abortget.bin", big);

    HeaderSet headers;
    headers.setHeader(HeaderSet::NAME, std::string("abortget.bin"));
    cdroid::Operation* op = client.get(&headers);
    cdroid::InputStream* in = op->openInputStream();

    /* Pull 70 KB — at least one complete body chunk with its 0x90 reply,
     * so the operation is mid-stream when abort() runs: the server is
     * parked in sendReply() waiting for the next GET-final continue and
     * takes the ABORT there (handleRemoteAbort). */
    std::vector<uint8_t> buf(4096);
    size_t got = 0;
    while (got < 70000) {
        const int n = in->read(buf);
        if (n < 0) {
            break;
        }
        got += (size_t)n;
    }
    CHECK(got >= 70000);
    CHECK(got < big.size());

    bool abortThrew = false;
    try {
        op->abort();
    } catch (const std::runtime_error&) {
        abortThrew = true;
    }
    CHECK(!abortThrew);
    CHECK(op->getResponseCode() == ResponseCodes::OBEX_HTTP_OK);
    CHECK(handler.getCalls() == 1);

    /* AOSP-NATIVE QUIRK, pinned here (do not "fix" without a decision):
     * handleGetRequest's catch sends INTERNAL_ERROR after an abort with NO
     * !isAborted guard — unlike handlePutRequest, whose catch carries the
     * guard AOSP itself added ("To fix bugs in aborted cases..."). Verified
     * in the frozen tree (ServerSession.java:250-253 vs :223-225) AND in
     * today's maintained external/obex main (com.android.obex, 2008
     * original unchanged): after a mid-GET abort the server wires OK (which
     * abort() consumed) FOLLOWED BY one unread 3-byte INTERNAL_ERROR frame
     * (0xD0 — javax.obex maps 500 to 0xD0, not HTTP's 0xC1/0xE0 family).
     * Any next operation on the session would misparse that stale reply —
     * a real phone hitting this (PBAP GET cancel) poisons the session
     * upstream too. Drain and assert it so the recovery check below runs
     * on a clean stream. */
    {
        cdroid::InputStream* rawIn = clientEnd->openInputStream();
        CHECK(rawIn->read() == ResponseCodes::OBEX_HTTP_INTERNAL_ERROR);
        CHECK(rawIn->read() == 0x00);
        CHECK(rawIn->read() == 0x03);
    }

    /* The buffered-but-unread chunk is unreachable: the closed parent
     * operation makes the next read throw instead of returning it. */
    bool threw = false;
    try {
        in->read(buf);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
    op->close();
    delete op;

    /* The session survives the aborted GET and the latch is free. */
    CHECK(clientPut(client, "after-abort-get.txt", "", VOfStr("payload"))
          == ResponseCodes::OBEX_HTTP_OK);
    CHECK(handler.putCalls() == 1);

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

static void testServerErrorMidGet() {
    std::pair<cdroid::PipeTransport*, cdroid::PipeTransport*> pair =
            cdroid::PipeTransport::createPair();
    cdroid::PipeTransport* const serverEnd = pair.first;
    cdroid::PipeTransport* const clientEnd = pair.second;

    PartialGetHandler handler;
    handler.mBody.resize(50000);
    for (size_t i = 0; i < handler.mBody.size(); i++) {
        handler.mBody[i] = (uint8_t)(i * 3 + 9);
    }
    cdroid::ServerSession server(*serverEnd, handler, nullptr);
    cdroid::ClientSession client(*clientEnd);

    HeaderSet connectResult = client.connect(nullptr);
    CHECK(connectResult.getResponseCode() == ResponseCodes::OBEX_HTTP_OK);

    /* The handler refuses the request after writing 10 KB: the partial
     * body arrives under the error reply (an End-of-Body chunk on the
     * 0xC3), the stream then ends, and the client surfaces the code. */
    HeaderSet headers;
    headers.setHeader(HeaderSet::NAME, std::string("partial.bin"));
    cdroid::Operation* op = client.get(&headers);
    cdroid::InputStream* in = op->openInputStream();

    std::vector<uint8_t> got;
    std::vector<uint8_t> buf(512);
    int n;
    while ((n = in->read(buf)) != -1) {
        if (n > 0) got.insert(got.end(), buf.begin(), buf.begin() + n);
    }
    CHECK(got == std::vector<uint8_t>(handler.mBody.begin(),
                                      handler.mBody.begin() + 10000));
    CHECK(op->getResponseCode() == ResponseCodes::OBEX_HTTP_FORBIDDEN);
    CHECK(handler.mGetCalls.load() == 1);
    op->close();
    delete op;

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

static void testDisconnectAndCloseUnderOpenOperation() {
    std::pair<cdroid::PipeTransport*, cdroid::PipeTransport*> pair =
            cdroid::PipeTransport::createPair();
    cdroid::PipeTransport* const serverEnd = pair.first;
    cdroid::PipeTransport* const clientEnd = pair.second;

    LoopbackHandler handler;
    cdroid::ServerSession server(*serverEnd, handler, nullptr);
    cdroid::ClientSession client(*clientEnd);

    HeaderSet connectResult = client.connect(nullptr);
    CHECK(connectResult.getResponseCode() == ResponseCodes::OBEX_HTTP_OK);

    /* DISCONNECT while an operation holds the one-request latch: refused
     * before any byte is sent; closing the operation frees the latch and
     * the DISCONNECT then completes. */
    HeaderSet headers;
    headers.setHeader(HeaderSet::NAME, std::string("pending.txt"));
    headers.setHeader(HeaderSet::LENGTH, (int64_t)100);
    cdroid::Operation* op = client.put(&headers);

    bool threw = false;
    try {
        client.disconnect(nullptr);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
    CHECK(!handler.disconnectCalled());

    op->close();
    delete op;

    HeaderSet disconnectResult = client.disconnect(nullptr);
    CHECK(handler.disconnectCalled());
    CHECK(disconnectResult.getResponseCode() == ResponseCodes::OBEX_HTTP_OK);

    /* Reconnect, then tear the transport down under an open operation:
     * the pending write fails with the session's "Connection closed"
     * (never UB), and the server unblocks at end of stream into
     * onClose(). */
    HeaderSet reconnect = client.connect(nullptr);
    CHECK(reconnect.getResponseCode() == ResponseCodes::OBEX_HTTP_OK);

    HeaderSet headers2;
    headers2.setHeader(HeaderSet::NAME, std::string("torn-down.txt"));
    headers2.setHeader(HeaderSet::LENGTH, (int64_t)100);
    cdroid::Operation* op2 = client.put(&headers2);
    cdroid::OutputStream* os = op2->openOutputStream();

    client.close();

    threw = false;
    std::string what;
    try {
        os->write(VOfStr("late"));
    } catch (const std::runtime_error& e) {
        threw = true;
        what = e.what();
    }
    CHECK(threw);
    CHECK(what.find("Connection closed") != std::string::npos);
    op2->close();
    delete op2;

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

static void testRawAbortBetweenOperations() {
    std::pair<cdroid::PipeTransport*, cdroid::PipeTransport*> pair =
            cdroid::PipeTransport::createPair();
    cdroid::PipeTransport* const serverEnd = pair.first;
    cdroid::PipeTransport* const clientEnd = pair.second;

    RawAbortHandler handler;
    cdroid::ServerSession server(*serverEnd, handler, nullptr);
    cdroid::ClientSession client(*clientEnd);

    HeaderSet connectResult = client.connect(nullptr);
    CHECK(connectResult.getResponseCode() == ResponseCodes::OBEX_HTTP_OK);

    /* An ABORT that arrives while the server is between operations is
     * taken by ServerSession::handleAbortRequest (a mid-operation ABORT
     * never reaches it — ServerOperation consumes it). The frames are
     * injected straight onto the client transport end because a
     * ClientSession only sends ABORT from inside a live operation. */
    cdroid::OutputStream* rawOut = clientEnd->openOutputStream();
    cdroid::InputStream* rawIn = clientEnd->openInputStream();

    /* a normal ABORT: onAbort's OBEX_HTTP_OK rides the 3-byte reply */
    rawOut->write(V({0xFF, 0x00, 0x03}));
    rawOut->flush();
    CHECK(rawIn->read() == 0xA0);
    CHECK(rawIn->read() == 0x00);
    CHECK(rawIn->read() == 0x03);
    CHECK(handler.mAborts.load() == 1);

    /* an invalid onAbort() reply is rewritten to INTERNAL_ERROR */
    handler.mAbortReply = 42;
    rawOut->write(V({0xFF, 0x00, 0x03}));
    rawOut->flush();
    CHECK(rawIn->read() == ResponseCodes::OBEX_HTTP_INTERNAL_ERROR);
    CHECK(rawIn->read() == 0x00);
    CHECK(rawIn->read() == 0x03);
    CHECK(handler.mAborts.load() == 2);

    /* a too-large ABORT packet is refused without consulting onAbort
     * (0xFFFF exceeds the 0xFFFE the loopback transport reports) */
    rawOut->write(V({0xFF, 0xFF, 0xFF}));
    rawOut->flush();
    CHECK(rawIn->read() == ResponseCodes::OBEX_HTTP_REQ_TOO_LARGE);
    CHECK(rawIn->read() == 0x00);
    CHECK(rawIn->read() == 0x03);
    CHECK(handler.mAborts.load() == 2);

    /* the session is still alive: a DISCONNECT completes normally */
    HeaderSet disconnectResult = client.disconnect(nullptr);
    CHECK(disconnectResult.getResponseCode() == ResponseCodes::OBEX_HTTP_OK);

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


/* ------------------------------------------------------------------ */
/* Malformed input / parser hardening                                  */
/* ------------------------------------------------------------------ */

/* Which exception family a throwing call landed in. The port maps Java's
 * exception taxonomy onto the std ones and the distinction is the
 * behavior under test: ArrayIndexOutOfBoundsException /
 * StringIndexOutOfBoundsException -> std::out_of_range,
 * IllegalArgumentException / NumberFormatException ->
 * std::invalid_argument (both logic_errors, so they escape a
 * catch(std::runtime_error) the way the unchecked originals escaped
 * Java's catch(IOException)), IOException -> std::runtime_error. */
struct Thrown {
    bool any = false;
    bool outOfRange = false;
    bool invalidArgument = false;
    bool runtime = false;
    std::string what;
};

template <typename Fn>
static Thrown captureThrow(Fn&& fn) {
    Thrown t;
    try {
        fn();
    } catch (const std::out_of_range& e) {
        t.any = true;
        t.outOfRange = true;
        t.what = e.what();
    } catch (const std::invalid_argument& e) {
        t.any = true;
        t.invalidArgument = true;
        t.what = e.what();
    } catch (const std::runtime_error& e) {
        t.any = true;
        t.runtime = true;
        t.what = e.what();
    } catch (...) {
        t.any = true;
        t.what = "unknown";
    }
    return t;
}

/* A byte-blob InputStream (the java.io ByteArrayInputStream shape) for
 * driving ObexPacket::read directly; the default bulk read in basestream.h
 * provides the rest of the contract. */
class VectorInputStream : public cdroid::InputStream {
public:
    explicit VectorInputStream(const std::vector<uint8_t>& data)
        : mData(data), mPos(0) {}
    int read() override {
        if (mPos >= mData.size()) {
            return -1;
        }
        return mData[mPos++];
    }
private:
    std::vector<uint8_t> mData;
    size_t mPos;
};

/* ObexHelper.updateHeaderSet over hand-built malformed header blocks: the
 * byte-exact error taxonomy of the header walk. */
static void testObexHelperMalformedHeaders() {
    /* Header length field 0: the length <= 3 guard logs and breaks the
     * switch (not the loop), so the three wire bytes are skipped silently
     * and nothing is set — AOSP ObexHelper.java:215, the known-cosmetic
     * check, kept verbatim. */
    {
        HeaderSet in;
        const Thrown t = captureThrow([&] {
            ObexHelper::updateHeaderSet(in, V({0x01, 0x00, 0x00}));
        });
        CHECK(!t.any);
        CHECK(in.getHeaderList().empty());
    }

    /* Header length exactly 3 (the wire form of the "empty NAME" header):
     * same cosmetic skip — NAME is NOT set and the parser resumes with the
     * following bytes as a fresh header. */
    {
        HeaderSet in;
        const Thrown t = captureThrow([&] {
            ObexHelper::updateHeaderSet(in, V({0x01, 0x00, 0x03,
                    0xC3, 0x12, 0x34, 0x56, 0x78}));
        });
        CHECK(!t.any);
        int64_t number = 0;
        CHECK(in.getHeader(HeaderSet::LENGTH, number) && number == 0x12345678);
        std::string str;
        CHECK(!in.getHeader(HeaderSet::NAME, str));
    }

    /* Header length larger than the block: the value copy runs off the
     * array. Java dies on a raw ArrayIndexOutOfBoundsException that
     * escapes updateHeaderSet (the outer catch only grabs IOException);
     * the port's std::out_of_range escapes raw the same way — NOT wrapped
     * into "Header was not formatted properly". */
    {
        HeaderSet in;
        const Thrown t = captureThrow([&] {
            ObexHelper::updateHeaderSet(in, V({0x01, 0x00, 0x20, 0x00, 0x41}));
        });
        CHECK(t.any && t.outOfRange);
    }
    /* Headers parsed before the malformed one stay set (partial update —
     * the HeaderSet is mutated in place as the walk proceeds). */
    {
        HeaderSet in;
        const Thrown t = captureThrow([&] {
            ObexHelper::updateHeaderSet(in, V({
                0x42, 0x00, 0x08, 'a', 'b', 'c', 'd', 0x00,
                0x01, 0x00, 0x20, 0x00, 0x41,
            }));
        });
        CHECK(t.any && t.outOfRange);
        std::string str;
        CHECK(in.getHeader(HeaderSet::TYPE, str) && str == "abcd");
    }

    /* Truncated length field itself. */
    {
        HeaderSet in;
        CHECK(captureThrow([&] { ObexHelper::updateHeaderSet(in, V({0x42})); })
              .outOfRange);
        CHECK(captureThrow([&] { ObexHelper::updateHeaderSet(in, V({0x42, 0x00})); })
              .outOfRange);
    }

    /* Unknown header id, unicode band (0x06): HeaderSet::setHeader rejects
     * it with the IllegalArgumentException text, which escapes raw. */
    {
        HeaderSet in;
        const Thrown t = captureThrow([&] {
            ObexHelper::updateHeaderSet(in, V({0x06, 0x00, 0x05, 0x00, 0x41}));
        });
        CHECK(t.any && t.invalidArgument);
        CHECK(t.what == "Invalid Header Identifier");
    }

    /* Unknown header id, byte sequence band (0x4B). */
    {
        HeaderSet in;
        const Thrown t = captureThrow([&] {
            ObexHelper::updateHeaderSet(in, V({0x4B, 0x00, 0x04, 0xAB}));
        });
        CHECK(t.any && t.invalidArgument);
    }

    /* Unknown header id, 1 byte band (0x80): the setHeader throw is caught
     * inside the case and the header ignored — no exception, a clean
     * 2-byte skip. The valid user defined 0xB0 right after it lands. */
    {
        HeaderSet in;
        const Thrown t = captureThrow([&] {
            ObexHelper::updateHeaderSet(in, V({0x80, 0x7F, 0xB0, 0x05}));
        });
        CHECK(!t.any);
        uint8_t byteHeader = 0;
        CHECK(in.getHeader(0xB0, byteHeader) && byteHeader == 0x05);
        CHECK(in.getHeaderList() == std::vector<int>({0xB0}));
    }

    /* Unknown header id, 4 byte band (0xC1): here the throw happens inside
     * the case's own guarded try and IS converted into the IOException
     * text (obexhelper.cc:490 -> 499 re-wraps it, same double wrap as
     * AOSP ObexHelper.java:341 -> 349). */
    {
        HeaderSet in;
        const Thrown t = captureThrow([&] {
            ObexHelper::updateHeaderSet(in, V({0xC1, 0x00, 0x00, 0x00, 0x01}));
        });
        CHECK(t.any && t.runtime);
        CHECK(t.what == "Header was not formatted properly");
    }

    /* BODY announcing more bytes than the block carries: raw out_of_range
     * (AOSP: raw ArrayIndexOutOfBoundsException out of the arraycopy). */
    {
        HeaderSet in;
        const Thrown t = captureThrow([&] {
            ObexHelper::updateHeaderSet(in, V({0x48, 0x00, 0x10, 0x01}));
        });
        CHECK(t.any && t.outOfRange);
    }

    /* Odd-length unicode value: convertToUnicode's
     * IllegalArgumentException escapes raw with its own text. */
    {
        HeaderSet in;
        const Thrown t = captureThrow([&] {
            ObexHelper::updateHeaderSet(in, V({0x01, 0x00, 0x06, 0x00, 0x68, 0x00}));
        });
        CHECK(t.any && t.invalidArgument);
        CHECK(t.what == "Byte array not of a valid form");
    }

    /* TIME ISO 8601, date too short for the fixed substring cuts: Java's
     * StringIndexOutOfBoundsException escaped raw. */
    {
        HeaderSet in;
        CHECK(captureThrow([&] {
            ObexHelper::updateHeaderSet(in, V({0x44, 0x00, 0x06, '2', '0', '2'}));
        }).outOfRange);
    }
    /* TIME ISO 8601, right length but non-digits: NumberFormatException
     * escaped raw. */
    {
        HeaderSet in;
        CHECK(captureThrow([&] {
            ObexHelper::updateHeaderSet(in, V({0x44, 0x00, 0x13,
                    'a', 'a', 'a', 'a', 'a', 'a', 'a', 'a',
                    'a', 'a', 'a', 'a', 'a', 'a', 'a', 'a'}));
        }).invalidArgument);
    }

    /* Truncated 4 byte header: the value copy happens BEFORE the case's
     * guarded try, so the out_of_range escapes raw. */
    {
        HeaderSet in;
        CHECK(captureThrow([&] {
            ObexHelper::updateHeaderSet(in, V({0xC3, 0x12, 0x34}));
        }).outOfRange);
    }
    /* Truncated 1 byte header: the bounds throw happens inside the
     * guarded setHeader call, is swallowed, and the walk ends cleanly. */
    {
        HeaderSet in;
        const Thrown t = captureThrow([&] {
            ObexHelper::updateHeaderSet(in, V({0xB0}));
        });
        CHECK(!t.any);
        CHECK(in.getHeaderList().empty());
    }

    /* TYPE trim behavior at the edges: a lone 0x00 value trims to a
     * present-but-empty string; a value with no trailing null is kept
     * verbatim (obexhelper.cc:381-393). */
    {
        HeaderSet in;
        CHECK(ObexHelper::updateHeaderSet(in, V({0x42, 0x00, 0x04, 0x00})).empty());
        std::string str;
        CHECK(in.getHeader(HeaderSet::TYPE, str) && str.empty());

        HeaderSet in2;
        ObexHelper::updateHeaderSet(in2, V({0x42, 0x00, 0x06, 'a', 'b', 'c'}));
        CHECK(in2.getHeader(HeaderSet::TYPE, str) && str == "abc");
    }

    /* The auth headers are captured raw into the public fields, never
     * through setHeader (they feed ObexSession::handleAuthChall/Resp). */
    {
        HeaderSet in;
        CHECK(ObexHelper::updateHeaderSet(in, V({
            0x4D, 0x00, 0x05, 0x01, 0x02,
            0x4E, 0x00, 0x05, 0x03, 0x04,
        })).empty());
        CHECK(in.mAuthChall == V({0x01, 0x02}));
        CHECK(in.mAuthResp == V({0x03, 0x04}));
        CHECK(in.getHeaderList().empty());
    }
}

/* ObexPacket::read over malformed / truncated wire framing. */
static void testObexPacketMalformed() {
    /* End of stream before anything: the -1s flow straight through the
     * 16-bit length arithmetic, exactly as in the Java original. */
    {
        VectorInputStream in(V({}));
        cdroid::ObexPacket p = cdroid::ObexPacket::read(in);
        CHECK(p.mHeaderId == -1);
        CHECK(p.mLength == -257);
        CHECK(p.mPayload.empty());
    }
    /* Announced length below the 3-byte prefix: no payload is read at all
     * (mPayload stays empty); the bogus length is kept verbatim, no
     * validation. */
    {
        VectorInputStream in(V({0x02, 0x00, 0x03}));
        cdroid::ObexPacket p = cdroid::ObexPacket::read(in);
        CHECK(p.mHeaderId == 0x02 && p.mLength == 3 && p.mPayload.empty());
    }
    {
        VectorInputStream in(V({0x02, 0x00, 0x01}));
        cdroid::ObexPacket p = cdroid::ObexPacket::read(in);
        CHECK(p.mHeaderId == 0x02 && p.mLength == 1 && p.mPayload.empty());
    }
    /* Exactly one payload byte. */
    {
        VectorInputStream in(V({0x83, 0x00, 0x04, 0xAA}));
        cdroid::ObexPacket p = cdroid::ObexPacket::read(in);
        CHECK(p.mHeaderId == 0x83 && p.mLength == 4 && p.mPayload == V({0xAA}));
    }
    /* End of stream inside the payload: the fill loop keeps re-reading,
     * the offset walks negative and the default bulk read rejects it with
     * std::out_of_range (Java: IndexOutOfBoundsException). The loop must
     * terminate instead of hanging. */
    {
        VectorInputStream in(V({0x83, 0x00, 0x06, 0x01, 0x02}));
        CHECK(captureThrow([&] { cdroid::ObexPacket::read(in); }).outOfRange);
    }
}

/* Minimal authenticator + session subclass so ObexSession's protected auth
 * plumbing (the "updateAuthResponses" seat) can be driven directly. */
class StaticAuthenticator : public cdroid::Authenticator {
public:
    cdroid::PasswordAuthentication* onAuthenticationChallenge(const std::string&,
            bool, bool) override {
        return new cdroid::PasswordAuthentication(nullptr, mPassword);
    }
    std::vector<uint8_t>* onAuthenticationResponse(
            const std::vector<uint8_t>* userName) override {
        (void)userName;
        return new std::vector<uint8_t>(mPassword);
    }
    void setPassword(const std::vector<uint8_t>& password) {
        mPassword = password;
    }
private:
    std::vector<uint8_t> mPassword;
};

class ProbeAuthSession : public cdroid::ObexSession {
public:
    void setAuthenticator(cdroid::Authenticator* auth) {
        mAuthenticator = auth;
    }
    void setChallengeDigest(const std::vector<uint8_t>& digest) {
        mChallengeDigest = digest;
    }
};

static void testObexSessionAuthHardening() {
    StaticAuthenticator auth;
    auth.setPassword(VOfStr("hunter2"));
    ProbeAuthSession session;

    /* No authenticator configured: every response is refused, nothing
     * throws. */
    CHECK(!session.handleAuthResp(V({0x00, 0x10,
            0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})));

    session.setAuthenticator(&auth);
    std::vector<uint8_t> nonce(16, 0x5A);
    session.setChallengeDigest(nonce);

    /* Response without the required 0x00 digest tag: Java indexes into a
     * null byte[] (NullPointerException); the port dies on .at() with
     * std::out_of_range escaping handleAuthResp raw. */
    CHECK(captureThrow([&] { session.handleAuthResp(V({0x01, 0x02, 'u', 's'})); })
          .outOfRange);
    /* Present-but-empty digest tag: same .at() death. */
    CHECK(captureThrow([&] { session.handleAuthResp(V({0x00, 0x00})); }).outOfRange);

    /* Well-formed but WRONG digest: a clean false, no throw. */
    {
        std::vector<uint8_t> wrong(V({0x00, 0x10}));
        wrong.resize(18, 0xEE);
        CHECK(!session.handleAuthResp(wrong));
    }

    /* Spec-correct digest MD5(nonce ':' password): true. This is the
     * deliberate divergence from frozen AOSP — ObexSession.java:207 there
     * omits the 0x3A separator its own handleAuthChall inserts, so the
     * stock tree would reject a correct response; the port hashes the
     * colon (obexsession.h banner, commit c24de0787). */
    {
        std::vector<uint8_t> digestInput = nonce;
        digestInput.push_back(0x3A);
        const std::string pw = "hunter2";
        digestInput.insert(digestInput.end(), pw.begin(), pw.end());
        std::vector<uint8_t> resp(V({0x00, 0x10}));
        const std::vector<uint8_t> md5 = ObexHelper::computeMd5Hash(digestInput);
        resp.insert(resp.end(), md5.begin(), md5.end());
        CHECK(session.handleAuthResp(resp));
    }
}

/* The server-side probe target for raw byte injection: records which
 * callbacks fired and with what, mirroring LoopbackHandler's mutex
 * discipline. */
class RawProbeHandler : public cdroid::ServerRequestHandler {
public:
    int onConnect(HeaderSet& request, HeaderSet& reply) override {
        (void)request;
        (void)reply;
        std::lock_guard<std::mutex> lock(mMu);
        mConnectCalls++;
        return ResponseCodes::OBEX_HTTP_OK;
    }
    int onSetPath(HeaderSet& request, HeaderSet& reply, bool backup,
            bool create) override {
        (void)reply;
        std::lock_guard<std::mutex> lock(mMu);
        mSetPathCalls++;
        mBackup = backup;
        mCreate = create;
        mSetPathHasName = request.getHeader(HeaderSet::NAME, mSetPathName);
        return ResponseCodes::OBEX_HTTP_OK;
    }
    int onPut(cdroid::Operation& operation) override {
        (void)operation;
        std::lock_guard<std::mutex> lock(mMu);
        mPutCalls++;
        return ResponseCodes::OBEX_HTTP_OK;
    }
    int onAbort(HeaderSet&, HeaderSet&) override {
        std::lock_guard<std::mutex> lock(mMu);
        mAbortCalls++;
        return ResponseCodes::OBEX_HTTP_OK;
    }
    void onClose() override {
        mClosedFlag.store(true);
    }

    int connectCalls() { std::lock_guard<std::mutex> lock(mMu); return mConnectCalls; }
    int setPathCalls() { std::lock_guard<std::mutex> lock(mMu); return mSetPathCalls; }
    bool backup() { std::lock_guard<std::mutex> lock(mMu); return mBackup; }
    bool create() { std::lock_guard<std::mutex> lock(mMu); return mCreate; }
    bool setPathHasName() { std::lock_guard<std::mutex> lock(mMu); return mSetPathHasName; }
    std::string setPathName() { std::lock_guard<std::mutex> lock(mMu); return mSetPathName; }
    int putCalls() { std::lock_guard<std::mutex> lock(mMu); return mPutCalls; }
    int abortCalls() { std::lock_guard<std::mutex> lock(mMu); return mAbortCalls; }

    std::atomic<bool> mClosedFlag{false};

private:
    std::mutex mMu;
    int mConnectCalls = 0;
    int mSetPathCalls = 0;
    bool mBackup = false;
    bool mCreate = false;
    bool mSetPathHasName = false;
    std::string mSetPathName;
    int mPutCalls = 0;
    int mAbortCalls = 0;
};

/* One framed OBEX reply read from the client end of the pipe. code == -1
 * means end of stream: the session died on the malformed request without
 * answering at all. */
struct RawReply {
    int code = -1;
    int announcedLength = -1;
    std::vector<uint8_t> payload;
};

/* The injection seam: a ServerSession bound to a fresh PipeTransport pair
 * (the same in-process loopback the session tests use), driven by raw
 * request bytes written from the client end instead of a ClientSession —
 * so hand-built malformed packets reach the server's parsers verbatim,
 * below any client-side construction rules. */
class RawServer {
public:
    RawServer(cdroid::ServerRequestHandler& handler, std::atomic<bool>& closedFlag)
            : mClosedFlag(closedFlag),
              mPair(cdroid::PipeTransport::createPair()),
              mServer(*mPair.first, handler, nullptr) {}
    ~RawServer() {
        /* the existing tests' teardown shape: let the server thread see
         * end of stream, wait for onClose(), give the tail of close()
         * (which still touches the transport after the flag) its grace
         * period, then free the transports */
        mPair.second->close();
        for (int i = 0; i < 1000 && !mClosedFlag.load(); i++) {
            usleep(10000);
        }
        usleep(100000);
        delete mPair.first;
        delete mPair.second;
    }
    void send(const std::vector<uint8_t>& bytes) {
        mPair.second->openOutputStream()->write(bytes);
    }
    RawReply readReply() {
        RawReply reply;
        cdroid::InputStream* in = mPair.second->openInputStream();
        reply.code = in->read();
        if (reply.code == -1) {
            return reply;   /* the session died: no reply was sent */
        }
        reply.announcedLength = (in->read() << 8) + in->read();
        const int payload = reply.announcedLength - 3;
        for (int i = 0; i < payload; i++) {
            reply.payload.push_back((uint8_t)in->read());
        }
        return reply;
    }
private:
    std::atomic<bool>& mClosedFlag;
    std::pair<cdroid::PipeTransport*, cdroid::PipeTransport*> mPair;
    cdroid::ServerSession mServer;
};

static void testMalformedConnectRequests() {
    /* Control: a well-formed raw CONNECT (MTU 0x0800). Byte-exact reply:
     * OK, version 0x10, flags 0, the negotiated MTU echoed, the server
     * assigned connection id 1 riding the 0xCB header. */
    {
        RawProbeHandler handler;
        RawServer raw(handler, handler.mClosedFlag);
        raw.send(V({0x80, 0x00, 0x07, 0x10, 0x00, 0x08, 0x00}));
        const RawReply reply = raw.readReply();
        CHECK(reply.code == ResponseCodes::OBEX_HTTP_OK);
        CHECK(reply.announcedLength == 12);
        CHECK(reply.payload == V({0x10, 0x00, 0x08, 0x00,
                0xCB, 0x00, 0x00, 0x00, 0x01}));
        CHECK(handler.connectCalls() == 1);
    }

    /* CONNECT with an absurd version (0xFF) and flags (0xEE): the server
     * reads both and ignores them ("should we check it?" —
     * ServerSession.java:551 / serversession.cc:486); the reply is
     * byte-identical to the control. */
    {
        RawProbeHandler handler;
        RawServer raw(handler, handler.mClosedFlag);
        raw.send(V({0x80, 0x00, 0x07, 0xFF, 0xEE, 0x08, 0x00}));
        const RawReply reply = raw.readReply();
        CHECK(reply.code == ResponseCodes::OBEX_HTTP_OK);
        CHECK(reply.payload == V({0x10, 0x00, 0x08, 0x00,
                0xCB, 0x00, 0x00, 0x00, 0x01}));
        CHECK(handler.connectCalls() == 1);
    }

    /* CONNECT with MTU 0: the negotiated length is 0, so the 12-byte OK
     * reply (7 + the 5-byte connection id header) cannot fit
     * (totalLength > mMaxPacketLength, serversession.cc:559) and the
     * server degrades to a bare 7-byte INTERNAL_ERROR with the headers
     * dropped. onConnect still ran. */
    {
        RawProbeHandler handler;
        RawServer raw(handler, handler.mClosedFlag);
        raw.send(V({0x80, 0x00, 0x07, 0x10, 0x00, 0x00, 0x00}));
        const RawReply reply = raw.readReply();
        CHECK(reply.code == ResponseCodes::OBEX_HTTP_INTERNAL_ERROR);
        CHECK(reply.announcedLength == 7);
        CHECK(reply.payload == V({0x10, 0x00, 0x00, 0x00}));
        CHECK(handler.connectCalls() == 1);
    }

    /* CONNECT with MTU 0xFFFF: clamped to MAX_PACKET_SIZE_INT (0xFFFE) and
     * echoed back (serversession.cc:487). */
    {
        RawProbeHandler handler;
        RawServer raw(handler, handler.mClosedFlag);
        raw.send(V({0x80, 0x00, 0x07, 0x10, 0x00, 0xFF, 0xFF}));
        const RawReply reply = raw.readReply();
        CHECK(reply.code == ResponseCodes::OBEX_HTTP_OK);
        CHECK(reply.payload == V({0x10, 0x00, 0xFF, 0xFE,
                0xCB, 0x00, 0x00, 0x00, 0x01}));
    }

    /* CONNECT announcing a 0xFFFF packet: above the 0xFFFE receive cap ->
     * REQ_TOO_LARGE, onConnect never fires, and the announced payload is
     * NOT consumed (the stream is desynced; the session is abandoned). */
    {
        RawProbeHandler handler;
        RawServer raw(handler, handler.mClosedFlag);
        raw.send(V({0x80, 0xFF, 0xFF, 0x10, 0x00, 0x08, 0x00}));
        const RawReply reply = raw.readReply();
        CHECK(reply.code == ResponseCodes::OBEX_HTTP_REQ_TOO_LARGE);
        CHECK(reply.announcedLength == 7);
        CHECK(handler.connectCalls() == 0);
    }

    /* CONNECT whose header block is malformed (unknown byte-sequence id
     * 0x4B -> raw std::invalid_argument out of updateHeaderSet): the parse
     * sits OUTSIDE every try in handleConnectRequest, the exception
     * reaches run()'s catch-all and the session closes without any reply —
     * the injector reads end of stream. Same call shape as AOSP
     * (ServerSession.java:566 is before the onConnect try). */
    {
        RawProbeHandler handler;
        RawServer raw(handler, handler.mClosedFlag);
        raw.send(V({0x80, 0x00, 0x0B, 0x10, 0x00, 0x08, 0x00,
                0x4B, 0x00, 0x04, 0xAB}));
        const RawReply reply = raw.readReply();
        CHECK(reply.code == -1);
        CHECK(handler.connectCalls() == 0);
        bool closed = false;
        for (int i = 0; i < 1000 && !closed; i++) {
            closed = handler.mClosedFlag.load();
            if (!closed) {
                usleep(10000);
            }
        }
        CHECK(closed);
    }
}

static void testMalformedSetPathRequests() {
    RawProbeHandler handler;
    RawServer raw(handler, handler.mClosedFlag);

    /* The SET_PATH flag/constant bytes: only bit 0 (backup) and bit 1 (no
     * create) of the flags byte are decoded; every other bit of both bytes
     * is ignored (serversession.cc:304-311 = ServerSession.java:377-383).
     * One session, a request per flag value. */
    const auto setPath = [&raw](uint8_t flags, uint8_t constants) {
        raw.send(V({0x85, 0x00, 0x05, flags, constants}));
        return raw.readReply();
    };

    RawReply reply = setPath(0x00, 0x00);
    CHECK(reply.code == ResponseCodes::OBEX_HTTP_OK);
    CHECK(reply.announcedLength == 3 && reply.payload.empty());
    CHECK(handler.setPathCalls() == 1 && !handler.backup() && handler.create());

    /* length == 5 (no header block): the connection-id assignment inside
     * the length > 5 branch never runs, so the reply carries no 0xCB. */
    reply = setPath(0x01, 0x00);
    CHECK(reply.code == ResponseCodes::OBEX_HTTP_OK && reply.announcedLength == 3);
    CHECK(handler.backup() && handler.create());

    reply = setPath(0x02, 0x00);
    CHECK(!handler.backup() && !handler.create());

    reply = setPath(0x03, 0x00);
    CHECK(handler.backup() && !handler.create());

    reply = setPath(0xFF, 0xC3);   /* high bits + the constants byte: ignored */
    CHECK(handler.backup() && !handler.create());
    CHECK(handler.setPathCalls() == 5);

    /* SET_PATH announcing fewer than 5 bytes (length 3): the server still
     * consumed flags + constants off the stream and answers normally — no
     * minimum-length validation anywhere. */
    raw.send(V({0x85, 0x00, 0x03, 0x01, 0x00}));
    reply = raw.readReply();
    CHECK(reply.code == ResponseCodes::OBEX_HTTP_OK && reply.announcedLength == 3);
    CHECK(handler.setPathCalls() == 6 && handler.backup() && handler.create());

    /* SET_PATH with a well-formed NAME header (length 12 > 5): this branch
     * assigns connection id 1 and it rides the reply. */
    raw.send(V({0x85, 0x00, 0x0C, 0x00, 0x00,
            0x01, 0x00, 0x07, 0x00, 'a', 0x00, 0x00}));
    reply = raw.readReply();
    CHECK(reply.code == ResponseCodes::OBEX_HTTP_OK);
    CHECK(reply.announcedLength == 8);
    CHECK(reply.payload == V({0xCB, 0x00, 0x00, 0x00, 0x01}));
    CHECK(handler.setPathCalls() == 7);
    CHECK(handler.setPathHasName() && handler.setPathName() == "a");

    /* SET_PATH whose header block is malformed: same silent session death
     * as CONNECT (the updateHeaderSet call at serversession.cc:275 sits in
     * no try). */
    {
        RawProbeHandler handler2;
        RawServer raw2(handler2, handler2.mClosedFlag);
        raw2.send(V({0x85, 0x00, 0x09, 0x00, 0x00,
                0x4B, 0x00, 0x04, 0xAB}));
        const RawReply r = raw2.readReply();
        CHECK(r.code == -1);
        CHECK(handler2.setPathCalls() == 0);
    }
}

static void testMalformedPutRequests() {
    /* Control: a raw PUT-final carrying a 3-byte end-of-body. onPut fires,
     * and the OK reply frames connection id 1 plus the empty 0x49
     * end-of-body sendReply() appends on its orginalBodyLength <= 0 arm
     * (serveroperation.cc:487-494). */
    {
        RawProbeHandler handler;
        RawServer raw(handler, handler.mClosedFlag);
        raw.send(V({0x82, 0x00, 0x09,
                0x49, 0x00, 0x06, 'h', 'i', '!'}));
        const RawReply reply = raw.readReply();
        CHECK(reply.code == ResponseCodes::OBEX_HTTP_OK);
        CHECK(reply.announcedLength == 11);
        CHECK(reply.payload == V({0xCB, 0x00, 0x00, 0x00, 0x01,
                0x49, 0x00, 0x03}));
        CHECK(handler.putCalls() == 1);
    }

    /* PUT-final whose BODY header announces 13 value bytes but carries
     * one: the ServerOperation CONSTRUCTOR's updateHeaderSet throws, and
     * the construction sits before handlePutRequest's try
     * (serversession.cc:173 / ServerSession.java:198), so the exception
     * lands in run()'s catch-all: no reply, no onPut, the session closes —
     * the injector reads end of stream. */
    {
        RawProbeHandler handler;
        RawServer raw(handler, handler.mClosedFlag);
        raw.send(V({0x82, 0x00, 0x07,
                0x48, 0x00, 0x10, 'x'}));
        const RawReply reply = raw.readReply();
        CHECK(reply.code == -1);
        CHECK(handler.putCalls() == 0);
    }
}

static void testMalformedOpcodeAndAbort() {
    /* An opcode the session does not know (0x05): the packet is drained by
     * its announced length and answered NOT_IMPLEMENTED; the session stays
     * alive (serversession.cc:126-139). */
    {
        RawProbeHandler handler;
        RawServer raw(handler, handler.mClosedFlag);
        raw.send(V({0x05, 0x00, 0x03}));
        const RawReply reply = raw.readReply();
        CHECK(reply.code == ResponseCodes::OBEX_HTTP_NOT_IMPLEMENTED);
        CHECK(reply.announcedLength == 3 && reply.payload.empty());

        /* the session survived: a follow-up request is still served */
        raw.send(V({0x85, 0x00, 0x05, 0x00, 0x00}));
        const RawReply second = raw.readReply();
        CHECK(second.code == ResponseCodes::OBEX_HTTP_OK);
        CHECK(handler.setPathCalls() == 1);
    }

    /* ABORT announcing 0xFFFF: above the receive cap -> REQ_TOO_LARGE,
     * onAbort never fires (serversession.cc:157-169). */
    {
        RawProbeHandler handler;
        RawServer raw(handler, handler.mClosedFlag);
        raw.send(V({0xFF, 0xFF, 0xFF}));
        const RawReply reply = raw.readReply();
        CHECK(reply.code == ResponseCodes::OBEX_HTTP_REQ_TOO_LARGE);
        CHECK(reply.announcedLength == 3 && reply.payload.empty());
        CHECK(handler.abortCalls() == 0);
    }
}


/* ------------------------------------------------------------------ */
/* OPP send path — pure logic (no adapter, no sockets, no daemon)      */
/* ------------------------------------------------------------------ */

/* BluetoothOppSendFileInfo::generateFileInfo() over real temp files: the
 * "file"-scheme branch of the original (fileName = last path segment,
 * length = File.length(), caller type verbatim), the extension guess that
 * stands in for the MimeTypeMap lookup, and the SEND_FILE_INFO_ERROR
 * shapes (unstat-able path, length 0), plus the 4 GB OBEX Length-header
 * limit the original throws IllegalArgumentException on. */
static void testOppSendFileInfo() {
    char path[128];
    snprintf(path, sizeof(path), "/tmp/obextests-opp-%d.txt", (int)getpid());
    const std::string content = "cdroid opp";   /* 10 bytes */
    FILE* f = fopen(path, "wb");
    CHECK(f != nullptr);
    if (f != nullptr) {
        fwrite(content.data(), 1, content.size(), f);
        fclose(f);
    }
    const std::string base =
            std::string(path).substr(std::string(path).find_last_of('/') + 1);

    /* caller-declared type wins verbatim (the intent type in the original) */
    cdroid::BluetoothOppSendFileInfo info =
            cdroid::BluetoothOppSendFileInfo::generateFileInfo(path,
                                                               "application/x-cdroid");
    CHECK(info.mFileName == base);
    CHECK(info.mLength == (int64_t)content.size());
    CHECK(info.mStatus == 0);   /* the original constructs success with 0 */
    CHECK(info.mMimetype == "application/x-cdroid");
    CHECK(info.mInputStream != nullptr && info.mInputStream->is_open());
    std::vector<char> back(16);
    info.mInputStream->read(back.data(), (std::streamsize)content.size());
    CHECK((size_t)info.mInputStream->gcount() == content.size());
    CHECK(std::string(back.data(), (size_t)info.mInputStream->gcount()) == content);

    /* empty declared type -> the extension lookup stands in */
    cdroid::BluetoothOppSendFileInfo guessed =
            cdroid::BluetoothOppSendFileInfo::generateFileInfo(path);
    CHECK(guessed.mMimetype == "text/plain");

    /* multi-dot name: the LAST extension decides ("....vcf" is a vCard) */
    char multi[128];
    snprintf(multi, sizeof(multi), "/tmp/obextests-opp-%d.contact.vcf", (int)getpid());
    f = fopen(multi, "wb");
    CHECK(f != nullptr);
    if (f != nullptr) {
        fwrite("BEGIN:VCARD", 1, 11, f);
        fclose(f);
    }
    cdroid::BluetoothOppSendFileInfo multiInfo =
            cdroid::BluetoothOppSendFileInfo::generateFileInfo(multi, "");
    CHECK(multiInfo.mFileName == std::string(multi).substr(
            std::string(multi).find_last_of('/') + 1));
    CHECK(multiInfo.mMimetype == "text/x-vcard");

    /* unstat-able path: the SEND_FILE_INFO_ERROR shape (Java null fileName
     * + STATUS_FILE_ERROR, no stream) */
    cdroid::BluetoothOppSendFileInfo missing =
            cdroid::BluetoothOppSendFileInfo::generateFileInfo(
                    "/tmp/obextests-opp-missing-" + std::to_string(getpid()));
    CHECK(missing.mFileName.empty() && missing.mMimetype.empty());
    CHECK(missing.mLength == 0);
    CHECK(missing.mStatus == cdroid::BluetoothOpp::STATUS_FILE_ERROR);
    CHECK(missing.mInputStream == nullptr);

    /* zero-length file: "Could not determine size of file" */
    char empty[128];
    snprintf(empty, sizeof(empty), "/tmp/obextests-opp-%d.empty", (int)getpid());
    f = fopen(empty, "wb");
    CHECK(f != nullptr);
    if (f != nullptr) {
        fclose(f);
    }
    cdroid::BluetoothOppSendFileInfo zero =
            cdroid::BluetoothOppSendFileInfo::generateFileInfo(empty);
    CHECK(zero.mStatus == cdroid::BluetoothOpp::STATUS_FILE_ERROR);
    CHECK(zero.mFileName.empty() && zero.mInputStream == nullptr);

    /* over the 0xffffffff limit: IllegalArgumentException in Java,
     * std::invalid_argument here. A sparse file carries the size without
     * the disk space; if the truncate fails the arm is skipped. */
    char huge[128];
    snprintf(huge, sizeof(huge), "/tmp/obextests-opp-%d.huge", (int)getpid());
    remove(huge);   /* no leftover from an earlier run */
    if (truncate(huge, 0x100000000LL) == 0) {
        bool threw = false;
        try {
            cdroid::BluetoothOppSendFileInfo::generateFileInfo(huge);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        CHECK(threw);
        remove(huge);
    }

    remove(path);
    remove(multi);
    remove(empty);
}

/* guessMimeType(): case-folded, last extension wins, unknown (or no / a
 * trailing dot) -> application/octet-stream. */
static void testOppGuessMimeType() {
    CHECK(cdroid::BluetoothOppSendFileInfo::guessMimeType("photo.JPG")
          == "image/jpeg");
    CHECK(cdroid::BluetoothOppSendFileInfo::guessMimeType("archive.tar.gz")
          == "application/gzip");
    CHECK(cdroid::BluetoothOppSendFileInfo::guessMimeType("contact.vcf")
          == "text/x-vcard");
    CHECK(cdroid::BluetoothOppSendFileInfo::guessMimeType("clip.3GP")
          == "video/3gpp");
    CHECK(cdroid::BluetoothOppSendFileInfo::guessMimeType("song.m4a")
          == "audio/mp4");
    CHECK(cdroid::BluetoothOppSendFileInfo::guessMimeType("doc.docx")
          == "application/vnd.openxmlformats-officedocument"
             ".wordprocessingml.document");
    CHECK(cdroid::BluetoothOppSendFileInfo::guessMimeType("noextension")
          == "application/octet-stream");
    CHECK(cdroid::BluetoothOppSendFileInfo::guessMimeType("trailing.")
          == "application/octet-stream");
}

/* BluetoothOpp::applyRemoteDeviceQuirks(): the Poloroid Pogo workaround —
 * addresses starting 00:04:48 get every '.' but the last renamed to '_',
 * the NAME header rewritten ONLY when a rename actually happened; other
 * remotes and a null address leave the request alone. */
static void testOppRemoteDeviceQuirks() {
    const std::string pogo = "00:04:48:8C:17:9A";
    const std::string other = "F8:8C:17:9A:00:04";
    const std::string exact = "00:04:48";   /* the prefix boundary itself */
    std::string name;

    HeaderSet request;
    request.setHeader(HeaderSet::NAME, std::string("a.b.jpg"));
    cdroid::BluetoothOpp::applyRemoteDeviceQuirks(request, &pogo, "a.b.jpg");
    CHECK(request.getHeader(HeaderSet::NAME, name) && name == "a_b.jpg");

    /* single dot: NOT CHANGED ('abc.jpg' -> 'abc.jpg') */
    HeaderSet single;
    single.setHeader(HeaderSet::NAME, std::string("abc.jpg"));
    cdroid::BluetoothOpp::applyRemoteDeviceQuirks(single, &pogo, "abc.jpg");
    CHECK(single.getHeader(HeaderSet::NAME, name) && name == "abc.jpg");

    /* many dots: all but the last go */
    HeaderSet many;
    many.setHeader(HeaderSet::NAME, std::string("x.y.z.txt"));
    cdroid::BluetoothOpp::applyRemoteDeviceQuirks(many, &pogo, "x.y.z.txt");
    CHECK(many.getHeader(HeaderSet::NAME, name) && name == "x_y_z.txt");

    /* non-Pogo remote and the null-address early return: untouched */
    HeaderSet elsewhere;
    elsewhere.setHeader(HeaderSet::NAME, std::string("a.b.jpg"));
    cdroid::BluetoothOpp::applyRemoteDeviceQuirks(elsewhere, &other, "a.b.jpg");
    CHECK(elsewhere.getHeader(HeaderSet::NAME, name) && name == "a.b.jpg");
    cdroid::BluetoothOpp::applyRemoteDeviceQuirks(elsewhere, nullptr, "a.b.jpg");
    CHECK(elsewhere.getHeader(HeaderSet::NAME, name) && name == "a.b.jpg");

    /* exactly the 8-char prefix still matches (startsWith semantics) */
    HeaderSet edge;
    edge.setHeader(HeaderSet::NAME, std::string("a.b.jpg"));
    cdroid::BluetoothOpp::applyRemoteDeviceQuirks(edge, &exact, "a.b.jpg");
    CHECK(edge.getHeader(HeaderSet::NAME, name) && name == "a_b.jpg");

    /* dot-less name stays put even on the Pogo */
    HeaderSet nodot;
    nodot.setHeader(HeaderSet::NAME, std::string("plainname"));
    cdroid::BluetoothOpp::applyRemoteDeviceQuirks(nodot, &pogo, "plainname");
    CHECK(nodot.getHeader(HeaderSet::NAME, name) && name == "plainname");
}

/* The OPP request wire shapes BluetoothOpp builds, pinned byte-exact:
 *  - sendFile()'s CONNECT: a single COUNT header (one share) — the 0xC0
 *    band, 4 raw big-endian bytes, no length prefix;
 *  - sendFileInfo()'s PUT: NAME (post Pogo rename) / TYPE / LENGTH in the
 *    exact order and wire forms the send path issues them; an empty
 *    mimetype issues setHeader(TYPE) (Java's setHeader(id, null)), so no
 *    TYPE byte survives. */
static void testOppPutHeaderWire() {
    /* CONNECT: COUNT = 1 share */
    HeaderSet connect;
    connect.setHeader(HeaderSet::COUNT, (int64_t)1);
    const std::vector<uint8_t> connectWire = ObexHelper::createHeader(connect, false);
    CHECK(connectWire == V({0xC0, 0x00, 0x00, 0x00, 0x01}));
    HeaderSet connectBack;
    CHECK(ObexHelper::updateHeaderSet(connectBack, connectWire).empty());
    int64_t count = -1;
    CHECK(connectBack.getHeader(HeaderSet::COUNT, count) && count == 1);

    /* PUT: the exact sequence sendFileInfo() issues, rename included */
    HeaderSet put;
    put.setHeader(HeaderSet::NAME, std::string("a.b.jpg"));
    put.setHeader(HeaderSet::TYPE, std::string("image/jpeg"));
    const std::string destination = "00:04:48:8C:17:9A";
    cdroid::BluetoothOpp::applyRemoteDeviceQuirks(put, &destination, "a.b.jpg");
    put.setHeader(HeaderSet::LENGTH, (int64_t)0x456);
    /* NAME "a_b.jpg" — the quirk keeps the LAST dot (rename changes every
     * '.' before it): UTF-16BE units + trailing null, 3+16 bytes = 0x0013 */
    CHECK(ObexHelper::createHeader(put, false) == V({
        0x01, 0x00, 0x13,
            0x00, 'a', 0x00, '_', 0x00, 'b', 0x00, '.', 0x00, 'j', 0x00, 'p',
            0x00, 'g', 0x00, 0x00,
        /* TYPE "image/jpeg": ISO-8859-1 bytes + one null, len 0x000E */
        0x42, 0x00, 0x0E,
            'i', 'm', 'a', 'g', 'e', '/', 'j', 'p', 'e', 'g', 0x00,
        /* LENGTH 0x00000456: 4 byte big endian */
        0xC3, 0x00, 0x00, 0x04, 0x56,
    }));

    /* type-less send: header removed -> never encoded, not even listed */
    HeaderSet typeless;
    typeless.setHeader(HeaderSet::NAME, std::string("note"));
    typeless.setHeader(HeaderSet::TYPE);   /* the null-value removal form */
    typeless.setHeader(HeaderSet::LENGTH, (int64_t)4);
    CHECK(typeless.getHeaderList()
          == std::vector<int>({HeaderSet::NAME, HeaderSet::LENGTH}));
    CHECK(ObexHelper::createHeader(typeless, false) == V({
        /* NAME "note": len 0x000D */
        0x01, 0x00, 0x0D,
            0x00, 'n', 0x00, 'o', 0x00, 't', 0x00, 'e', 0x00, 0x00,
        0xC3, 0x00, 0x00, 0x00, 0x04,
    }));
}

/* Paste into main() after testSessionAuthentication() and before alarm(0):

    fprintf(stderr, "== testOppSendFileInfo\n");
    testOppSendFileInfo();
    fprintf(stderr, "== testOppGuessMimeType\n");
    testOppGuessMimeType();
    fprintf(stderr, "== testOppRemoteDeviceQuirks\n");
    testOppRemoteDeviceQuirks();
    fprintf(stderr, "== testOppPutHeaderWire\n");
    testOppPutHeaderWire();
 */


/* A deadlock in the blocking session exchange would hang the suite; bail
 * out loudly instead of parking the test run. */
static void hangGuard(int) {
    fprintf(stderr, "obextests: timed out (session deadlock?)\n");
    _exit(42);
}

int main() {
    std::signal(SIGALRM, hangGuard);
    /* Java has no SIGPIPE: a stream write to a closed peer throws
     * IOException (EPIPE), it never kills the process. The port maps that
     * to a std::runtime_error from the transport adapter, so the suite must
     * not die at the default SIGPIPE disposition when a test tears the pipe
     * down while the server thread still has a reply in flight — ignore it
     * and let the write fail with an exception like the original. */
    std::signal(SIGPIPE, SIG_IGN);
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

    fprintf(stderr, "== testSrmHeaderCodec\n");
    testSrmHeaderCodec();
    fprintf(stderr, "== testObexHelperMalformedHeaders\n");
    testObexHelperMalformedHeaders();
    fprintf(stderr, "== testObexPacketMalformed\n");
    testObexPacketMalformed();
    fprintf(stderr, "== testObexSessionAuthHardening\n");
    testObexSessionAuthHardening();
    fprintf(stderr, "== testOppSendFileInfo\n");
    testOppSendFileInfo();
    fprintf(stderr, "== testOppGuessMimeType\n");
    testOppGuessMimeType();
    fprintf(stderr, "== testOppRemoteDeviceQuirks\n");
    testOppRemoteDeviceQuirks();
    fprintf(stderr, "== testOppPutHeaderWire\n");
    testOppPutHeaderWire();
    fprintf(stderr, "== testSessionSrmPut\n");
    testSessionSrmPut();
    fprintf(stderr, "== testSessionSrmGetFinalFirst\n");
    testSessionSrmGetFinalFirst();
    fprintf(stderr, "== testSessionSrmRequestedNotGranted\n");
    testSessionSrmRequestedNotGranted();
    fprintf(stderr, "== testAbortMidPut\n");
    testAbortMidPut();
    fprintf(stderr, "== testAbortMidGet\n");
    testAbortMidGet();
    fprintf(stderr, "== testServerErrorMidGet\n");
    testServerErrorMidGet();
    fprintf(stderr, "== testDisconnectAndCloseUnderOpenOperation\n");
    testDisconnectAndCloseUnderOpenOperation();
    fprintf(stderr, "== testRawAbortBetweenOperations\n");
    testRawAbortBetweenOperations();
    fprintf(stderr, "== testMalformedConnectRequests\n");
    testMalformedConnectRequests();
    fprintf(stderr, "== testMalformedSetPathRequests\n");
    testMalformedSetPathRequests();
    fprintf(stderr, "== testMalformedPutRequests\n");
    testMalformedPutRequests();
    fprintf(stderr, "== testMalformedOpcodeAndAbort\n");
    testMalformedOpcodeAndAbort();
    alarm(0);
    printf(gFailures == 0 ? "ALL PASS\n" : "%d FAILURES\n", gFailures);
    return gFailures == 0 ? 0 : 1;
}
