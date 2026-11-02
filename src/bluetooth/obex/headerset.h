/*********************************************************************************
 * Port of javax.obex.HeaderSet: the OBEX header container shared by every
 * request and reply of an OBEX over RFCOMM / OBEX over l2cap connection.
 * One typed slot per defined header plus the four user defined ranges
 * (unicode string 0x30-0x3F, byte sequence 0x70-0x7F, byte 0xB0-0xBF,
 * 4 byte unsigned integer 0xF0-0xFF).
 *
 * Java's untyped setHeader(int, Object) / Object getHeader(int) become
 * typed overloads in C++ (Java byte[] -> std::vector<uint8_t>, boxed
 * Long -> int64_t, String -> std::string):
 *  - setHeader(id) is the Java null argument: it removes the header.
 *  - setHeader(id, value) / getHeader(id, value) are the Long / String /
 *    byte[] / Byte / Calendar values selected by the overload.
 *  - getHeader(id, value) returns true and fills value where Java
 *    returned a non-null Object; false where Java returned null.
 *  - A header id that belongs to another value's family throws the
 *    original IllegalArgumentException text as std::invalid_argument
 *    (replacing Java's instanceof checks; for getHeader it replaces the
 *    ClassCastException a wrong typed cast would raise); ids outside
 *    every defined header throw "Invalid Header Identifier".
 *  - An uncast integer literal is ambiguous between the int64_t and
 *    uint8_t overloads; Java rejects it too (no autoboxing to Long/Byte).
 *    Cast integral literals explicitly: (int64_t)5 for a Long and
 *    (uint8_t)0x01 for a Byte.
 *
 * Null semantics: a header slot is null (header absent) or set (header
 * present — an empty string or an empty byte sequence is a present
 * header that still encodes on the wire, distinct from setEmptyNameHeader()).
 * Slots therefore keep the lazily allocated pointer form, never resident
 * containers, so null stays distinct from empty. The Java-public wire
 * fields nonce / mAuthChall / mAuthResp / mConnectionID are plain
 * vectors with empty() meaning Java null — the contract obexsession.h
 * already relies on.
 *
 * java.util.Calendar is not ported at this layer; ObexCalendar below is
 * the stand-in carrying the fields ObexHelper exchanges with it.
 *
 * Exceptions: IllegalArgumentException -> std::invalid_argument,
 * IOException -> std::runtime_error.
 *********************************************************************************/
#ifndef __CDROID_BLUETOOTH_OBEX_HEADERSET_H__
#define __CDROID_BLUETOOTH_OBEX_HEADERSET_H__

#include <cstdint>
#include <string>
#include <vector>

namespace cdroid {

/* Stand-in for java.util.Calendar for the two OBEX time headers: the
 * wall-clock fields Calendar.get()/set() exchange with ObexHelper, plus
 * the epoch milliseconds Calendar.getTime().getTime() returns for the
 * 4 byte time header. month is zero-based like Calendar.MONTH; the utc
 * flag mirrors the "UTC" time zone that decides the ISO 8601 'Z' suffix.
 * Each header uses only one view — the ISO header reads the fields, the
 * 4 byte header reads timeMillis — so the two never need to agree. */
struct ObexCalendar {
    int year = 1970;           /* Calendar.YEAR */
    int month = 0;             /* Calendar.MONTH, zero-based */
    int dayOfMonth = 1;        /* Calendar.DAY_OF_MONTH, one-based */
    int hourOfDay = 0;         /* Calendar.HOUR_OF_DAY */
    int minute = 0;            /* Calendar.MINUTE */
    int second = 0;            /* Calendar.SECOND */
    bool utc = false;          /* time zone is "UTC" */
    int64_t timeMillis = 0;    /* Calendar.getTime().getTime() */
};

class HeaderSet final {
public:
    /* Represents the OBEX Count header. This allows the connection
     * statement to tell the server how many objects it plans to send or
     * retrieve. The value is 0xC0 (192). */
    static constexpr int COUNT = 0xC0;

    /* Represents the OBEX Name header. This specifies the name of the
     * object. The value is 0x01 (1). */
    static constexpr int NAME = 0x01;

    /* Represents the OBEX Type header. This allows a request to specify
     * the type of the object (e.g. text, html, binary, etc.). The value
     * is 0x42 (66). */
    static constexpr int TYPE = 0x42;

    /* Represents the OBEX Length header. This is the length of the
     * object in bytes. The value is 0xC3 (195). */
    static constexpr int LENGTH = 0xC3;

    /* Represents the OBEX Time header using the ISO 8601 standards.
     * This is the preferred time header. The value is 0x44 (68). */
    static constexpr int TIME_ISO_8601 = 0x44;

    /* Represents the OBEX Time header using the 4 byte representation.
     * This is only included for backwards compatibility. It represents
     * the number of seconds since January 1, 1970. The value is
     * 0xC4 (196). */
    static constexpr int TIME_4_BYTE = 0xC4;

