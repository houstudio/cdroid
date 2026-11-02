/*********************************************************************************
 * Port of javax.obex.ServerOperation (see serveroperation.h for the class
 * contract). Every method body below is the original's logic: the request
 * packet intake loops of the constructor, the SRM state machine, and the
 * chunked reply path of sendReply() (header splitting, body/end-of-body
 * framing, skip-send/skip-receive while SRM is active).
 *********************************************************************************/

/* Module convention: fprintf-based logging (cdblue links no cdroid). */
#define LOGV(...) do { std::fprintf(stdout, "ServerOperation V: " __VA_ARGS__); \
        std::fprintf(stdout, "\n"); } while (0)
#define LOGD(...) do { std::fprintf(stdout, "ServerOperation D: " __VA_ARGS__); \
        std::fprintf(stdout, "\n"); } while (0)
#define LOGW(...) do { std::fprintf(stderr, "ServerOperation W: " __VA_ARGS__); \
        std::fprintf(stderr, "\n"); } while (0)

#include <cstdio>
#include <stdexcept>

#include <obex/serveroperation.h>

#include <obex/obexhelper.h>
#include <obex/obexpacket.h>
#include <obex/privateinputstream.h>
#include <obex/privateoutputstream.h>
#include <obex/responsecodes.h>
#include <obex/serverrequesthandler.h>
#include <obex/serversession.h>

