#ifndef __CDROID_BLUETOOTH_OBEX_SESSIONNOTIFIER_H__
#define __CDROID_BLUETOOTH_OBEX_SESSIONNOTIFIER_H__

namespace cdroid {

class ObexSession;
class ServerRequestHandler;
class Authenticator;

/**
 * Port of javax.obex.SessionNotifier: a connection notifier for
 * server-side OBEX connections. Once created, acceptAndOpen() listens
 * for a transport-layer connection; when one arrives it returns the
 * server-side ObexSession for it (the caller owns the returned session)
 * and hands the client's requests to the ServerRequestHandler.
 * IOException maps to std::runtime_error.
 */
class SessionNotifier {
public:
    virtual ~SessionNotifier() = default;

    /* Waits for a transport connection; handler responds to the client's
     * OBEX requests. No authenticator is associated with the connection,
     * so it is implementation dependent how authentication
     * challenge/response headers are handled.
     * Java throws NullPointerException on a null handler, hence the
     * reference. */
    virtual ObexSession* acceptAndOpen(ServerRequestHandler& handler) = 0;

    /* Same, with the Authenticator used to respond to authentication
     * challenge and response headers; a null auth means none is used. */
    virtual ObexSession* acceptAndOpen(ServerRequestHandler& handler,
                                       Authenticator* auth) = 0;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_SESSIONNOTIFIER_H__ */
