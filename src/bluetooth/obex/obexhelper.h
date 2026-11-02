/*********************************************************************************
 * Port of javax.obex.ObexHelper: the OBEX wire codec shared by every
 * session and operation class. updateHeaderSet() parses an incoming
 * header block into a HeaderSet, createHeader() serializes a HeaderSet
 * into the header part of an OBEX packet (connection id first, SRM
 * headers in the tail, the nullOut clearing side effect), and the rest
 * are the conversions the codec is built on: the TLV tag lookup, the
 * big-endian long/byte-array pair, OBEX unicode, MD5, the
 * authentication-challenge encoding and the transport packet-size
 * validation.
 *
 * Supported, byte-exact per the original: the header walk over the four
 * encoding bands (0x00 unicode / 0x40 byte sequence / 0x80 byte /
 * 0xC0 4-byte integer) with the trailing-null trim of TYPE, the direct
 * capture of AUTH_CHALLENGE/AUTH_RESPONSE/CONNECTION_ID, body
 * extraction, the ISO-8601 and 4-byte date forms, the fixed header
 * order of createHeader (including the Java quirk that a connection id
 * is dropped when a TARGET header is present), findHeaderEnd's
 * packet-size splitting, and computeAuthenticationChallenge's
 * tag-length-value layout.
 *
 * Not ported: android.util.Log (fprintf shim in obexhelper.cc) and
 * java.security.MessageDigest (a self-contained RFC 1321 MD5 lives in
 * obexhelper.cc). convertToUnicodeByteArray(null) is unrepresentable —
 * a reference cannot be null; every Java caller dereferences a
 * non-null pointer first, and so do the ports.
 *
 * Cross-file contracts:
 *  - HeaderSet (the sibling headerset.h port, included by obexhelper.cc)
 *    carries the Java header-id constants and the public byte-array
 *    members mAuthChall/mAuthResp/mConnectionID (empty = Java null).
 *    Its typed setHeader(id, value) overloads replace Java's
 *    setHeader(int, Object), the value-less setHeader(id) is the Java
 *    null argument, and the fill-style getHeader(id, value) -> bool is
 *    the Java "Object getHeader + cast + null check" (false = header
 *    not set; a wrong value family throws std::invalid_argument where
 *    Java threw IllegalArgumentException / ClassCastException) —
 *    updateHeaderSet relies on those throws for its "ignore invalid
 *    headers" paths. computeAuthenticationChallenge()'s realm pointer
 *    matches HeaderSet::createAuthenticationChallenge()'s.
 *  - The OBEX date headers move as headerset.h's ObexCalendar: the ISO
 *    form reads/writes the wall-clock fields (month zero-based, exactly
 *    the raw Calendar.MONTH the Java writes on the wire, 'Z' selected
 *    by the utc flag that stands for the "UTC" time zone), the 4-byte
 *    form reads/writes timeMillis (Java's getTime().getTime()).
 *  - Where Java returns a null byte[] (getTagValue on an absent tag,
 *    updateHeaderSet with no body header), the port returns the empty
 *    vector; convertToUnicode returns the empty string for a null/empty
 *    input. Callers treat empty as the Java null path (obexsession.h).
 *********************************************************************************/
#ifndef __CDROID_BLUETOOTH_OBEX_OBEXHELPER_H__
#define __CDROID_BLUETOOTH_OBEX_OBEXHELPER_H__

#include <cstdint>
#include <string>
#include <vector>

#include <obex/obextransport.h>

namespace cdroid {

class HeaderSet;   /* the sibling headerset.h port; see the banner */

/**
 * This class defines a set of helper methods for the implementation of
 * Obex. Port of javax.obex.ObexHelper (@hide): a static-only utility —
 * construction is prevented, as in the Java original.
 */
class ObexHelper {
public:
    static constexpr bool VDBG = false;

    /**
     * Defines the basic packet length used by OBEX. Every OBEX packet
     * has the same basic format:
     * Byte 0: Request or Response Code; Bytes 1&2: Length of the packet.
     */
    static constexpr int BASE_PACKET_LENGTH = 3;

    /**
     * The maximum packet size for OBEX packets that this client can
     * handle. Set as 0xFFFE to match the remote MPS; the value must be
     * larger than or equal to the L2CAP SDU.
     */
    static constexpr int MAX_PACKET_SIZE_INT = 0xFFFE;

