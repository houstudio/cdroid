/*
 * C++ port of com.android.bips.ipp.GetCapabilitiesTask: a background task
 * that queries a specific URI for its complete capabilities.
 *
 * The natives are replaced by direct cdroid::net::ipp calls: doInBackground
 * probes the device with a TCP connect (Java: a plain Socket) and then runs
 * net::ipp::getCapabilities. The result is a heap LocalPrinterCapabilities
 * owned by the receiver of onPostExecute (nullptr on failure), matching the
 * Java null-capabilities contract.
 *
 * PriorityLock (com.android.bips.util.PriorityLock) is ported inline: do not
 * permit more than a single concurrent capabilities call, always letting
 * priority attempts go first.
 */
#ifndef __CDROID_BIPS_IPP_GETCAPABILITIESTASK_H__
#define __CDROID_BIPS_IPP_GETCAPABILITIESTASK_H__

#include <bips/discoveredprinter.h>
#include <bips/ipp/backend.h>
#include <net/ipp/ipphelper.h>
#include <net/ipp/localprintercapabilities.h>
#include <os/asynctask.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace cdroid {
namespace bips {

class Backend;

/** Port of com.android.bips.util.PriorityLock. */
class PriorityLock final {
public:
    /** Return when locked, always giving priority to the highest request. */
    void lock(int priority) {
        std::unique_lock<std::mutex> uniqueLock(mMutex);
        if (mLocked) {
            mPriorities.push_back(priority);
            std::sort(mPriorities.begin(), mPriorities.end());
            while (mLocked || priority < mPriorities.back()) {
                mCondition.wait(uniqueLock);
                // Re-sort: new (possibly higher) priorities may have arrived.
                std::sort(mPriorities.begin(), mPriorities.end());
            }
            mPriorities.erase(std::find(mPriorities.begin(), mPriorities.end(), priority));
        }
        mLocked = true;
    }

    /** Unlock this object (when it is already locked). */
    void unlock() {
        std::lock_guard<std::mutex> lock(mMutex);
        mLocked = false;
        mCondition.notify_all();
    }

private:
    std::mutex mMutex;
    std::condition_variable mCondition;
    bool mLocked = false;
    std::vector<int> mPriorities;
};

class GetCapabilitiesTask : public cdroid::os::AsyncTask<void*, void,
        cdroid::net::ipp::LocalPrinterCapabilities*> {
public:
    GetCapabilitiesTask(Backend* backend, const std::string& uri, int64_t timeout,
            bool priority)
        : mBackend(backend)
        , mUri(uri)
        , mTimeout(timeout)
        , mPriority(priority)
    {
    }

    /**
     * Probe the host with a TCP connect carrying the request timeout (the
     * Java Socket connect analog).
     */
    bool isDeviceOnline(const std::string& host, int port);

    /** Forcibly cancel this task, including stopping any socket opened. */
    void forceCancel();

    cdroid::net::ipp::LocalPrinterCapabilities* doInBackground() override;

private:
    Backend* mBackend;
    std::string mUri;
    int64_t mTimeout;
    bool mPriority;

    /**
     * Socket of the in-flight online probe, or -1 when nobody owns one.
     *
     * Exchange-ownership discipline (worker = doInBackground, canceler =
     * forceCancel): the worker publishes the fd with store(fd) and always
     * RETRIEVES it with exchange(-1) before closing; the canceler takes it
     * with exchange(-1) only. Exactly one side observes the fd (atomic
     * exchange), so exactly one side closes it -- the loser of the race
     * must tolerate losing without closing. The invariant that makes -1
     * the sole sentinel: the worker removes the fd from mSocketFd BEFORE
     * closing it, so a non-negative value read by the canceler is always a
     * live, close-owned-by-nobody-yet descriptor (never a closed number
     * some other thread may have reallocated).
     */
    std::atomic<int> mSocketFd {-1};
};

inline bool GetCapabilitiesTask::isDeviceOnline(const std::string& host, int port) {
    // Java: new Socket() + connect(InetSocketAddress(host, port), timeout).
    struct addrinfo hints;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo* result = nullptr;
    if (::getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &result) != 0
            || result == nullptr) {
        return false;
    }

    bool online = false;
    for (struct addrinfo* ai = result; ai != nullptr && !online; ai = ai->ai_next) {
        if (isCancelled()) {
            break; // upstream checks between addresses
        }
        const int fd = ::socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) {
            continue;
        }
        mSocketFd.store(fd);

        // Non-blocking connect + poll so the probe honors mTimeout and
        // forceCancel() can break it by taking (and closing) the socket.
        int flags = ::fcntl(fd, F_GETFL, 0);
        ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        const int connectResult = ::connect(fd, ai->ai_addr, ai->ai_addrlen);
        if (connectResult == 0) {
            online = true;
        } else if (errno == EINPROGRESS) {
            struct pollfd pfd;
            pfd.fd = fd;
            pfd.events = POLLOUT;
            const int ready = ::poll(&pfd, 1, static_cast<int>(mTimeout));
            if (ready > 0) {
                int error = 0;
                socklen_t errorLength = sizeof(error);
                online = ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &errorLength) == 0
                        && error == 0;
            }
        }

        // Retake the fd before closing (see mSocketFd): if forceCancel()
        // took it in the meantime (exchange returns -1), the canceler owns
        // the close and we must not touch the descriptor again.
        if (mSocketFd.exchange(-1) == fd) {
            ::close(fd);
        }
    }
    ::freeaddrinfo(result);
    return online;
}

inline void GetCapabilitiesTask::forceCancel() {
    cancel(true);
    // Take the socket by exchange-ownership (see mSocketFd): a non-negative
    // prev means the worker's probe is (or was) blocked on it -- shut it
    // down to break the poll, then close. -1 means no probe owns a socket
    // or the worker already retook it for its own close: do nothing.
    const int fd = mSocketFd.exchange(-1);
    if (fd >= 0) {
        ::shutdown(fd, SHUT_RDWR);
        ::close(fd);
    }
}

inline cdroid::net::ipp::LocalPrinterCapabilities* GetCapabilitiesTask::doInBackground() {
    std::string scheme;
    std::string host;
    int port = -1;
    std::string path;
    if (!DiscoveredPrinter::parseUri(mUri, &scheme, &host, &port, &path)) {
        return nullptr;
    }
    if (port <= 0) {
        port = 631; // ippPort() default
    }

    const bool online = isDeviceOnline(host, port);
    if (!online || isCancelled()) {
        return nullptr;
    }

    // Do not permit more than a single call to this API or crashes may
    // result; always allow priority capability requests to execute first.
    static PriorityLock sLock;
    sLock.lock(mPriority ? 1 : 0);
    cdroid::net::ipp::LocalPrinterCapabilities* printerCaps = nullptr;
    if (!isCancelled()) {
        printerCaps = cdroid::net::ipp::getCapabilities(
                Backend::getIp(host), port, path.empty() ? std::string("/") : path);
    }
    sLock.unlock();
    return printerCaps;
}

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_IPP_GETCAPABILITIESTASK_H__ */
