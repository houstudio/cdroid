/*********************************************************************************
 * Port of javax.obex.Authenticator: the interface an application implements
 * to answer OBEX authentication challenges and responses. When a client or
 * server receives an authentication challenge or authentication response
 * header, onAuthenticationChallenge() or onAuthenticationResponse() is
 * called respectively by the session implementation (ObexSession).
 *
 * Authentication challenges: the application returns the user name (if
 * needed) and password via a PasswordAuthentication object. The password
 * itself is not sent; the 16-byte challenge is combined with the password
 * through MD5, and the digest is sent in the authentication response along
 * with the user name if provided.
 *
 * Authentication responses: onAuthenticationResponse() is invoked with the
 * user name received in the response header (nullptr when none was
 * provided) and must return the correct password, or nullptr to fail the
 * request without a password check (e.g. unknown user name). The
 * implementation then hashes password + challenge and compares against the
 * received digest; the connection is NOT closed on failure.
 *
 * Returned objects are owned by the caller and deleted when done (Java
 * relies on GC here; the C++ port hands over raw ownership).
 *********************************************************************************/
#ifndef __CDROID_BLUETOOTH_OBEX_AUTHENTICATOR_H__
#define __CDROID_BLUETOOTH_OBEX_AUTHENTICATOR_H__

#include <cstdint>
#include <string>
#include <vector>

#include <obex/passwordauthentication.h>

namespace cdroid {

class Authenticator {
public:
    virtual ~Authenticator() = default;

    /* Called when a client or a server receives an authentication challenge
     * header. It should respond to the challenge with a
     * PasswordAuthentication that contains the correct user name and
     * password for the challenge.
     * @param description the description of which user name and password
     * should be used; if no description is provided in the authentication
     * challenge or the description is encoded in an encoding scheme that
     * is not supported, an empty string will be provided
     * @param isUserIdRequired true if the user ID is required; false if
     * the user ID is not required
     * @param isFullAccess true if full access to the server will be
     * granted; false if read only access will be granted
     * @return a PasswordAuthentication object containing the user name and
     * password used for authentication (caller-owned); nullptr makes the
     * session drop the request instead of resending it */
    virtual PasswordAuthentication* onAuthenticationChallenge(const std::string& description,
            bool isUserIdRequired, bool isFullAccess) = 0;

    /* Called when a client or server receives an authentication response
     * header. This method will provide the user name and expect the
     * correct password to be returned.
     * @param userName the user name provided in the authentication
     * response; may be nullptr
     * @return the correct password for the user name provided (caller-
     * owned); if nullptr is returned then the authentication request
     * failed */
    virtual std::vector<uint8_t>* onAuthenticationResponse(
            const std::vector<uint8_t>* userName) = 0;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_AUTHENTICATOR_H__ */
