/*********************************************************************************
 * Port of javax.obex.ServerSession: the OBEX server side of one transport
 * connection. The constructor starts the request processing thread (Java:
 * new Thread(this).start()); run() reads one request opcode after another
 * and dispatches CONNECT/DISCONNECT/GET/PUT/SETPATH/ABORT to the matching
 * ServerRequestHandler callback, driving PUT/GET through a ServerOperation.
 *
 * Threading and lifetime:
 *  - The processing thread is detached when started (Java's Thread object
 *    is GC-managed and never joined). run() always ends with close(), so
 *    the thread exits once the transport does; delete the ServerSession
 *    only after that (i.e. after close() unblocked it), the same
 *    discipline the Java caller needed.
 *  - close() is the only synchronized method of the original; its monitor
 *    is the mutex below. The Java original races close() against the
 *    processing thread's unsynchronized stream reads (the NPEs that race
 *    produced were swallowed by run()'s catch) — the port keeps the same
 *    shape, with mClosed atomic so the loop's read of it is defined.
 *
 * Stream ownership: mInput/mOutput belong to the transport (obextransport.h)
 * and are only nulled out here, never freed — as in the Java original.
 *********************************************************************************/
#ifndef __CDROID_BLUETOOTH_OBEX_SERVERSESSION_H__
#define __CDROID_BLUETOOTH_OBEX_SERVERSESSION_H__

#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

#include <obex/basestream.h>
#include <obex/headerset.h>
#include <obex/obexsession.h>
#include <obex/obextransport.h>

namespace cdroid {

class ServerRequestHandler;

/**
 * This class in an implementation of the OBEX ServerSession.
 */
class ServerSession final : public ObexSession {
public:
    /**
     * Creates new ServerSession.
     * @param trans the connection to the client
     * @param handler the event listener that will process requests
     * @param auth the authenticator to use with this connection; nullptr
     *        = none
     * @throws std::runtime_error if an error occurred while opening the
     *         input and output streams (IOException in Java)
     */
    ServerSession(ObexTransport& trans, ServerRequestHandler& handler,
            Authenticator* auth);

    ~ServerSession() override;

    /**
     * Processes requests made to the server and forwards them to the
     * appropriate event listener (Runnable.run() of the original; called
     * on the processing thread started by the constructor).
     */
    void run();

    /**
     * Send standard response.
     * @param code the response code to send
     * @param header the headers to include in the response; nullptr sends
     *        a headerless response (the Java null argument)
     * @throws std::runtime_error if an IO error occurs
     */
    void sendResponse(int code, const std::vector<uint8_t>* header);

    /**
     * Closes the server session - in detail close I/O streams and the
     * underlying transport layer. Internal flag is also set so that later
     * attempt to read/write will throw an exception.
     */
    void close();

    /**
     * The connection to the client, or nullptr once the session closed.
     */
    ObexTransport* getTransport() const;

private:
    /**
     * Handles a ABORT request from a client: reads the rest of the
     * request, passes a request/reply HeaderSet pair to the handler's
     * onAbort() and sends the reply.
     * @throws std::runtime_error if an error occurred at the transport
     *         layer
     */
    void handleAbortRequest();

    /**
     * Handles a PUT request from a client through a ServerOperation (a
     * final-bit PUT without a body dispatches to onDelete() instead).
     * @param type the type of request received; either 0x02 or 0x82
     * @throws std::runtime_error if an error occurred at the transport
     *         layer
     */
    void handlePutRequest(int type);

    /**
     * Handles a GET request from a client through a ServerOperation.
     * @param type the type of request received; either 0x03 or 0x83
     * @throws std::runtime_error if an error occurred at the transport
     *         layer
     */
    void handleGetRequest(int type);

    /**
     * Handles a SETPATH request from a client: reads the rest of the
     * request, hands request/reply HeaderSets plus the backup/create flags
     * to the handler's onSetPath() and sends the reply.
     * @throws std::runtime_error if an error occurred at the transport
     *         layer
     */
    void handleSetPathRequest();

    /**
     * Handles a disconnect request from a client: reads the rest of the
     * request, hands request/reply HeaderSets to the handler's
     * onDisconnect() and sends the reply.
     * @throws std::runtime_error if an error occurred at the transport
     *         layer
     */
    void handleDisconnectRequest();

    /**
     * Handles a connect request from a client: reads the rest of the
     * request (negotiating the max packet length), hands request/reply
     * HeaderSets to the handler's onConnect() and sends the reply.
     * @throws std::runtime_error if an error occurred at the transport
     *         layer
     */
    void handleConnectRequest();

    /**
     * Verifies that the response code is valid. If it is not valid, it
     * will return the <code>OBEX_HTTP_INTERNAL_ERROR</code> response
     * code.
     * @param code the response code to check
     * @return the valid response code or
     *         <code>OBEX_HTTP_INTERNAL_ERROR</code> if <code>code</code>
     *         is not valid
     */
    int validateResponseCode(int code) const;

    ObexTransport* mTransport;

    InputStream* mInput;

    OutputStream* mOutput;

    ServerRequestHandler* mListener;

    std::thread mProcessThread;

    int mMaxPacketLength;

    /* Java: plain boolean; atomic here so the processing thread's loop
     * condition (unsynchronized in the original too) is not a data race
     * against synchronized close(). */
    std::atomic<bool> mClosed;

    /* the object's monitor for Java's synchronized close() */
    std::mutex mLock;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_SERVERSESSION_H__ */
