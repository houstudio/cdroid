/*********************************************************************************
 * Port of javax.obex.ServerOperation: the Operation a ServerSession hands
 * to the ServerRequestHandler for every PUT/GET request. It consumes the
 * request packets (reading the body into its PrivateInputStream), answers
 * each one with OBEX_HTTP_CONTINUE until the request is complete, and
 * streams the response back chunk by chunk through sendReply() — the
 * 0x48/0x49 body headers, the packet-size splitting of oversized header
 * sets (findHeaderEnd) and the Single Response Mode (SRM) state machine
 * included, verbatim from the original.
 *
 * Cross-file contracts:
 *  - The Java-public fields isAborted / requestHeader / replyHeader /
 *    finalBitSet stay public: ServerSession drives the PUT/GET reply flow
 *    through them (op.finalBitSet, mListener.onDelete(op.requestHeader,
 *    op.replyHeader), ...).
 *  - The streams returned by openInputStream()/openOutputStream() belong
 *    to this operation (operation.h ownership note); the Data* wrappers
 *    belong to the caller.
 *  - The empty std::string / std::vector stand for the Java null of
 *    mExceptionString / body values, exactly as in the other obex ports.
 *  - Java's synchronized sendReply()/continueOperation() map to the
 *    per-object monitor below — a recursive mutex, because a Java monitor
 *    is reentrant and continueOperation() holds it while sendReply()
 *    re-enters.
 *  - abort()/getResponseCode() always throw ("Called from a server"): the
 *    client side is the only side allowed to drive them.
 *********************************************************************************/
#ifndef __CDROID_BLUETOOTH_OBEX_SERVEROPERATION_H__
#define __CDROID_BLUETOOTH_OBEX_SERVEROPERATION_H__

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <obex/basestream.h>
#include <obex/headerset.h>
#include <obex/operation.h>

namespace cdroid {

class ObexPacket;
class ObexTransport;
class PrivateInputStream;
class PrivateOutputStream;
class ServerRequestHandler;
class ServerSession;

/**
 * This class implements the Operation interface for server side
 * connections.
 * <P>
 * <STRONG>Request Codes</STRONG> There are four different request codes
 * that are in this class. 0x02 is a PUT request that signals that the
 * request is not complete and requires an additional OBEX packet. 0x82 is
 * a PUT request that says that request is complete. In this case, the
 * server can begin sending the response. The 0x03 is a GET request that
 * signals that the request is not finished. When the server receives a
 * 0x83, the client is signaling the server that it is done with its
 * request.
 */
class ServerOperation final : public Operation, public BaseStream {
public:
    /* true once an ABORT request from the client was handled; the session
     * suppresses the error reply paths while set. */
    bool isAborted = false;

    /* The headers of the request being processed (filled by the packets
     * read in the constructor and in sendReply()). */
    HeaderSet requestHeader;

    /* The headers to send in the next reply. */
    HeaderSet replyHeader;

    /* true when the last request packet had the final bit set (0x82 PUT,
     * or a GET reply with OBEX_HTTP_OK). */
    bool finalBitSet = false;

    /**
     * Creates new ServerOperation. Reads the first request packet, feeds
     * any body headers into the operation's PrivateInputStream and keeps
     * replying OBEX_HTTP_CONTINUE until the request is complete (the SRM
     * rules can suppress those continues).
     * @param p the parent that created this object
     * @param in the input stream to read from
     * @param request the initial request that was received from the client
     * @param maxSize the max packet size that the client will accept
     * @param listen the listener that is responding to the request
     * @throws std::runtime_error if an IO error occurs (IOException in
     *         Java), or the request code is not a PUT/GET opcode
     */
    ServerOperation(ServerSession& p, InputStream& in, int request, int maxSize,
            ServerRequestHandler& listen);

    ~ServerOperation() override;

    /* true when the request carried a BODY/END_OF_BODY header so far. */
    bool isValidBody() const;

    /**
     * Determines if the operation should continue or should wait. If it
     * should continue, this method will continue the operation.
     * @param sendEmpty if <code>true</code> then this will continue the
     *        operation even if no headers will be sent; if
     *        <code>false</code> then this method will only continue the
     *        operation if there are headers to send
     * @param inStream if <code>true</code> the stream is input stream,
     *        otherwise output stream
     * @return <code>true</code> if the operation was completed;
     *         <code>false</code> if no operation took place
     */
    bool continueOperation(bool sendEmpty, bool inStream) override;

