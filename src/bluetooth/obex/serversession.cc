/*********************************************************************************
 * Port of javax.obex.ServerSession (see serversession.h for the class
 * contract). The request loop of run(), every handle*Request() body —
 * packet-length validation against the transport, the connection-id
 * adoption, the authentication response/challenge handling, the reply
 * framing (SETPATH/DISCONNECT 3-byte, CONNECT 7-byte with the negotiated
 * max packet length) — and the PUT/GET dispatch through ServerOperation
 * are the original's logic, line for line.
 *********************************************************************************/

/* Module convention: fprintf-based logging (cdblue links no cdroid). */
#define LOGV(...) do { std::fprintf(stdout, "Obex ServerSession V: " __VA_ARGS__); \
        std::fprintf(stdout, "\n"); } while (0)
#define LOGD(...) do { std::fprintf(stdout, "Obex ServerSession D: " __VA_ARGS__); \
        std::fprintf(stdout, "\n"); } while (0)
#define LOGW(...) do { std::fprintf(stderr, "Obex ServerSession W: " __VA_ARGS__); \
        std::fprintf(stderr, "\n"); } while (0)

#include <algorithm>
#include <cstdio>
#include <stdexcept>

#include <obex/serversession.h>

#include <obex/obexhelper.h>
#include <obex/responsecodes.h>
#include <obex/serveroperation.h>
#include <obex/serverrequesthandler.h>

