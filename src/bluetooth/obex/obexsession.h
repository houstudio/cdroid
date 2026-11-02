#ifndef __CDROID_BLUETOOTH_OBEX_OBEXSESSION_H__
#define __CDROID_BLUETOOTH_OBEX_OBEXSESSION_H__

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <obex/authenticator.h>
#include <obex/headerset.h>
#include <obex/obexhelper.h>
#include <obex/passwordauthentication.h>

namespace cdroid {

/**
 * Port of javax.obex.ObexSession: characterizes the term "OBEX
 * Connection" as defined in the IrDA Object Exchange Protocol v1.2 —
 * either the server-side or the client-side view of a connection
 * established by the server accepting a client issued CONNECT. Common
 * super class of ClientSession and ServerSession.
 *
 * Cross-file contracts assumed here (Java byte[] -> std::vector<uint8_t>):
 *  - HeaderSet exposes the Java-public fields mAuthChall / mAuthResp.
 *  - ObexHelper::getTagValue() returns an empty vector where Java
 *    returns null (tag absent); an empty result is therefore treated as
 *    the Java null checks treat it.
 *  - Authenticator results are caller-owned (see authenticator.h) and
 *    deleted here once consumed.
 *  - PasswordAuthentication::getPassword() returns a non-null password
 *    by const reference (the Java constructor rejects null); the Java
 *    password == null check below is unreachable and is not ported.
 *    getUserName() returns a pointer (null = no user name).
 */
class ObexSession {
public:
    virtual ~ObexSession() = default;

    /* Called when an authentication challenge header was received; the
     * authenticator handles it and the response header is written back
     * into header.mAuthResp. Returns true if the last request should be
     * resent, false if it should not. */
    bool handleAuthChall(HeaderSet& header);

    /* Called when an authentication response header was received;
     * verifies it against the challenge digest this session sent.
     * Returns true if the response passed, false if it failed. */
    bool handleAuthResp(const std::vector<uint8_t>& authResp);

protected:
    Authenticator* mAuthenticator = nullptr;   /* null = none (Java default) */

    /* The 16-byte nonce this session challenged the peer with; set by
     * the subclass when it sends an authentication challenge. */
    std::vector<uint8_t> mChallengeDigest;

private:
    /* True when `tag` has an entry in the auth TLV blob. Java's
     * getTagValue returns null for absent vs byte[0] for present-empty;
     * the port's vector collapses both, so presence is probed separately
     * wherever the Java control flow depends on the distinction. */
    static bool tagPresent(uint8_t tag, const std::vector<uint8_t>& tlv) {
        size_t i = 0;
        while (i + 2 <= tlv.size()) {
            if (tlv[i] == tag) return true;
            i += 2 + tlv[i + 1];
        }
        return false;
    }

    /* System.arraycopy equivalent, bounds-checked like the original
     * (Java ArrayIndexOutOfBoundsException -> std::out_of_range). */
    static void arraycopy(const std::vector<uint8_t>& src, int srcPos,
                          std::vector<uint8_t>& dst, int dstPos, int length) {
        if (length < 0 || srcPos < 0 || dstPos < 0
                || (size_t)(srcPos + length) > src.size()
                || (size_t)(dstPos + length) > dst.size()) {
            throw std::out_of_range("index outof bound");
        }
        if (length > 0) {
            std::copy(src.begin() + srcPos, src.begin() + srcPos + length,
                      dst.begin() + dstPos);
        }
    }