    // The minimum allowed max packet size is 255 according to the OBEX
    // specification
    static constexpr int LOWER_LIMIT_MAX_PACKET_SIZE = 255;

    // The length of OBEX Byte Sequence Header Id according to the OBEX
    // specification
    static constexpr int OBEX_BYTE_SEQ_HEADER_LEN = 0x03;

    /**
     * Temporary workaround to be able to push files to Windows 7.
     */
    static constexpr int MAX_CLIENT_PACKET_SIZE = 0xFC00;

    static constexpr int OBEX_OPCODE_FINAL_BIT_MASK = 0x80;

    static constexpr int OBEX_OPCODE_CONNECT = 0x80;

    static constexpr int OBEX_OPCODE_DISCONNECT = 0x81;

    static constexpr int OBEX_OPCODE_PUT = 0x02;

    static constexpr int OBEX_OPCODE_PUT_FINAL = 0x82;

    static constexpr int OBEX_OPCODE_GET = 0x03;

    static constexpr int OBEX_OPCODE_GET_FINAL = 0x83;

    static constexpr int OBEX_OPCODE_RESERVED = 0x04;

    static constexpr int OBEX_OPCODE_RESERVED_FINAL = 0x84;

    static constexpr int OBEX_OPCODE_SETPATH = 0x85;

    static constexpr int OBEX_OPCODE_ABORT = 0xFF;

    static constexpr int OBEX_AUTH_REALM_CHARSET_ASCII = 0x00;

    static constexpr int OBEX_AUTH_REALM_CHARSET_ISO_8859_1 = 0x01;

    static constexpr int OBEX_AUTH_REALM_CHARSET_ISO_8859_2 = 0x02;

    static constexpr int OBEX_AUTH_REALM_CHARSET_ISO_8859_3 = 0x03;

    static constexpr int OBEX_AUTH_REALM_CHARSET_ISO_8859_4 = 0x04;

    static constexpr int OBEX_AUTH_REALM_CHARSET_ISO_8859_5 = 0x05;

    static constexpr int OBEX_AUTH_REALM_CHARSET_ISO_8859_6 = 0x06;

    static constexpr int OBEX_AUTH_REALM_CHARSET_ISO_8859_7 = 0x07;

    static constexpr int OBEX_AUTH_REALM_CHARSET_ISO_8859_8 = 0x08;

    static constexpr int OBEX_AUTH_REALM_CHARSET_ISO_8859_9 = 0x09;

    static constexpr int OBEX_AUTH_REALM_CHARSET_UNICODE = 0xFF;

    static constexpr uint8_t OBEX_SRM_ENABLE = 0x01;   // For BT we only need enable/disable
    static constexpr uint8_t OBEX_SRM_DISABLE = 0x00;
    static constexpr uint8_t OBEX_SRM_SUPPORT = 0x02;  // Unused for now

    static constexpr uint8_t OBEX_SRMP_WAIT = 0x01;    // Only SRMP value used by BT

    /**
     * Updates the HeaderSet with the headers received in the byte array
     * provided. Invalid headers are ignored. The first two bits of an
     * OBEX header id specify the encoding: 0x00 null-terminated unicode
     * text, 0x40 byte sequence (both length-prefixed with a 2 byte
     * unsigned integer), 0x80 a 1 byte quantity, 0xC0 a 4 byte quantity
     * in network byte order.
     * @param header the HeaderSet to update
     * @param headerArray the byte array containing headers
     * @return the last start-body/end-body header received, with its id
     *         in the first byte; the empty vector when none was
     *         (Java null)
     * @throws std::runtime_error if an invalid header was found (the
     *         port of IOException)
     */
    static std::vector<uint8_t> updateHeaderSet(HeaderSet& header,
            const std::vector<uint8_t>& headerArray);

    /**
     * Creates the header part of an OBEX packet based on the header
     * provided.
     * @param head the header used to construct the byte array
     * @param nullOut true if the header should be set to null once it
     *        is added to the array or false if it should not be nulled
     *        out
     * @return the header of an OBEX packet
     */
    static std::vector<uint8_t> createHeader(HeaderSet& head, bool nullOut);

