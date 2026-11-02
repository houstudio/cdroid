/*********************************************************************************
 * Port of javax.obex.PasswordAuthentication: holds a user name and password
 * combination for the OBEX authentication handshake. The constructor deep
 * copies both arrays (the Java original clones them too), so the caller's
 * buffers may go away afterwards.
 *
 * Nullability is load-bearing in the protocol: ObexSession omits the user
 * id tag entirely when none was provided (38+n vs 36 byte auth response),
 * so the absent user name is a null pointer, not an empty vector — getUserName()
 * returning nullptr is the Java getUserName() == null check.
 *********************************************************************************/
#ifndef __CDROID_BLUETOOTH_OBEX_PASSWORDAUTHENTICATION_H__
#define __CDROID_BLUETOOTH_OBEX_PASSWORDAUTHENTICATION_H__

#include <cstdint>
#include <vector>

namespace cdroid {

class PasswordAuthentication {
public:
    /* Creates a new PasswordAuthentication with the user name and password
     * provided.
     * @param userName the user name to include; this may be nullptr
     * @param password the password to include in the response */
    PasswordAuthentication(const std::vector<uint8_t>* userName,
            const std::vector<uint8_t>& password)
        : mUserName(userName ? new std::vector<uint8_t>(*userName) : nullptr),
          mPassword(password) {
    }

    PasswordAuthentication(const PasswordAuthentication& other)
        : mUserName(other.mUserName ? new std::vector<uint8_t>(*other.mUserName) : nullptr),
          mPassword(other.mPassword) {
    }

    PasswordAuthentication& operator=(const PasswordAuthentication& other) {
        if (this != &other) {
            delete mUserName;
            mUserName = other.mUserName ? new std::vector<uint8_t>(*other.mUserName) : nullptr;
            mPassword = other.mPassword;
        }
        return *this;
    }

    ~PasswordAuthentication() {
        delete mUserName;
    }

    /* Retrieves the user name that was specified in the constructor. The
     * user name may be nullptr.
     * @return the user name, or nullptr when none was provided */
    const std::vector<uint8_t>* getUserName() const {
        return mUserName;
    }

    /* Retrieves the password.
     * @return the password (never absent: the Java constructor rejects a
     * null one, which a reference parameter expresses) */
    const std::vector<uint8_t>& getPassword() const {
        return mPassword;
    }

private:
    /* Nullptr when no user name was provided (Java's null byte[]). */
    std::vector<uint8_t>* mUserName;

    /* Final in the Java original; non-const here only so the deep-copying
     * assignment above compiles. */
    std::vector<uint8_t> mPassword;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_PASSWORDAUTHENTICATION_H__ */