    /* Represents the OBEX Description header. This is a text description
     * of the object. The value is 0x05 (5). */
    static constexpr int DESCRIPTION = 0x05;

    /* Represents the OBEX Target header. This is the name of the service
     * an operation is targeted to. The value is 0x46 (70). */
    static constexpr int TARGET = 0x46;

    /* Represents the OBEX HTTP header. This allows an HTTP 1.X header to
     * be included in a request or reply. The value is 0x47 (71). */
    static constexpr int HTTP = 0x47;

    /* Represents the OBEX BODY header. The value is 0x48 (72). */
    static constexpr int BODY = 0x48;

    /* Represents the OBEX End of BODY header. The value is 0x49 (73). */
    static constexpr int END_OF_BODY = 0x49;

    /* Represents the OBEX Who header. Identifies the OBEX application to
     * determine if the two peers are talking to each other. The value is
     * 0x4A (74). */
    static constexpr int WHO = 0x4A;

    /* Represents the OBEX Connection ID header. Identifies used for OBEX
     * connection multiplexing. The value is 0xCB (203). */
    static constexpr int CONNECTION_ID = 0xCB;

    /* Represents the OBEX Application Parameter header. This header
     * specifies additional application request and response information.
     * The value is 0x4C (76). */
    static constexpr int APPLICATION_PARAMETER = 0x4C;

    /* Represents the OBEX authentication digest-challenge. The value is
     * 0x4D (77). */
    static constexpr int AUTH_CHALLENGE = 0x4D;

    /* Represents the OBEX authentication digest-response. The value is
     * 0x4E (78). */
    static constexpr int AUTH_RESPONSE = 0x4E;

    /* Represents the OBEX Object Class header. This header specifies the
     * OBEX object class of the object. The value is 0x4F (79). */
    static constexpr int OBJECT_CLASS = 0x4F;

    /* Represents the OBEX Single Response Mode (SRM). This header is used
     * for Single response mode, introduced in OBEX 1.5. The value is
     * 0x97 (151). */
    static constexpr int SINGLE_RESPONSE_MODE = 0x97;

    /* Represents the OBEX Single Response Mode Parameters. This header is
     * used for Single response mode, introduced in OBEX 1.5. The value is
     * 0x98 (152). */
    static constexpr int SINGLE_RESPONSE_MODE_PARAMETER = 0x98;

    /* Creates a new HeaderSet object. */
    HeaderSet();

    /* Deep copy: Operation::getReceivedHeader() hands the stored headers
     * back by value ("a copy — modifying it has no effect, as in Java"),
     * so the container is copyable with per-slot clones. */
    HeaderSet(const HeaderSet& other);

    HeaderSet& operator=(const HeaderSet& other);

    ~HeaderSet();

    /* Sets flag for special "value" of NAME header which should be empty.
     * This is not the same as NAME header with empty string in which case
     * it will have length of 5 bytes. It should be 3 bytes with only
     * header id and length field. */
    void setEmptyNameHeader();

    /* Gets flag for special "value" of NAME header which should be empty.
     * See setEmptyNameHeader(). */
    bool getEmptyNameHeader() const;

    /* Sets the value of the header identifier to the value provided. The
     * overload chosen must correspond to the type defined for the header
     * identifier; the null-value form setHeader(id) removes the header
     * from the set of headers to include in the next request.
     * @param headerID the identifier to include in the message
     * @param headerValue the value of the header identifier
     * @throws std::invalid_argument if the header identifier provided is
     *         not one defined in this interface or a user-defined header
     *         (IllegalArgumentException in Java), or the value is out of
     *         range (COUNT/LENGTH/integer user defined must fit
     *         0..0xFFFFFFFF) */
    void setHeader(int headerID);
    void setHeader(int headerID, int64_t headerValue);
    void setHeader(int headerID, const std::string& headerValue);
    void setHeader(int headerID, const std::vector<uint8_t>& headerValue);
    void setHeader(int headerID, uint8_t headerValue);
    void setHeader(int headerID, const ObexCalendar& headerValue);

    /* Retrieves the value of the header identifier provided.
     * @param headerID the header identifier whose value is to be returned
     * @param headerValue filled with the value of the header
     * @return true if the header is set (Java returned a non-null
     *         Object); false if it is not part of this HeaderSet (Java
     *         returned null)
     * @throws std::invalid_argument if the headerID is not one defined in
     *         this interface or any of the user-defined headers, or
     *         belongs to another value's family. Java also declares
     *         IOException here, but the original body never throws it;
     *         neither does this port. */
    bool getHeader(int headerID, int64_t& headerValue) const;
    bool getHeader(int headerID, std::string& headerValue) const;
    bool getHeader(int headerID, std::vector<uint8_t>& headerValue) const;
    bool getHeader(int headerID, uint8_t& headerValue) const;
    bool getHeader(int headerID, ObexCalendar& headerValue) const;

