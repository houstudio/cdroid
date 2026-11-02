/*********************************************************************************
 * Port of javax.obex.ClientSession: the OBEX client side of a connection —
 * sends the initial CONNECT and the session-level requests (SETPATH,
 * DISCONNECT), and creates the Operation objects that carry PUT/GET
 * (ClientOperation). Faithful to the AOSP original: the same request
 * state latch (only one OBEX request may be in flight per session), the
 * same connect-time max-packet-size negotiation (lower of the peer's
 * offer, MAX_CLIENT_PACKET_SIZE and the transport limit), the same
 * authentication retry (an UNAUTHORIZED reply with a challenge re-sends
 * the request carrying the authentication response header) and the same
 * SRM gating (enabled only when the local transport supports it and the
 * peer agreed).
 *
 * Cross-file contracts (Java -> C++ seams already fixed by the prior stages):
 *  - The transport streams (mInput/mOutput) belong to the ObexTransport
 *    (see obextransport.h): close() closes them, the session never frees
 *    them. The transport itself is borrowed (Java reference) and must
 *    outlive the session.
 *  - Java byte[] nullability maps to pointers for parameters
 *    (HeaderSet* header) and to the empty vector for the wire fields
 *    (HeaderSet::nonce / mConnectionID / mAuthChall / mAuthResp).
 *  - get()/put() return a caller-owned Operation (new ClientOperation);
 *    delete it when done — Java relied on GC. Operations must not outlive
 *    this session (ClientOperation keeps a reference to it).
 *  - delete() is spelled delete_() here: "delete" is a C++ keyword.
 *  - IOException -> std::runtime_error, IllegalArgumentException ->
 *    std::invalid_argument.
 *  - The Java synchronized methods (ensureOpen, setRequestActive,
 *    setRequestInactive and the synchronized(this) block in disconnect())
 *    map to one recursive per-object mutex (recursive because Java
 *    monitors are reentrant: disconnect() holds it across
 *    setRequestInactive()).
 *********************************************************************************/
#ifndef __CDROID_BLUETOOTH_OBEX_CLIENTSESSION_H__
#define __CDROID_BLUETOOTH_OBEX_CLIENTSESSION_H__

#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <vector>

#include <obex/basestream.h>
#include <obex/obexhelper.h>
#include <obex/obexsession.h>

namespace cdroid {

class ClientOperation;
class Operation;
class PrivateInputStream;

/**
 * This class is an implementation of the OBEX ClientSession. @hide
 */
class ClientSession final : public ObexSession {
public:
    /**
     * Creates a ClientSession over the transport given; the transport's
     * SRM support decides whether Single Response Mode is requested.
     * @param trans The transport to use for OBEX transactions
     * @throws std::runtime_error if it occurs while opening the transport
     *         streams (IOException in Java)
     */
    explicit ClientSession(ObexTransport& trans);

    /**
     * Creates a ClientSession over the transport given.
     * @param trans The transport to use for OBEX transactions
     * @param supportsSrm True if Single Response Mode should be used, e.g.
     *        if the supplied transport is a TCP or l2cap channel
     * @throws std::runtime_error if it occurs while opening the transport
     *         streams (IOException in Java)
     */
    ClientSession(ObexTransport& trans, bool supportsSrm);

    ClientSession(const ClientSession&) = delete;
    ClientSession& operator=(const ClientSession&) = delete;

    /**
     * Performs the OBEX CONNECT handshake with the server.
     * @param header the headers to send in the CONNECT request, or nullptr
     *        for none
     * @return the reply headers (a copy), with the response code set
     * @throws std::runtime_error if the session is closed, already
     *         connected, or an IO error occurs
     */
    HeaderSet connect(HeaderSet* header);

    /**
     * Starts a GET operation: the returned Operation exchanges the request
     * headers and the body with the server (caller-owned).
     * @param header the headers to send in the request, or nullptr for none
     * @throws std::runtime_error if not connected to the server
     */
    Operation* get(HeaderSet* header);

