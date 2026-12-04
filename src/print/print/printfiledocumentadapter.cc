#include <print/printfiledocumentadapter.h>

#include <porting/cdlog.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

namespace cdroid {
namespace print {

namespace {

/* FileUtils.copy() chunk size (8k), the upstream buffering for the copy. */
const size_t kCopyBufferSize = 8192;

} // namespace

PrintFileDocumentAdapter::PrintFileDocumentAdapter(Context& context,
        const std::string& filePath, const PrintDocumentInfo& documentInfo)
    : mContext(context)
    , mFilePath(filePath)
    , mDocumentInfo(documentInfo) {
    if (mFilePath.empty()) {
        LOGE("PrintFileDocumentAdapter: file cannot be null!");
    }
}

void PrintFileDocumentAdapter::onLayout(PrintAttributes& /*oldAttributes*/,
        PrintAttributes& /*newAttributes*/, os::CancellationSignal& /*cancellationSignal*/,
        LayoutResultCallback callback, Bundle* /*extras*/) {
    // The job must have a readable document behind it: refresh the recorded
    // data size from the file on disk and report it back (module-plan
    // behavior; upstream echoes the fixed documentInfo instead).
    struct stat st;
    if (::stat(mFilePath.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
        LOGE("PrintFileDocumentAdapter: layout failed, cannot stat %s (%s)",
                mFilePath.c_str(), strerror(errno));
        if (callback.onLayoutFailed) {
            callback.onLayoutFailed("Cannot open file for printing");
        }
        return;
    }
    PrintDocumentInfo info = mDocumentInfo;
    info.setDataSize(static_cast<int64_t>(st.st_size));
    if (callback.onLayoutFinished) {
        callback.onLayoutFinished(info, false);
    }
}

void PrintFileDocumentAdapter::onWrite(std::vector<PageRange>& /*pages*/,
        os::ParcelFileDescriptor& destination, os::CancellationSignal& cancellationSignal,
        WriteResultCallback callback) {
    FILE* in = ::fopen(mFilePath.c_str(), "rb");
    if (in == nullptr) {
        LOGE("PrintFileDocumentAdapter: Error writing data! cannot open %s (%s)",
                mFilePath.c_str(), strerror(errno));
        if (callback.onWriteFailed) {
            callback.onWriteFailed("Cannot write file");
        }
        return;
    }

    // FileUtils.copy(in, out, cancellationSignal, null, null): the signal is
    // polled between chunks; a cancel aborts the copy and reports the
    // upstream cancelled reason (onCancelled == onWriteFailed(cancelled)).
    std::vector<char> buffer(kCopyBufferSize);
    const int outFd = destination.getFd();
    bool cancelled = false;
    bool failed = false;
    while (true) {
        if (cancellationSignal.isCanceled()) {
            cancelled = true;
            break;
        }
        const size_t readCount = ::fread(buffer.data(), 1, buffer.size(), in);
        if (readCount > 0) {
            const ssize_t written = ::write(outFd, buffer.data(), readCount);
            if (written < 0 || static_cast<size_t>(written) != readCount) {
                LOGE("PrintFileDocumentAdapter: Error writing data! %s", strerror(errno));
                failed = true;
                break;
            }
        }
        if (readCount < buffer.size()) {
            if (::ferror(in)) {
                LOGE("PrintFileDocumentAdapter: Error reading data!");
                failed = true;
            }
            break;
        }
    }
    ::fclose(in);

    if (cancelled) {
        // onPostExecute/onCancelled(Void): upstream reports cancellation
        // through onWriteFailed(write_fail_reason_cancelled).
        if (callback.onWriteFailed) {
            callback.onWriteFailed("Cancelled");
        }
        return;
    }
    if (failed) {
        if (callback.onWriteFailed) {
            callback.onWriteFailed("Cannot write file");
        }
        return;
    }
    if (callback.onWriteFinished) {
        callback.onWriteFinished(std::vector<PageRange>{PageRange::ALL_PAGES});
    }
}

} // namespace print
} // namespace cdroid
