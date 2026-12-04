/*********************************************************************************
 * Port of javax.obex.ServerRequestHandler: the event listener that responds
 * to OBEX requests made to the server. An application subclasses it and
 * hands it to a SessionNotifier / ServerSession; the session dispatches
 * every received request to the matching on*() method.
 *
 * The onConnect(), onSetPath(), onDelete(), onGet() and onPut() methods
 * may return any response code defined in the ResponseCodes class except
 * for OBEX_HTTP_CONTINUE. If OBEX_HTTP_CONTINUE or a value not defined in
 * the ResponseCodes class is returned, the server implementation sends an
 * OBEX_HTTP_INTERNAL_ERROR response to the client (ServerSession::
 * validateResponseCode()).
 *
 * Java nullability: the request/reply HeaderSets and the Operation are
 * documented "@param ... will never be null" and arrive as references;
 * the user name of onAuthenticationFailure() is nullable in Java
 * (no user id tag in the authentication response) and arrives as a
 * pointer, nullptr standing for the Java null — the authenticator.h
 * convention. Exceptions: IllegalArgumentException ->
 * std::invalid_argument.
 *
 * Header-only: every method body is the original's default (a constant,
 * an empty body or a field access); nothing to link.
 *********************************************************************************/
#ifndef __CDROID_BLUETOOTH_OBEX_SERVERREQUESTHANDLER_H__
#define __CDROID_BLUETOOTH_OBEX_SERVERREQUESTHANDLER_H__

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include <obex/responsecodes.h>

namespace cdroid {

class HeaderSet;
class Operation;

/**
 * The <code>ServerRequestHandler</code> class defines an event listener
 * that will respond to OBEX requests made to the server.
 * <P>
 * <STRONG>Connection ID and Target Headers</STRONG>
 * <P>
 * According to the IrOBEX specification, a packet may not contain a
 * Connection ID and Target header. Since the Connection ID header is
 * managed by the implementation, it will not send a Connection ID header,
 * if a Connection ID was specified, in a packet that has a Target header.
 * In other words, if an application adds a Target header to a
 * <code>HeaderSet</code> object used in an OBEX operation and a Connection
 * ID was specified, no Connection ID will be sent in the packet containing
 * the Target header.
 * <P>
 * <STRONG>CREATE-EMPTY Requests</STRONG>
 * <P>
 * A CREATE-EMPTY request allows clients to create empty objects on the
 * server. When a CREATE-EMPTY request is received, the <code>onPut()</code>
 * method will be called by the implementation. To differentiate between a
 * normal PUT request and a CREATE-EMPTY request, an application must open
 * the <code>InputStream</code> from the <code>Operation</code> object
 * passed to the <code>onPut()</code> method. For a PUT request, the
 * application will be able to read Body data from this
 * <code>InputStream</code>. For a CREATE-EMPTY request, there will be no
 * Body data to read. Therefore, a call to <code>InputStream.read()</code>
 * will return -1.
 */
class ServerRequestHandler {
public:
    virtual ~ServerRequestHandler() = default;

    /**
     * Sets the connection ID header to include in the reply packets.
     * @param connectionId the connection ID to use; -1 if no connection ID
     *        should be sent
     * @throws std::invalid_argument if <code>connectionId</code> is not in
     *         the range -1 to 2<sup>32</sup>-1 (IllegalArgumentException
     *         in Java)
     */
    void setConnectionId(int64_t connectionId) {
        if ((connectionId < -1) || (connectionId > 0xFFFFFFFFL)) {
            throw std::invalid_argument("Illegal Connection ID");
        }
        mConnectionId = connectionId;
    }

    /**
     * Retrieves the connection ID that is being used in the present
     * connection. This method will return -1 if no connection ID is being
     * used.
     * @return the connection id being used or -1 if no connection ID is
     *         being used
     */
    int64_t getConnectionId() const {
        return mConnectionId;
    }

    /**
     * Called when a CONNECT request is received.
     * <P>
     * If this method is not implemented by the class that extends this
     * class, <code>onConnect()</code> will always return an
     * <code>OBEX_HTTP_OK</code> response code.
     * <P>
     * The headers received in the request can be retrieved from the
     * <code>request</code> argument. The headers that should be sent in
     * the reply must be specified in the <code>reply</code> argument.
     * @param request contains the headers sent by the client
     * @param reply the headers that should be sent in the reply
     * @return a response code defined in <code>ResponseCodes</code> that
     *         will be returned to the client; if an invalid response code
     *         is provided, the <code>OBEX_HTTP_INTERNAL_ERROR</code>
     *         response code will be used
     */
    virtual int onConnect(HeaderSet& request, HeaderSet& reply) {
        (void)request;
        (void)reply;
        return ResponseCodes::OBEX_HTTP_OK;
    }

    /**
     * Called when a DISCONNECT request is received.
     * <P>
     * The headers received in the request can be retrieved from the
     * <code>request</code> argument. The headers that should be sent in
     * the reply must be specified in the <code>reply</code> argument.
     * @param request contains the headers sent by the client
     * @param reply the headers that should be sent in the reply
     */
    virtual void onDisconnect(HeaderSet& request, HeaderSet& reply) {
        (void)request;
        (void)reply;
    }

