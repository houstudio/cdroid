/**
 * Port of javax.obex.PrivateOutputStream (AOSP obex package, Motorola
 * BSD): the private output stream shared between an Operation and its
 * writer side, packet-throttled by the parent operation.
 */
#include <obex/privateoutputstream.h>

#include <algorithm>

namespace cdroid {

PrivateOutputStream::PrivateOutputStream(BaseStream& p, int maxSize)
    : mParent(p), mOpen(true), mMaxPacketSize(maxSize) {
}

int PrivateOutputStream::size() const {
    /* not synchronized in the Java original either; mArray locks itself */
    return mArray.size();
}

void PrivateOutputStream::write(int b) {
    std::lock_guard<std::recursive_mutex> lock(mLock);
    ensureOpen();
    mParent.ensureNotDone();
    mArray.write(b);
    if (mArray.size() == mMaxPacketSize) {
        mParent.continueOperation(true, false);
    }
}

void PrivateOutputStream::write(const std::vector<uint8_t>& buffer) {
    /* not synchronized in the Java original either */
    write(buffer, 0, (int)buffer.size());
}

void PrivateOutputStream::write(const std::vector<uint8_t>& buffer, int offset,
                                int count) {
    std::lock_guard<std::recursive_mutex> lock(mLock);
    int offset1 = offset;
    int remainLength = count;

    /* Java also rejects a null buffer with IOException("buffer is null");
     * a C++ reference cannot be null. */
    if ((offset | count) < 0 || count > (int)buffer.size() - offset) {
        throw std::out_of_range("index outof bound");
    }

    ensureOpen();
    mParent.ensureNotDone();
    while ((mArray.size() + remainLength) >= mMaxPacketSize) {
        const int bufferLeft = mMaxPacketSize - mArray.size();
        mArray.write(buffer, offset1, bufferLeft);
        offset1 += bufferLeft;
        remainLength -= bufferLeft;
        mParent.continueOperation(true, false);
    }
    if (remainLength > 0) {
        mArray.write(buffer, offset1, remainLength);
    }
}

std::vector<uint8_t> PrivateOutputStream::readBytes(int size) {
    std::lock_guard<std::recursive_mutex> lock(mLock);
    if (mArray.size() > 0) {
        std::vector<uint8_t> temp = mArray.toByteArray();
        mArray.reset();
        std::vector<uint8_t> result((size_t)size);
        /* throws std::out_of_range where Java's System.arraycopy would
         * throw ArrayIndexOutOfBoundsException (fewer than size bytes
         * buffered) */
        if (size < 0 || (size_t)size > temp.size()) {
            throw std::out_of_range("index outof bound");
        }
        std::copy(temp.begin(), temp.begin() + size, result.begin());
        if ((int)temp.size() != size) {
            mArray.write(temp, size, (int)temp.size() - size);
        }
        return result;
    } else {
        /* Java returns null */
        return std::vector<uint8_t>();
    }
}

void PrivateOutputStream::ensureOpen() {
    mParent.ensureOpen();
    if (!mOpen) {
        throw std::runtime_error("Output stream is closed");
    }
}

void PrivateOutputStream::close() {
    mOpen = false;
    mParent.streamClosed(false);
}

bool PrivateOutputStream::isClosed() const {
    return !mOpen;
}

} // namespace cdroid
