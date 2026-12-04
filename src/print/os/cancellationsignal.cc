/* Port of android.os.CancellationSignal (android-35). */
#include <os/cancellationsignal.h>

namespace cdroid {
namespace os {

bool CancellationSignal::isCanceled() const
{
    std::lock_guard<std::mutex> lock(mLock);
    return mIsCanceled;
}

void CancellationSignal::throwIfCanceled() const
{
    if (isCanceled()) {
        throw OperationCanceledException();
    }
}

void CancellationSignal::cancel()
{
    OnCancelListener listener;
    {
        std::lock_guard<std::mutex> lock(mLock);
        if (mIsCanceled) {
            return;
        }
        mIsCanceled = true;
        mCancelInProgress = true;
        listener = mOnCancelListener;
    }

    // Invoked outside the lock so the listener may itself call setters.
    if (listener) {
        listener();
    }

    {
        std::lock_guard<std::mutex> lock(mLock);
        mCancelInProgress = false;
        mCancelFinished.notify_all();
    }
}

void CancellationSignal::setOnCancelListener(const OnCancelListener& listener)
{
    {
        std::unique_lock<std::mutex> lock(mLock);
        waitForCancelFinishedLocked(lock);

        // Java short-circuits "same listener" here; std::function has no
        // equality, so every install goes through -- the guarantees above
        // are unaffected (an empty listener is the removal path).
        mOnCancelListener = listener;
        if (!mIsCanceled || !listener) {
            return;
        }
    }

    // Already canceled: fire the new listener now (outside the lock).
    listener();
}

void CancellationSignal::waitForCancelFinishedLocked(std::unique_lock<std::mutex>& lock)
{
    while (mCancelInProgress) {
        mCancelFinished.wait(lock);
    }
}

} // namespace os
} // namespace cdroid