    /**
     * Called when a SETPATH request is received.
     * <P>
     * If this method is not implemented by the class that extends this
     * class, <code>onSetPath()</code> will always return an
     * <code>OBEX_HTTP_NOT_IMPLEMENTED</code> response code.
     * <P>
     * The headers received in the request can be retrieved from the
     * <code>request</code> argument. The headers that should be sent in
     * the reply must be specified in the <code>reply</code> argument.
     * @param request contains the headers sent by the client
     * @param reply the headers that should be sent in the reply
     * @param backup <code>true</code> if the client requests that the
     *        server back up one directory before changing to the path
     *        described by <code>name</code>; <code>false</code> to apply
     *        the request to the present path
     * @param create <code>true</code> if the path should be created if it
     *        does not already exist; <code>false</code> if the path should
     *        not be created if it does not exist and an error code should
     *        be returned
     * @return a response code defined in <code>ResponseCodes</code> that
     *         will be returned to the client; if an invalid response code
     *         is provided, the <code>OBEX_HTTP_INTERNAL_ERROR</code>
     *         response code will be used
     */
    virtual int onSetPath(HeaderSet& request, HeaderSet& reply, bool backup,
            bool create) {
        (void)request;
        (void)reply;
        (void)backup;
        (void)create;
        return ResponseCodes::OBEX_HTTP_NOT_IMPLEMENTED;
    }

    /**
     * Called when a DELETE request is received.
     * <P>
     * If this method is not implemented by the class that extends this
     * class, <code>onDelete()</code> will always return an
     * <code>OBEX_HTTP_NOT_IMPLEMENTED</code> response code.
     * <P>
     * The headers received in the request can be retrieved from the
     * <code>request</code> argument. The headers that should be sent in
     * the reply must be specified in the <code>reply</code> argument.
     * @param request contains the headers sent by the client
     * @param reply the headers that should be sent in the reply
     * @return a response code defined in <code>ResponseCodes</code> that
     *         will be returned to the client; if an invalid response code
     *         is provided, the <code>OBEX_HTTP_INTERNAL_ERROR</code>
     *         response code will be used
     */
    virtual int onDelete(HeaderSet& request, HeaderSet& reply) {
        (void)request;
        (void)reply;
        return ResponseCodes::OBEX_HTTP_NOT_IMPLEMENTED;
    }

    /**
     * Called when a ABORT request is received.
     */
    virtual int onAbort(HeaderSet& request, HeaderSet& reply) {
        (void)request;
        (void)reply;
        return ResponseCodes::OBEX_HTTP_NOT_IMPLEMENTED;
    }

    /**
     * Called when a PUT request is received.
     * <P>
     * If this method is not implemented by the class that extends this
     * class, <code>onPut()</code> will always return an
     * <code>OBEX_HTTP_NOT_IMPLEMENTED</code> response code.
     * <P>
     * If an ABORT request is received during the processing of a PUT
     * request, <code>operation</code> will be closed by the
     * implementation.
     * @param operation contains the headers sent by the client and allows
     *        new headers to be sent in the reply
     * @return a response code defined in <code>ResponseCodes</code> that
     *         will be returned to the client; if an invalid response code
     *         is provided, the <code>OBEX_HTTP_INTERNAL_ERROR</code>
     *         response code will be used
     *
     * LIFETIME (C++ port): the Operation is stack-allocated by
     * ServerSession::handlePutRequest and dies when onPut() returns.
     * A handler must NOT stash the Operation (or its streams) beyond
     * this call — Java's GC allowed it, the port does not.
     */
    virtual int onPut(Operation& operation) {
        (void)operation;
        return ResponseCodes::OBEX_HTTP_NOT_IMPLEMENTED;
    }

    /**
     * Called when a GET request is received.
     * <P>
     * If this method is not implemented by the class that extends this
     * class, <code>onGet()</code> will always return an
     * <code>OBEX_HTTP_NOT_IMPLEMENTED</code> response code.
     * <P>
     * If an ABORT request is received during the processing of a GET
     * request, <code>operation</code> will be closed by the
     * implementation.
     * @param operation contains the headers sent by the client and allows
     *        new headers to be sent in the reply
     * @return a response code defined in <code>ResponseCodes</code> that
     *         will be returned to the client; if an invalid response code
     *         is provided, the <code>OBEX_HTTP_INTERNAL_ERROR</code>
     *         response code will be used
     *
     * LIFETIME (C++ port): same as onPut() — the Operation is
     * stack-allocated by ServerSession::handleGetRequest and dies when
     * onGet() returns; do not stash it.
     */
    virtual int onGet(Operation& operation) {
        (void)operation;
        return ResponseCodes::OBEX_HTTP_NOT_IMPLEMENTED;
    }

    /**
     * Called when this object attempts to authenticate a client and the
     * authentication request fails because the response digest in the
     * authentication response header was wrong.
     * <P>
     * If this method is not implemented by the class that extends this
     * class, this method will do nothing.
     * @param userName the user name returned in the authentication
     *        response; nullptr if no user name was provided in the
     *        response (Java null)
     */
    virtual void onAuthenticationFailure(const std::vector<uint8_t>* userName) {
        (void)userName;
    }

    /**
     * Called by ServerSession to update the status of current transaction.
     * <P>
     * If this method is not implemented by the class that extends this
     * class, this method will do nothing.
     */
    virtual void updateStatus(const std::string& message) {
        (void)message;
    }

    /**
     * Called when session is closed.
     * <P>
     * If this method is not implemented by the class that extends this
     * class, this method will do nothing.
     */
    virtual void onClose() {
    }

    /**
     * Override to add Single Response Mode support - e.g. if the supplied
     * transport is l2cap.
     * @return True if SRM is supported, else False
     */
    virtual bool isSrmSupported() const {
        return false;
    }

protected:
    /* Creates a ServerRequestHandler. A connection ID of -1 implies there
     * is no connection ID (protected in the Java original: only a subclass
     * may instantiate it). */
    ServerRequestHandler()
        : mConnectionId(-1) {
    }

private:
    int64_t mConnectionId;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_SERVERREQUESTHANDLER_H__ */