    /**
     * 0xCB Connection Id: an identifier used for OBEX connection
     * multiplexing.
     * @throws std::invalid_argument if the id is not in 0..0xFFFFFFFF
     */
    void setConnectionID(int64_t id);

    /* Java name: delete — a C++ keyword. Performs the OBEX DELETE request:
     * a PUT with no body, whose reply headers are returned. */
    HeaderSet delete_(HeaderSet* header);

    /**
     * Sends the OBEX DISCONNECT request and marks the session
     * disconnected. The reply's response code and headers are ignored, as
     * in the original.
     * @throws std::runtime_error if not connected to the server
     */
    HeaderSet disconnect(HeaderSet* header);

    /* The connection id set with setConnectionID(), or -1 when none. */
    int64_t getConnectionID() const;

    /**
     * Starts a PUT operation: the returned Operation exchanges the request
     * headers and the body with the server (caller-owned).
     * @param header the headers to send in the request, or nullptr for none
     * @throws std::runtime_error if not connected to the server
     */
    Operation* put(HeaderSet* header);

    /**
     * Sets the Authenticator that answers authentication challenges and
     * verifies authentication responses. The authenticator is borrowed and
     * must outlive the session.
     * @throws std::runtime_error if auth is nullptr (IOException in Java)
     */
    void setAuthenticator(Authenticator* auth);

    /**
     * Performs the OBEX SETPATH request.
     * @param header the headers to send in the request, or nullptr for none
     * @param backup true to move one directory up
     * @param create true to create missing path elements
     * @return the reply headers (a copy), with the response code set
     * @throws std::runtime_error if not connected to the server
     */
    HeaderSet setPath(HeaderSet* header, bool backup, bool create);

    /**
     * Verifies that the connection is open.
     * @throws std::runtime_error if the connection is closed
     */
    void ensureOpen();

    /* Set request inactive. Allows Put and get operation objects to tell
     * this object when they are done. (Package-private in Java;
     * ClientOperation is the in-package caller.) */
    void setRequestInactive();

    /**
     * Sends a standard request to the server, waits for the reply and
     * updates the header set object provided. If any authentication
     * headers (i.e. authentication challenge or authentication response)
     * are received, they will be processed; an UNAUTHORIZED reply with a
     * challenge whose handling succeeds re-sends the request carrying the
     * authentication response header.
     * @param opCode the type of request to send to the server
     * @param head the headers to send, or nullptr for none
     * @param header the header object to update with the response
     * @param privateInput the input stream used by the Operation object;
     *        nullptr if this is called on a CONNECT, SETPATH or DISCONNECT
     * @param srmActive true while a SRM operation is in flight (the
     *        continue replies are then skipped, exactly as the original)
     * @return true if the operation completed successfully; false if an
     *         authentication response failed to pass
     * @throws std::runtime_error if an IO error occurs
     */
    bool sendRequest(int opCode, const std::vector<uint8_t>* head, HeaderSet& header,
            PrivateInputStream* privateInput, bool srmActive);

    /* Closes the session's streams (the transport owns them and releases
     * them). */
    void close();

    /* True when the local side supports Single Response Mode. */
    bool isSrmSupported() const;

private:
    /* Set request to active.
     * @throws std::runtime_error if already active */
    void setRequestActive();

    bool mOpen = false;

    // Determines if an OBEX layer connection has been established
    bool mObexConnected = false;

    /* The 4-byte connection id; empty = Java null. */
    std::vector<uint8_t> mConnectionId;

    /*
     * The max packet size must be at least 255 according to the OBEX
     * specification.
     */
    int mMaxTxPacketSize = ObexHelper::LOWER_LIMIT_MAX_PACKET_SIZE;

    bool mRequestActive = false;

    /* The transport streams; owned by the transport, closed by close(). */
    InputStream* mInput;
    OutputStream* mOutput;

    const bool mLocalSrmSupported;

    /* Borrowed, as in Java (a reference member kept as the ctor's). */
    ObexTransport& mTransport;

    /* The object's monitor, for the Java synchronized methods (recursive,
     * like a Java monitor — see the class banner). */
    mutable std::recursive_mutex mLock;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_CLIENTSESSION_H__ */
