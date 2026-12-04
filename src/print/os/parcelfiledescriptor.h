/*
 * C++ port of android.os.ParcelFileDescriptor (android-35), reduced to the
 * fd-owning core the print stack needs: the spooler hands document data and
 * the bips tasks exchange work files through these. Upstream's parcel/binder
 * surface (createPipe, adoptFd plumbing on the binder side, comm status) is
 * out of scope -- in-process CDROID passes the raw fd, so this class is just
 * the disciplined owner of one.
 *
 * Deviation from upstream: open() reports failure by returning nullptr
 * instead of throwing FileNotFoundException (embedded house style); a bad
 * mode mask still throws std::invalid_argument, mirroring
 * FileUtils.translateModePfdToPosix's IllegalArgumentException.
 */
#ifndef __CDROID_OS_PARCELFILEDESCRIPTOR_H__
#define __CDROID_OS_PARCELFILEDESCRIPTOR_H__

#include <string>

namespace cdroid {
namespace os {

class ParcelFileDescriptor {
public:
    /** Create-mode bits (ParcelFileDescriptor.java:130-180). */
    enum {
        MODE_WORLD_READABLE = 0x00000001,   // deprecated upstream, kept for fidelity
        MODE_WORLD_WRITEABLE = 0x00000002,  // deprecated upstream, kept for fidelity
        MODE_READ_ONLY = 0x10000000,
        MODE_WRITE_ONLY = 0x20000000,
        MODE_READ_WRITE = 0x30000000,
        MODE_CREATE = 0x08000000,
        MODE_TRUNCATE = 0x04000000,
        MODE_APPEND = 0x02000000,
    };

    /**
     * Opens the file at @p path with the given MODE_* mask and returns an
     * owning wrapper, or nullptr if the open failed. Caller deletes the
     * result; the fd is closed by the destructor unless detached/closed
     * first.
     */
    static ParcelFileDescriptor* open(const std::string& path, int modeFlags);

    /** Adopts an already-open descriptor (upstream's adoptFd analog). */
    explicit ParcelFileDescriptor(int fd);

    ~ParcelFileDescriptor();

    ParcelFileDescriptor(const ParcelFileDescriptor&) = delete;
    ParcelFileDescriptor& operator=(const ParcelFileDescriptor&) = delete;

    /** The wrapped fd, or -1 once closed/detached. */
    int getFd() const;

    /** Returns the fd and stops owning it (caller closes). */
    int detachFd();

    /** Closes the fd if still owned; idempotent. */
    void close();

private:
    int mFd;
};

} // namespace os
} // namespace cdroid

#endif /* __CDROID_OS_PARCELFILEDESCRIPTOR_H__ */