namespace cdroid {

namespace {

const bool V = ObexHelper::VDBG;   /* Verbose debugging (false in release,
                                    * as in the Java original) */

/* Java's sendHeaders() round-trips every header through the untyped
 * Object getHeader(int) / setHeader(int, Object) pair; the port's typed
 * overloads spell out the value family the header id belongs to (the same
 * tables HeaderSet::verifySetType()/verifyGetType() enforce). Copies one
 * header of headerID's family from src into dst. */
void copyHeader(HeaderSet& dst, const HeaderSet& src, int headerID) {
    int64_t longValue;
    std::string stringValue;
    std::vector<uint8_t> bytesValue;
    uint8_t byteValue;
    ObexCalendar calendarValue;

    switch (headerID) {
        case HeaderSet::COUNT:
        case HeaderSet::LENGTH:
            if (src.getHeader(headerID, longValue)) {
                dst.setHeader(headerID, longValue);
            }
            break;

        case HeaderSet::NAME:
        case HeaderSet::TYPE:
        case HeaderSet::DESCRIPTION:
            if (src.getHeader(headerID, stringValue)) {
                dst.setHeader(headerID, stringValue);
            }
            break;

        case HeaderSet::TIME_ISO_8601:
        case HeaderSet::TIME_4_BYTE:
            if (src.getHeader(headerID, calendarValue)) {
                dst.setHeader(headerID, calendarValue);
            }
            break;

        case HeaderSet::TARGET:
        case HeaderSet::HTTP:
        case HeaderSet::WHO:
        case HeaderSet::APPLICATION_PARAMETER:
        case HeaderSet::OBJECT_CLASS:
            if (src.getHeader(headerID, bytesValue)) {
                dst.setHeader(headerID, bytesValue);
            }
            break;

        case HeaderSet::SINGLE_RESPONSE_MODE:
        case HeaderSet::SINGLE_RESPONSE_MODE_PARAMETER:
            if (src.getHeader(headerID, byteValue)) {
                dst.setHeader(headerID, byteValue);
            }
            break;

        default:
            if (headerID >= 0x30 && headerID <= 0x3F) {
                /* unicode string user defined */
                if (src.getHeader(headerID, stringValue)) {
                    dst.setHeader(headerID, stringValue);
                }
            } else if (headerID >= 0x70 && headerID <= 0x7F) {
                /* byte sequence user defined */
                if (src.getHeader(headerID, bytesValue)) {
                    dst.setHeader(headerID, bytesValue);
                }
            } else if (headerID >= 0xB0 && headerID <= 0xBF) {
                /* 1 byte user defined */
                if (src.getHeader(headerID, byteValue)) {
                    dst.setHeader(headerID, byteValue);
                }
            } else if (headerID >= 0xF0 && headerID <= 0xFF) {
                /* 4 byte unsigned integer user defined */
                if (src.getHeader(headerID, longValue)) {
                    dst.setHeader(headerID, longValue);
                }
            }
            break;
    }
}

} // namespace

ServerOperation::ServerOperation(ServerSession& p, InputStream& in, int request,
        int maxSize, ServerRequestHandler& listen)
    : mInput(in),
      mParent(p),
      mMaxPacketLength(maxSize),
      mResponseSize(3),
      mClosed(false),
      mGetOperation(false),
      mTransport(nullptr),
      mPrivateOutputOpen(false),
      mListener(listen),
      mRequestFinished(false),
      mHasBody(false) {
    isAborted = false;
    /* Java: requestHeader = new HeaderSet(); replyHeader = new HeaderSet();
     * — default constructed members here. */
    mPrivateInput.reset(new PrivateInputStream(*this));
    /* Java declared the ObexPacket local up front and assigned it below;
     * the private constructor leaves no default form to declare, so the
     * variable is defined at the assignment. */
    mTransport = p.getTransport();

    /*
     * Determine if this is a PUT request
     */
    if ((request == ObexHelper::OBEX_OPCODE_PUT) ||
            (request == ObexHelper::OBEX_OPCODE_PUT_FINAL)) {
        /*
         * It is a PUT request.
         */
        mGetOperation = false;

        /*
         * Determine if the final bit is set
         */
        if ((request & ObexHelper::OBEX_OPCODE_FINAL_BIT_MASK) == 0) {
            finalBitSet = false;
        } else {
            finalBitSet = true;
            mRequestFinished = true;
        }
    } else if ((request == ObexHelper::OBEX_OPCODE_GET) ||
            (request == ObexHelper::OBEX_OPCODE_GET_FINAL)) {
        /*
         * It is a GET request.
         */
        mGetOperation = true;

        // For Get request, final bit set is decided by server side logic
        finalBitSet = false;

        if (request == ObexHelper::OBEX_OPCODE_GET_FINAL) {
            mRequestFinished = true;
        }
    } else {
        throw std::runtime_error("ServerOperation can not handle such request");
    }

    ObexPacket packet = ObexPacket::read(request, mInput);

    /*
     * Determine if the packet length is larger than this device can receive
     */
    if (packet.mLength > ObexHelper::getMaxRxPacketSize(*mTransport)) {
        mParent.sendResponse(ResponseCodes::OBEX_HTTP_REQ_TOO_LARGE, nullptr);
        throw std::runtime_error("Packet received was too large. Length: "
                + std::to_string(packet.mLength) + " maxLength: "
                + std::to_string(ObexHelper::getMaxRxPacketSize(*mTransport)));
    }

    /*
     * Determine if any headers were sent in the initial request
     */
    if (packet.mLength > 3) {
        if (!handleObexPacket(packet)) {
            return;
        }
        /* Don't Pre-Send continue when Remote requested for SRM
         * Let the Application confirm.
         */
        if (V) {
            LOGD("Get App confirmation if SRM ENABLED case: %d not hasBody case: %d",
                    mSrmEnabled, mHasBody);
        }
        if (!mHasBody && !mSrmEnabled) {
            while ((!mGetOperation) && (!finalBitSet)) {
                sendReply(ResponseCodes::OBEX_HTTP_CONTINUE);
                if (mPrivateInput->available() > 0) {
                    break;
                }
            }
        }
    }
    /* Don't Pre-Send continue when Remote requested for SRM
      * Let the Application confirm.
      */
    if (V) {
        LOGD("Get App confirmation if SRM ENABLED case: %d not finalPacket: %d"
                " not GETOp Case: %d", mSrmEnabled, finalBitSet, mGetOperation);
    }
    while ((!mSrmEnabled) && (!mGetOperation) && (!finalBitSet)
            && (mPrivateInput->available() == 0)) {
        sendReply(ResponseCodes::OBEX_HTTP_CONTINUE);
        if (mPrivateInput->available() > 0) {
            break;
        }
    }

    // wait for get request finished !!!!
    while (mGetOperation && !mRequestFinished) {
        sendReply(ResponseCodes::OBEX_HTTP_CONTINUE);
    }
}

ServerOperation::~ServerOperation() = default;

bool ServerOperation::handleObexPacket(const ObexPacket& packet) {
    std::vector<uint8_t> body = updateRequestHeaders(packet);

    if (!body.empty()) {
        mHasBody = true;
    }
    if (mListener.getConnectionId() != -1 && !requestHeader.mConnectionID.empty()) {
        mListener.setConnectionId(ObexHelper::convertToLong(requestHeader.mConnectionID));
    } else {
        mListener.setConnectionId(1);
    }

    if (!requestHeader.mAuthResp.empty()) {
        if (!mParent.handleAuthResp(requestHeader.mAuthResp)) {
            mExceptionString = "Authentication Failed";
            mParent.sendResponse(ResponseCodes::OBEX_HTTP_UNAUTHORIZED, nullptr);
            mClosed = true;
            requestHeader.mAuthResp.clear();
            return false;
        }
        requestHeader.mAuthResp.clear();
    }

    if (!requestHeader.mAuthChall.empty()) {
        mParent.handleAuthChall(requestHeader);
        // send the authResp to the client
        /* Java allocated replyHeader.mAuthResp and arraycopy'd
         * requestHeader.mAuthResp into it; a vector assignment copies the
         * same bytes. */
        replyHeader.mAuthResp = requestHeader.mAuthResp;
        requestHeader.mAuthResp.clear();
        requestHeader.mAuthChall.clear();
    }

    if (!body.empty()) {
        mPrivateInput->writeBytes(body, 1);
    }
    return true;
}

std::vector<uint8_t> ServerOperation::updateRequestHeaders(const ObexPacket& packet) {
    std::vector<uint8_t> body;   /* Java null */
    if (!packet.mPayload.empty()) {
        body = ObexHelper::updateHeaderSet(requestHeader, packet.mPayload);
    }
    uint8_t srmMode = 0;
    if (mTransport->isSrmSupported()
            && requestHeader.getHeader(HeaderSet::SINGLE_RESPONSE_MODE, srmMode)
            && srmMode == ObexHelper::OBEX_SRM_ENABLE) {
        mSrmEnabled = true;
        if (V) LOGD("SRM is now ENABLED (but not active) for this operation");
    }
    checkForSrmWait(packet.mHeaderId);
    if ((!mSrmWaitingForRemote) && (mSrmEnabled)) {
        if (V) LOGD("SRM is now ACTIVE for this operation");
        mSrmActive = true;
    }
    return body;
}

void ServerOperation::checkForSrmWait(int headerId) {
    if (mSrmEnabled && (headerId == ObexHelper::OBEX_OPCODE_GET
            || headerId == ObexHelper::OBEX_OPCODE_GET_FINAL
            || headerId == ObexHelper::OBEX_OPCODE_PUT)) {
        try {
            mSrmWaitingForRemote = false;
            uint8_t srmp = 0;
            if (requestHeader.getHeader(HeaderSet::SINGLE_RESPONSE_MODE_PARAMETER, srmp)
                    && srmp == ObexHelper::OBEX_SRMP_WAIT) {
                mSrmWaitingForRemote = true;
                // Clear the wait header, as the absents of the header when the final bit is set
                // indicates don't wait.
                requestHeader.setHeader(HeaderSet::SINGLE_RESPONSE_MODE_PARAMETER);
            }
        } catch (const std::runtime_error& e) {
            if (V) LOGW("Exception while extracting header");
        }
    }
}

bool ServerOperation::isValidBody() const {
    return mHasBody;
}

bool ServerOperation::continueOperation(bool sendEmpty, bool inStream) {
    std::lock_guard<std::recursive_mutex> lock(mLock);
    (void)inStream;   /* unused in the original's body too */
    if (!mGetOperation) {
        if (!finalBitSet) {
            if (sendEmpty) {
                sendReply(ResponseCodes::OBEX_HTTP_CONTINUE);
                return true;
            } else {
                if ((mResponseSize > 3) || (mPrivateOutput->size() > 0)) {
                    sendReply(ResponseCodes::OBEX_HTTP_CONTINUE);
                    return true;
                } else {
                    return false;
                }
            }
        } else {
            return false;
        }
    } else {
        sendReply(ResponseCodes::OBEX_HTTP_CONTINUE);
        return true;
    }
}

bool ServerOperation::sendReply(int type) {
    std::lock_guard<std::recursive_mutex> lock(mLock);
    ByteArrayOutputStream out;
    bool skipSend = false;
    bool skipReceive = false;
    bool srmRespSendPending = false;

    int64_t id = mListener.getConnectionId();
    if (id == -1) {
        replyHeader.mConnectionID.clear();
    } else {
        replyHeader.mConnectionID = ObexHelper::convertToByteArray(id);
    }

    if (mSrmEnabled && !mSrmResponseSent) {
        // As we are not ensured that the SRM enable is in the first OBEX packet
        // We must check for each reply.
        if (V) LOGV("mSrmEnabled==true, sending SRM enable response.");
        replyHeader.setHeader(HeaderSet::SINGLE_RESPONSE_MODE,
                (uint8_t)ObexHelper::OBEX_SRM_ENABLE);
        srmRespSendPending = true;
    }

    if (mSrmEnabled && !mGetOperation && mSrmLocalWait) {
        replyHeader.setHeader(HeaderSet::SINGLE_RESPONSE_MODE_PARAMETER,
                (uint8_t)ObexHelper::OBEX_SRMP_WAIT);
    }

    std::vector<uint8_t> headerArray = ObexHelper::createHeader(replyHeader, true); // This clears the headers
    int bodyLength = -1;
    int orginalBodyLength = -1;

    if (mPrivateOutput != nullptr) {
        bodyLength = mPrivateOutput->size();
        orginalBodyLength = bodyLength;
    }

    if ((ObexHelper::BASE_PACKET_LENGTH + (int)headerArray.size()) > mMaxPacketLength) {

        int end = 0;
        int start = 0;

        while (end != (int)headerArray.size()) {
            end = ObexHelper::findHeaderEnd(headerArray, start, mMaxPacketLength
                    - ObexHelper::BASE_PACKET_LENGTH);
            if (end == -1) {

                mClosed = true;

                if (mPrivateInput != nullptr) {
                    mPrivateInput->close();
                }

                if (mPrivateOutput != nullptr) {
                    mPrivateOutput->close();
                }
                mParent.sendResponse(ResponseCodes::OBEX_HTTP_INTERNAL_ERROR, nullptr);
                throw std::runtime_error("OBEX Packet exceeds max packet size");
            }
            std::vector<uint8_t> sendHeader(headerArray.begin() + start,
                    headerArray.begin() + end);

            mParent.sendResponse(type, &sendHeader);
            start = end;
        }

        if (bodyLength > 0) {
            return true;
        } else {
            return false;
        }

    } else {
        out.write(headerArray);
    }

    // For Get operation: if response code is OBEX_HTTP_OK, then this is the
    // last packet; so set finalBitSet to true.
    if (mGetOperation && type == ResponseCodes::OBEX_HTTP_OK) {
        finalBitSet = true;
    }

    if (mSrmActive) {
        if (!mGetOperation && type == ResponseCodes::OBEX_HTTP_CONTINUE &&
                mSrmResponseSent == true) {
            // we are in the middle of a SRM PUT operation, don't send a continue.
            skipSend = true;
        } else if (mGetOperation && mRequestFinished == false && mSrmResponseSent == true) {
            // We are still receiving the get request, receive, but don't send continue.
            skipSend = true;
        } else if (mGetOperation && mRequestFinished == true) {
            // All done receiving the GET request, send data to the client, without
            // expecting a continue.
            skipReceive = true;
        }
        if (V) {
            LOGV("type==%d skipSend==%d skipReceive==%d", type, skipSend, skipReceive);
        }
    }
    if (srmRespSendPending) {
        if (V) {
            LOGV("SRM Enabled (srmRespSendPending == true)- sending SRM Enable response");
        }
        mSrmResponseSent = true;
    }

    if ((finalBitSet) || ((int)headerArray.size() < (mMaxPacketLength - 20))) {
        if (bodyLength > 0) {
            /*
             * Determine if I can send the whole body or just part of
             * the body.  Remember that there is the 3 bytes for the
             * response message and 3 bytes for the header ID and length
             */
            if (bodyLength > (mMaxPacketLength - (int)headerArray.size() - 6)) {
                bodyLength = mMaxPacketLength - (int)headerArray.size() - 6;
            }

            std::vector<uint8_t> body = mPrivateOutput->readBytes(bodyLength);

            /*
             * Since this is a put request if the final bit is set or
             * the output stream is closed we need to send the 0x49
             * (End of Body) otherwise, we need to send 0x48 (Body)
             */
            if ((finalBitSet) || (mPrivateOutput->isClosed())) {
                if (mSendBodyHeader == true) {
                    out.write(0x49);
                    bodyLength += 3;
                    out.write((uint8_t)(bodyLength >> 8));
                    out.write((uint8_t)bodyLength);
                    out.write(body);
                }
            } else {
                if (mSendBodyHeader == true) {
                    out.write(0x48);
                    bodyLength += 3;
                    out.write((uint8_t)(bodyLength >> 8));
                    out.write((uint8_t)bodyLength);
                    out.write(body);
                }
            }

        }
    }

    if ((finalBitSet) && (type == ResponseCodes::OBEX_HTTP_OK) && (orginalBodyLength <= 0)) {
        if (mSendBodyHeader) {
            out.write(0x49);
            orginalBodyLength = 3;
            out.write((uint8_t)(orginalBodyLength >> 8));
            out.write((uint8_t)orginalBodyLength);
        }
    }

    if (skipSend == false) {
        mResponseSize = 3;
        std::vector<uint8_t> data = out.toByteArray();
        mParent.sendResponse(type, &data);
    }

    if (type == ResponseCodes::OBEX_HTTP_CONTINUE) {

        if (mGetOperation && skipReceive) {
            // Here we need to check for and handle abort (throw an exception).
            // Any other signal received should be discarded silently (only on server side)
            checkSrmRemoteAbort();
        } else {
            // Receive and handle data (only send reply if !skipSend)
            // Read a complete OBEX Packet
            ObexPacket packet = ObexPacket::read(mInput);

            int headerId = packet.mHeaderId;
            if ((headerId != ObexHelper::OBEX_OPCODE_PUT)
                    && (headerId != ObexHelper::OBEX_OPCODE_PUT_FINAL)
                    && (headerId != ObexHelper::OBEX_OPCODE_GET)
                    && (headerId != ObexHelper::OBEX_OPCODE_GET_FINAL)) {

                /*
                 * Determine if an ABORT was sent as the reply
                 */
                if (headerId == ObexHelper::OBEX_OPCODE_ABORT) {
                    handleRemoteAbort();
                } else {
                    // TODO:shall we send this if it occurs during SRM? Errata on the subject
                    mParent.sendResponse(ResponseCodes::OBEX_HTTP_BAD_REQUEST, nullptr);
                    mClosed = true;
                    mExceptionString = "Bad Request Received";
                    throw std::runtime_error("Bad Request Received");
                }
            } else {

                if ((headerId == ObexHelper::OBEX_OPCODE_PUT_FINAL)) {
                    finalBitSet = true;
                } else if (headerId == ObexHelper::OBEX_OPCODE_GET_FINAL) {
                    mRequestFinished = true;
                }

                /*
                 * Determine if the packet length is larger than the negotiated packet size
                 */
                if (packet.mLength > ObexHelper::getMaxRxPacketSize(*mTransport)) {
                    mParent.sendResponse(ResponseCodes::OBEX_HTTP_REQ_TOO_LARGE, nullptr);
                    throw std::runtime_error("Packet received was too large");
                }

                /*
                 * Determine if any headers were sent in the initial request
                 */
                if (packet.mLength > 3 || (mSrmEnabled && packet.mLength == 3)) {
                    if (handleObexPacket(packet) == false) {
                        return false;
                    }
                }
            }

        }
        return true;
    } else {
        return false;
    }
}

void ServerOperation::checkSrmRemoteAbort() {
    if (mInput.available() > 0) {
        ObexPacket packet = ObexPacket::read(mInput);
        /*
         * Determine if an ABORT was sent as the reply
         */
        if (packet.mHeaderId == ObexHelper::OBEX_OPCODE_ABORT) {
            handleRemoteAbort();
        } else {
            // TODO: should we throw an exception here anyway? - don't see how to
            //       ignore SRM/SRMP headers without ignoring the complete signal
            //       (in this particular case).
            LOGW("Received unexpected request from client - discarding... headerId: %d"
                    " length: %d", packet.mHeaderId, packet.mLength);
        }
    }
}

void ServerOperation::handleRemoteAbort() {
    /* TODO: To increase the speed of the abort operation in SRM, we need
     *       to be able to flush the L2CAP queue for the PSM in use.
     *       This could be implemented by introducing a control
     *       message to be send over the socket, that in the abort case
     *       could carry a flush command. */
    mParent.sendResponse(ResponseCodes::OBEX_HTTP_OK, nullptr);
    mClosed = true;
    isAborted = true;
    mExceptionString = "Abort Received";
    throw std::runtime_error("Abort Received");
}

void ServerOperation::abort() {
    throw std::runtime_error("Called from a server");
}

HeaderSet ServerOperation::getReceivedHeader() {
    ensureOpen();
    return requestHeader;
}

void ServerOperation::sendHeaders(const HeaderSet& headers) {
    ensureOpen();

    /* Java throws an IOException on a null headers argument; a reference
     * cannot be null here, so that path is unrepresentable. */

    std::vector<int> headerList = headers.getHeaderList();
    /* Java guarded the copy loop with headerList != null; the port returns
     * the empty list where Java returned null — the loop is the guard. */
    for (size_t i = 0; i < headerList.size(); i++) {
        copyHeader(replyHeader, headers, headerList[i]);
    }
}

int ServerOperation::getResponseCode() {
    throw std::runtime_error("Called from a server");
}

std::string ServerOperation::getEncoding() const {
    return std::string();   /* Java returns null */
}

std::string ServerOperation::getType() const {
    /* Java caught an IOException from getHeader() and returned null; the
     * TYPE lookup cannot fail here (the family is fixed), so the catch has
     * no reachable port. */
    std::string type;
    if (requestHeader.getHeader(HeaderSet::TYPE, type)) {
        return type;
    }
    return std::string();
}

int64_t ServerOperation::getLength() const {
    int64_t temp = 0;
    if (requestHeader.getHeader(HeaderSet::LENGTH, temp)) {
        return temp;
    }
    return -1;
}

int ServerOperation::getMaxPacketSize() const {
    return mMaxPacketLength - 6 - getHeaderLength();
}

int ServerOperation::getHeaderLength() const {
    int64_t id = mListener.getConnectionId();
    /* Java refreshes replyHeader.mConnectionID here (a mutation the const
     * Operation interface cannot express); createHeader(., false) does
     * not clear values, so this only updates the connection id slot. */
    HeaderSet& reply = const_cast<HeaderSet&>(replyHeader);
    if (id == -1) {
        reply.mConnectionID.clear();
    } else {
        reply.mConnectionID = ObexHelper::convertToByteArray(id);
    }

    std::vector<uint8_t> headerArray = ObexHelper::createHeader(reply, false);

    return (int)headerArray.size();
}

InputStream* ServerOperation::openInputStream() {
    ensureOpen();
    return mPrivateInput.get();
}

DataInputStream* ServerOperation::openDataInputStream() {
    return new DataInputStream(*openInputStream());
}

OutputStream* ServerOperation::openOutputStream() {
    ensureOpen();

    if (mPrivateOutputOpen) {
        throw std::runtime_error("no more input streams available, stream already opened");
    }

    if (!mRequestFinished) {
        throw std::runtime_error("no  output streams available ,request not finished");
    }

    if (mPrivateOutput == nullptr) {
        mPrivateOutput.reset(new PrivateOutputStream(*this, getMaxPacketSize()));
    }
    mPrivateOutputOpen = true;
    return mPrivateOutput.get();
}

DataOutputStream* ServerOperation::openDataOutputStream() {
    return new DataOutputStream(*openOutputStream());
}

void ServerOperation::close() {
    ensureOpen();
    mClosed = true;
}

void ServerOperation::ensureOpen() {
    if (!mExceptionString.empty()) {
        throw std::runtime_error(mExceptionString);
    }
    if (mClosed) {
        throw std::runtime_error("Operation has already ended");
    }
}

void ServerOperation::ensureNotDone() {
    /* Included to implement the BaseStream interface only. It does not do
     * anything on the server side since the operation of the Operation
     * object is not done until after the handler returns from its method. */
}

void ServerOperation::streamClosed(bool inStream) {
    (void)inStream;   /* a no-op on the server side, as in the original */
}

void ServerOperation::noBodyHeader() {
    mSendBodyHeader = false;
}

} // namespace cdroid
