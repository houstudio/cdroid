/*********************************************************************************
 * Port of javax.obex.ClientSession (see clientsession.h for the contract).
 *********************************************************************************/

/* Module convention: fprintf-based logging (cdblue links no cdroid). */
#define LOGW(...) do { std::fprintf(stderr, "ClientSession W: " __VA_ARGS__); \
        std::fprintf(stderr, "\n"); } while (0)

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <vector>

#include <obex/clientsession.h>
#include <obex/clientoperation.h>
#include <obex/headerset.h>
#include <obex/operation.h>
#include <obex/privateinputstream.h>
#include <obex/responsecodes.h>

namespace cdroid {

namespace {

/* System.arraycopy equivalent, bounds-checked like the original (a Java
 * ArrayIndexOutOfBoundsException -> std::out_of_range). Named
 * systemArraycopy because the inherited private ObexSession::arraycopy
 * would hide a plain arraycopy inside ClientSession's member functions. */
void systemArraycopy(const std::vector<uint8_t>& src, int srcPos,
        std::vector<uint8_t>& dst, int dstPos, int length) {
    if (length < 0 || srcPos < 0 || dstPos < 0
            || (size_t)(srcPos + length) > src.size()
            || (size_t)(dstPos + length) > dst.size()) {
        throw std::out_of_range("index out of bound");
    }
    if (length > 0) {
        std::copy(src.begin() + srcPos, src.begin() + srcPos + length,
                dst.begin() + dstPos);
    }
}

} // namespace

ClientSession::ClientSession(ObexTransport& trans)
    : ClientSession(trans, trans.isSrmSupported()) {
    /* The Java one-argument constructor repeated the body of the two-
     * argument one with mLocalSrmSupported = trans.isSrmSupported(). */
}

ClientSession::ClientSession(ObexTransport& trans, bool supportsSrm)
    : mInput(trans.openInputStream()),
      mOutput(trans.openOutputStream()),
      mLocalSrmSupported(supportsSrm),
      mTransport(trans) {
    mOpen = true;
    mRequestActive = false;
}

HeaderSet ClientSession::connect(HeaderSet* header) {
    ensureOpen();
    if (mObexConnected) {
        throw std::runtime_error("Already connected to server");
    }
    setRequestActive();

    int totalLength = 4;
    std::vector<uint8_t> headBuffer;   /* Java kept null until set */
    const std::vector<uint8_t>* head = nullptr;

    // Determine the header byte array
    if (header != nullptr) {
        if (!header->nonce.empty()) {
            mChallengeDigest.assign(16, 0);
            systemArraycopy(header->nonce, 0, mChallengeDigest, 0, 16);
        }
        headBuffer = ObexHelper::createHeader(*header, false);
        head = &headBuffer;
        totalLength += (int)headBuffer.size();
    }
    /*
     * Write the OBEX CONNECT packet to the server.
     * Byte 0: 0x80
     * Byte 1&2: Connect Packet Length
     * Byte 3: OBEX Version Number (Presently, 0x10)
     * Byte 4: Flags (For TCP 0x00)
     * Byte 5&6: Max OBEX Packet Length (Defined in MAX_PACKET_SIZE)
     * Byte 7 to n: headers
     */
    std::vector<uint8_t> requestPacket((size_t)totalLength, 0);
    int maxRxPacketSize = ObexHelper::getMaxRxPacketSize(mTransport);
    // We just need to start at byte 3 since the sendRequest() method will
    // handle the length and 0x80.
    requestPacket[0] = (uint8_t)0x10;
    requestPacket[1] = (uint8_t)0x00;
    requestPacket[2] = (uint8_t)(maxRxPacketSize >> 8);
    requestPacket[3] = (uint8_t)(maxRxPacketSize & 0xFF);
    if (head != nullptr) {
        systemArraycopy(*head, 0, requestPacket, 4, (int)head->size());
    }

    // Since we are not yet connected, the peer max packet size is unknown,
    // hence we are only guaranteed the server will use the first 7 bytes.
    if (((int)requestPacket.size() + 3) > ObexHelper::MAX_PACKET_SIZE_INT) {
        throw std::runtime_error("Packet size exceeds max packet size for connect");
    }

    HeaderSet returnHeaderSet;
    sendRequest(ObexHelper::OBEX_OPCODE_CONNECT, &requestPacket, returnHeaderSet,
            nullptr, false);

    /*
     * Read the response from the OBEX server.
     * Byte 0: Response Code (If successful then OBEX_HTTP_OK)
     * Byte 1&2: Packet Length
     * Byte 3: OBEX Version Number
     * Byte 4: Flags3
     * Byte 5&6: Max OBEX packet Length
     * Byte 7 to n: Optional HeaderSet
     */
    if (returnHeaderSet.responseCode == ResponseCodes::OBEX_HTTP_OK) {
        mObexConnected = true;
    }
    setRequestInactive();

    return returnHeaderSet;
}

Operation* ClientSession::get(HeaderSet* header) {
    if (!mObexConnected) {
        throw std::runtime_error("Not connected to the server");
    }
    setRequestActive();

    ensureOpen();

    /* Java bound head either to the caller's HeaderSet or to a fresh one;
     * a fresh HeaderSet carries no nonce, so the single check below covers
     * both branches. */
    HeaderSet emptyHeaderSet;
    HeaderSet& head = (header != nullptr) ? *header : emptyHeaderSet;
    if (!head.nonce.empty()) {
        mChallengeDigest.assign(16, 0);
        systemArraycopy(head.nonce, 0, mChallengeDigest, 0, 16);
    }

    // Add the connection ID if one exists
    if (!mConnectionId.empty()) {
        head.mConnectionID.assign(4, 0);
        systemArraycopy(mConnectionId, 0, head.mConnectionID, 0, 4);
    }

    if (mLocalSrmSupported) {
        head.setHeader(HeaderSet::SINGLE_RESPONSE_MODE, ObexHelper::OBEX_SRM_ENABLE);
        /* TODO: Consider creating an interface to get the wait state.
         * On an android system, I cannot see when this is to be used.
         * except perhaps if we are to wait for user accept on a push message.
        if(getLocalWaitState()) {
            head.setHeader(HeaderSet.SINGLE_RESPONSE_MODE_PARAMETER,
                    ObexHelper.OBEX_SRMP_WAIT);
        }
        */
    }

    return new ClientOperation(mMaxTxPacketSize, *this, head, true);
}

void ClientSession::setConnectionID(int64_t id) {
    if ((id < 0) || (id > 0xFFFFFFFFLL)) {
        throw std::invalid_argument("Connection ID is not in a valid range");
    }
    mConnectionId = ObexHelper::convertToByteArray(id);
}

HeaderSet ClientSession::delete_(HeaderSet* header) {
    /* Java relied on GC for the operation; the port owns it for the scope
     * of the request. */
    std::unique_ptr<Operation> op(put(header));
    op->getResponseCode();
    HeaderSet returnValue = op->getReceivedHeader();
    op->close();

    return returnValue;
}

HeaderSet ClientSession::disconnect(HeaderSet* header) {
    if (!mObexConnected) {
        throw std::runtime_error("Not connected to the server");
    }
    setRequestActive();

    ensureOpen();
    // Determine the header byte array
    std::vector<uint8_t> headBuffer;   /* Java kept null until set */
    const std::vector<uint8_t>* head = nullptr;
    if (header != nullptr) {
        if (!header->nonce.empty()) {
            mChallengeDigest.assign(16, 0);
            systemArraycopy(header->nonce, 0, mChallengeDigest, 0, 16);
        }
        // Add the connection ID if one exists
        if (!mConnectionId.empty()) {
            header->mConnectionID.assign(4, 0);
            systemArraycopy(mConnectionId, 0, header->mConnectionID, 0, 4);
        }
        headBuffer = ObexHelper::createHeader(*header, false);
        head = &headBuffer;

        if (((int)headBuffer.size() + 3) > mMaxTxPacketSize) {
            throw std::runtime_error("Packet size exceeds max packet size");
        }
    } else {
        // Add the connection ID if one exists
        if (!mConnectionId.empty()) {
            headBuffer.assign(5, 0);
            headBuffer[0] = (uint8_t)HeaderSet::CONNECTION_ID;
            systemArraycopy(mConnectionId, 0, headBuffer, 1, 4);
            head = &headBuffer;
        }
    }

    HeaderSet returnHeaderSet;
    sendRequest(ObexHelper::OBEX_OPCODE_DISCONNECT, head, returnHeaderSet, nullptr,
            false);

    /*
     * An OBEX DISCONNECT reply from the server:
     * Byte 1: Response code
     * Bytes 2 & 3: packet size
     * Bytes 4 & up: headers
     */

    /* response code, and header are ignored */

    {
        std::lock_guard<std::recursive_mutex> lock(mLock);
        mObexConnected = false;
        setRequestInactive();
    }

    return returnHeaderSet;
}

int64_t ClientSession::getConnectionID() const {
    if (mConnectionId.empty()) {
        return -1;
    }
    return ObexHelper::convertToLong(mConnectionId);
}

Operation* ClientSession::put(HeaderSet* header) {
    if (!mObexConnected) {
        throw std::runtime_error("Not connected to the server");
    }
    setRequestActive();

    ensureOpen();
    /* Java bound head either to the caller's HeaderSet or to a fresh one;
     * a fresh HeaderSet carries no nonce, so the single check below covers
     * both branches. */
    HeaderSet emptyHeaderSet;
    HeaderSet& head = (header != nullptr) ? *header : emptyHeaderSet;
    // when auth is initiated by client, save the digest
    if (!head.nonce.empty()) {
        mChallengeDigest.assign(16, 0);
        systemArraycopy(head.nonce, 0, mChallengeDigest, 0, 16);
    }

    // Add the connection ID if one exists
    if (!mConnectionId.empty()) {
        head.mConnectionID.assign(4, 0);
        systemArraycopy(mConnectionId, 0, head.mConnectionID, 0, 4);
    }

    if (mLocalSrmSupported) {
        head.setHeader(HeaderSet::SINGLE_RESPONSE_MODE, ObexHelper::OBEX_SRM_ENABLE);
        /* TODO: Consider creating an interface to get the wait state.
         * On an android system, I cannot see when this is to be used.
        if(getLocalWaitState()) {
            head.setHeader(HeaderSet.SINGLE_RESPONSE_MODE_PARAMETER,
                    ObexHelper.OBEX_SRMP_WAIT);
        }
         */
    }
    return new ClientOperation(mMaxTxPacketSize, *this, head, false);
}

void ClientSession::setAuthenticator(Authenticator* auth) {
    if (auth == nullptr) {
        throw std::runtime_error("Authenticator may not be null");
    }
    mAuthenticator = auth;
}

HeaderSet ClientSession::setPath(HeaderSet* header, bool backup, bool create) {
    if (!mObexConnected) {
        throw std::runtime_error("Not connected to the server");
    }
    setRequestActive();
    ensureOpen();

    int totalLength = 2;
    /* Java bound headset either to the caller's HeaderSet or to a fresh
     * one; a fresh HeaderSet carries no nonce, so the checks below cover
     * both branches (the original tests the nonce twice — kept). */
    HeaderSet emptyHeaderSet;
    HeaderSet& headset = (header != nullptr) ? *header : emptyHeaderSet;
    if (!headset.nonce.empty()) {
        mChallengeDigest.assign(16, 0);
        systemArraycopy(headset.nonce, 0, mChallengeDigest, 0, 16);
    }

    // when auth is initiated by client, save the digest
    if (!headset.nonce.empty()) {
        mChallengeDigest.assign(16, 0);
        systemArraycopy(headset.nonce, 0, mChallengeDigest, 0, 16);
    }

    // Add the connection ID if one exists
    if (!mConnectionId.empty()) {
        headset.mConnectionID.assign(4, 0);
        systemArraycopy(mConnectionId, 0, headset.mConnectionID, 0, 4);
    }

    std::vector<uint8_t> head = ObexHelper::createHeader(headset, false);
    totalLength += (int)head.size();

    if (totalLength > mMaxTxPacketSize) {
        throw std::runtime_error("Packet size exceeds max packet size");
    }

    int flags = 0;
    /*
     * The backup flag bit is bit 0 so if we add 1, this will set that bit
     */
    if (backup) {
        flags++;
    }
    /*
     * The create bit is bit 1 so if we or with 2 the bit will be set.
     */
    if (!create) {
        flags |= 2;
    }

    /*
     * An OBEX SETPATH packet to the server:
     * Byte 1: 0x85
     * Byte 2 & 3: packet size
     * Byte 4: flags
     * Byte 5: constants
     * Byte 6 & up: headers
     */
    std::vector<uint8_t> packet((size_t)totalLength, 0);
    packet[0] = (uint8_t)flags;
    packet[1] = (uint8_t)0x00;
    /* Java re-tested `headset != null` here; the local is never null after
     * the normalization above (a reference cannot be null). */
    systemArraycopy(head, 0, packet, 2, (int)head.size());

    HeaderSet returnHeaderSet;
    sendRequest(ObexHelper::OBEX_OPCODE_SETPATH, &packet, returnHeaderSet, nullptr,
            false);

    /*
     * An OBEX SETPATH reply from the server:
     * Byte 1: Response code
     * Bytes 2 & 3: packet size
     * Bytes 4 & up: headers
     */

    setRequestInactive();

    return returnHeaderSet;
}

void ClientSession::ensureOpen() {
    std::lock_guard<std::recursive_mutex> lock(mLock);
    if (!mOpen) {
        throw std::runtime_error("Connection closed");
    }
}

void ClientSession::setRequestInactive() {
    std::lock_guard<std::recursive_mutex> lock(mLock);
    mRequestActive = false;
}

void ClientSession::setRequestActive() {
    std::lock_guard<std::recursive_mutex> lock(mLock);
    if (mRequestActive) {
        throw std::runtime_error("OBEX request is already being performed");
    }
    mRequestActive = true;
}

bool ClientSession::sendRequest(int opCode, const std::vector<uint8_t>* head,
        HeaderSet& header, PrivateInputStream* privateInput, bool srmActive) {
    // check header length with local max size
    if (head != nullptr) {
        if (((int)head->size() + 3) > ObexHelper::MAX_PACKET_SIZE_INT) {
            // TODO: This is an implementation limit - not a specification requirement.
            throw std::runtime_error("header too large ");
        }
    }

    bool skipSend = false;
    bool skipReceive = false;
    if (srmActive == true) {
        if (opCode == ObexHelper::OBEX_OPCODE_PUT) {
            // we are in the middle of a SRM PUT operation, don't expect a continue.
            skipReceive = true;
        } else if (opCode == ObexHelper::OBEX_OPCODE_GET) {
            // We are still sending the get request, send, but don't expect continue
            // until the request is transfered (the final bit is set)
            skipReceive = true;
        } else if (opCode == ObexHelper::OBEX_OPCODE_GET_FINAL) {
            // All done sending the request, expect data from the server, without
            // sending continue.
            skipSend = true;
        }
    }

    int bytesReceived;
    ByteArrayOutputStream out;
    out.write(opCode);

    // Determine if there are any headers to send
    if (head == nullptr) {
        out.write(0x00);
        out.write(0x03);
    } else {
        out.write(((int)head->size() + 3) >> 8);
        out.write(((int)head->size() + 3));
        out.write(*head);
    }

    if (!skipSend) {
        // Write the request to the output stream and flush the stream
        mOutput->write(out.toByteArray());
        // TODO: is this really needed? if this flush is implemented
        //       correctly, we will get a gap between each obex packet.
        //       which is kind of the idea behind SRM to avoid.
        //  Consider offloading to another thread (async action)
        mOutput->flush();
    }

    if (!skipReceive) {
        header.responseCode = mInput->read();

        /* Java evaluated (mInput.read() << 8) | mInput.read() relying on
         * left-to-right argument evaluation; C++ leaves the order
         * unspecified, so the reads are sequenced explicitly. */
        const int lengthHigh = mInput->read();
        const int length = (lengthHigh << 8) | mInput->read();

        if (length > ObexHelper::getMaxRxPacketSize(mTransport)) {
            throw std::runtime_error("Packet received exceeds packet size limit");
        }
        if (length > ObexHelper::BASE_PACKET_LENGTH) {
            std::vector<uint8_t> data;
            if (opCode == ObexHelper::OBEX_OPCODE_CONNECT) {
                /* int version = */ mInput->read();
                /* int flags = */ mInput->read();
                /* Java evaluated (mInput.read() << 8) + mInput.read()
                 * relying on left-to-right evaluation; sequenced
                 * explicitly, as above. */
                const int txHigh = mInput->read();
                mMaxTxPacketSize = (txHigh << 8) + mInput->read();

                // check with local max size
                if (mMaxTxPacketSize > ObexHelper::MAX_CLIENT_PACKET_SIZE) {
                    mMaxTxPacketSize = ObexHelper::MAX_CLIENT_PACKET_SIZE;
                }

                // check with transport maximum size
                if (mMaxTxPacketSize > ObexHelper::getMaxTxPacketSize(mTransport)) {
                    // To increase this size, increase the buffer size in L2CAP layer
                    // in Bluedroid.
                    /* The missing space before "was" is the original's
                     * string concatenation. */
                    LOGW("An OBEX packet size of %dwas"
                         " requested. Transport only allows: %d"
                         " Lowering limit to this value.",
                         mMaxTxPacketSize, ObexHelper::getMaxTxPacketSize(mTransport));
                    mMaxTxPacketSize = ObexHelper::getMaxTxPacketSize(mTransport);
                }

                if (length > 7) {
                    data.assign((size_t)(length - 7), 0);

                    bytesReceived = mInput->read(data);
                    while (bytesReceived != (length - 7)) {
                        bytesReceived += mInput->read(data, bytesReceived,
                                (int)data.size() - bytesReceived);
                    }
                } else {
                    return true;
                }
            } else {
                data.assign((size_t)(length - 3), 0);
                bytesReceived = mInput->read(data);

                while (bytesReceived != (length - 3)) {
                    bytesReceived += mInput->read(data, bytesReceived,
                            (int)data.size() - bytesReceived);
                }
                if (opCode == ObexHelper::OBEX_OPCODE_ABORT) {
                    return true;
                }
            }

            std::vector<uint8_t> body = ObexHelper::updateHeaderSet(header, data);
            if ((privateInput != nullptr) && (!body.empty())) {
                privateInput->writeBytes(body, 1);
            }

            if (!header.mConnectionID.empty()) {
                mConnectionId.assign(4, 0);
                systemArraycopy(header.mConnectionID, 0, mConnectionId, 0, 4);
            }

            if (!header.mAuthResp.empty()) {
                if (!handleAuthResp(header.mAuthResp)) {
                    setRequestInactive();
                    throw std::runtime_error("Authentication Failed");
                }
            }

            if ((header.responseCode == ResponseCodes::OBEX_HTTP_UNAUTHORIZED)
                    && (!header.mAuthChall.empty())) {
                if (handleAuthChall(header)) {
                    const int authRespLength = (int)header.mAuthResp.size();
                    out.write(HeaderSet::AUTH_RESPONSE);
                    out.write((authRespLength + 3) >> 8);
                    out.write(authRespLength + 3);
                    out.write(header.mAuthResp);
                    header.mAuthChall.clear();
                    header.mAuthResp.clear();

                    std::vector<uint8_t> outBytes = out.toByteArray();
                    std::vector<uint8_t> sendHeaders(outBytes.size() - 3);
                    systemArraycopy(outBytes, 3, sendHeaders, 0, (int)sendHeaders.size());

                    return sendRequest(opCode, &sendHeaders, header, privateInput,
                            false);
                }
            }
        }
    }

    return true;
}

void ClientSession::close() {
    mOpen = false;
    mInput->close();
    mOutput->close();
}

bool ClientSession::isSrmSupported() const {
    return mLocalSrmSupported;
}

} // namespace cdroid
