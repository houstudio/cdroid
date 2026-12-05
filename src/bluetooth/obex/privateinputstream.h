#ifndef __CDROID_BLUETOOTH_OBEX_PRIVATEINPUTSTREAM_H__
#define __CDROID_BLUETOOTH_OBEX_PRIVATEINPUTSTREAM_H__

#include <condition_variable>
#include <mutex>
#include <vector>

#include <obex/basestream.h>

namespace cdroid {

/**
 * Port of javax.obex.PrivateInputStream: the input stream the Operation
 * objects in this package read from. The transport side appends received
 * body data with writeBytes(); a reader that drained the buffer blocks
 * in read() while continueOperation() pumps the operation forward.
 * Java's synchronized methods map to the per-object monitor below — a
 * recursive one, because Java monitors are reentrant: read() holds the
 * monitor while continueOperation() re-enters writeBytes() on this same
 * object (the real Operation classes deliver body data that way).
 * writeBytes() notifyAll()s the condition variable like the original.
 */
class PrivateInputStream final : public InputStream {
public:
    /* p: the connection this input stream is for. */
    explicit PrivateInputStream(BaseStream& p);

    /* Bytes readable without blocking. */
    int available() override;

    /* Next byte, 0..255, or -1 at end of stream; blocks until the parent
     * operation delivers data or completes. */
    int read() override;

    int read(std::vector<uint8_t>& b) override;

    int read(std::vector<uint8_t>& b, int offset, int length) override;

    /* Allows the OperationImpl thread to add body data to the input
     * stream. body: the data to add; start: where in body to start
     * copying. */
    void writeBytes(const std::vector<uint8_t>& body, int start);

    /* Closes the stream; the parent is told via streamClosed(true). */
    void close() override;

private:
    /* Verifies that this stream is open; throws when it is not. */
    void ensureOpen();

    PrivateInputStream(const PrivateInputStream&) = delete;
    PrivateInputStream& operator=(const PrivateInputStream&) = delete;

    BaseStream& mParent;
    std::vector<uint8_t> mData;
    int mIndex;
    bool mOpen;
    /* the object's monitor, for Java synchronized methods (reentrant,
     * like a Java monitor — see the class comment) */
    mutable std::recursive_mutex mLock;
    std::condition_variable mCond;
};

} // namespace cdroid

#endif /* __CDROID_BLUETOOTH_OBEX_PRIVATEINPUTSTREAM_H__ */