    /* Java: new String(bytes, "ISO8859_1") — every byte is one code
     * point 0x00..0xFF; cdroid strings are UTF-8, so bytes >= 0x80 are
     * widened to their two-byte UTF-8 form. */
    static std::string decodeIso8859_1(const std::vector<uint8_t>& bytes) {
        std::string out;
        out.reserve(bytes.size());
        for (uint8_t b : bytes) {
            if (b < 0x80) {
                out.push_back((char)b);
            } else {
                out.push_back((char)(0xC0 | (b >> 6)));
                out.push_back((char)(0x80 | (b & 0x3F)));
            }
        }
        return out;
    }
};

inline bool ObexSession::handleAuthChall(HeaderSet& header) {
    if (mAuthenticator == nullptr) {
        return false;
    }

    /*
     * An authentication challenge is made up of one required and two
     * optional tag length value triplets. The tag 0x00 is required to be
     * in the authentication challenge and it represents the challenge
     * digest that was received. The tag 0x01 is the options tag. This
     * tag tracks if user ID is required and if full access will be
     * granted. The tag 0x02 is the realm, which provides a description
     * of which user name and password to use.
     */
    std::vector<uint8_t> challenge =
            ObexHelper::getTagValue((uint8_t)0x00, header.mAuthChall);
    std::vector<uint8_t> option =
            ObexHelper::getTagValue((uint8_t)0x01, header.mAuthChall);
    std::vector<uint8_t> description =
            ObexHelper::getTagValue((uint8_t)0x02, header.mAuthChall);

    std::string realm;   /* Java null = no realm in the challenge */
    /* Presence, not emptiness, gates the block: a present-but-empty 0x02
     * tag makes Java take `new byte[length - 1]` = new byte[-1] →
     * NegativeArraySizeException; the port mirrors that throw instead of
     * continuing gracefully (review: control-flow divergence). */
    if (tagPresent((uint8_t)0x02, header.mAuthChall)) {
        if (description.empty()) {
            throw std::runtime_error("auth challenge realm tag present but empty"
                    " (Java NegativeArraySizeException)");
        }
        std::vector<uint8_t> realmString(description.size() - 1);
        arraycopy(description, 1, realmString, 0, (int)realmString.size());

        switch (description[0] & 0xFF) {
            case ObexHelper::OBEX_AUTH_REALM_CHARSET_ASCII:
                // ASCII encoding
                // Fall through
            case ObexHelper::OBEX_AUTH_REALM_CHARSET_ISO_8859_1:
                // ISO-8859-1 encoding
                realm = decodeIso8859_1(realmString);
                break;

            case ObexHelper::OBEX_AUTH_REALM_CHARSET_UNICODE:
                // UNICODE encoding
                realm = ObexHelper::convertToUnicode(realmString, false);
                break;

            default:
                throw std::runtime_error("Unsupported Encoding Scheme");
        }
    }

    bool isUserIDRequired = false;
    bool isFullAccess = true;
    /* Same presence rule: a present-but-empty 0x01 tag dies on option[0]
     * in Java (AIOOBE); .at() mirrors that as std::out_of_range. */
    if (tagPresent((uint8_t)0x01, header.mAuthChall)) {
        if ((option.at(0) & 0x01) != 0) {
            isUserIDRequired = true;
        }

        if ((option.at(0) & 0x02) != 0) {
            isFullAccess = false;
        }
    }

    PasswordAuthentication* result = nullptr;
    header.mAuthChall.clear();   /* Java: header.mAuthChall = null */

    try {
        result = mAuthenticator->onAuthenticationChallenge(realm, isUserIDRequired,
                                                           isFullAccess);
    } catch (...) {
        if (ObexHelper::VDBG) {
            std::fprintf(stderr, "ObexSession: Exception occured - returning false\n");
        }
        return false;
    }

    /*
     * If no password is provided then we do not resend the request
     */
    if (result == nullptr) {
        return false;
    }

    const std::vector<uint8_t>& password = result->getPassword();

    const std::vector<uint8_t>* userName = result->getUserName();

    /*
     * Create the authentication response header. It includes 1 required
     * and 2 optional tag length value triples. The required triple has a
     * tag of 0x00 and is the response digest. The first optional tag is
     * 0x01 and represents the user ID. If no user ID is provided, then
     * no user ID will be sent. The second optional tag is 0x02 and is
     * the challenge that was received. This will always be sent
     */
    if (userName != nullptr) {
        header.mAuthResp.resize(38 + userName->size());
        header.mAuthResp[36] = (uint8_t)0x01;
        header.mAuthResp[37] = (uint8_t)userName->size();
        arraycopy(*userName, 0, header.mAuthResp, 38, (int)userName->size());
    } else {
        header.mAuthResp.resize(36);
    }

    // Create the secret String
    std::vector<uint8_t> digest(challenge.size() + password.size() + 1);
    arraycopy(challenge, 0, digest, 0, (int)challenge.size());
    // Insert colon between challenge and password
    digest[challenge.size()] = (uint8_t)0x3A;
    arraycopy(password, 0, digest, (int)challenge.size() + 1, (int)password.size());

    /* result was caller-owned (authenticator.h) and is fully consumed */
    delete result;

    // Add the Response Digest
    header.mAuthResp[0] = (uint8_t)0x00;
    header.mAuthResp[1] = (uint8_t)0x10;

    arraycopy(ObexHelper::computeMd5Hash(digest), 0, header.mAuthResp, 2, 16);

    // Add the challenge
    header.mAuthResp[18] = (uint8_t)0x02;
    header.mAuthResp[19] = (uint8_t)0x10;
    arraycopy(challenge, 0, header.mAuthResp, 20, 16);

    return true;
}

inline bool ObexSession::handleAuthResp(const std::vector<uint8_t>& authResp) {
    if (mAuthenticator == nullptr) {
        return false;
    }
    // get the correct password from the application; an absent user-id
    // tag (Java's null byte[]) is passed as nullptr
    std::vector<uint8_t> userName = ObexHelper::getTagValue((uint8_t)0x01, authResp);
    /* Caller-owned result (authenticator.h); owned here so a throwing
     * arraycopy below (short mChallengeDigest) cannot leak it — Java
     * survived the same path by GC (review: LSan-proven leak). */
    std::unique_ptr<std::vector<uint8_t>> correctPassword(
            mAuthenticator->onAuthenticationResponse(userName.empty() ? nullptr : &userName));
    if (correctPassword == nullptr) {
        return false;
    }

    /* Deliberate divergence from AOSP: handleAuthResp there omits the ':'
     * separator its own handleAuthChall inserts (0x3A) before hashing, so
     * stock MD5 digest auth rejects correct credentials — verified both in
     * the frozen android-12 reference (frameworks/base/obex,
     * ObexSession.java:207-209) and in today's maintained successor
     * (external/obex, com.android.obex, AOSP main checked 2026-11; never
     * fixed upstream). The client formula is the IrOBEX spec one; match it
     * here so correct credentials pass. */
    std::vector<uint8_t> temp(correctPassword->size() + 17);

    arraycopy(mChallengeDigest, 0, temp, 0, 16);
    temp[16] = (uint8_t)0x3A;
    arraycopy(*correctPassword, 0, temp, 17, (int)correctPassword->size());

    std::vector<uint8_t> correctResponse = ObexHelper::computeMd5Hash(temp);
    std::vector<uint8_t> actualResponse =
            ObexHelper::getTagValue((uint8_t)0x00, authResp);

    /* the password was consumed above; the unique_ptr frees it on every path */

    // compare the MD5 hash array. .at() throws std::out_of_range where
    // Java dies on a null/short response (NPE / ArrayIndexOutOfBounds).
    for (int i = 0; i < 16; i++) {
        if (correctResponse.at(i) != actualResponse.at(i)) {
            return false;
        }
    }

    return true;
}

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_OBEXSESSION_H__ */
