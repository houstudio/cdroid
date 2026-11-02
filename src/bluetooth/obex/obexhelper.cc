/* Module convention: fprintf-based logging (cdblue links no cdroid). */
#define LOGE(...) do { std::fprintf(stderr, "ObexHelper E: " __VA_ARGS__); \
        std::fprintf(stderr, "\n"); } while (0)
#define LOGW(...) do { std::fprintf(stderr, "ObexHelper W: " __VA_ARGS__); \
        std::fprintf(stderr, "\n"); } while (0)

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include <obex/headerset.h>
#include <obex/obexhelper.h>

namespace cdroid {

namespace {

/* ------------------------------------------------------------------ */
/* java.lang/java.util glue the codec is written against               */
/* ------------------------------------------------------------------ */

/* System.arraycopy equivalent, bounds-checked like the original (a
 * Java ArrayIndexOutOfBoundsException -> std::out_of_range, which
 * propagates unwrapped exactly like the Java runtime exception does). */
void arraycopy(const std::vector<uint8_t>& src, int srcPos,
        std::vector<uint8_t>& dst, int dstPos, int length) {
    if (length < 0 || srcPos < 0 || dstPos < 0
            || (size_t)(srcPos + length) > src.size()
            || (size_t)(dstPos + length) > dst.size()) {
        throw std::out_of_range("index out of bound");
    }
    if (length > 0) {
        std::copy(src.begin() + srcPos, src.begin() + srcPos + length,
                dst.begin() + dstPos);
    }
}

/* Checked element read — the bounds-checked stand-in for Java's array
 * indexing (ArrayIndexOutOfBoundsException -> std::out_of_range). */
uint8_t at(const std::vector<uint8_t>& v, int index) {
    if (index < 0 || (size_t)index >= v.size()) {
        throw std::out_of_range("index out of bound");
    }
    return v[(size_t)index];
}

/* new byte[length] + System.arraycopy(src, pos, value, 0, length). */
std::vector<uint8_t> copyOfRange(const std::vector<uint8_t>& src, int pos,
        int length) {
    std::vector<uint8_t> value(length == 0 ? 0 : length, 0);
    arraycopy(src, pos, value, 0, length);
    return value;
}

/* String.substring(begin, end) — the Java original throws
 * StringIndexOutOfBoundsException, mapped to std::out_of_range (an
 * std::string::substr call would silently return a short tail). */
std::string substring(const std::string& s, int begin, int end) {
    if (begin < 0 || end > (int)s.length() || begin > end) {
        throw std::out_of_range("String index out of range: " + std::to_string(end));
    }
    return s.substr((size_t)begin, (size_t)(end - begin));
}

/* Integer.parseInt — strict over the whole string (std::stoi would
 * silently accept a digit prefix). NumberFormatException ->
 * std::invalid_argument. */
int parseInt(const std::string& s) {
    if (s.empty()) {
        throw std::invalid_argument("For input string: \"" + s + "\"");
    }
    for (char c : s) {
        if (c < '0' || c > '9') {
            throw std::invalid_argument("For input string: \"" + s + "\"");
        }
    }
    return (int)std::stol(s);
}

/* new String(bytes, offset, count, "ISO8859_1") — every byte is one
 * code point 0x00..0xFF; a cdroid string is UTF-8, so bytes >= 0x80 are
 * widened to their two-byte UTF-8 form (the obexsession.h precedent). */
std::string decodeIso8859_1(const uint8_t* bytes, size_t count) {
    std::string out;
    out.reserve(count);
    for (size_t i = 0; i < count; i++) {
        if (bytes[i] < 0x80) {
            out.push_back((char)bytes[i]);
        } else {
            out.push_back((char)(0xC0 | (bytes[i] >> 6)));
            out.push_back((char)(0x80 | (bytes[i] & 0x3F)));
        }
    }
    return out;
}

/* UTF-8 bytes -> UTF-16 code units (the char[] of a Java string). Code
 * points above 0xFFFF become their surrogate pair; malformed input maps
 * to U+FFFD — unreachable for strings this codec produced itself. */
std::u16string utf8ToUtf16(const std::string& s) {
    std::u16string units;
    const char* p = s.data();
    const size_t n = s.size();
    for (size_t i = 0; i < n;) {
        uint8_t b = (uint8_t)p[i];
        uint32_t cp;
        size_t len;
        if (b < 0x80) {
            cp = b;
            len = 1;
        } else if ((b & 0xE0) == 0xC0) {
            cp = b & 0x1F;
            len = 2;
        } else if ((b & 0xF0) == 0xE0) {
            cp = b & 0x0F;
            len = 3;
        } else if ((b & 0xF8) == 0xF0) {
            cp = b & 0x07;
            len = 4;
        } else {
            cp = 0xFFFD;
            len = 1;
        }
        bool valid = (i + len <= n);
        for (size_t k = 1; valid && k < len; k++) {
            if (((uint8_t)p[i + k] & 0xC0) != 0x80) {
                valid = false;
            }
        }
        if (!valid) {
            units.push_back(u'�');
            i += 1;
            continue;
        }
        for (size_t k = 1; k < len; k++) {
            cp = (cp << 6) | ((uint8_t)p[i + k] & 0x3F);
        }
        if (cp > 0x10FFFF || (len == 2 && cp < 0x80) || (len == 3 && cp < 0x800)
                || (len == 4 && cp < 0x10000)) {
            /* overlong encoding */
            units.push_back(u'�');
        } else if (cp > 0xFFFF) {
            cp -= 0x10000;
            units.push_back((char16_t)(0xD800 | (cp >> 10)));
            units.push_back((char16_t)(0xDC00 | (cp & 0x3FF)));
        } else {
            units.push_back((char16_t)cp);
        }
        i += len;
    }
    return units;
}

/* UTF-16 code units -> UTF-8 bytes. Surrogate pairs combine; a lone
 * surrogate keeps the three-byte form, so the
 * convertToUnicode/convertToUnicodeByteArray pair round-trips whatever
 * it encoded (the obexsession.h stub behavior). */
std::string utf16ToUtf8(const char16_t* units, size_t count) {
    std::string out;
    out.reserve(count);
    for (size_t i = 0; i < count; i++) {
        uint32_t cp = units[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < count
                && units[i + 1] >= 0xDC00 && units[i + 1] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (units[i + 1] - 0xDC00);
            i++;
        }
        if (cp < 0x80) {
            out.push_back((char)cp);
        } else if (cp < 0x800) {
            out.push_back((char)(0xC0 | (cp >> 6)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back((char)(0xE0 | (cp >> 12)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        } else {
            out.push_back((char)(0xF0 | (cp >> 18)));
            out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

/* String.getBytes("ISO8859_1") — one byte per UTF-16 code unit; code
 * units above 0xFF map to '?' like the Java encoder's replacement. */
std::vector<uint8_t> encodeIso8859_1(const std::string& s) {
    std::u16string units = utf8ToUtf16(s);
    std::vector<uint8_t> out(units.size());
    for (size_t i = 0; i < units.size(); i++) {
        out[i] = units[i] <= 0xFF ? (uint8_t)units[i] : (uint8_t)'?';
    }
    return out;
}

/* ------------------------------------------------------------------ */
/* Self-contained RFC 1321 MD5 (java.security.MessageDigest("MD5") is */
/* a JDK service with no counterpart in cdblue)                      */
/* ------------------------------------------------------------------ */

class Md5 {
public:
    Md5() : mA(0x67452301), mB(0xefcdab89), mC(0x98badcfe), mD(0x10325476),
            mTotal(0), mBuffered(0) {}

    void update(const uint8_t* data, size_t len) {
        mTotal += len;
        if (mBuffered > 0) {
            const size_t fill = std::min(len, sizeof(mBuffer) - mBuffered);
            std::memcpy(mBuffer + mBuffered, data, fill);
            mBuffered += fill;
            data += fill;
            len -= fill;
            if (mBuffered == sizeof(mBuffer)) {
                processBlock(mBuffer);
                mBuffered = 0;
            }
        }
        while (len >= sizeof(mBuffer)) {
            processBlock(data);
            data += sizeof(mBuffer);
            len -= sizeof(mBuffer);
        }
        if (len > 0) {
            std::memcpy(mBuffer, data, len);
            mBuffered = len;
        }
    }

    std::vector<uint8_t> finish() {
        const uint64_t bits = mTotal * 8;
        static const uint8_t padByte = 0x80;
        update(&padByte, 1);
        static const uint8_t zeroByte = 0;
        while (mBuffered != 56) {
            update(&zeroByte, 1);
        }
        uint8_t lengthBytes[8];
        for (int i = 0; i < 8; i++) {
            lengthBytes[i] = (uint8_t)(bits >> (8 * i));   // little-endian bit count
        }
        update(lengthBytes, sizeof(lengthBytes));
        std::vector<uint8_t> digest(16);
        store(mA, digest.data());
        store(mB, digest.data() + 4);
        store(mC, digest.data() + 8);
        store(mD, digest.data() + 12);
        return digest;
    }

private:
    static uint32_t rol(uint32_t x, int c) {
        return (x << c) | (x >> (32 - c));
    }

    static void store(uint32_t v, uint8_t* out) {
        out[0] = (uint8_t)v;
        out[1] = (uint8_t)(v >> 8);
        out[2] = (uint8_t)(v >> 16);
        out[3] = (uint8_t)(v >> 24);
    }

    void processBlock(const uint8_t* p) {
        uint32_t x[16];
        for (int i = 0; i < 16; i++) {
            x[i] = (uint32_t)p[4 * i] | ((uint32_t)p[4 * i + 1] << 8)
                    | ((uint32_t)p[4 * i + 2] << 16) | ((uint32_t)p[4 * i + 3] << 24);
        }
        uint32_t a = mA, b = mB, c = mC, d = mD;
        for (int i = 0; i < 64; i++) {
            uint32_t f;
            int g;
            if (i < 16) {
                f = (b & c) | (~b & d);
                g = i;
            } else if (i < 32) {
                f = (d & b) | (~d & c);
                g = (5 * i + 1) % 16;
            } else if (i < 48) {
                f = b ^ c ^ d;
                g = (3 * i + 5) % 16;
            } else {
                f = c ^ (b | ~d);
                g = (7 * i) % 16;
            }
            const uint32_t tmp = d;
            d = c;
            c = b;
            b = b + rol(a + f + K[i] + x[g], S[i]);
            a = tmp;
        }
        mA += a;
        mB += b;
        mC += c;
        mD += d;
    }

    static const uint32_t K[64];
    static const int S[64];

    uint32_t mA, mB, mC, mD;
    uint64_t mTotal;
    uint8_t mBuffer[64];
    size_t mBuffered;
};

const uint32_t Md5::K[64] = {
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee,
    0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
    0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be,
    0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
    0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa,
    0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
    0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed,
    0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
    0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c,
    0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
    0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05,
    0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
    0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039,
    0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
    0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1,
    0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391
};

const int Md5::S[64] = {
    7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
    5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
    4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
    6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21
};

} // namespace

/* ------------------------------------------------------------------ */
/* ObexHelper                                                          */
/* ------------------------------------------------------------------ */

std::vector<uint8_t> ObexHelper::updateHeaderSet(HeaderSet& header,
        const std::vector<uint8_t>& headerArray) {
    int index = 0;
    int length = 0;
    int headerID;
    std::vector<uint8_t> value;
    std::vector<uint8_t> body;   /* Java null = no body header seen */
    HeaderSet& headerImpl = header;
    try {
        while (index < (int)headerArray.size()) {
            headerID = 0xFF & at(headerArray, index);
            switch (headerID & (0xC0)) {

                /*
                 * 0x00 is a unicode null terminate string with the first
                 * two bytes after the header identifier being the length
                 */
                case 0x00:
                    // Fall through
                    /*
                     * 0x40 is a byte sequence with the first
                     * two bytes after the header identifier being the length
                     */
                case 0x40: {
                    bool trimTail = true;
                    index++;
                    length = ((0xFF & at(headerArray, index)) << 8)
                            + (0xFF & at(headerArray, index + 1));
                    index += 2;
                    if (length <= OBEX_BYTE_SEQ_HEADER_LEN) {
                        LOGE("Remote sent an OBEX packet with incorrect header length = %d",
                                length);
                        break;
                    }
                    length -= OBEX_BYTE_SEQ_HEADER_LEN;
                    value = copyOfRange(headerArray, index, length);
                    if (length == 0 || (length > 0 && (value[length - 1] != 0))) {
                        trimTail = false;
                    }
                    switch (headerID) {
                        case HeaderSet::TYPE:
                            // Remove trailing null
                            if (trimTail == false) {
                                headerImpl.setHeader(headerID,
                                        decodeIso8859_1(value.data(), value.size()));
                            } else {
                                headerImpl.setHeader(headerID,
                                        decodeIso8859_1(value.data(), value.size() - 1));
                            }
                            break;

                        case HeaderSet::AUTH_CHALLENGE:
                            headerImpl.mAuthChall = copyOfRange(headerArray, index, length);
                            break;

                        case HeaderSet::AUTH_RESPONSE:
                            headerImpl.mAuthResp = copyOfRange(headerArray, index, length);
                            break;

                        case HeaderSet::BODY:
                            /* Fall Through */
                        case HeaderSet::END_OF_BODY:
                            body.resize(length + 1);
                            body[0] = (uint8_t)headerID;
                            arraycopy(headerArray, index, body, 1, length);
                            break;

                        case HeaderSet::TIME_ISO_8601: {
                            std::string dateString =
                                    decodeIso8859_1(value.data(), value.size());
                            /* Java builds a Calendar and switches it to the
                             * "UTC" zone for the trailing 'Z'; ObexCalendar's
                             * utc flag is that zone (it selects the 'Z' when
                             * the header is encoded again). */
                            ObexCalendar temp;
                            if (((int)dateString.length() == 16)
                                    && (dateString[15] == 'Z')) {
                                temp.utc = true;
                            }
                            temp.year = parseInt(substring(dateString, 0, 4));
                            temp.month = parseInt(substring(dateString, 4, 6));
                            temp.dayOfMonth = parseInt(substring(dateString, 6, 8));
                            temp.hourOfDay = parseInt(substring(dateString, 9, 11));
                            temp.minute = parseInt(substring(dateString, 11, 13));
                            temp.second = parseInt(substring(dateString, 13, 15));
                            headerImpl.setHeader(HeaderSet::TIME_ISO_8601, temp);
                            break;
                        }

                        default:
                            if ((headerID & 0xC0) == 0x00) {
                                headerImpl.setHeader(headerID,
                                        ObexHelper::convertToUnicode(value, true));
                            } else {
                                headerImpl.setHeader(headerID, value);
                            }
                    }

                    index += length;
                    break;
                }

                /*
                 * 0x80 is a byte header. The only valid byte headers are
                 * the 16 user defined byte headers.
                 */
                case 0x80:
                    index++;
                    try {
                        headerImpl.setHeader(headerID, at(headerArray, index));
                    } catch (...) {
                        // Not a valid header so ignore
                    }
                    index++;
                    break;

                /*
                 * 0xC0 is a 4 byte unsigned integer header and with the
                 * exception of TIME_4_BYTE will be converted to a Long
                 * and added.
                 */
                case 0xC0: {
                    index++;
                    value = copyOfRange(headerArray, index, 4);
                    try {
                        if (headerID != HeaderSet::TIME_4_BYTE) {
                            // Determine if it is a connection ID. These
                            // need to be handled differently
                            if (headerID == HeaderSet::CONNECTION_ID) {
                                headerImpl.mConnectionID =
                                        copyOfRange(headerArray, index, 4);
                            } else {
                                headerImpl.setHeader(headerID,
                                        ObexHelper::convertToLong(value));
                            }
                        } else {
                            /* Java: Calendar.getInstance() + setTime(new
                             * Date(seconds * 1000)) — ObexCalendar keeps the
                             * epoch milliseconds directly. */
                            ObexCalendar temp;
                            temp.timeMillis = ObexHelper::convertToLong(value) * 1000L;
                            headerImpl.setHeader(HeaderSet::TIME_4_BYTE, temp);
                        }
                    } catch (const std::exception& e) {
                        // Not a valid header so ignore
                        throw std::runtime_error("Header was not formatted properly");
                    }
                    index += 4;
                    break;
                }
            }

        }
    } catch (const std::runtime_error& e) {
        throw std::runtime_error("Header was not formatted properly");
    }

    return body;
}

std::vector<uint8_t> ObexHelper::createHeader(HeaderSet& head, bool nullOut) {
    int64_t intHeader = 0;
    std::string stringHeader;
    ObexCalendar dateHeader;
    uint8_t byteHeader = 0;
    std::vector<uint8_t> value;
    std::vector<uint8_t> lengthArray(2);
    int length = 0;
    HeaderSet& headImpl = head;
    ByteArrayOutputStream out;

    /* The Java original wraps everything below in a try/catch that
     * swallows IOException and a finally that collects the result; the
     * ByteArrayOutputStream this port reuses (basestream.h) cannot
     * fail, so the ceremony drops away and the result is returned
     * directly. getHeader(id, value) -> bool is the Java "Object
     * getHeader + cast + null check": false is the Java null. */

    /*
     * Determine if there is a connection ID to send. If there is,
     * then it should be the first header in the packet.
     */
    if (!headImpl.mConnectionID.empty()
            && !headImpl.getHeader(HeaderSet::TARGET, value)) {

        out.write((int)HeaderSet::CONNECTION_ID);
        out.write(headImpl.mConnectionID);
    }

    // Count Header
    if (headImpl.getHeader(HeaderSet::COUNT, intHeader)) {
        out.write((int)HeaderSet::COUNT);
        value = ObexHelper::convertToByteArray(intHeader);
        out.write(value);
        if (nullOut) {
            headImpl.setHeader(HeaderSet::COUNT);
        }
    }

    // Name Header
    if (headImpl.getHeader(HeaderSet::NAME, stringHeader)) {
        out.write((int)HeaderSet::NAME);
        value = ObexHelper::convertToUnicodeByteArray(stringHeader);
        length = (int)value.size() + 3;
        lengthArray[0] = (uint8_t)(0xFF & (length >> 8));
        lengthArray[1] = (uint8_t)(0xFF & length);
        out.write(lengthArray);
        out.write(value);
        if (nullOut) {
            headImpl.setHeader(HeaderSet::NAME);
        }
    } else if (headImpl.getEmptyNameHeader()) {
        out.write((int)HeaderSet::NAME);
        lengthArray[0] = (uint8_t)0x00;
        lengthArray[1] = (uint8_t)0x03;
        out.write(lengthArray);
    }

    // Type Header
    if (headImpl.getHeader(HeaderSet::TYPE, stringHeader)) {
        out.write((int)HeaderSet::TYPE);
        value = encodeIso8859_1(stringHeader);

        length = (int)value.size() + 4;
        lengthArray[0] = (uint8_t)(255 & (length >> 8));
        lengthArray[1] = (uint8_t)(255 & length);
        out.write(lengthArray);
        out.write(value);
        out.write(0x00);
        if (nullOut) {
            headImpl.setHeader(HeaderSet::TYPE);
        }
    }

    // Length Header
    if (headImpl.getHeader(HeaderSet::LENGTH, intHeader)) {
        out.write((int)HeaderSet::LENGTH);
        value = ObexHelper::convertToByteArray(intHeader);
        out.write(value);
        if (nullOut) {
            headImpl.setHeader(HeaderSet::LENGTH);
        }
    }

    // Time ISO Header
    if (headImpl.getHeader(HeaderSet::TIME_ISO_8601, dateHeader)) {

        /*
         * The ISO Header should take the form YYYYMMDDTHHMMSSZ. The
         * 'Z' will only be included if it is a UTC time.
         */
        std::string buffer;
        int temp = dateHeader.year;
        for (int i = temp; i < 1000; i = i * 10) {
            buffer.append("0");
        }
        buffer.append(std::to_string(temp));
        temp = dateHeader.month;
        if (temp < 10) {
            buffer.append("0");
        }
        buffer.append(std::to_string(temp));
        temp = dateHeader.dayOfMonth;
        if (temp < 10) {
            buffer.append("0");
        }
        buffer.append(std::to_string(temp));
        buffer.append("T");
        temp = dateHeader.hourOfDay;
        if (temp < 10) {
            buffer.append("0");
        }
        buffer.append(std::to_string(temp));
        temp = dateHeader.minute;
        if (temp < 10) {
            buffer.append("0");
        }
        buffer.append(std::to_string(temp));
        temp = dateHeader.second;
        if (temp < 10) {
            buffer.append("0");
        }
        buffer.append(std::to_string(temp));

        if (dateHeader.utc) {   /* Java: getTimeZone().getID() == "UTC" */
            buffer.append("Z");
        }

        value = encodeIso8859_1(buffer);

        length = (int)value.size() + 3;
        lengthArray[0] = (uint8_t)(255 & (length >> 8));
        lengthArray[1] = (uint8_t)(255 & length);
        out.write((int)HeaderSet::TIME_ISO_8601);
        out.write(lengthArray);
        out.write(value);
        if (nullOut) {
            headImpl.setHeader(HeaderSet::TIME_ISO_8601);
        }
    }

    // Time 4 Byte Header
    if (headImpl.getHeader(HeaderSet::TIME_4_BYTE, dateHeader)) {
        out.write((int)HeaderSet::TIME_4_BYTE);

        /*
         * Need to call getTime() twice. The first call will return
         * a java.util.Date object. The second call returns the number
         * of milliseconds since January 1, 1970. We need to convert
         * it to seconds since the TIME_4_BYTE expects the number of
         * seconds since January 1, 1970. ObexCalendar.timeMillis is
         * that millisecond value.
         */
        value = ObexHelper::convertToByteArray(dateHeader.timeMillis / 1000L);
        out.write(value);
        if (nullOut) {
            headImpl.setHeader(HeaderSet::TIME_4_BYTE);
        }
    }

    // Description Header
    if (headImpl.getHeader(HeaderSet::DESCRIPTION, stringHeader)) {
        out.write((int)HeaderSet::DESCRIPTION);
        value = ObexHelper::convertToUnicodeByteArray(stringHeader);
        length = (int)value.size() + 3;
        lengthArray[0] = (uint8_t)(255 & (length >> 8));
        lengthArray[1] = (uint8_t)(255 & length);
        out.write(lengthArray);
        out.write(value);
        if (nullOut) {
            headImpl.setHeader(HeaderSet::DESCRIPTION);
        }
    }

    // Target Header
    if (headImpl.getHeader(HeaderSet::TARGET, value)) {
        out.write((int)HeaderSet::TARGET);
        length = (int)value.size() + 3;
        lengthArray[0] = (uint8_t)(255 & (length >> 8));
        lengthArray[1] = (uint8_t)(255 & length);
        out.write(lengthArray);
        out.write(value);
        if (nullOut) {
            headImpl.setHeader(HeaderSet::TARGET);
        }
    }

    // HTTP Header
    if (headImpl.getHeader(HeaderSet::HTTP, value)) {
        out.write((int)HeaderSet::HTTP);
        length = (int)value.size() + 3;
        lengthArray[0] = (uint8_t)(255 & (length >> 8));
        lengthArray[1] = (uint8_t)(255 & length);
        out.write(lengthArray);
        out.write(value);
        if (nullOut) {
            headImpl.setHeader(HeaderSet::HTTP);
        }
    }

    // Who Header
    if (headImpl.getHeader(HeaderSet::WHO, value)) {
        out.write((int)HeaderSet::WHO);
        length = (int)value.size() + 3;
        lengthArray[0] = (uint8_t)(255 & (length >> 8));
        lengthArray[1] = (uint8_t)(255 & length);
        out.write(lengthArray);
        out.write(value);
        if (nullOut) {
            headImpl.setHeader(HeaderSet::WHO);
        }
    }

    // Application Parameter Header
    if (headImpl.getHeader(HeaderSet::APPLICATION_PARAMETER, value)) {
        out.write((int)HeaderSet::APPLICATION_PARAMETER);
        length = (int)value.size() + 3;
        lengthArray[0] = (uint8_t)(255 & (length >> 8));
        lengthArray[1] = (uint8_t)(255 & length);
        out.write(lengthArray);
        out.write(value);
        if (nullOut) {
            headImpl.setHeader(HeaderSet::APPLICATION_PARAMETER);
        }
    }

    // Object Class Header
    if (headImpl.getHeader(HeaderSet::OBJECT_CLASS, value)) {
        out.write((int)HeaderSet::OBJECT_CLASS);
        length = (int)value.size() + 3;
        lengthArray[0] = (uint8_t)(255 & (length >> 8));
        lengthArray[1] = (uint8_t)(255 & length);
        out.write(lengthArray);
        out.write(value);
        if (nullOut) {
            headImpl.setHeader(HeaderSet::OBJECT_CLASS);
        }
    }

    // Check User Defined Headers
    for (int i = 0; i < 16; i++) {

        //Unicode String Header
        if (headImpl.getHeader(i + 0x30, stringHeader)) {
            out.write(i + 0x30);
            value = ObexHelper::convertToUnicodeByteArray(stringHeader);
            length = (int)value.size() + 3;
            lengthArray[0] = (uint8_t)(255 & (length >> 8));
            lengthArray[1] = (uint8_t)(255 & length);
            out.write(lengthArray);
            out.write(value);
            if (nullOut) {
                headImpl.setHeader(i + 0x30);
            }
        }

        // Byte Sequence Header
        if (headImpl.getHeader(i + 0x70, value)) {
            out.write(i + 0x70);
            length = (int)value.size() + 3;
            lengthArray[0] = (uint8_t)(255 & (length >> 8));
            lengthArray[1] = (uint8_t)(255 & length);
            out.write(lengthArray);
            out.write(value);
            if (nullOut) {
                headImpl.setHeader(i + 0x70);
            }
        }

        // Byte Header
        if (headImpl.getHeader(i + 0xB0, byteHeader)) {
            out.write(i + 0xB0);
            out.write((int)byteHeader);
            if (nullOut) {
                headImpl.setHeader(i + 0xB0);
            }
        }

        // Integer header
        if (headImpl.getHeader(i + 0xF0, intHeader)) {
            out.write(i + 0xF0);
            out.write(ObexHelper::convertToByteArray(intHeader));
            if (nullOut) {
                headImpl.setHeader(i + 0xF0);
            }
        }
    }

    // Add the authentication challenge header
    if (!headImpl.mAuthChall.empty()) {
        out.write((int)HeaderSet::AUTH_CHALLENGE);
        length = (int)headImpl.mAuthChall.size() + 3;
        lengthArray[0] = (uint8_t)(255 & (length >> 8));
        lengthArray[1] = (uint8_t)(255 & length);
        out.write(lengthArray);
        out.write(headImpl.mAuthChall);
        if (nullOut) {
            headImpl.mAuthChall.clear();   /* Java: mAuthChall = null */
        }
    }

    // Add the authentication response header
    if (!headImpl.mAuthResp.empty()) {
        out.write((int)HeaderSet::AUTH_RESPONSE);
        length = (int)headImpl.mAuthResp.size() + 3;
        lengthArray[0] = (uint8_t)(255 & (length >> 8));
        lengthArray[1] = (uint8_t)(255 & length);
        out.write(lengthArray);
        out.write(headImpl.mAuthResp);
        if (nullOut) {
            headImpl.mAuthResp.clear();   /* Java: mAuthResp = null */
        }
    }

    // TODO:
    // If the SRM and SRMP header is in use, they must be send in the same OBEX packet
    // But the current structure of the obex code cannot handle this, and therefore
    // it makes sense to put them in the tail of the headers, since we then reduce the
    // chance of enabling SRM to soon. The down side is that SRM cannot be used while
    // transferring non-body headers

    // Add the SRM header
    if (headImpl.getHeader(HeaderSet::SINGLE_RESPONSE_MODE, byteHeader)) {
        out.write((int)HeaderSet::SINGLE_RESPONSE_MODE);
        out.write((int)byteHeader);
        if (nullOut) {
            headImpl.setHeader(HeaderSet::SINGLE_RESPONSE_MODE);
        }
    }

    // Add the SRM parameter header
    if (headImpl.getHeader(HeaderSet::SINGLE_RESPONSE_MODE_PARAMETER, byteHeader)) {
        out.write((int)HeaderSet::SINGLE_RESPONSE_MODE_PARAMETER);
        out.write((int)byteHeader);
        if (nullOut) {
            headImpl.setHeader(HeaderSet::SINGLE_RESPONSE_MODE_PARAMETER);
        }
    }

    return out.toByteArray();
}

int ObexHelper::findHeaderEnd(const std::vector<uint8_t>& headerArray, int start,
        int maxSize) {

    int fullLength = 0;
    int lastLength = -1;
    int index = start;
    int length = 0;

    // TODO: Ensure SRM and SRMP headers are not split into two OBEX packets

    while ((fullLength < maxSize) && (index < (int)headerArray.size())) {
        int headerID = at(headerArray, index);
        lastLength = fullLength;

        switch (headerID & (0xC0)) {

            case 0x00:
                // Fall through
            case 0x40: {
                index++;
                length = at(headerArray, index);
                length = length << 8;
                index++;
                length += at(headerArray, index);
                length -= 3;
                index++;
                index += length;
                fullLength += length + 3;
                break;
            }

            case 0x80: {
                index++;
                index++;
                fullLength += 2;
                break;
            }

            case 0xC0: {
                index += 5;
                fullLength += 5;
                break;
            }
        }

    }

    /*
     * Determine if this is the last header or not
     */
    if (lastLength == 0) {
        /*
         * Since this is the last header, check to see if the size of this
         * header is less then maxSize. If it is, return the length of the
         * header, otherwise return -1. The length of the header is
         * returned since it would be the start of the next header
         */
        if (fullLength < maxSize) {
            return (int)headerArray.size();
        } else {
            return -1;
        }
    } else {
        return lastLength + start;
    }
}

int64_t ObexHelper::convertToLong(const std::vector<uint8_t>& b) {
    int64_t result = 0;
    int64_t value = 0;
    int64_t power = 0;

    for (int i = (int)b.size() - 1; i >= 0; i--) {
        /* Java sign-extends b[i] and adds 256 when negative, which is
         * the unsigned byte value a uint8_t already carries. */
        value = b[(size_t)i];
        result = result | (value << power);
        power += 8;
    }

    return result;
}

std::vector<uint8_t> ObexHelper::convertToByteArray(int64_t l) {
    std::vector<uint8_t> b(4);

    b[0] = (uint8_t)(255 & (l >> 24));
    b[1] = (uint8_t)(255 & (l >> 16));
    b[2] = (uint8_t)(255 & (l >> 8));
    b[3] = (uint8_t)(255 & l);

    return b;
}

std::vector<uint8_t> ObexHelper::convertToUnicodeByteArray(const std::string& s) {
    std::u16string c = utf8ToUtf16(s);   /* Java: s.toCharArray() */
    std::vector<uint8_t> result((c.size() * 2) + 2);
    for (size_t i = 0; i < c.size(); i++) {
        result[(i * 2)] = (uint8_t)(c[i] >> 8);
        result[((i * 2) + 1)] = (uint8_t)c[i];
    }

    // Add the UNICODE null character
    result[result.size() - 2] = 0;
    result[result.size() - 1] = 0;

    return result;
}

std::vector<uint8_t> ObexHelper::getTagValue(uint8_t tag,
        const std::vector<uint8_t>& triplet) {

    int index = findTag(tag, triplet);
    if (index == -1) {
        return std::vector<uint8_t>();   /* Java null: tag absent */
    }

    index++;
    int length = at(triplet, index);

    std::vector<uint8_t> result(length == 0 ? 0 : length, 0);
    index++;
    arraycopy(triplet, index, result, 0, length);

    return result;
}

int ObexHelper::findTag(uint8_t tag, const std::vector<uint8_t>& value) {
    int length = 0;

    if (value.empty()) {   /* Java: value == null */
        return -1;
    }

    int index = 0;

    while ((index < (int)value.size()) && (at(value, index) != tag)) {
        length = at(value, index + 1);
        index += length + 2;
    }

    if (index >= (int)value.size()) {
        return -1;
    }

    return index;
}

std::string ObexHelper::convertToUnicode(const std::vector<uint8_t>& b,
        bool includesNull) {
    if (b.empty()) {
        return std::string();   /* Java null (see the banner) */
    }
    int arrayLength = (int)b.size();
    if (!((arrayLength % 2) == 0)) {
        throw std::invalid_argument("Byte array not of a valid form");
    }
    arrayLength = (arrayLength >> 1);
    if (includesNull) {
        arrayLength -= 1;
    }

    std::u16string c(arrayLength == 0 ? 0 : arrayLength, u'\0');
    for (int i = 0; i < arrayLength; i++) {
        int upper = b[2 * i];
        int lower = b[(2 * i) + 1];
        // If upper and lower both equal 0, it should be the end of string.
        // Ignore left bytes from array to avoid potential issues
        if (upper == 0 && lower == 0) {
            return utf16ToUtf8(c.data(), (size_t)i);
        }

        c[(size_t)i] = (char16_t)((upper << 8) | lower);
    }

    return utf16ToUtf8(c.data(), (size_t)arrayLength);
}

std::vector<uint8_t> ObexHelper::computeMd5Hash(const std::vector<uint8_t>& in) {
    /* Java routes through MessageDigest.getInstance("MD5") and turns
     * the impossible NoSuchAlgorithmException into a RuntimeException;
     * the algorithm below always exists, so nothing can be thrown. */
    Md5 md5;
    md5.update(in.data(), in.size());
    return md5.finish();
}

std::vector<uint8_t> ObexHelper::computeAuthenticationChallenge(
        const std::vector<uint8_t>& nonce, const std::string* realm, bool access,
        bool userID) {
    std::vector<uint8_t> authChall;

    if (nonce.size() != 16) {
        throw std::invalid_argument("Nonce must be 16 bytes long");
    }

    /*
     * The authentication challenge is a byte sequence of the following form
     * byte 0: 0x00 - the tag for the challenge
     * byte 1: 0x10 - the length of the challenge; must be 16
     * byte 2-17: the authentication challenge
     * byte 18: 0x01 - the options tag; this is optional in the spec, but
     *                 we are going to include it in every message
     * byte 19: 0x01 - length of the options; must be 1
     * byte 20: the value of the options; bit 0 is set if user ID is
     *          required; bit 1 is set if access mode is read only
     * byte 21: 0x02 - the tag for authentication realm; only included if
     *                 an authentication realm is specified
     * byte 22: the length of the authentication realm; only included if
     *          the authentication realm is specified
     * byte 23: the encoding scheme of the authentication realm; we will use
     *          the ISO 8859-1 encoding scheme since it is part of the KVM
     * byte 24 & up: the realm if one is specified.
     */
    std::vector<uint8_t> realmBytes;
    if (realm == nullptr) {
        authChall.resize(21);
    } else {
        /* Java measures the realm with String.length() (UTF-16 code
         * units) and then getBytes("ISO8859_1") encodes one byte per
         * code unit — encodeIso8859_1 produces exactly that, so its
         * size is the Java realm.length(). */
        realmBytes = encodeIso8859_1(*realm);
        if (realmBytes.size() >= 255) {
            throw std::invalid_argument("Realm must be less then 255 bytes");
        }
        authChall.resize(24 + realmBytes.size());
        authChall[21] = 0x02;
        authChall[22] = (uint8_t)(realmBytes.size() + 1);
        authChall[23] = 0x01;   // ISO 8859-1 Encoding
        std::copy(realmBytes.begin(), realmBytes.end(), authChall.begin() + 24);
    }

    // Include the nonce field in the header
    authChall[0] = 0x00;
    authChall[1] = 0x10;
    std::copy(nonce.begin(), nonce.end(), authChall.begin() + 2);

    // Include the options header
    authChall[18] = 0x01;
    authChall[19] = 0x01;
    authChall[20] = 0x00;

    if (!access) {
        authChall[20] = (uint8_t)(authChall[20] | 0x02);
    }
    if (userID) {
        authChall[20] = (uint8_t)(authChall[20] | 0x01);
    }

    return authChall;
}

int ObexHelper::getMaxTxPacketSize(const ObexTransport& transport) {
    int size = transport.getMaxTransmitPacketSize();
    return validateMaxPacketSize(size);
}

int ObexHelper::getMaxRxPacketSize(const ObexTransport& transport) {
    int size = transport.getMaxReceivePacketSize();
    return validateMaxPacketSize(size);
}

int ObexHelper::validateMaxPacketSize(int size) {
    if (VDBG && (size > MAX_PACKET_SIZE_INT)) {
        LOGW("The packet size supported for the connection (%d) is larger"
                " than the configured OBEX packet size: %d", size, MAX_PACKET_SIZE_INT);
    }
    if (size != -1 && size < MAX_PACKET_SIZE_INT) {
        if (size < LOWER_LIMIT_MAX_PACKET_SIZE) {
            throw std::invalid_argument(std::to_string(size)
                    + " is less that the lower limit: "
                    + std::to_string(LOWER_LIMIT_MAX_PACKET_SIZE));
        }
        return size;
    }
    return MAX_PACKET_SIZE_INT;
}

} // namespace cdroid
