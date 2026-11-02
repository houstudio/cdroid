#include <algorithm>

#include <obex/applicationparameter.h>

namespace cdroid {

ApplicationParameter::ApplicationParameter() {
    mArray.assign(mMaxLength, 0);
    mLength = 0;
}

void ApplicationParameter::addAPPHeader(uint8_t tag, uint8_t len,
        const std::vector<uint8_t>& value) {
    /* Java's len is a signed byte: 0x80..0xFF is negative, the growth
     * guard `(mLength + len + 2) > mMaxLength` can never fire, and
     * arraycopy(value, 0, mArray, mLength, len) throws on the negative
     * length unconditionally — mirror that instead of appending. */
    if ((int8_t)len < 0) {
        throw std::runtime_error("ApplicationParameter: negative length"
                " (Java negative byte in arraycopy)");
    }
    if ((mLength + len + 2) > mMaxLength) {
        mArray.resize(mLength + 4 * (int)len);
        mMaxLength = mLength + 4 * (int)len;
    }
    /* Java indexes into mArray/value and lets the runtime throw; the
     * checks are consolidated here. The first is reachable only with
     * len == 0 on a full buffer (the growth rule covers len >= 1). */
    if (mLength + len + 2 > (int)mArray.size() || len > (int)value.size()) {
        throw std::runtime_error("ApplicationParameter: index out of bounds");
    }

    mArray[mLength++] = tag;
    mArray[mLength++] = len;
    std::copy(value.begin(), value.begin() + len, mArray.begin() + mLength);
    mLength += len;
}

std::vector<uint8_t> ApplicationParameter::getAPPparam() const {
    return std::vector<uint8_t>(mArray.begin(), mArray.begin() + mLength);
}

} // namespace cdroid
