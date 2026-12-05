/*********************************************************************************
 * Port of javax.obex.ClientOperation: the Operation a ClientSession creates
 * for a PUT or a GET — the request/response exchange of the OBEX packets
 * that carry the headers and the body. The chunking is the original's:
 * 0x48 (BODY) partial packets while the negotiated packet size fills, the
 * 0x49 (End of Body) header once the private output stream closed and the
 * final bit rides the last request; multi-packet header blocks are split
 * on header boundaries by ObexHelper::findHeaderEnd(). SRM (Single
 * Response Mode) is negotiated per operation: requested when the local
 * transport supports it, latched active once the server agreed and no
 * SRMP "wait" is pending — while active, the 0x90 continue replies are
 * skipped.
 *
 * Lifetime: the object borrows its parent ClientSession, which must
 * outlive it, and owns the two HeaderSets and the private streams it
 * handed out (see Operation's stream ownership note in operation.h) —
 * the destructor frees them (Java relied on GC).
 *
 * Cross-file contracts:
 *  - Java's untyped setHeader(int, Object)/Object getHeader(int) moves a
 *    header value between HeaderSets by its runtime type; the port probes
 *    the typed getHeader() overloads (a family mismatch throws
 *    std::invalid_argument, standing in for the Java cast that could not
 *    fail) — see copyHeader() in clientoperation.cc.
 *  - mExceptionMessage keeps the empty string for the Java null.
 *  - The Java synchronized methods (abort, getResponseCode,
 *    startProcessing, continueOperation) map to one recursive per-object
 *    mutex (recursive because Java monitors are reentrant: getResponseCode
 *    holds it across startProcessing, and the header-split path of
 *    sendRequest holds it across abort()).
 *********************************************************************************/
#ifndef __CDROID_BLUETOOTH_OBEX_CLIENTOPERATION_H__
#define __CDROID_BLUETOOTH_OBEX_CLIENTOPERATION_H__

#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

#include <obex/basestream.h>
#include <obex/headerset.h>
#include <obex/operation.h>

namespace cdroid {

class ClientSession;
class PrivateInputStream;
class PrivateOutputStream;

/**
 * This class implements the <code>Operation</code> interface. It will read
 * and write data via puts and gets. @hide
 */
class ClientOperation final : public Operation, public BaseStream {
public:
    /**
     * Creates a new ClientOperation to read and write data to a server.
     * @param maxSize the maximum packet size
     * @param p the parent to this object
     * @param header the header to set in the initial request (borrowed —
     *        the values are copied into the request HeaderSet, as in Java)
     * @param type true if this is a get request; false if this is a put
     *        request
     */
    ClientOperation(int maxSize, ClientSession& p, HeaderSet& header, bool type);

    /* Frees the request/reply HeaderSets and the private streams (the
     * streams belong to this operation per operation.h). */
    ~ClientOperation() override;

    ClientOperation(const ClientOperation&) = delete;
    ClientOperation& operator=(const ClientOperation&) = delete;

    /**
     * Allows to set a flag which will force GET to be always sent as a
     * single packet request with the final flag set. This is to improve
     * compatibility with some profiles, i.e. PBAP, which require requests
     * to be sent this way.
     */
    void setGetFinalFlag(bool flag);

    /**
     * Sends an ABORT message to the server. By calling this method, the
     * corresponding input and output streams will be closed along with
     * this object.
     * @throws std::runtime_error if the transaction has already ended or
     *         if an OBEX server called this method
     */
    void abort() override;

    /**
     * Retrieves the response code retrieved from the server. Response
     * codes are defined in the <code>ResponseCodes</code> class.
     * @return the response code retrieved from the server
     * @throws std::runtime_error if an error occurred in the transport
     *         layer during the transaction
     */
    int getResponseCode() override;

    /* Always the empty string (Java returns null). */
    std::string getEncoding() const override;

    /**
     * Returns the type of content that the resource connected to is
     * providing. E.g. if the connection is via HTTP, then the value of the
     * content-type header field is returned.
     * @return the content type of the resource that the URL references,
     *         or the empty string if not known (Java null)
     */
    std::string getType() const override;

    /**
     * Returns the length of the content which is being provided. E.g. if
     * the connection is via HTTP, then the value of the content-length
     * header field is returned.
     * @return the content length of the resource that this connection's
     *         URL references, or -1 if the content length is not known
     */
    int64_t getLength() const override;

    /**
     * Open and return an input stream for a connection.
     * @return an input stream (owned by this operation)
     * @throws std::runtime_error if an I/O error occurs
     */
    InputStream* openInputStream() override;

