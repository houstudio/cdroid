/* Module-internal POSIX file helpers: the single canonical mkdir / copy
 * implementations shared by PrintSpooler, PrintedPdfDocument and the bips
 * Backend (three private copies with diverging error handling previously
 * coexisted; the short-write-swallowing bug fixed in copyFileToFd lived in
 * the weakest one). Header-only — no source-list entry. Consumers include
 * <fileutil.h> (the src/print include root). */
#ifndef __CDROID_PRINT_FILEUTIL_H__
#define __CDROID_PRINT_FILEUTIL_H__

#include <porting/cdlog.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace cdroid {
namespace print {

/* mkdir -p; false only when a component fails with an error other than
 * EEXIST (the Backend::makeDirectory contract). */
inline bool makeDirectoryTree(const std::string& path, mode_t mode) {
    if (path.empty()) return false;
    std::string partial;
    size_t start = 0;
    while (start < path.size()) {
        const size_t end = path.find('/', start);
        partial.append(path, start,
                (end == std::string::npos ? path.size() : end) - start);
        if (!partial.empty()) {
            if (::mkdir(partial.c_str(), mode) != 0 && errno != EEXIST) {
                return false;
            }
        }
        if (end == std::string::npos) {
            break;
        }
        partial.push_back('/');
        start = end + 1;
    }
    return true;
}

/* Stream one file's bytes into an fd. A short ::write is pumped to
 * completion (never mistaken for success) and a short fread consults
 * ferror(), so a partial copy is reported as the failure it is. */
inline bool copyFileToFd(const std::string& path, int fd) {
    FILE* in = ::fopen(path.c_str(), "rb");
    if (in == nullptr) {
        LOGE("fileutil: cannot open %s (%s)", path.c_str(), strerror(errno));
        return false;
    }
    char buffer[8192];
    bool ok = true;
    while (ok) {
        const size_t readCount = ::fread(buffer, 1, sizeof(buffer), in);
        if (readCount > 0) {
            size_t written = 0;
            while (written < readCount) {
                const ssize_t n = ::write(fd, buffer + written, readCount - written);
                if (n < 0) {
                    if (errno == EINTR) continue;
                    LOGE("fileutil: error writing %s (%s)", path.c_str(),
                            strerror(errno));
                    ok = false;
                    break;
                }
                written += static_cast<size_t>(n);
            }
        }
        if (readCount < sizeof(buffer)) {
            if (::ferror(in)) {
                LOGE("fileutil: error reading %s", path.c_str());
                ok = false;
            }
            break;
        }
    }
    ::fclose(in);
    return ok;
}

/* Stream an fd's bytes into a fresh (truncating) file. */
inline bool copyFdToFile(int fd, const std::string& path) {
    if (fd < 0) return false;
    FILE* out = ::fopen(path.c_str(), "wb");
    if (out == nullptr) return false;
    char buffer[8192];
    bool ok = true;
    for (;;) {
        const ssize_t n = ::read(fd, buffer, sizeof(buffer));
        if (n < 0) {
            if (errno == EINTR) continue;
            ok = false;
            break;
        }
        if (n == 0) {
            break;
        }
        if (::fwrite(buffer, 1, static_cast<size_t>(n), out)
                != static_cast<size_t>(n)) {
            ok = false;
            break;
        }
    }
    ::fclose(out);
    return ok;
}

} // namespace print
} // namespace cdroid

#endif /* __CDROID_PRINT_FILEUTIL_H__ */
