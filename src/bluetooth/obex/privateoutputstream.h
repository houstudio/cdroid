#ifndef __CDROID_BLUETOOTH_OBEX_PRIVATEOUTPUTSTREAM_H__
#define __CDROID_BLUETOOTH_OBEX_PRIVATEOUTPUTSTREAM_H__

#include <mutex>
#include <vector>

#include <obex/basestream.h>

namespace cdroid {

/**
 * Port of javax.obex.PrivateOutputStream: the output stream the
 * Operation objects in this package write to. Bytes accumulate in a
 * ByteArrayOutputStream; when the negotiated packet size is reached the
 * parent operation is asked to continueOperation() (which drains a
 * packet with readBytes()) before more bytes are accepted. Java's
 * synchronized methods map to the per-object monitor below — a
 * recursive one, because Java monitors are reentrant: write() holds the
 * monitor while continueOperation() re-enters readBytes() on this same
 * object.
 */
class PrivateOutputStream final : public OutputStream {
public:
    /* p: the connection that this stream runs over; maxSize: the OBEX
     * packet size at which the parent is asked to send. */
    PrivateOutputStream(BaseStream& p, int maxSize);

    /* Bytes written to the stream so far. */
    int size() const;

    void write(int b) override;

    void write(const std::vector<uint8_t>& buffer) override;

    void write(const std::vector<uint8_t>& buffer, int offset, int count) override;

    /* Reads the bytes that have been written to this stream: returns
     * exactly size bytes, keeping any surplus buffered; an empty result
     * stands for the Java null "nothing has been written". */
    std::vector<uint8_t> readBytes(int size);

    /* Closes the stream; the parent is told via streamClosed(false). */
    void close() override;

    /* true if the connection is closed. */
    bool isClosed() const;

private:
    /* Verifies that this stream is open; throws when it is not. */
    void ensureOpen();

    PrivateOutputStream(const PrivateOutputStream&) = delete;
    PrivateOutputStream& operator=(const PrivateOutputStream&) = delete;

    BaseStream& mParent;
    ByteArrayOutputStream mArray;
    bool mOpen;
    int mMaxPacketSize;
    /* the object's monitor, for Java synchronized methods (reentrant,
     * like a Java monitor — see the class comment) */
    mutable std::recursive_mutex mLock;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_PRIVATEOUTPUTSTREAM_H__ */