    /**
     * Open and return a data input stream for a connection.
     * @return a data input stream (caller-owned wrapper over the
     *         operation's input stream)
     * @throws std::runtime_error if an I/O error occurs
     */
    DataInputStream* openDataInputStream() override;

    /**
     * Open and return an output stream for a connection.
     * @return an output stream (owned by this operation)
     * @throws std::runtime_error if an I/O error occurs
     */
    OutputStream* openOutputStream() override;

    /* The payload bytes that fit into one packet after the headers. */
    int getMaxPacketSize() const override;

    /* The size of the serialized request headers (OPP may need it). */
    int getHeaderLength() const override;

    /**
     * Open and return a data output stream for a connection.
     * @return a data output stream (caller-owned wrapper over the
     *         operation's output stream)
     * @throws std::runtime_error if an I/O error occurs
     */
    DataOutputStream* openDataOutputStream() override;

    /**
     * Closes the connection and ends the transaction.
     * @throws std::runtime_error if the operation has already ended or is
     *         closed
     */
    void close() override;

    /**
     * Returns the headers that have been received during the operation (a
     * copy — modifying it has no effect on the headers that are sent or
     * retrieved).
     * @return the headers received during this <code>Operation</code>
     * @throws std::runtime_error if this <code>Operation</code> has been
     *         closed
     */
    HeaderSet getReceivedHeader() override;

    /**
     * Specifies the headers that should be sent in the next OBEX message
     * that is sent.
     * @param headers the headers to send in the next message
     * @throws std::runtime_error if this <code>Operation</code> has been
     *         closed or the transaction has ended and no further messages
     *         will be exchanged
     */
    void sendHeaders(const HeaderSet& headers) override;

    /* Verifies that additional information may be sent. In other words,
     * the operation is not done.
     * @throws std::runtime_error if the operation is completed */
    void ensureNotDone() override;

    /* Verifies that the connection is open and no exceptions should be
     * thrown.
     * @throws std::runtime_error if an exception needs to be thrown */
    void ensureOpen() override;

    /**
     * Continues the operation since there is no data to read.
     * @param sendEmpty true if the operation should send an empty packet
     *        or not send anything if there is no data to send (the Java
     *        body never consults it; neither does this port)
     * @param inStream true if the stream is input stream or is output
     *        stream
     * @return true if the operation was completed; false if no operation
     *         took place
     * @throws std::runtime_error if an IO error occurs
     */
    bool continueOperation(bool sendEmpty, bool inStream) override;

    /* Called when the output or input stream is closed.
     * @param inStream true if the input stream is closed; false if the
     *        output stream is closed
     * @throws std::runtime_error if an IO error occurs */
    void streamClosed(bool inStream) override;

    /* Suppresses the (empty) Body header of the first request packet. */
    void noBodyHeader() override;

private:
    /* Verifies that the connection is open and the proper data has been
     * read.
     * @throws std::runtime_error if an IO error occurs */
    void validateConnection();

    /**
     * Sends a request to the server of the specified type. This function
     * will enable SRM and set SRM active if the server response allows
     * this.
     * @param opCode the request code to send to the server
     * @return true if there is more data to send; false if there is no
     *         more data to send
     * @throws std::runtime_error if an IO error occurs
     */
    bool sendRequest(int opCode);

    /* Latches the SRM state from the reply headers (see the class banner). */
    void checkForSrm();

    /**
     * This method starts the processing of the results. It will send the
     * initial request. If the response takes more than one packet, more
     * requests are issued to handle the additional data.
     * @throws std::runtime_error if an IO error occurs
     */
    void startProcessing();

    ClientSession& mParent;

    bool mInputOpen;

    PrivateInputStream* mPrivateInput;

    bool mPrivateInputOpen;

    PrivateOutputStream* mPrivateOutput;

    bool mPrivateOutputOpen;

    /* The pending abort/abort reason; the empty string is the Java null
     * (a thrown message is never empty). */
    std::string mExceptionMessage;

    int mMaxPacketSize;

    bool mOperationDone;

    bool mGetOperation;

    bool mGetFinalFlag;

    HeaderSet* mRequestHeader;

    HeaderSet* mReplyHeader;

    bool mEndOfBodySent;

    bool mSendBodyHeader = true;

    // A latch - when triggered, there is no way back ;-)
    bool mSrmActive = false;

    // Assume SRM disabled - until support is confirmed by the server
    bool mSrmEnabled = false;

    // keep waiting until the final bit is received in the request to
    // handle the case where the SRM enable header is in a different OBEX
    // packet than the SRMP header.
    bool mSrmWaitingForRemote = true;

    /* The object's monitor, for the Java synchronized methods (recursive,
     * like a Java monitor — see the class banner). */
    mutable std::recursive_mutex mLock;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_CLIENTOPERATION_H__ */
