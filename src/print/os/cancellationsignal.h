/*
 * C++ port of android.os.CancellationSignal (android-35).
 *
 * Deviation from upstream: the binder transport half (setRemote /
 * createTransport / fromTransport, ICancellationSignal) is dropped -- there
 * is no remote caller in-process. The listener contract is kept verbatim:
 * cancel() invokes the listener at most once, outside the lock, and a
 * listener installed after cancellation fires immediately; a listener is
 * never invoked after it has been replaced or removed. The listener is
 * stored by value (std::function, empty = remove) -- no RefBase.
 */
#ifndef __CDROID_OS_CANCELLATIONSIGNAL_H__
#define __CDROID_OS_CANCELLATIONSIGNAL_H__

#include <condition_variable>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <string>

namespace cdroid {
namespace os {

/** Port of android.os.OperationCanceledException. */
class OperationCanceledException : public std::runtime_error {
public:
    explicit OperationCanceledException(const std::string& message = "The operation has been canceled.")
        : std::runtime_error(message)
    {
    }
};

class CancellationSignal final {
public:
    /** java: interface OnCancelListener -- onCancel(). */
    using OnCancelListener = std::function<void()>;

    /** Creates a cancellation signal, initially not canceled. */
    CancellationSignal() = default;

    CancellationSignal(const CancellationSignal&) = delete;
    CancellationSignal& operator=(const CancellationSignal&) = delete;

    /** Returns true if the operation has been canceled. */
    bool isCanceled() const;

    /** Throws OperationCanceledException if the operation has been canceled. */
    void throwIfCanceled() const;

    /**
     * Cancels the operation and signals the cancellation listener. If the
     * operation has not yet started, then it will be canceled as soon as it
     * does. Returns immediately if already canceled.
     */
    void cancel();

    /**
     * Sets the cancellation listener to be called when canceled (empty
     * removes it). If cancel() has already been called, the provided
     * listener is invoked immediately -- from this thread, outside the lock.
     */
    void setOnCancelListener(const OnCancelListener& listener);

private:
    // Java's waitForCancelFinishedLocked: a setter must not install its
    // listener while the old one is mid-invocation, or the "never called
    // after removed" guarantee would break.
    void waitForCancelFinishedLocked(std::unique_lock<std::mutex>& lock);

    mutable std::mutex mLock;
    std::condition_variable mCancelFinished;
    bool mIsCanceled = false;
    bool mCancelInProgress = false;
    OnCancelListener mOnCancelListener;
};

} // namespace os
} // namespace cdroid

#endif /* __CDROID_OS_CANCELLATIONSIGNAL_H__ */
