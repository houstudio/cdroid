/* Port of android.os.ParcelFileDescriptor (android-35), fd-owning core. */
#include <os/parcelfiledescriptor.h>

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

#include <stdexcept>

#include <porting/cdlog.h>

namespace cdroid {
namespace os {

// FileUtils.translateModePfdToPosix (android-35): exactly one of the three
// access bits must be present, the rest OR in. O_CLOEXEC matches upstream's
// ifAtLeastQ(O_CLOEXEC) -- we are always at least Q.
static int translateModePfdToPosix(int mode)
{
    int res;
    if ((mode & ParcelFileDescriptor::MODE_READ_WRITE) == ParcelFileDescriptor::MODE_READ_WRITE) {
        res = O_RDWR;
    } else if ((mode & ParcelFileDescriptor::MODE_WRITE_ONLY)
            == ParcelFileDescriptor::MODE_WRITE_ONLY) {
        res = O_WRONLY;
    } else if ((mode & ParcelFileDescriptor::MODE_READ_ONLY)
            == ParcelFileDescriptor::MODE_READ_ONLY) {
        res = O_RDONLY;
    } else {
        throw std::invalid_argument("Bad mode: " + std::to_string(mode));
    }
    if ((mode & ParcelFileDescriptor::MODE_CREATE) == ParcelFileDescriptor::MODE_CREATE) {
        res |= O_CREAT;
    }
    if ((mode & ParcelFileDescriptor::MODE_TRUNCATE) == ParcelFileDescriptor::MODE_TRUNCATE) {
        res |= O_TRUNC;
    }
    if ((mode & ParcelFileDescriptor::MODE_APPEND) == ParcelFileDescriptor::MODE_APPEND) {
        res |= O_APPEND;
    }
    return res | O_CLOEXEC;
}

ParcelFileDescriptor* ParcelFileDescriptor::open(const std::string& path, int modeFlags)
{
    const int flags = translateModePfdToPosix(modeFlags);
    // Upstream creates with 0700 unless the (deprecated) world mode bits say
    // otherwise; the spool directory is process-private, so 0700 it is.
    const bool worldReadable = (modeFlags & MODE_WORLD_READABLE) != 0;
    const bool worldWriteable = (modeFlags & MODE_WORLD_WRITEABLE) != 0;
    const mode_t permissions = worldReadable ? 0644 : (worldWriteable ? 0600 : 0700);

    const int fd = ::open(path.c_str(), flags, permissions);
    if (fd < 0) {
        LOGW("ParcelFileDescriptor::open failed for %s (errno=%d)", path.c_str(), errno);
        return nullptr;
    }
    return new ParcelFileDescriptor(fd);
}

ParcelFileDescriptor::ParcelFileDescriptor(int fd) : mFd(fd)
{
}

ParcelFileDescriptor::~ParcelFileDescriptor()
{
    close();
}

int ParcelFileDescriptor::getFd() const
{
    return mFd;
}

int ParcelFileDescriptor::detachFd()
{
    const int fd = mFd;
    mFd = -1;
    return fd;
}

void ParcelFileDescriptor::close()
{
    if (mFd >= 0) {
        ::close(mFd);
        mFd = -1;
    }
}

} // namespace os
} // namespace cdroid