    /**
     * Sends a reply to the client. If the reply is a OBEX_HTTP_CONTINUE,
     * it will wait for a response from the client before ending unless
     * SRM is active.
     * @param type the response code to send back to the client
     * @return <code>true</code> if the final bit was not set on the reply;
     *         <code>false</code> if no reply was received because the
     *         operation ended, an abort was received, the final bit was
     *         set in the reply or SRM is active.
     * @throws std::runtime_error if an IO error occurs (IOException in
     *         Java)
     */
    bool sendReply(int type);

    /* --- Operation ------------------------------------------------------- */

    /* Always throws: an OBEX server never aborts its own operation. */
    void abort() override;

    /* The headers that have been received during the operation (a copy —
     * modifying it has no effect, as in Java). */
    HeaderSet getReceivedHeader() override;

    /* Copies the headers of <code>headers</code> into the next reply. */
    void sendHeaders(const HeaderSet& headers) override;

    /* Always throws: there is no response code on the server side. */
    int getResponseCode() override;

    /* Always empty (Java returns null). */
    std::string getEncoding() const override;

    /* The value specified in the OBEX Type header; empty when the header
     * was not included (Java null). */
    std::string getType() const override;

    /* The length specified by the OBEX Length header, or -1 when the
     * header was not included. */
    int64_t getLength() const override;

    int getMaxPacketSize() const override;

    int getHeaderLength() const override;

    /* See the ownership note in operation.h: raw streams are the
     * Operation's, the Data* wrappers are the caller's. */
    InputStream* openInputStream() override;
    DataInputStream* openDataInputStream() override;
    OutputStream* openOutputStream() override;
    DataOutputStream* openDataOutputStream() override;

    /* Closes the connection and ends the transaction. */
    void close() override;

    /* Suppresses the Body header of the replies (empty End-of-Body only). */
    void noBodyHeader() override;

    /* --- BaseStream ------------------------------------------------------- */

    /* Verifies that the connection is open and no exceptions should be
     * thrown. */
    void ensureOpen() override;

    /* Included to implement the BaseStream interface only; it does not do
     * anything on the server side since the operation of the Operation
     * object is not done until after the handler returns from its
     * method. */
    void ensureNotDone() override;

    /* Called when the output or input stream is closed; a no-op on the
     * server side, as in the original. */
    void streamClosed(bool inStream) override;

private:
    /* Parse headers and update member variables.
     * @return false for failing authentication — and an
     * OBEX_HTTP_UNAUTHORIZED response has been sent; else true. */
    bool handleObexPacket(const ObexPacket& packet);

    /* Update the request header set, and sniff on SRM headers to update
     * local state.
     * @return any bytes in a body/end-of-body header returned by
     *         ObexHelper.updateHeaderSet() */
    std::vector<uint8_t> updateRequestHeaders(const ObexPacket& packet);

    /* Call this only when a complete request has been received. */
    void checkForSrmWait(int headerId);

    /* Looks for an abort from the peer during a SRM transfer; any other
     * request is discarded silently, as per the GOEP specification. */
    void checkSrmRemoteAbort();

    /* Replies OBEX_HTTP_OK to an ABORT and marks the operation aborted;
     * throws ("Abort Received") so the caller unwinds. */
    void handleRemoteAbort();

    InputStream& mInput;

    ServerSession& mParent;

    int mMaxPacketLength;

    int mResponseSize;

    bool mClosed;

    bool mGetOperation;

    std::unique_ptr<PrivateInputStream> mPrivateInput;

    std::unique_ptr<PrivateOutputStream> mPrivateOutput;

    ObexTransport* mTransport;

    bool mPrivateOutputOpen;

    std::string mExceptionString;   /* empty = Java null */

    ServerRequestHandler& mListener;

    bool mRequestFinished;

    bool mHasBody;

    bool mSendBodyHeader = true;

    // Assume SRM disabled - needs to be explicit enabled by client
    bool mSrmEnabled = false;

    // A latch - when triggered, there is not way back ;-)
    bool mSrmActive = false;

    // Set to true when a SRM enable response have been send
    bool mSrmResponseSent = false;

    // keep waiting until final-bit is received in request to handle the
    // case where the SRM enable header is in a different OBEX packet than
    // the SRMP header.
    bool mSrmWaitingForRemote = true;

    // Why should we wait? - currently not exposed to apps.
    bool mSrmLocalWait = false;

    /* the object's monitor for Java's synchronized sendReply() /
     * continueOperation() (reentrant, like a Java monitor — see the class
     * banner) */
    mutable std::recursive_mutex mLock;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_SERVEROPERATION_H__ */
