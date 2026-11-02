/*********************************************************************************
 * Port of javax.obex.ClientOperation (see clientoperation.h for the
 * contract). The 0x48/0x49 body chunking, the final-bit dance and the SRM
 * latch follow the AOSP original statement by statement.
 *********************************************************************************/

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include <obex/clientoperation.h>
#include <obex/clientsession.h>
#include <obex/obexhelper.h>
#include <obex/privateinputstream.h>
#include <obex/privateoutputstream.h>
#include <obex/responsecodes.h>

namespace cdroid {

namespace {

/* System.arraycopy equivalent, bounds-checked like the original (a Java
 * ArrayIndexOutOfBoundsException -> std::out_of_range). */
void arraycopy(const std::vector<uint8_t>& src, int srcPos,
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

/* Java: mRequestHeader.setHeader(id, header.getHeader(id)) — the Object
 * value moves with its runtime type. The port probes the typed getHeader()
 * overloads of the id's family: a wrong family throws
 * std::invalid_argument (standing in for the Java cast, which cannot fail
 * because getHeaderList() only lists ids of the stored family), and the
 * matching overload returns false only for an unset header. */
void copyHeader(const HeaderSet& src, HeaderSet& dst, int id) {
    int64_t longValue = 0;
    try {
        if (src.getHeader(id, longValue)) {
            dst.setHeader(id, longValue);
            return;
        }
    } catch (const std::invalid_argument&) {
    }
    std::string stringValue;
    try {
        if (src.getHeader(id, stringValue)) {
            dst.setHeader(id, stringValue);
            return;
        }
    } catch (const std::invalid_argument&) {
    }
    std::vector<uint8_t> bytesValue;
    try {
        if (src.getHeader(id, bytesValue)) {
            dst.setHeader(id, bytesValue);
            return;
        }
    } catch (const std::invalid_argument&) {
    }
    uint8_t byteValue = 0;
    try {
        if (src.getHeader(id, byteValue)) {
            dst.setHeader(id, byteValue);
            return;
        }
    } catch (const std::invalid_argument&) {
    }
    ObexCalendar calendarValue;
    try {
        if (src.getHeader(id, calendarValue)) {
            dst.setHeader(id, calendarValue);
            return;
        }
    } catch (const std::invalid_argument&) {
    }
}

} // namespace

/**
 * Creates a new ClientOperation to read and write data to a server.
 */
ClientOperation::ClientOperation(int maxSize, ClientSession& p, HeaderSet& header,
        bool type)
    : mParent(p) {
    mEndOfBodySent = false;
    mInputOpen = true;
    mOperationDone = false;
    mMaxPacketSize = maxSize;
    mGetOperation = type;
    mGetFinalFlag = false;

    mPrivateInputOpen = false;
    mPrivateOutputOpen = false;
    mPrivateInput = nullptr;
    mPrivateOutput = nullptr;

    mReplyHeader = new HeaderSet();

    mRequestHeader = new HeaderSet();

    std::vector<int> headerList = header.getHeaderList();

    for (size_t i = 0; i < headerList.size(); i++) {
        copyHeader(header, *mRequestHeader, headerList[i]);
    }

    if (!header.mAuthChall.empty()) {
        mRequestHeader->mAuthChall = header.mAuthChall;
    }

    if (!header.mAuthResp.empty()) {
        mRequestHeader->mAuthResp = header.mAuthResp;
    }

    if (!header.mConnectionID.empty()) {
        mRequestHeader->mConnectionID.assign(4, 0);
        arraycopy(header.mConnectionID, 0, mRequestHeader->mConnectionID, 0, 4);
    }
}

ClientOperation::~ClientOperation() {
    /* Java relied on GC; the port frees the streams it handed out (their
     * ownership is the operation's, see operation.h) and the header sets. */
    delete mPrivateInput;
    delete mPrivateOutput;
    delete mRequestHeader;
    delete mReplyHeader;
}

void ClientOperation::setGetFinalFlag(bool flag) {
    mGetFinalFlag = flag;
}

void ClientOperation::abort() {
    std::lock_guard<std::recursive_mutex> lock(mLock);
    ensureOpen();
    // no compatible with sun-ri
    if ((mOperationDone) && (mReplyHeader->responseCode != ResponseCodes::OBEX_HTTP_CONTINUE)) {
        throw std::runtime_error("Operation has already ended");
    }

    mExceptionMessage = "Operation aborted";
    if ((!mOperationDone) && (mReplyHeader->responseCode == ResponseCodes::OBEX_HTTP_CONTINUE)) {
        mOperationDone = true;
        /*
         * Since we are not sending any headers or returning any headers then
         * we just need to write and read the same bytes
         */
        mParent.sendRequest(ObexHelper::OBEX_OPCODE_ABORT, nullptr, *mReplyHeader,
                nullptr, false);

        if (mReplyHeader->responseCode != ResponseCodes::OBEX_HTTP_OK) {
            throw std::runtime_error("Invalid response code from server");
        }

        mExceptionMessage.clear();   /* Java: mExceptionMessage = null */
    }

    close();
}

int ClientOperation::getResponseCode() {
    std::lock_guard<std::recursive_mutex> lock(mLock);
    if ((mReplyHeader->responseCode == -1)
            || (mReplyHeader->responseCode == ResponseCodes::OBEX_HTTP_CONTINUE)) {
        validateConnection();
    }

    return mReplyHeader->responseCode;
}

std::string ClientOperation::getEncoding() const {
    /* Java returns null. */
    return std::string();
}

std::string ClientOperation::getType() const {
    /* Java wrapped the read in a try/catch for an IOException getHeader()
     * declares but never throws, returning null on it; the port's
     * getHeader() cannot throw for TYPE either. */
    std::string type;
    if (mReplyHeader->getHeader(HeaderSet::TYPE, type)) {
        return type;
    }
    return std::string();
}

int64_t ClientOperation::getLength() const {
    /* Same try/catch shape as getType() in the original. */
    int64_t temp = 0;
    if (mReplyHeader->getHeader(HeaderSet::LENGTH, temp)) {
        return temp;
    }
    return -1;
}

InputStream* ClientOperation::openInputStream() {
    ensureOpen();

    if (mPrivateInputOpen) {
        throw std::runtime_error("no more input streams available");
    }
    if (mGetOperation) {
        // send the GET request here
        validateConnection();
    } else {
        if (mPrivateInput == nullptr) {
            mPrivateInput = new PrivateInputStream(*this);
        }
    }

    mPrivateInputOpen = true;

    return mPrivateInput;
}

DataInputStream* ClientOperation::openDataInputStream() {
    return new DataInputStream(*openInputStream());
}

OutputStream* ClientOperation::openOutputStream() {
    ensureOpen();
    ensureNotDone();

    if (mPrivateOutputOpen) {
        throw std::runtime_error("no more output streams available");
    }

    if (mPrivateOutput == nullptr) {
        // there are 3 bytes operation headers and 3 bytes body headers //
        mPrivateOutput = new PrivateOutputStream(*this, getMaxPacketSize());
    }

    mPrivateOutputOpen = true;

    return mPrivateOutput;
}

int ClientOperation::getMaxPacketSize() const {
    return mMaxPacketSize - 6 - getHeaderLength();
}

int ClientOperation::getHeaderLength() const {
    // OPP may need it
    std::vector<uint8_t> headerArray = ObexHelper::createHeader(*mRequestHeader, false);
    return (int)headerArray.size();
}

DataOutputStream* ClientOperation::openDataOutputStream() {
    return new DataOutputStream(*openOutputStream());
}

void ClientOperation::close() {
    mInputOpen = false;
    mPrivateInputOpen = false;
    mPrivateOutputOpen = false;
    mParent.setRequestInactive();
}

HeaderSet ClientOperation::getReceivedHeader() {
    ensureOpen();

    /* A deep copy, as the Operation interface documents ("modifying it has
     * no effect", the Java reference semantics). */
    return *mReplyHeader;
}

void ClientOperation::sendHeaders(const HeaderSet& headers) {
    ensureOpen();
    if (mOperationDone) {
        throw std::runtime_error("Operation has already exchanged all data");
    }

    /* Java also threw IOException("Headers may not be null") for a null
     * argument; the interface hands over a reference, which cannot be
     * null. */

    std::vector<int> headerList = headers.getHeaderList();
    for (size_t i = 0; i < headerList.size(); i++) {
        copyHeader(headers, *mRequestHeader, headerList[i]);
    }
}

void ClientOperation::ensureNotDone() {
    if (mOperationDone) {
        throw std::runtime_error("Operation has completed");
    }
}

void ClientOperation::ensureOpen() {
    mParent.ensureOpen();

    if (!mExceptionMessage.empty()) {
        throw std::runtime_error(mExceptionMessage);
    }
    if (!mInputOpen) {
        throw std::runtime_error("Operation has already ended");
    }
}

void ClientOperation::validateConnection() {
    ensureOpen();

    // Make sure that a response has been recieved from remote
    // before continuing
    if (mPrivateInput == nullptr || mReplyHeader->responseCode == -1) {
        startProcessing();
    }
}

bool ClientOperation::sendRequest(int opCode) {
    bool returnValue = false;
    ByteArrayOutputStream out;
    int bodyLength = -1;
    std::vector<uint8_t> headerArray = ObexHelper::createHeader(*mRequestHeader, true);
    if (mPrivateOutput != nullptr) {
        bodyLength = mPrivateOutput->size();
    }

    /*
     * Determine if there is space to add a body request.  At present
     * this method checks to see if there is room for at least a 17
     * byte body header.  This number needs to be at least 6 so that
     * there is room for the header ID and length and the reply ID and
     * length, but it is a waste of resources if we can't send much of
     * the body.
     */
    const int MINIMUM_BODY_LENGTH = 3;
    if ((ObexHelper::BASE_PACKET_LENGTH + (int)headerArray.size() + MINIMUM_BODY_LENGTH)
            > mMaxPacketSize) {
        int end = 0;
        int start = 0;
        // split & send the headerArray in multiple packets.

        while (end != (int)headerArray.size()) {
            // split the headerArray

            end = ObexHelper::findHeaderEnd(headerArray, start,
                    mMaxPacketSize - ObexHelper::BASE_PACKET_LENGTH);
            // can not split
            if (end == -1) {
                mOperationDone = true;
                abort();
                mExceptionMessage = "Header larger then can be sent in a packet";
                mInputOpen = false;

                if (mPrivateInput != nullptr) {
                    mPrivateInput->close();
                }

                if (mPrivateOutput != nullptr) {
                    mPrivateOutput->close();
                }
                throw std::runtime_error("OBEX Packet exceeds max packet size");
            }

            std::vector<uint8_t> sendHeader((size_t)(end - start));
            arraycopy(headerArray, start, sendHeader, 0, (int)sendHeader.size());
            if (!mParent.sendRequest(opCode, &sendHeader, *mReplyHeader, mPrivateInput,
                    false)) {
                return false;
            }

            if (mReplyHeader->responseCode != ResponseCodes::OBEX_HTTP_CONTINUE) {
                return false;
            }

            start = end;
        }

        // Enable SRM if it should be enabled
        checkForSrm();

        if (bodyLength > 0) {
            return true;
        } else {
            return false;
        }
    } else {
        /* All headers will fit into a single package */
        if (mSendBodyHeader == false) {
            /* As we are not to send any body data, set the FINAL_BIT */
            opCode |= ObexHelper::OBEX_OPCODE_FINAL_BIT_MASK;
        }
        out.write(headerArray);
    }

    if (bodyLength > 0) {
        /*
         * Determine if we can send the whole body or just part of
         * the body.  Remember that there is the 3 bytes for the
         * response message and 3 bytes for the header ID and length
         */
        if (bodyLength > (mMaxPacketSize - (int)headerArray.size() - 6)) {
            returnValue = true;

            bodyLength = mMaxPacketSize - (int)headerArray.size() - 6;
        }

        std::vector<uint8_t> body = mPrivateOutput->readBytes(bodyLength);

        /*
         * Since this is a put request if the final bit is set or
         * the output stream is closed we need to send the 0x49
         * (End of Body) otherwise, we need to send 0x48 (Body)
         */
        if ((mPrivateOutput->isClosed()) && (!returnValue) && (!mEndOfBodySent)
                && ((opCode & ObexHelper::OBEX_OPCODE_FINAL_BIT_MASK) != 0)) {
            out.write(HeaderSet::END_OF_BODY);
            mEndOfBodySent = true;
        } else {
            out.write(HeaderSet::BODY);
        }

        bodyLength += 3;
        out.write(bodyLength >> 8);
        out.write(bodyLength);

        if (!body.empty()) {
            out.write(body);
        }
    }

    if (mPrivateOutputOpen && bodyLength <= 0 && !mEndOfBodySent) {
        // only 0x82 or 0x83 can send 0x49
        if ((opCode & ObexHelper::OBEX_OPCODE_FINAL_BIT_MASK) == 0) {
            out.write(HeaderSet::BODY);
        } else {
            out.write(HeaderSet::END_OF_BODY);
            mEndOfBodySent = true;
        }

        bodyLength = 3;
        out.write(bodyLength >> 8);
        out.write(bodyLength);
    }

    if (out.size() == 0) {
        if (!mParent.sendRequest(opCode, nullptr, *mReplyHeader, mPrivateInput,
                mSrmActive)) {
            return false;
        }
        // Enable SRM if it should be enabled
        checkForSrm();
        return returnValue;
    }
    if (out.size() > 0) {
        std::vector<uint8_t> outBytes = out.toByteArray();
        if (!mParent.sendRequest(opCode, &outBytes, *mReplyHeader, mPrivateInput,
                mSrmActive)) {
            return false;
        }
    }
    // Enable SRM if it should be enabled
    checkForSrm();

    // send all of the output data in 0x48,
    // send 0x49 with empty body
    if ((mPrivateOutput != nullptr) && (mPrivateOutput->size() > 0)) {
        returnValue = true;
    }

    return returnValue;
}

void ClientOperation::checkForSrm() {
    uint8_t srmMode = 0;
    const bool haveSrmMode =
            mReplyHeader->getHeader(HeaderSet::SINGLE_RESPONSE_MODE, srmMode);
    if ((mParent.isSrmSupported() == true) && haveSrmMode
            && (srmMode == ObexHelper::OBEX_SRM_ENABLE)) {
        mSrmEnabled = true;
    }
    /**
     * Call this only when a complete obex packet have been received.
     * (This is not optimal, but the current design is not really suited to
     * the way SRM is specified.)
     * The BT usage of SRM is not really safe - it assumes that the SRMP will fit
     * into every OBEX packet, hence if another header occupies the entire packet,
     * the scheme will not work - unlikely though.
     */
    if (mSrmEnabled) {
        mSrmWaitingForRemote = false;
        uint8_t srmp = 0;
        const bool haveSrmp = mReplyHeader->getHeader(
                HeaderSet::SINGLE_RESPONSE_MODE_PARAMETER, srmp);
        if (haveSrmp && (srmp == ObexHelper::OBEX_SRMP_WAIT)) {
            mSrmWaitingForRemote = true;
            // Clear the wait header, as the absence of the header in the next packet
            // indicates don't wait anymore.
            mReplyHeader->setHeader(HeaderSet::SINGLE_RESPONSE_MODE_PARAMETER);
        }
    }
    if ((mSrmWaitingForRemote == false) && (mSrmEnabled == true)) {
        mSrmActive = true;
    }
}

void ClientOperation::startProcessing() {
    std::lock_guard<std::recursive_mutex> lock(mLock);

    if (mPrivateInput == nullptr) {
        mPrivateInput = new PrivateInputStream(*this);
    }
    bool more = true;

    if (mGetOperation) {
        if (!mOperationDone) {
            if (!mGetFinalFlag) {
                mReplyHeader->responseCode = ResponseCodes::OBEX_HTTP_CONTINUE;
                while ((more) && (mReplyHeader->responseCode
                        == ResponseCodes::OBEX_HTTP_CONTINUE)) {
                    more = sendRequest(ObexHelper::OBEX_OPCODE_GET);
                }
                // For GET we need to loop until all headers have been sent,
                // And then we wait for the first continue package with the
                // reply.
                if (mReplyHeader->responseCode == ResponseCodes::OBEX_HTTP_CONTINUE) {
                    mParent.sendRequest(ObexHelper::OBEX_OPCODE_GET_FINAL, nullptr,
                            *mReplyHeader, mPrivateInput, mSrmActive);
                }
                if (mReplyHeader->responseCode != ResponseCodes::OBEX_HTTP_CONTINUE) {
                    mOperationDone = true;
                } else {
                    checkForSrm();
                }
            } else {
                more = sendRequest(ObexHelper::OBEX_OPCODE_GET_FINAL);

                if (more) {
                    throw std::runtime_error(
                            "FINAL_GET forced, data didn't fit into one packet");
                }

                mOperationDone = true;
            }
        }
    } else {
        // PUT operation
        if (!mOperationDone) {
            mReplyHeader->responseCode = ResponseCodes::OBEX_HTTP_CONTINUE;
            while ((more) && (mReplyHeader->responseCode
                    == ResponseCodes::OBEX_HTTP_CONTINUE)) {
                more = sendRequest(ObexHelper::OBEX_OPCODE_PUT);
            }
        }

        if (mReplyHeader->responseCode == ResponseCodes::OBEX_HTTP_CONTINUE) {
            mParent.sendRequest(ObexHelper::OBEX_OPCODE_PUT_FINAL, nullptr,
                    *mReplyHeader, mPrivateInput, mSrmActive);
        }

        if (mReplyHeader->responseCode != ResponseCodes::OBEX_HTTP_CONTINUE) {
            mOperationDone = true;
        }
    }
}

bool ClientOperation::continueOperation(bool sendEmpty, bool inStream) {
    /* The Java body never consults sendEmpty; neither does this port. */
    (void)sendEmpty;

    std::lock_guard<std::recursive_mutex> lock(mLock);

    // One path to the first put operation - the other one does not need to
    // handle SRM, as all will fit into one packet.

    if (mGetOperation) {
        if ((inStream) && (!mOperationDone)) {
            // to deal with inputstream in get operation
            mParent.sendRequest(ObexHelper::OBEX_OPCODE_GET_FINAL, nullptr,
                    *mReplyHeader, mPrivateInput, mSrmActive);
            /*
             * Determine if that was not the last packet in the operation
             */
            if (mReplyHeader->responseCode != ResponseCodes::OBEX_HTTP_CONTINUE) {
                mOperationDone = true;
            } else {
                checkForSrm();
            }

            return true;

        } else if ((!inStream) && (!mOperationDone)) {
            // to deal with outputstream in get operation

            if (mPrivateInput == nullptr) {
                mPrivateInput = new PrivateInputStream(*this);
            }

            if (!mGetFinalFlag) {
                sendRequest(ObexHelper::OBEX_OPCODE_GET);
            } else {
                sendRequest(ObexHelper::OBEX_OPCODE_GET_FINAL);
            }
            if (mReplyHeader->responseCode != ResponseCodes::OBEX_HTTP_CONTINUE) {
                mOperationDone = true;
            }
            return true;

        } else if (mOperationDone) {
            return false;
        }

    } else {
        // PUT operation
        if ((!inStream) && (!mOperationDone)) {
            // to deal with outputstream in put operation
            if (mReplyHeader->responseCode == -1) {
                mReplyHeader->responseCode = ResponseCodes::OBEX_HTTP_CONTINUE;
            }
            sendRequest(ObexHelper::OBEX_OPCODE_PUT);
            return true;
        } else if ((inStream) && (!mOperationDone)) {
            // How to deal with inputstream in put operation?
            return false;

        } else if (mOperationDone) {
            return false;
        }

    }
    return false;
}

void ClientOperation::streamClosed(bool inStream) {
    if (!mGetOperation) {
        if ((!inStream) && (!mOperationDone)) {
            // to deal with outputstream in put operation

            bool more = true;

            if ((mPrivateOutput != nullptr) && (mPrivateOutput->size() <= 0)) {
                std::vector<uint8_t> headerArray =
                        ObexHelper::createHeader(*mRequestHeader, false);
                if ((int)headerArray.size() <= 0) {
                    more = false;
                }
            }
            // If have not sent any data so send all now
            if (mReplyHeader->responseCode == -1) {
                mReplyHeader->responseCode = ResponseCodes::OBEX_HTTP_CONTINUE;
            }

            while ((more) && (mReplyHeader->responseCode
                    == ResponseCodes::OBEX_HTTP_CONTINUE)) {
                more = sendRequest(ObexHelper::OBEX_OPCODE_PUT);
            }

            /*
             * According to the IrOBEX specification, after the final put, you
             * only have a single reply to send.  so we don't need the while
             * loop.
             */
            while (mReplyHeader->responseCode == ResponseCodes::OBEX_HTTP_CONTINUE) {
                sendRequest(ObexHelper::OBEX_OPCODE_PUT_FINAL);
            }
            mOperationDone = true;
        } else if ((inStream) && (mOperationDone)) {
            // how to deal with input stream in put stream?
            mOperationDone = true;
        }
    } else {
        if ((inStream) && (!mOperationDone)) {
            // to deal with inputstream in get operation
            // Have not sent any data so send it all now

            if (mReplyHeader->responseCode == -1) {
                mReplyHeader->responseCode = ResponseCodes::OBEX_HTTP_CONTINUE;
            }

            while (mReplyHeader->responseCode == ResponseCodes::OBEX_HTTP_CONTINUE
                    && !mOperationDone) {
                if (!sendRequest(ObexHelper::OBEX_OPCODE_GET_FINAL)) {
                    break;
                }
            }
            while (mReplyHeader->responseCode == ResponseCodes::OBEX_HTTP_CONTINUE
                    && !mOperationDone) {
                mParent.sendRequest(ObexHelper::OBEX_OPCODE_GET_FINAL, nullptr,
                        *mReplyHeader, mPrivateInput, false);
                // Regardless of the SRM state, wait for the response.
            }
            mOperationDone = true;
        } else if ((!inStream) && (!mOperationDone)) {
            // to deal with outputstream in get operation
            // part of the data may have been sent in continueOperation.

            bool more = true;

            if ((mPrivateOutput != nullptr) && (mPrivateOutput->size() <= 0)) {
                std::vector<uint8_t> headerArray =
                        ObexHelper::createHeader(*mRequestHeader, false);
                if ((int)headerArray.size() <= 0) {
                    more = false;
                }
            }

            if (mPrivateInput == nullptr) {
                mPrivateInput = new PrivateInputStream(*this);
            }
            if ((mPrivateOutput != nullptr) && (mPrivateOutput->size() <= 0)) {
                more = false;
            }

            mReplyHeader->responseCode = ResponseCodes::OBEX_HTTP_CONTINUE;
            while ((more) && (mReplyHeader->responseCode
                    == ResponseCodes::OBEX_HTTP_CONTINUE)) {
                more = sendRequest(ObexHelper::OBEX_OPCODE_GET);
            }
            sendRequest(ObexHelper::OBEX_OPCODE_GET_FINAL);
            //                parent.sendRequest(0x83, null, replyHeaders, privateInput);
            if (mReplyHeader->responseCode != ResponseCodes::OBEX_HTTP_CONTINUE) {
                mOperationDone = true;
            }
        }
    }
}

void ClientOperation::noBodyHeader() {
    mSendBodyHeader = false;
}

} // namespace cdroid
