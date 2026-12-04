/**
 * Port of javax.obex.PrivateInputStream (AOSP obex package, Motorola
 * BSD): the private input stream shared between an Operation and its
 * transport-side processing thread.
 */
#include <obex/privateinputstream.h>

#include <algorithm>

namespace cdroid {

namespace {

/* System.arraycopy equivalent, bounds-checked like the original (Java
 * ArrayIndexOutOfBoundsException -> std::out_of_range). */
void arraycopy(const std::vector<uint8_t>& src, int srcPos,
               std::vector<uint8_t>& dst, int dstPos, int length) {
    if (length < 0 || srcPos < 0 || dstPos < 0
            || (size_t)(srcPos + length) > src.size()
            || (size_t)(dstPos + length) > dst.size()) {
        throw std::out_of_range("index outof bound");
    }
    if (length > 0) {
        std::copy_n(src.begin() + srcPos, length, dst.begin() + dstPos);
    }
}

} // namespace

PrivateInputStream::PrivateInputStream(BaseStream& p)
    : mParent(p), mIndex(0), mOpen(true) {
    /* Java: mData = new byte[0] */
}

int PrivateInputStream::available() {
    std::lock_guard<std::recursive_mutex> lock(mLock);
    ensureOpen();
    return (int)mData.size() - mIndex;
}

int PrivateInputStream::read() {
    std::lock_guard<std::recursive_mutex> lock(mLock);
    ensureOpen();
    while ((int)mData.size() == mIndex) {
        if (!mParent.continueOperation(true, true)) {
            return -1;
        }
    }
    return mData[mIndex++] & 0xFF;
}

int PrivateInputStream::read(std::vector<uint8_t>& b) {
    /* not synchronized in the Java original either */
    return read(b, 0, (int)b.size());
}

int PrivateInputStream::read(std::vector<uint8_t>& b, int offset, int length) {
    std::lock_guard<std::recursive_mutex> lock(mLock);

    /* Java also rejects a null buffer with IOException("buffer is null");
     * a C++ reference cannot be null. */
    if ((offset | length) < 0 || length > (int)b.size() - offset) {
        throw std::out_of_range("index outof bound");
    }
    ensureOpen();

    int currentDataLength = (int)mData.size() - mIndex;
    int remainReadLength = length;
    int offset1 = offset;
    int result = 0;

    while (currentDataLength <= remainReadLength) {
        arraycopy(mData, mIndex, b, offset1, currentDataLength);
        mIndex += currentDataLength;
        offset1 += currentDataLength;
        result += currentDataLength;
        remainReadLength -= currentDataLength;

        if (!mParent.continueOperation(true, true)) {
            return result == 0 ? -1 : result;
        }
        currentDataLength = (int)mData.size() - mIndex;
    }
    if (remainReadLength > 0) {
        arraycopy(mData, mIndex, b, offset1, remainReadLength);
        mIndex += remainReadLength;
        result += remainReadLength;
    }
    return result;
}

void PrivateInputStream::writeBytes(const std::vector<uint8_t>& body, int start) {
    std::lock_guard<std::recursive_mutex> lock(mLock);

    const int length = ((int)body.size() - start) + ((int)mData.size() - mIndex);
    std::vector<uint8_t> temp((size_t)length);

    arraycopy(mData, mIndex, temp, 0, (int)mData.size() - mIndex);
    arraycopy(body, start, temp, (int)mData.size() - mIndex,
              (int)body.size() - start);

    mData = std::move(temp);
    mIndex = 0;
    mCond.notify_all();
}

void PrivateInputStream::ensureOpen() {
    mParent.ensureOpen();
    if (!mOpen) {
        throw std::runtime_error("Input stream is closed");
    }
}

void PrivateInputStream::close() {
    mOpen = false;
    mParent.streamClosed(true);
}

} // namespace cdroid