    /**
     * Determines where the maximum divide is between headers. This
     * method is used by put and get operations to separate headers to a
     * size that meets the max packet size allowed.
     * @param headerArray the headers to separate
     * @param start the starting index to search
     * @param maxSize the maximum size of a packet
     * @return the index of the end of the header block to send or -1 if
     *         the header could not be divided because the header is too
     *         large
     */
    static int findHeaderEnd(const std::vector<uint8_t>& headerArray, int start,
            int maxSize);

    /**
     * Converts the byte array to a long (big-endian, unsigned).
     * @param b the byte array to convert to a long
     * @return the byte array as a long
     */
    static int64_t convertToLong(const std::vector<uint8_t>& b);

    /**
     * Converts the long to a 4 byte array. The long must be non
     * negative.
     * @param l the long to convert
     * @return a byte array that is the same as the long
     */
    static std::vector<uint8_t> convertToByteArray(int64_t l);

    /**
     * Converts the String to a UNICODE (UTF-16BE) byte array. It will
     * also add the ending null characters to the end of the string.
     * @param s the string to convert
     * @return the unicode byte array of the string
     */
    static std::vector<uint8_t> convertToUnicodeByteArray(const std::string& s);

    /**
     * Retrieves the value from the byte array for the tag value
     * specified. The array should be of the form Tag - Length - Value
     * triplet.
     * @param tag the tag to retrieve from the byte array
     * @param triplet the byte sequence containing the tag length value
     *        form
     * @return the value of the specified tag; the empty vector when the
     *         tag is absent (Java null)
     */
    static std::vector<uint8_t> getTagValue(uint8_t tag,
            const std::vector<uint8_t>& triplet);

    /**
     * Finds the index that starts the tag value pair in the byte array
     * provided.
     * @param tag the tag to look for
     * @param value the byte array to search
     * @return the starting index of the tag or -1 if the tag could not
     *         be found
     */
    static int findTag(uint8_t tag, const std::vector<uint8_t>& value);

    /**
     * Converts the byte array provided to a unicode string (UTF-16BE
     * bytes to the UTF-8 form of a cdroid string; an embedded unicode
     * null ends the string early, as in the original).
     * @param b the byte array to convert to a string
     * @param includesNull determine if the byte string provided contains
     *        the UNICODE null character at the end or not; if it does,
     *        it will be removed
     * @return a Unicode string; the empty string for a null/empty input
     *         (Java null)
     * @throws std::invalid_argument if the byte array has an odd length
     */
    static std::string convertToUnicode(const std::vector<uint8_t>& b,
            bool includesNull);

    /**
     * Compute the MD5 hash of the byte array provided. Does not
     * accumulate input.
     * @param in the byte array to hash
     * @return the MD5 hash of the byte array
     */
    static std::vector<uint8_t> computeMd5Hash(const std::vector<uint8_t>& in);

    /**
     * Computes an authentication challenge header.
     * @param nonce the challenge that will be provided to the peer; the
     *        challenge must be 16 bytes long
     * @param realm a short description that describes what password to
     *        use; null = no realm is sent (the Java null maps to a null
     *        pointer)
     * @param access if true then full access will be granted if
     *        successful; if false then read only access will be granted
     *        if successful
     * @param userID if true, a user ID is required in the reply; if
     *        false, no user ID is required
     * @throws std::invalid_argument if the challenge is not 16 bytes
     *         long or the realm can not be encoded in less than 255
     *         bytes
     */
    static std::vector<uint8_t> computeAuthenticationChallenge(
            const std::vector<uint8_t>& nonce, const std::string* realm, bool access,
            bool userID);

    /**
     * Return the maximum allowed OBEX packet to transmit. OBEX packets
     * transmitted must be smaller than this value.
     * @param transport Reference to the ObexTransport in use.
     * @return the maximum allowed OBEX packet to transmit
     */
    static int getMaxTxPacketSize(const ObexTransport& transport);

    /**
     * Return the maximum allowed OBEX packet to receive - used in OBEX
     * connect.
     * @param transport Reference to the ObexTransport in use.
     * @return the maximum allowed OBEX packet to receive
     */
    static int getMaxRxPacketSize(const ObexTransport& transport);

private:
    static int validateMaxPacketSize(int size);

    /* Prevent object construction of helper class */
    ObexHelper() = delete;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_OBEXHELPER_H__ */