namespace cdroid {

namespace {

const bool V = ObexHelper::VDBG;

/* System.arraycopy equivalent, bounds-checked like the original (Java
 * ArrayIndexOutOfBoundsException -> std::out_of_range). */
void obexArraycopy(const std::vector<uint8_t>& src, int srcPos,
        std::vector<uint8_t>& dst, int dstPos, int length) {
    if (length < 0 || srcPos < 0 || dstPos < 0
            || (size_t)(srcPos + length) > src.size()
            || (size_t)(dstPos + length) > dst.size()) {
        throw std::out_of_range("index outof bound");
    }
    if (length > 0) {
        std::copy(src.begin() + srcPos, src.begin() + srcPos + length,
                dst.begin() + dstPos);
    }
}

/* Java delivered the user name tag of the authentication response to
 * onAuthenticationFailure() as a byte[] that is null when the tag was
 * absent; getTagValue() reports that absence as an empty vector, so the
 * empty result maps back to the null pointer here. */
void notifyAuthenticationFailure(ServerRequestHandler& listener,
        const std::vector<uint8_t>& authResp) {
    std::vector<uint8_t> userName = ObexHelper::getTagValue((uint8_t)0x01, authResp);
    listener.onAuthenticationFailure(userName.empty() ? nullptr : &userName);
}

} // namespace

ServerSession::ServerSession(ObexTransport& trans, ServerRequestHandler& handler,
        Authenticator* auth)
    : mTransport(&trans),
      mInput(nullptr),
      mOutput(nullptr),
      mListener(&handler),
      mMaxPacketLength(256),
      mClosed(false) {
    mAuthenticator = auth;
    mInput = mTransport->openInputStream();
    mOutput = mTransport->openOutputStream();

    /* Java: mProcessThread = new Thread(this); mProcessThread.start();
     * — the thread reference is kept but never joined there, hence the
     * detach here (see the header's lifetime note). */
    mProcessThread = std::thread(&ServerSession::run, this);
    mProcessThread.detach();
}

ServerSession::~ServerSession() {
    /* No explicit close in the Java original either; the processing
     * thread must already have left run() (it ends with close()) before
     * the session object is destroyed. */
}

void ServerSession::run() {
    try {

        bool done = false;
        while (!done && !mClosed) {
            if (V) LOGV("Waiting for incoming request...");
            int requestType = mInput->read();
            if (V) LOGV("Read request: %d", requestType);
            switch (requestType) {
                case ObexHelper::OBEX_OPCODE_CONNECT:
                    handleConnectRequest();
                    break;

                case ObexHelper::OBEX_OPCODE_DISCONNECT:
                    handleDisconnectRequest();
                    break;

                case ObexHelper::OBEX_OPCODE_GET:
                case ObexHelper::OBEX_OPCODE_GET_FINAL:
                    handleGetRequest(requestType);
                    break;

                case ObexHelper::OBEX_OPCODE_PUT:
                case ObexHelper::OBEX_OPCODE_PUT_FINAL:
                    handlePutRequest(requestType);
                    break;

                case ObexHelper::OBEX_OPCODE_SETPATH:
                    handleSetPathRequest();
                    break;
                case ObexHelper::OBEX_OPCODE_ABORT:
                    handleAbortRequest();
                    break;

                case -1:
                    done = true;
                    break;

                default: {
                    /*
                     * Received a request type that is not recognized so I am
                     * just going to read the packet and send a not implemented
                     * to the client
                     */
                    int length = mInput->read();
                    length = (length << 8) + mInput->read();
                    for (int i = 3; i < length; i++) {
                        mInput->read();
                    }
                    sendResponse(ResponseCodes::OBEX_HTTP_NOT_IMPLEMENTED, nullptr);
                    break;
                }
            }
        }

    } catch (const std::exception& e) {
        /* Java caught NullPointerException and Exception with the same
         * ignore-body; every exception the port raises derives from
         * std::exception. */
        LOGD("Exception occured - ignoring: %s", e.what());
    }
    close();
}

void ServerSession::handleAbortRequest() {
    int code = ResponseCodes::OBEX_HTTP_OK;
    HeaderSet request;
    HeaderSet reply;

    int length = mInput->read();
    length = (length << 8) + mInput->read();
    if (length > ObexHelper::getMaxRxPacketSize(*mTransport)) {
        code = ResponseCodes::OBEX_HTTP_REQ_TOO_LARGE;
    } else {
        for (int i = 3; i < length; i++) {
            mInput->read();
        }
        code = mListener->onAbort(request, reply);
        LOGV("onAbort request handler return value- %d", code);
        code = validateResponseCode(code);
    }
    sendResponse(code, nullptr);
}

void ServerSession::handlePutRequest(int type) {
    ServerOperation op(*this, *mInput, type, mMaxPacketLength, *mListener);
    try {
        int response = -1;

        if ((op.finalBitSet) && !op.isValidBody()) {
            response = validateResponseCode(
                    mListener->onDelete(op.requestHeader, op.replyHeader));
        } else {
            response = validateResponseCode(mListener->onPut(op));
        }
        if (response != ResponseCodes::OBEX_HTTP_OK && !op.isAborted) {
            op.sendReply(response);
        } else if (!op.isAborted) {
            // wait for the final bit
            while (!op.finalBitSet) {
                op.sendReply(ResponseCodes::OBEX_HTTP_CONTINUE);
            }
            op.sendReply(response);
        }
    } catch (const std::exception& e) {
        /*To fix bugs in aborted cases,
         *(client abort file transfer prior to the last packet which has the end of body header,
         *internal error should not be sent because server has already replied with
         *OK response in "sendReply")
         */
        if (V) LOGD("Exception occured - sending OBEX_HTTP_INTERNAL_ERROR reply");
        if (!op.isAborted) {
            sendResponse(ResponseCodes::OBEX_HTTP_INTERNAL_ERROR, nullptr);
        }
    }
}

void ServerSession::handleGetRequest(int type) {
    ServerOperation op(*this, *mInput, type, mMaxPacketLength, *mListener);
    try {
        int response = validateResponseCode(mListener->onGet(op));

        if (!op.isAborted) {
            op.sendReply(response);
        }
    } catch (const std::exception& e) {
        if (V) LOGD("Exception occured - sending OBEX_HTTP_INTERNAL_ERROR reply");
        sendResponse(ResponseCodes::OBEX_HTTP_INTERNAL_ERROR, nullptr);
    }
}

void ServerSession::sendResponse(int code, const std::vector<uint8_t>* header) {
    int totalLength = 3;
    std::vector<uint8_t> data;
    OutputStream* op = mOutput;
    if (op == nullptr) {
        return;
    }

    if (header != nullptr) {
        totalLength += (int)header->size();
        data.resize(totalLength);
        data[0] = (uint8_t)code;
        data[1] = (uint8_t)(totalLength >> 8);
        data[2] = (uint8_t)totalLength;
        obexArraycopy(*header, 0, data, 3, (int)header->size());
    } else {
        data.resize(totalLength);
        data[0] = (uint8_t)code;
        data[1] = (uint8_t)0x00;
        data[2] = (uint8_t)totalLength;
    }
    op->write(data);
    op->flush(); // TODO: Do we need to flush?
}

void ServerSession::handleSetPathRequest() {
    int length;
    int flags;
    int constants;   /* @SuppressWarnings("unused") in the original */
    int totalLength = 3;
    std::vector<uint8_t> head;   /* empty stands for the Java null — the
                                  * framed reply bytes are identical */
    int code = -1;
    int bytesReceived;
    HeaderSet request;
    HeaderSet reply;

    length = mInput->read();
    length = (length << 8) + mInput->read();
    flags = mInput->read();
    constants = mInput->read();
    (void)constants;   /* unused below, exactly as in the original */

    if (length > ObexHelper::getMaxRxPacketSize(*mTransport)) {
        code = ResponseCodes::OBEX_HTTP_REQ_TOO_LARGE;
        totalLength = 3;
    } else {
        if (length > 5) {
            std::vector<uint8_t> headers(length - 5, 0);
            bytesReceived = mInput->read(headers);

            while (bytesReceived != (int)headers.size()) {
                bytesReceived += mInput->read(headers, bytesReceived,
                        (int)headers.size() - bytesReceived);
            }

            ObexHelper::updateHeaderSet(request, headers);

            if (mListener->getConnectionId() != -1 && !request.mConnectionID.empty()) {
                mListener->setConnectionId(ObexHelper::convertToLong(request.mConnectionID));
            } else {
                mListener->setConnectionId(1);
            }
            // the Auth chan is initiated by the server, client sent back the authResp .
            if (!request.mAuthResp.empty()) {
                if (!handleAuthResp(request.mAuthResp)) {
                    code = ResponseCodes::OBEX_HTTP_UNAUTHORIZED;
                    notifyAuthenticationFailure(*mListener, request.mAuthResp);
                }
                request.mAuthResp.clear();
            }
        }

        if (code != ResponseCodes::OBEX_HTTP_UNAUTHORIZED) {
            // the Auth challenge is initiated by the client
            // the server will send back the authResp to the client
            if (!request.mAuthChall.empty()) {
                handleAuthChall(request);
                /* Java allocated reply.mAuthResp and arraycopy'd
                 * request.mAuthResp into it; a vector assignment copies the
                 * same bytes. */
                reply.mAuthResp = request.mAuthResp;
                request.mAuthChall.clear();
                request.mAuthResp.clear();
            }
            bool backup = false;
            bool create = true;
            if (!((flags & 1) == 0)) {
                backup = true;
            }
            if (!((flags & 2) == 0)) {
                create = false;
            }

            try {
                code = mListener->onSetPath(request, reply, backup, create);
            } catch (const std::exception& e) {
                if (V) LOGD("Exception occured - sending OBEX_HTTP_INTERNAL_ERROR reply");
                sendResponse(ResponseCodes::OBEX_HTTP_INTERNAL_ERROR, nullptr);
                return;
            }

            code = validateResponseCode(code);

            if (!reply.nonce.empty()) {
                mChallengeDigest.assign(16, 0);
                obexArraycopy(reply.nonce, 0, mChallengeDigest, 0, 16);
            } else {
                mChallengeDigest.clear();   /* Java null */
            }

            int64_t id = mListener->getConnectionId();
            if (id == -1) {
                reply.mConnectionID.clear();
            } else {
                reply.mConnectionID = ObexHelper::convertToByteArray(id);
            }

            head = ObexHelper::createHeader(reply, false);
            totalLength += (int)head.size();

            if (totalLength > mMaxPacketLength) {
                totalLength = 3;
                head.clear();   /* Java: head = null */
                code = ResponseCodes::OBEX_HTTP_INTERNAL_ERROR;
            }
        }
    }

    // Compute Length of OBEX SETPATH packet
    std::vector<uint8_t> replyData(totalLength, 0);
    replyData[0] = (uint8_t)code;
    replyData[1] = (uint8_t)(totalLength >> 8);
    replyData[2] = (uint8_t)totalLength;
    if (!head.empty()) {
        obexArraycopy(head, 0, replyData, 3, (int)head.size());
    }
    /*
     * Write the OBEX SETPATH packet to the server. Byte 0: response code
     * Byte 1&2: Connect Packet Length Byte 3 to n: headers
     */
    mOutput->write(replyData);
    mOutput->flush();
}

void ServerSession::handleDisconnectRequest() {
    int length;
    int code = ResponseCodes::OBEX_HTTP_OK;
    int totalLength = 3;
    std::vector<uint8_t> head;   /* empty = Java null (see sendResponse) */
    int bytesReceived;
    HeaderSet request;
    HeaderSet reply;

    length = mInput->read();
    length = (length << 8) + mInput->read();

    if (length > ObexHelper::getMaxRxPacketSize(*mTransport)) {
        code = ResponseCodes::OBEX_HTTP_REQ_TOO_LARGE;
        totalLength = 3;
    } else {
        if (length > 3) {
            std::vector<uint8_t> headers(length - 3, 0);
            bytesReceived = mInput->read(headers);

            while (bytesReceived != (int)headers.size()) {
                bytesReceived += mInput->read(headers, bytesReceived,
                        (int)headers.size() - bytesReceived);
            }

            ObexHelper::updateHeaderSet(request, headers);
        }

        if (mListener->getConnectionId() != -1 && !request.mConnectionID.empty()) {
            mListener->setConnectionId(ObexHelper::convertToLong(request.mConnectionID));
        } else {
            mListener->setConnectionId(1);
        }

        if (!request.mAuthResp.empty()) {
            if (!handleAuthResp(request.mAuthResp)) {
                code = ResponseCodes::OBEX_HTTP_UNAUTHORIZED;
                notifyAuthenticationFailure(*mListener, request.mAuthResp);
            }
            request.mAuthResp.clear();
        }

        if (code != ResponseCodes::OBEX_HTTP_UNAUTHORIZED) {

            if (!request.mAuthChall.empty()) {
                handleAuthChall(request);
                request.mAuthChall.clear();
            }

            try {
                mListener->onDisconnect(request, reply);
            } catch (const std::exception& e) {
                if (V) LOGD("Exception occured - sending OBEX_HTTP_INTERNAL_ERROR reply");
                sendResponse(ResponseCodes::OBEX_HTTP_INTERNAL_ERROR, nullptr);
                return;
            }

            int64_t id = mListener->getConnectionId();
            if (id == -1) {
                reply.mConnectionID.clear();
            } else {
                reply.mConnectionID = ObexHelper::convertToByteArray(id);
            }

            head = ObexHelper::createHeader(reply, false);
            totalLength += (int)head.size();

            if (totalLength > mMaxPacketLength) {
                totalLength = 3;
                head.clear();   /* Java: head = null */
                code = ResponseCodes::OBEX_HTTP_INTERNAL_ERROR;
            }
        }
    }

    // Compute Length of OBEX CONNECT packet
    std::vector<uint8_t> replyData(3 + head.size(), 0);
    replyData[0] = (uint8_t)code;
    replyData[1] = (uint8_t)(totalLength >> 8);
    replyData[2] = (uint8_t)totalLength;
    if (!head.empty()) {
        obexArraycopy(head, 0, replyData, 3, (int)head.size());
    }
    /*
     * Write the OBEX DISCONNECT packet to the server. Byte 0: response code
     * Byte 1&2: Connect Packet Length Byte 3 to n: headers
     */
    mOutput->write(replyData);
    mOutput->flush();
}

void ServerSession::handleConnectRequest() {
    int packetLength;
    int version;    /* read but unused, as in the original */
    int flags;      /* read but unused, as in the original */
    int totalLength = 7;
    std::vector<uint8_t> head;   /* empty = Java null (see sendResponse) */
    int code = -1;
    HeaderSet request;
    HeaderSet reply;
    int bytesReceived;

    if (V) LOGV("handleConnectRequest()");

    /*
     * Read in the length of the OBEX packet, OBEX version, flags, and max
     * packet length
     */
    packetLength = mInput->read();
    packetLength = (packetLength << 8) + mInput->read();
    if (V) LOGV("handleConnectRequest() - packetLength: %d", packetLength);

    version = mInput->read();
    flags = mInput->read();
    mMaxPacketLength = mInput->read();
    mMaxPacketLength = (mMaxPacketLength << 8) + mInput->read();

    if (V) {
        LOGV("handleConnectRequest() - version: %d MaxLength: %d flags: %d",
                version, mMaxPacketLength, flags);
    }

    // should we check it?
    if (mMaxPacketLength > ObexHelper::MAX_PACKET_SIZE_INT) {
        mMaxPacketLength = ObexHelper::MAX_PACKET_SIZE_INT;
    }

    if (mMaxPacketLength > ObexHelper::getMaxTxPacketSize(*mTransport)) {
        LOGW("Requested MaxObexPacketSize %d is larger than the max size supported"
                " by the transport: %d Reducing to this size.", mMaxPacketLength,
                ObexHelper::getMaxTxPacketSize(*mTransport));
        mMaxPacketLength = ObexHelper::getMaxTxPacketSize(*mTransport);
    }

    if (packetLength > ObexHelper::getMaxRxPacketSize(*mTransport)) {
        code = ResponseCodes::OBEX_HTTP_REQ_TOO_LARGE;
        totalLength = 7;
    } else {
        if (packetLength > 7) {
            std::vector<uint8_t> headers(packetLength - 7, 0);
            bytesReceived = mInput->read(headers);

            while (bytesReceived != (int)headers.size()) {
                bytesReceived += mInput->read(headers, bytesReceived,
                        (int)headers.size() - bytesReceived);
            }

            ObexHelper::updateHeaderSet(request, headers);
        }

        if (mListener->getConnectionId() != -1 && !request.mConnectionID.empty()) {
            mListener->setConnectionId(ObexHelper::convertToLong(request.mConnectionID));
        } else {
            mListener->setConnectionId(1);
        }

        if (!request.mAuthResp.empty()) {
            if (!handleAuthResp(request.mAuthResp)) {
                code = ResponseCodes::OBEX_HTTP_UNAUTHORIZED;
                notifyAuthenticationFailure(*mListener, request.mAuthResp);
            }
            request.mAuthResp.clear();
        }

        if (code != ResponseCodes::OBEX_HTTP_UNAUTHORIZED) {
            if (!request.mAuthChall.empty()) {
                handleAuthChall(request);
                /* Java allocated reply.mAuthResp and arraycopy'd
                 * request.mAuthResp into it; a vector assignment copies the
                 * same bytes. */
                reply.mAuthResp = request.mAuthResp;
                request.mAuthChall.clear();
                request.mAuthResp.clear();
            }

            try {
                code = mListener->onConnect(request, reply);
                code = validateResponseCode(code);

                if (!reply.nonce.empty()) {
                    mChallengeDigest.assign(16, 0);
                    obexArraycopy(reply.nonce, 0, mChallengeDigest, 0, 16);
                } else {
                    mChallengeDigest.clear();   /* Java null */
                }
                int64_t id = mListener->getConnectionId();
                if (id == -1) {
                    reply.mConnectionID.clear();
                } else {
                    reply.mConnectionID = ObexHelper::convertToByteArray(id);
                }

                head = ObexHelper::createHeader(reply, false);
                totalLength += (int)head.size();

                if (totalLength > mMaxPacketLength) {
                    totalLength = 7;
                    head.clear();   /* Java: head = null */
                    code = ResponseCodes::OBEX_HTTP_INTERNAL_ERROR;
                }
            } catch (const std::exception& e) {
                if (V) LOGD("Exception occured - sending OBEX_HTTP_INTERNAL_ERROR reply");
                totalLength = 7;
                head.clear();   /* Java: head = null */
                code = ResponseCodes::OBEX_HTTP_INTERNAL_ERROR;
            }

        }
    }

    // Compute Length of OBEX CONNECT packet
    std::vector<uint8_t> length = ObexHelper::convertToByteArray(totalLength);

    /*
     * Write the OBEX CONNECT packet to the server. Byte 0: response code
     * Byte 1&2: Connect Packet Length Byte 3: OBEX Version Number
     * (Presently, 0x10) Byte 4: Flags (For TCP 0x00) Byte 5&6: Max OBEX
     * Packet Length (Defined in MAX_PACKET_SIZE) Byte 7 to n: headers
     */
    std::vector<uint8_t> sendData(totalLength, 0);
    int maxRxLength = ObexHelper::getMaxRxPacketSize(*mTransport);
    if (maxRxLength > mMaxPacketLength) {
        if (V) {
            LOGV("Set maxRxLength to min of maxRxServrLen: %d and MaxNegotiated"
                    " from Client: %d", maxRxLength, mMaxPacketLength);
        }
        maxRxLength = mMaxPacketLength;
    }
    sendData[0] = (uint8_t)code;
    sendData[1] = length[2];
    sendData[2] = length[3];
    sendData[3] = (uint8_t)0x10;
    sendData[4] = (uint8_t)0x00;
    sendData[5] = (uint8_t)(maxRxLength >> 8);
    sendData[6] = (uint8_t)(maxRxLength & 0xFF);

    if (!head.empty()) {
        obexArraycopy(head, 0, sendData, 7, (int)head.size());
    }

    mOutput->write(sendData);
    mOutput->flush();
}

void ServerSession::close() {
    std::lock_guard<std::mutex> lock(mLock);
    if (mListener != nullptr) {
        mListener->onClose();
    }
    try {
        /* Set state to closed before interrupting the thread by closing the streams */
        mClosed = true;
        if (mInput != nullptr)
            mInput->close();
        if (mOutput != nullptr)
            mOutput->close();
        if (mTransport != nullptr)
            mTransport->close();
    } catch (const std::exception& e) {
        if (V) LOGD("Exception occured during close() - ignore");
    }
    mTransport = nullptr;
    mInput = nullptr;
    mOutput = nullptr;
    mListener = nullptr;
}

int ServerSession::validateResponseCode(int code) const {
    if ((code >= ResponseCodes::OBEX_HTTP_OK) && (code <= ResponseCodes::OBEX_HTTP_PARTIAL)) {
        return code;
    }
    if ((code >= ResponseCodes::OBEX_HTTP_MULT_CHOICE)
            && (code <= ResponseCodes::OBEX_HTTP_USE_PROXY)) {
        return code;
    }
    if ((code >= ResponseCodes::OBEX_HTTP_BAD_REQUEST)
            && (code <= ResponseCodes::OBEX_HTTP_UNSUPPORTED_TYPE)) {
        return code;
    }
    if ((code >= ResponseCodes::OBEX_HTTP_INTERNAL_ERROR)
            && (code <= ResponseCodes::OBEX_HTTP_VERSION)) {
        return code;
    }
    if ((code >= ResponseCodes::OBEX_DATABASE_FULL)
            && (code <= ResponseCodes::OBEX_DATABASE_LOCKED)) {
        return code;
    }
    return ResponseCodes::OBEX_HTTP_INTERNAL_ERROR;
}

ObexTransport* ServerSession::getTransport() const {
    return mTransport;
}

} // namespace cdroid
