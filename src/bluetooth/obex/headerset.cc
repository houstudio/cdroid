/*********************************************************************************
 * Port of javax.obex.HeaderSet (see headerset.h for the container contract).
 * Storage and null/empty semantics follow the Java original member by
 * member; the typed setHeader()/getHeader() overloads share the Java
 * switch tables through verifySetType()/verifyGetType().
 *********************************************************************************/

#include <obex/headerset.h>

#include <random>
#include <stdexcept>

#include <obex/obexhelper.h>

namespace cdroid {

HeaderSet::HeaderSet() {
    /* Java allocated the four 16-slot user defined arrays here; the port
     * keeps them as statically sized pointer arrays, all null. */
    responseCode = -1;
}

HeaderSet::HeaderSet(const HeaderSet& other) {
    responseCode = -1;
    copyFrom(other);
}

HeaderSet& HeaderSet::operator=(const HeaderSet& other) {
    if (this != &other) {
        clear();
        copyFrom(other);
    }
    return *this;
}

HeaderSet::~HeaderSet() {
    clear();
}

void HeaderSet::setEmptyNameHeader() {
    delete mName;
    mName = nullptr;
    mEmptyName = true;
}

bool HeaderSet::getEmptyNameHeader() const {
    return mEmptyName;
}

void HeaderSet::setHeader(int headerID) {
    /* Java passed null as the headerValue: every defined header accepts
     * it and is removed from the set. */
    verifySetType(headerID, NULL_VALUE);

    switch (headerID) {
        case COUNT:
            delete mCount;
            mCount = nullptr;
            break;
        case NAME:
            mEmptyName = false;
            delete mName;
            mName = nullptr;
            break;
        case TYPE:
            delete mType;
            mType = nullptr;
            break;
        case LENGTH:
            delete mLength;
            mLength = nullptr;
            break;
        case TIME_ISO_8601:
            delete mIsoTime;
            mIsoTime = nullptr;
            break;
        case TIME_4_BYTE:
            delete mByteTime;
            mByteTime = nullptr;
            break;
        case DESCRIPTION:
            delete mDescription;
            mDescription = nullptr;
            break;
        case TARGET:
            delete mTarget;
            mTarget = nullptr;
            break;
        case HTTP:
            delete mHttpHeader;
            mHttpHeader = nullptr;
            break;
        case WHO:
            delete mWho;
            mWho = nullptr;
            break;
        case OBJECT_CLASS:
            delete mObjectClass;
            mObjectClass = nullptr;
            break;
        case APPLICATION_PARAMETER:
            delete mAppParam;
            mAppParam = nullptr;
            break;
        case SINGLE_RESPONSE_MODE:
            delete mSingleResponseMode;
            mSingleResponseMode = nullptr;
            break;
        case SINGLE_RESPONSE_MODE_PARAMETER:
            delete mSrmParam;
            mSrmParam = nullptr;
            break;
        default:
            if ((headerID >= 0x30) && (headerID <= 0x3F)) {
                delete mUnicodeUserDefined[headerID - 0x30];
                mUnicodeUserDefined[headerID - 0x30] = nullptr;
            } else if ((headerID >= 0x70) && (headerID <= 0x7F)) {
                delete mSequenceUserDefined[headerID - 0x70];
                mSequenceUserDefined[headerID - 0x70] = nullptr;
            } else if ((headerID >= 0xB0) && (headerID <= 0xBF)) {
                delete mByteUserDefined[headerID - 0xB0];
                mByteUserDefined[headerID - 0xB0] = nullptr;
            } else {
                /* 0xF0..0xFF — the only range verifySetType() left. */
                delete mIntegerUserDefined[headerID - 0xF0];
                mIntegerUserDefined[headerID - 0xF0] = nullptr;
            }
            break;
    }
}

void HeaderSet::setHeader(int headerID, int64_t headerValue) {
    verifySetType(headerID, LONG_VALUE);

    int64_t temp = headerValue;
    if (headerID == COUNT) {
        if ((temp < 0LL) || (temp > 0xFFFFFFFFLL)) {
            throw std::invalid_argument("Count must be between 0 and 0xFFFFFFFF");
        }
        delete mCount;
        mCount = new int64_t(temp);
    } else if (headerID == LENGTH) {
        if ((temp < 0LL) || (temp > 0xFFFFFFFFLL)) {
            throw std::invalid_argument("Length must be between 0 and 0xFFFFFFFF");
        }
        delete mLength;
        mLength = new int64_t(temp);
    } else {
        /* Integer user defined 0xF0..0xFF — guaranteed by verifySetType(). */
        if ((temp < 0LL) || (temp > 0xFFFFFFFFLL)) {
            throw std::invalid_argument("Integer User Defined must be between 0 and 0xFFFFFFFF");
        }
        delete mIntegerUserDefined[headerID - 0xF0];
        mIntegerUserDefined[headerID - 0xF0] = new int64_t(temp);
    }
}

void HeaderSet::setHeader(int headerID, const std::string& headerValue) {
    verifySetType(headerID, STRING_VALUE);

    if (headerID == NAME) {
        mEmptyName = false;
        delete mName;
        mName = new std::string(headerValue);
    } else if (headerID == TYPE) {
        delete mType;
        mType = new std::string(headerValue);
    } else if (headerID == DESCRIPTION) {
        delete mDescription;
        mDescription = new std::string(headerValue);
    } else {
        /* Unicode string user defined 0x30..0x3F. */
        delete mUnicodeUserDefined[headerID - 0x30];
        mUnicodeUserDefined[headerID - 0x30] = new std::string(headerValue);
    }
}

void HeaderSet::setHeader(int headerID, const std::vector<uint8_t>& headerValue) {
    verifySetType(headerID, BYTES_VALUE);

    /* Java copied the array into the slot (System.arraycopy) — the store
     * is a clone. */
    std::vector<uint8_t>** slot;
    switch (headerID) {
        case TARGET:
            slot = &mTarget;
            break;
        case HTTP:
            slot = &mHttpHeader;
            break;
        case WHO:
            slot = &mWho;
            break;
        case OBJECT_CLASS:
            slot = &mObjectClass;
            break;
        case APPLICATION_PARAMETER:
            slot = &mAppParam;
            break;
        default:
            /* Byte sequence user defined 0x70..0x7F. */
            slot = &mSequenceUserDefined[headerID - 0x70];
            break;
    }
    delete *slot;
    *slot = new std::vector<uint8_t>(headerValue);
}

void HeaderSet::setHeader(int headerID, uint8_t headerValue) {
    verifySetType(headerID, BYTE_VALUE);

    uint8_t** slot;
    if (headerID == SINGLE_RESPONSE_MODE) {
        slot = &mSingleResponseMode;
    } else if (headerID == SINGLE_RESPONSE_MODE_PARAMETER) {
        slot = &mSrmParam;
    } else {
        /* Byte user defined 0xB0..0xBF. */
        slot = &mByteUserDefined[headerID - 0xB0];
    }
    delete *slot;
    *slot = new uint8_t(headerValue);
}

void HeaderSet::setHeader(int headerID, const ObexCalendar& headerValue) {
    verifySetType(headerID, CALENDAR_VALUE);

    if (headerID == TIME_ISO_8601) {
        delete mIsoTime;
        mIsoTime = new ObexCalendar(headerValue);
    } else {
        /* TIME_4_BYTE — guaranteed by verifySetType(). */
        delete mByteTime;
        mByteTime = new ObexCalendar(headerValue);
    }
}

bool HeaderSet::getHeader(int headerID, int64_t& headerValue) const {
    verifyGetType(headerID, LONG_VALUE);

    const int64_t* value;
    if (headerID == COUNT) {
        value = mCount;
    } else if (headerID == LENGTH) {
        value = mLength;
    } else {
        /* Integer user defined 0xF0..0xFF — guaranteed by verifyGetType(). */
        value = mIntegerUserDefined[headerID - 0xF0];
    }
    if (value == nullptr) {
        return false;
    }
    headerValue = *value;
    return true;
}

bool HeaderSet::getHeader(int headerID, std::string& headerValue) const {
    verifyGetType(headerID, STRING_VALUE);

    const std::string* value;
    if (headerID == NAME) {
        value = mName;
    } else if (headerID == TYPE) {
        value = mType;
    } else if (headerID == DESCRIPTION) {
        value = mDescription;
    } else {
        /* Unicode string user defined 0x30..0x3F. */
        value = mUnicodeUserDefined[headerID - 0x30];
    }
    if (value == nullptr) {
        return false;
    }
    headerValue = *value;
    return true;
}

bool HeaderSet::getHeader(int headerID, std::vector<uint8_t>& headerValue) const {
    verifyGetType(headerID, BYTES_VALUE);

    if (headerID == CONNECTION_ID) {
        /* The Java-public field: an absent id is the null byte[] the
         * sessions test for, carried as an empty vector. */
        if (mConnectionID.empty()) {
            return false;
        }
        headerValue = mConnectionID;
        return true;
    }

    const std::vector<uint8_t>* value;
    switch (headerID) {
        case TARGET:
            value = mTarget;
            break;
        case HTTP:
            value = mHttpHeader;
            break;
        case WHO:
            value = mWho;
            break;
        case OBJECT_CLASS:
            value = mObjectClass;
            break;
        case APPLICATION_PARAMETER:
            value = mAppParam;
            break;
        default:
            /* Byte sequence user defined 0x70..0x7F. */
            value = mSequenceUserDefined[headerID - 0x70];
            break;
    }
    if (value == nullptr) {
        return false;
    }
    headerValue = *value;
    return true;
}

bool HeaderSet::getHeader(int headerID, uint8_t& headerValue) const {
    verifyGetType(headerID, BYTE_VALUE);

    const uint8_t* value;
    if (headerID == SINGLE_RESPONSE_MODE) {
        value = mSingleResponseMode;
    } else if (headerID == SINGLE_RESPONSE_MODE_PARAMETER) {
        value = mSrmParam;
    } else {
        /* Byte user defined 0xB0..0xBF. */
        value = mByteUserDefined[headerID - 0xB0];
    }
    if (value == nullptr) {
        return false;
    }
    headerValue = *value;
    return true;
}

bool HeaderSet::getHeader(int headerID, ObexCalendar& headerValue) const {
    verifyGetType(headerID, CALENDAR_VALUE);

    const ObexCalendar* value = (headerID == TIME_ISO_8601) ? mIsoTime : mByteTime;
    if (value == nullptr) {
        return false;
    }
    headerValue = *value;
    return true;
}

std::vector<int> HeaderSet::getHeaderList() const {
    /* Java accumulated the ids into a ByteArrayOutputStream and widened
     * the bytes back to positive ints; the port collects the ids
     * directly, in the same order. The CONNECTION ID, the authentication
     * headers and the body headers are not listed, exactly as in the
     * original. */
    std::vector<int> out;

    if (mCount != nullptr) {
        out.push_back((int)COUNT);
    }
    if (mName != nullptr) {
        out.push_back((int)NAME);
    }
    if (mType != nullptr) {
        out.push_back((int)TYPE);
    }
    if (mLength != nullptr) {
        out.push_back((int)LENGTH);
    }
    if (mIsoTime != nullptr) {
        out.push_back((int)TIME_ISO_8601);
    }
    if (mByteTime != nullptr) {
        out.push_back((int)TIME_4_BYTE);
    }
    if (mDescription != nullptr) {
        out.push_back((int)DESCRIPTION);
    }
    if (mTarget != nullptr) {
        out.push_back((int)TARGET);
    }
    if (mHttpHeader != nullptr) {
        out.push_back((int)HTTP);
    }
    if (mWho != nullptr) {
        out.push_back((int)WHO);
    }
    if (mAppParam != nullptr) {
        out.push_back((int)APPLICATION_PARAMETER);
    }
    if (mObjectClass != nullptr) {
        out.push_back((int)OBJECT_CLASS);
    }
    if (mSingleResponseMode != nullptr) {
        out.push_back((int)SINGLE_RESPONSE_MODE);
    }
    if (mSrmParam != nullptr) {
        out.push_back((int)SINGLE_RESPONSE_MODE_PARAMETER);
    }

    for (int i = 0x30; i < 0x40; i++) {
        if (mUnicodeUserDefined[i - 0x30] != nullptr) {
            out.push_back(i);
        }
    }

    for (int i = 0x70; i < 0x80; i++) {
        if (mSequenceUserDefined[i - 0x70] != nullptr) {
            out.push_back(i);
        }
    }

    for (int i = 0xB0; i < 0xC0; i++) {
        if (mByteUserDefined[i - 0xB0] != nullptr) {
            out.push_back(i);
        }
    }

    for (int i = 0xF0; i < 0x100; i++) {
        if (mIntegerUserDefined[i - 0xF0] != nullptr) {
            out.push_back(i);
        }
    }

    /* Java returned null when no header is set; the port returns the
     * empty vector. */
    return out;
}

void HeaderSet::createAuthenticationChallenge(const std::string* realm, bool userID, bool access) {
    nonce.clear();
    nonce.resize(16);
    /* Java kept a lazily created java.security.SecureRandom member and
     * filled each nonce byte with the low 8 bits of nextInt(); the port
     * takes the low 8 bits of successive std::random_device draws (the
     * OS entropy source). */
    std::random_device random;
    for (int i = 0; i < 16; i++) {
        nonce[i] = (uint8_t)random();
    }

    mAuthChall = ObexHelper::computeAuthenticationChallenge(nonce, realm, access, userID);
}

int HeaderSet::getResponseCode() const {
    if (responseCode == -1) {
        throw std::runtime_error("May not be called on a server");
    } else {
        return responseCode;
    }
}

void HeaderSet::verifySetType(int headerID, ValueKind kind) {
    const char* message = nullptr;

    switch (headerID) {
        case COUNT:
            if ((kind != LONG_VALUE) && (kind != NULL_VALUE)) message = "Count must be a Long";
            break;
        case NAME:
            if ((kind != STRING_VALUE) && (kind != NULL_VALUE)) message = "Name must be a String";
            break;
        case TYPE:
            if ((kind != STRING_VALUE) && (kind != NULL_VALUE)) message = "Type must be a String";
            break;
        case LENGTH:
            if ((kind != LONG_VALUE) && (kind != NULL_VALUE)) message = "Length must be a Long";
            break;
        case TIME_ISO_8601:
            if ((kind != CALENDAR_VALUE) && (kind != NULL_VALUE)) {
                message = "Time ISO 8601 must be a Calendar";
            }
            break;
        case TIME_4_BYTE:
            if ((kind != CALENDAR_VALUE) && (kind != NULL_VALUE)) {
                message = "Time 4 Byte must be a Calendar";
            }
            break;
        case DESCRIPTION:
            if ((kind != STRING_VALUE) && (kind != NULL_VALUE)) {
                message = "Description must be a String";
            }
            break;
        case TARGET:
            if ((kind != BYTES_VALUE) && (kind != NULL_VALUE)) message = "Target must be a byte array";
            break;
        case HTTP:
            if ((kind != BYTES_VALUE) && (kind != NULL_VALUE)) message = "HTTP must be a byte array";
            break;
        case WHO:
            if ((kind != BYTES_VALUE) && (kind != NULL_VALUE)) message = "WHO must be a byte array";
            break;
        case OBJECT_CLASS:
            if ((kind != BYTES_VALUE) && (kind != NULL_VALUE)) {
                message = "Object Class must be a byte array";
            }
            break;
        case APPLICATION_PARAMETER:
            if ((kind != BYTES_VALUE) && (kind != NULL_VALUE)) {
                message = "Application Parameter must be a byte array";
            }
            break;
        case SINGLE_RESPONSE_MODE:
            if ((kind != BYTE_VALUE) && (kind != NULL_VALUE)) {
                message = "Single Response Mode must be a Byte";
            }
            break;
        case SINGLE_RESPONSE_MODE_PARAMETER:
            if ((kind != BYTE_VALUE) && (kind != NULL_VALUE)) {
                message = "Single Response Mode Parameter must be a Byte";
            }
            break;
        default:
            /* Verify that it was not a Unicode String user Defined. */
            if ((headerID >= 0x30) && (headerID <= 0x3F)) {
                if ((kind != STRING_VALUE) && (kind != NULL_VALUE)) {
                    message = "Unicode String User Defined must be a String";
                }
            } else if ((headerID >= 0x70) && (headerID <= 0x7F)) {
                /* Verify that it was not a byte sequence user defined value. */
                if ((kind != BYTES_VALUE) && (kind != NULL_VALUE)) {
                    message = "Byte Sequence User Defined must be a byte array";
                }
            } else if ((headerID >= 0xB0) && (headerID <= 0xBF)) {
                /* Verify that it was not a Byte user Defined. */
                if ((kind != BYTE_VALUE) && (kind != NULL_VALUE)) {
                    message = "ByteUser Defined must be a Byte";
                }
            } else if ((headerID >= 0xF0) && (headerID <= 0xFF)) {
                /* Verify that it was not the 4 byte unsigned integer user
                 * defined header. */
                if ((kind != LONG_VALUE) && (kind != NULL_VALUE)) {
                    message = "Integer User Defined must be a Long";
                }
            } else {
                /* The typo in the message above is the original's; ids
                 * outside every header (including BODY, END_OF_BODY, the
                 * auth headers and CONNECTION_ID, which setHeader() does
                 * not accept) land here. */
                message = "Invalid Header Identifier";
            }
            break;
    }

    if (message != nullptr) {
        throw std::invalid_argument(message);
    }
}

void HeaderSet::verifyGetType(int headerID, ValueKind kind) {
    /* The family map of Java getHeader()'s switch: CONNECTION_ID is
     * readable as a byte[] here although setHeader() rejects it. A kind
     * mismatch would be a failing cast in Java
     * (ClassCastException); this port throws the family message instead. */
    const char* message = nullptr;

    switch (headerID) {
        case COUNT:
            if (kind != LONG_VALUE) message = "Count must be a Long";
            break;
        case NAME:
            if (kind != STRING_VALUE) message = "Name must be a String";
            break;
        case TYPE:
            if (kind != STRING_VALUE) message = "Type must be a String";
            break;
        case LENGTH:
            if (kind != LONG_VALUE) message = "Length must be a Long";
            break;
        case TIME_ISO_8601:
            if (kind != CALENDAR_VALUE) message = "Time ISO 8601 must be a Calendar";
            break;
        case TIME_4_BYTE:
            if (kind != CALENDAR_VALUE) message = "Time 4 Byte must be a Calendar";
            break;
        case DESCRIPTION:
            if (kind != STRING_VALUE) message = "Description must be a String";
            break;
        case TARGET:
            if (kind != BYTES_VALUE) message = "Target must be a byte array";
            break;
        case HTTP:
            if (kind != BYTES_VALUE) message = "HTTP must be a byte array";
            break;
        case WHO:
            if (kind != BYTES_VALUE) message = "WHO must be a byte array";
            break;
        case CONNECTION_ID:
            if (kind != BYTES_VALUE) message = "Connection ID must be a byte array";
            break;
        case OBJECT_CLASS:
            if (kind != BYTES_VALUE) message = "Object Class must be a byte array";
            break;
        case APPLICATION_PARAMETER:
            if (kind != BYTES_VALUE) message = "Application Parameter must be a byte array";
            break;
        case SINGLE_RESPONSE_MODE:
            if (kind != BYTE_VALUE) message = "Single Response Mode must be a Byte";
            break;
        case SINGLE_RESPONSE_MODE_PARAMETER:
            if (kind != BYTE_VALUE) message = "Single Response Mode Parameter must be a Byte";
            break;
        default:
            /* Verify that it was not a Unicode String user Defined. */
            if ((headerID >= 0x30) && (headerID <= 0x3F)) {
                if (kind != STRING_VALUE) message = "Unicode String User Defined must be a String";
            } else if ((headerID >= 0x70) && (headerID <= 0x7F)) {
                /* Verify that it was not a byte sequence user defined header. */
                if (kind != BYTES_VALUE) message = "Byte Sequence User Defined must be a byte array";
            } else if ((headerID >= 0xB0) && (headerID <= 0xBF)) {
                /* Verify that it was not a byte user defined header. */
                if (kind != BYTE_VALUE) message = "ByteUser Defined must be a Byte";
            } else if ((headerID >= 0xF0) && (headerID <= 0xFF)) {
                /* Verify that it was not a integer user defined header. */
                if (kind != LONG_VALUE) message = "Integer User Defined must be a Long";
            } else {
                message = "Invalid Header Identifier";
            }
            break;
    }

    if (message != nullptr) {
        throw std::invalid_argument(message);
    }
}

void HeaderSet::clear() {
    delete mCount;
    mCount = nullptr;
    delete mName;
    mName = nullptr;
    mEmptyName = false;
    delete mType;
    mType = nullptr;
    delete mLength;
    mLength = nullptr;
    delete mIsoTime;
    mIsoTime = nullptr;
    delete mByteTime;
    mByteTime = nullptr;
    delete mDescription;
    mDescription = nullptr;
    delete mTarget;
    mTarget = nullptr;
    delete mHttpHeader;
    mHttpHeader = nullptr;
    delete mWho;
    mWho = nullptr;
    delete mAppParam;
    mAppParam = nullptr;
    delete mObjectClass;
    mObjectClass = nullptr;
    delete mSingleResponseMode;
    mSingleResponseMode = nullptr;
    delete mSrmParam;
    mSrmParam = nullptr;
    for (int i = 0; i < 16; i++) {
        delete mUnicodeUserDefined[i];
        mUnicodeUserDefined[i] = nullptr;
        delete mSequenceUserDefined[i];
        mSequenceUserDefined[i] = nullptr;
        delete mByteUserDefined[i];
        mByteUserDefined[i] = nullptr;
        delete mIntegerUserDefined[i];
        mIntegerUserDefined[i] = nullptr;
    }
    nonce.clear();
    mAuthChall.clear();
    mAuthResp.clear();
    mConnectionID.clear();
    responseCode = -1;
}

void HeaderSet::copyFrom(const HeaderSet& other) {
    /* Java-public wire fields and the response code travel with the copy. */
    nonce = other.nonce;
    mAuthChall = other.mAuthChall;
    mAuthResp = other.mAuthResp;
    mConnectionID = other.mConnectionID;
    responseCode = other.responseCode;

    mEmptyName = other.mEmptyName;

    mCount = other.mCount != nullptr ? new int64_t(*other.mCount) : nullptr;
    mName = other.mName != nullptr ? new std::string(*other.mName) : nullptr;
    mType = other.mType != nullptr ? new std::string(*other.mType) : nullptr;
    mLength = other.mLength != nullptr ? new int64_t(*other.mLength) : nullptr;
    mIsoTime = other.mIsoTime != nullptr ? new ObexCalendar(*other.mIsoTime) : nullptr;
    mByteTime = other.mByteTime != nullptr ? new ObexCalendar(*other.mByteTime) : nullptr;
    mDescription =
            other.mDescription != nullptr ? new std::string(*other.mDescription) : nullptr;
    mTarget = other.mTarget != nullptr ? new std::vector<uint8_t>(*other.mTarget) : nullptr;
    mHttpHeader =
            other.mHttpHeader != nullptr ? new std::vector<uint8_t>(*other.mHttpHeader) : nullptr;
    mWho = other.mWho != nullptr ? new std::vector<uint8_t>(*other.mWho) : nullptr;
    mAppParam = other.mAppParam != nullptr ? new std::vector<uint8_t>(*other.mAppParam) : nullptr;
    mObjectClass =
            other.mObjectClass != nullptr ? new std::vector<uint8_t>(*other.mObjectClass) : nullptr;
    mSingleResponseMode =
            other.mSingleResponseMode != nullptr ? new uint8_t(*other.mSingleResponseMode) : nullptr;
    mSrmParam = other.mSrmParam != nullptr ? new uint8_t(*other.mSrmParam) : nullptr;
    for (int i = 0; i < 16; i++) {
        mUnicodeUserDefined[i] =
                other.mUnicodeUserDefined[i] != nullptr
                        ? new std::string(*other.mUnicodeUserDefined[i])
                        : nullptr;
        mSequenceUserDefined[i] =
                other.mSequenceUserDefined[i] != nullptr
                        ? new std::vector<uint8_t>(*other.mSequenceUserDefined[i])
                        : nullptr;
        mByteUserDefined[i] = other.mByteUserDefined[i] != nullptr
                        ? new uint8_t(*other.mByteUserDefined[i])
                        : nullptr;
        mIntegerUserDefined[i] = other.mIntegerUserDefined[i] != nullptr
                        ? new int64_t(*other.mIntegerUserDefined[i])
                        : nullptr;
    }
}

} // namespace cdroid