    /* Retrieves the list of headers that may be retrieved via
     * getHeader() that will not return null. In other words, this method
     * returns all the headers that are available in this object, in the
     * order ObexHelper writes them.
     * @return the ids of the headers that are set in this object, or an
     *         empty vector if no headers are available (Java returned
     *         null) */
    std::vector<int> getHeaderList() const;

    /* Sets the authentication challenge header. The realm will be encoded
     * based upon the default encoding scheme used by the implementation
     * to encode strings. Therefore, the encoding scheme used to encode
     * the realm is application dependent.
     * @param realm a short description that describes what password to
     *        use; if nullptr no realm will be sent in the authentication
     *        challenge header
     * @param userID if true, a user ID is required in the reply; if
     *        false, no user ID is required
     * @param access if true then full access will be granted if
     *        successful; if false then read-only access will be granted
     *        if successful
     * @throws std::runtime_error (IOException in Java) from
     *         ObexHelper::computeAuthenticationChallenge */
    void createAuthenticationChallenge(const std::string* realm, bool userID, bool access);

    /* Returns the response code received from the server. Response codes
     * are defined in the ResponseCodes class.
     * @return the response code retrieved from the server
     * @throws std::runtime_error (IOException in Java) if this method is
     *         called on a HeaderSet object created by calling
     *         createHeaderSet() in a ClientSession object, or if this
     *         object was created by an OBEX server */
    int getResponseCode() const;

    /* The nonce of the last authentication challenge created here
     * (package-private in Java; the sessions read it back to verify the
     * response). Empty = Java null; 16 bytes after a challenge. */
    std::vector<uint8_t> nonce;

    /* The authentication challenge header (empty = Java null). */
    std::vector<uint8_t> mAuthChall;

    /* The authentication response header (empty = Java null). */
    std::vector<uint8_t> mAuthResp;

    /* The connection ID (empty = Java null; 4 bytes when set). */
    std::vector<uint8_t> mConnectionID;

    /* -1 until a response code was received (see getResponseCode()). */
    int responseCode;

private:
    /* Value kinds of the typed setHeader()/getHeader() overloads, i.e.
     * the runtime type of Java's headerValue Object. NULL_VALUE is the
     * Java null argument, accepted by every settable header id. */
    enum ValueKind {
        NULL_VALUE,
        LONG_VALUE,
        STRING_VALUE,
        BYTES_VALUE,
        BYTE_VALUE,
        CALENDAR_VALUE
    };

    /* Java setHeader()'s instanceof guards: throws the original
     * IllegalArgumentException text (std::invalid_argument) when kind
     * does not match the header id's family, and "Invalid Header
     * Identifier" for ids outside every settable header. */
    static void verifySetType(int headerID, ValueKind kind);

    /* Java getHeader()'s switch: same as verifySetType() but for the
     * reading side, where CONNECTION_ID is readable (byte[]) though
     * setHeader() rejects it. */
    static void verifyGetType(int headerID, ValueKind kind);

    /* Frees every header slot (the destructor's body); copyFrom()
     * deep-clones every set slot from other (the copy constructor's
     * body). */
    void clear();
    void copyFrom(const HeaderSet& other);

    int64_t* mCount = nullptr;               /* 4 byte unsigned integer */

    std::string* mName = nullptr;            /* null terminated Unicode text string */

    bool mEmptyName = false;

    std::string* mType = nullptr;            /* null terminated ASCII text string */

    int64_t* mLength = nullptr;              /* 4 byte unsigned integer */

    ObexCalendar* mIsoTime = nullptr;        /* String of the form YYYYMMDDTHHMMSSZ */

    ObexCalendar* mByteTime = nullptr;       /* 4 byte unsigned integer */

    std::string* mDescription = nullptr;     /* null terminated Unicode text String */

    std::vector<uint8_t>* mTarget = nullptr; /* byte sequence */

    std::vector<uint8_t>* mHttpHeader = nullptr; /* byte sequence */

    std::vector<uint8_t>* mWho = nullptr;    /* length prefixed byte sequence */

    std::vector<uint8_t>* mAppParam = nullptr; /* byte sequence of the form tag length value */

    std::vector<uint8_t>* mObjectClass = nullptr; /* byte sequence */

    std::string* mUnicodeUserDefined[16] = {}; /* null terminated unicode string */

    std::vector<uint8_t>* mSequenceUserDefined[16] = {}; /* byte sequence user defined */

    uint8_t* mByteUserDefined[16] = {};      /* 1 byte */

    int64_t* mIntegerUserDefined[16] = {};   /* 4 byte unsigned integer */

    /* Java kept a lazily created java.security.SecureRandom here; the
     * port draws each challenge byte from std::random_device (the OS
     * entropy source) instead — see createAuthenticationChallenge(). */

    uint8_t* mSingleResponseMode = nullptr;  /* byte to indicate enable/disable/support for SRM */

    uint8_t* mSrmParam = nullptr;            /* byte representing the SRM parameters — only
                                              * "wait" is supported by Bluetooth */
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_HEADERSET_H__ */
