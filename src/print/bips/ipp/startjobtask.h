/*
 * C++ port of com.android.bips.ipp.StartJobTask: a background task that
 * starts sending a print job. The result is an integer defined by Backend
 * ERROR_* codes or a non-negative job id for success.
 *
 * Document hand-off: upstream always copied the spooled fd to
 * <filesDir>/jobs/<jobId>.pdf before printing. The landed PrintDocumentSource
 * exposes the spooled file's path directly, so that path is preferred and
 * the fd copy is only the fallback (CDROID seam, per the module plan).
 *
 * Job parameters are prepared exactly like upstream populateJobParams() and
 * handed to cdroid::net::ipp::startJob with document-format
 * "application/pdf" (PDF-direct: no format conversion exists in this port;
 * printers whose capabilities lack canPrintPdf are rejected earlier, in
 * LocalPrintJob).
 */
#ifndef __CDROID_BIPS_IPP_STARTJOBTASK_H__
#define __CDROID_BIPS_IPP_STARTJOBTASK_H__

#include <bips/builtinprintservice.h>
#include <bips/ipp/backend.h>
#include <bips/localprinter.h>
#include <net/ipp/ipphelper.h>
#include <net/ipp/localjobparams.h>
#include <net/ipp/localprintercapabilities.h>
#include <net/ipp/mediasizes.h>
#include <os/asynctask.h>
#include <print/printattributes.h>
#include <print/printdocumentinfo.h>
#include <print/printjobinfo.h>
#include <printservice/printjob.h>

#include <cstdio>
#include <memory>
#include <string>
#include <unistd.h>

#include <porting/cdlog.h>

namespace cdroid {
namespace bips {

class StartJobTask : public cdroid::os::AsyncTask<void*, void, int> {
public:
    StartJobTask(BuiltInPrintService* printService, std::weak_ptr<Backend> backend,
            const std::string& destination, cdroid::printservice::PrintJob& printJob,
            const cdroid::net::ipp::LocalPrinterCapabilities& capabilities);

    int doInBackground() override;

private:
    void populateJobParams();
    bool isBorderless() const;
    int getSides() const;
    bool getFillPage() const;
    int getMediaType() const;
    int getColorSpace() const;
    std::string getDocumentCategory() const;

    /*
     * The service is NOT held: this task runs on a detached worker that can
     * outlive BuiltInPrintService, so everything the worker needs from it is
     * copied at construction. mDataDir is that copy of getDataDir() (the
     * raw pointer plus a live-service dereference mid doInBackground was a
     * post-mortem hazard).
     */
    std::string mDataDir;
    std::weak_ptr<Backend> mBackend;
    std::string mDestination;
    cdroid::net::ipp::LocalPrinterCapabilities mCapabilities;
    cdroid::net::ipp::LocalJobParams mJobParams;
    cdroid::printservice::PrintJob mPrintJob;
    std::string mJobId;
    cdroid::print::PrintJobInfo mJobInfo;
    cdroid::print::PrintDocumentInfo mDocInfo;
};

inline StartJobTask::StartJobTask(BuiltInPrintService* printService,
        std::weak_ptr<Backend> backend, const std::string& destination,
        cdroid::printservice::PrintJob& printJob,
        const cdroid::net::ipp::LocalPrinterCapabilities& capabilities)
    : mDataDir(printService->getDataDir())
    , mBackend(backend)
    , mDestination(destination)
    , mCapabilities(capabilities)
    , mPrintJob(printJob)
    , mJobId(printJob.getId().flattenToString())
    , mJobInfo(printJob.getInfo())
    , mDocInfo(printJob.getDocument().getInfo())
{
}

inline void StartJobTask::populateJobParams() {
    const cdroid::print::PrintAttributes* attributes = mJobInfo.getAttributes();
    const cdroid::print::PrintAttributes::MediaSize* mediaSize =
            attributes != nullptr ? attributes->getMediaSize() : nullptr;
    if (mediaSize == nullptr && !mCapabilities.mediaDefault.empty()) {
        // No printer picked a size: fall back to the printer's own default
        // media (upstream always had a dialog-selected MediaSize here).
        mediaSize = LocalPrinter::toMediaSize(mCapabilities.mediaDefault);
    }

    mJobParams.borderless = isBorderless() ? 1 : 0;
    mJobParams.duplex = getSides();
    // Java PrintJobInfo defaults copies to 0 ("unset"); upstream the
    // PrintActivity guarantees >= 1 before the job reaches a service, so
    // this seam applies the same floor here (fillJob also suppresses <=0).
    mJobParams.numCopies = mJobInfo.getCopies() > 0 ? mJobInfo.getCopies() : 1;
    mJobParams.pdfRenderResolution = 300; // RESOLUTION_300_DPI
    mJobParams.fitToPage = !getFillPage();
    mJobParams.fillPage = getFillPage();
    mJobParams.jobName = mJobInfo.getLabel();
    mJobParams.jobOriginatingUserName = cdroid::net::ipp::REQUESTING_USER_NAME; // Build.MODEL analog
    mJobParams.autoRotate = false;
    mJobParams.portraitMode = mediaSize == nullptr || mediaSize->isPortrait();
    mJobParams.landscapeMode = !mJobParams.portraitMode;
    // wprintGetFinalJobParameters folded the orientation booleans onto the
    // render flags _fill_job reads (upstream that native seam lives in
    // backend.cpp, which this merged port replaces) — without it,
    // orientation-requested never reaches the IPP request.
    if (mJobParams.portraitMode) {
        mJobParams.renderFlags |= cdroid::net::ipp::RENDER_FLAG_PORTRAIT_MODE;
    }
    if (mJobParams.landscapeMode) {
        mJobParams.renderFlags |= cdroid::net::ipp::RENDER_FLAG_LANDSCAPE_MODE;
    }
    mJobParams.mediaSize = mediaSize != nullptr
            ? LocalPrinter::toMediaCode(*mediaSize)
            : 0;
    mJobParams.mediaType = getMediaType();
    mJobParams.colorSpace = getColorSpace();
    mJobParams.documentCategory = getDocumentCategory();

    mJobParams.jobMarginTop = mJobParams.jobMarginTop > 0.0f ? mJobParams.jobMarginTop : 0.0f;
    mJobParams.jobMarginLeft = mJobParams.jobMarginLeft > 0.0f ? mJobParams.jobMarginLeft : 0.0f;
    mJobParams.jobMarginRight =
            mJobParams.jobMarginRight > 0.0f ? mJobParams.jobMarginRight : 0.0f;
    mJobParams.jobMarginBottom =
            mJobParams.jobMarginBottom > 0.0f ? mJobParams.jobMarginBottom : 0.0f;

    mJobParams.alignment = 17; // Gravity.CENTER

    // wprintGetFinalJobParams merged the capability-derived flags; the
    // landed net layer carries them on the params instead.
    mJobParams.ipp20Supported = mCapabilities.ippVersionMajor >= 2;
    mJobParams.copiesSupported = mCapabilities.canCopy;
    mJobParams.resolutionSupported = mCapabilities.resolutionDpi > 0;
    if (mJobParams.resolutionSupported) {
        mJobParams.pixelUnits = static_cast<unsigned int>(mCapabilities.resolutionDpi);
    }
    mJobParams.mediaColSupported = mCapabilities.mediaColSupported;
}

inline bool StartJobTask::isBorderless() const {
    return mCapabilities.borderless
            && mDocInfo.getContentType() == cdroid::print::PrintDocumentInfo::CONTENT_TYPE_PHOTO;
}

inline int StartJobTask::getSides() const {
    // Never duplex photo media; may damage printers
    if (mDocInfo.getContentType() == cdroid::print::PrintDocumentInfo::CONTENT_TYPE_PHOTO) {
        return cdroid::net::ipp::DUPLEX_MODE_NONE;
    }

    const int32_t duplexMode = mJobInfo.getAttributes() != nullptr
            ? mJobInfo.getAttributes()->getDuplexMode()
            : 0;
    switch (duplexMode) {
        case cdroid::print::PrintAttributes::DUPLEX_MODE_LONG_EDGE:
            return cdroid::net::ipp::DUPLEX_MODE_BOOK;
        case cdroid::print::PrintAttributes::DUPLEX_MODE_SHORT_EDGE:
            return cdroid::net::ipp::DUPLEX_MODE_TABLET;
        case cdroid::print::PrintAttributes::DUPLEX_MODE_NONE:
        default:
            return cdroid::net::ipp::DUPLEX_MODE_NONE;
    }
}

inline bool StartJobTask::getFillPage() const {
    switch (mDocInfo.getContentType()) {
        case cdroid::print::PrintDocumentInfo::CONTENT_TYPE_PHOTO:
            return true;
        case cdroid::print::PrintDocumentInfo::CONTENT_TYPE_UNKNOWN:
        case cdroid::print::PrintDocumentInfo::CONTENT_TYPE_DOCUMENT:
        default:
            return false;
    }
}

inline int StartJobTask::getMediaType() const {
    // Upstream scans mCapabilities.supportedMediaTypes (PCL media type
    // codes); the landed net capabilities do not carry them, so the
    // default MEDIA_PLAIN stands (the PDF path ignores media types).
    return cdroid::net::ipp::MEDIA_PLAIN;
}

inline int StartJobTask::getColorSpace() const {
    const int32_t colorMode = mJobInfo.getAttributes() != nullptr
            ? mJobInfo.getAttributes()->getColorMode()
            : 0;
    switch (colorMode) {
        case cdroid::print::PrintAttributes::COLOR_MODE_COLOR:
            return cdroid::net::ipp::COLOR_SPACE_COLOR;
        case cdroid::print::PrintAttributes::COLOR_MODE_MONOCHROME:
        default:
            return cdroid::net::ipp::COLOR_SPACE_MONO;
    }
}

inline std::string StartJobTask::getDocumentCategory() const {
    // BackendConstants.PRINT_DOCUMENT_CATEGORY__PHOTO / __DOCUMENT
    return mDocInfo.getContentType() == cdroid::print::PrintDocumentInfo::CONTENT_TYPE_PHOTO
            ? std::string("photo")
            : std::string("document");
}

inline int StartJobTask::doInBackground() {
    std::string scheme;
    std::string host;
    int port = -1;
    std::string path;
    if (!DiscoveredPrinter::parseUri(mDestination, &scheme, &host, &port, &path)) {
        return Backend::ERROR_FILE;
    }
    if (port <= 0) {
        port = 631; // ippPort() default
    }

    std::string localPdf; // non-empty when this task made its own copy
    std::string documentPath = mPrintJob.getDocument().getDataPath();
    if (documentPath.empty()) {
        // Fallback: copy the spooled fd into the temp jobs folder.
        if (!Backend::makeDirectory(mDataDir + "/" + Backend::TEMP_JOB_FOLDER)) {
            return Backend::ERROR_FILE;
        }
        localPdf = mDataDir + "/" + Backend::TEMP_JOB_FOLDER + "/" + mJobId + ".pdf";
        const int fd = mPrintJob.getDocument().getDataFd();
        if (fd < 0) {
            return Backend::ERROR_FILE;
        }
        // The spooler dups the document per openDocumentFd (coordinated
        // contract), so this fd is owned by the task: close it once the
        // copy is done, on both the success and failure paths.
        const bool copied = Backend::copyFdToFile(fd, localPdf);
        ::close(fd);
        if (!copied) {
            return Backend::ERROR_FILE;
        }
        documentPath = localPdf;
    }

    if (isCancelled()) {
        return Backend::ERROR_CANCEL;
    }

    // Get default job parameters (nativeGetDefaultJobParameters): the
    // landed LocalJobParams carries its own defaults -- nothing to fill.

    // Fill in job parameters from capabilities and print job info, then
    // finalize them (nativeGetFinalJobParameters analog).
    populateJobParams();

    if (isCancelled()) {
        return Backend::ERROR_CANCEL;
    }

    // PDF-only guard: no format conversion exists in this port.
    if (!mCapabilities.canPrintPdf) {
        return Backend::ERROR_FILE;
    }

    std::weak_ptr<Backend> backendWeak = mBackend;
    const cdroid::net::ipp::Status status = cdroid::net::ipp::startJob(host, port, path,
            mJobParams, documentPath,
            [backendWeak](const cdroid::net::ipp::JobCallbackParams& params) {
                std::shared_ptr<Backend> backend = backendWeak.lock();
                if (backend != nullptr) {
                    backend->jobCallback(params.jobId, params);
                }
            },
            // lib_wprint polled job_params.cancelled between chunks; the
            // task's cancelled flag plays the same cooperative probe here,
            // so Backend::cancel() aborts an in-flight transfer at the next
            // chunk boundary instead of waiting the exchange out.
            [this] { return isCancelled(); });

    if (status == cdroid::net::ipp::OK) {
        const int jobId = mJobParams.jobId;
        if (jobId > 0 && isCancelled()) {
            // Cancel landed after the printer accepted the job: kill it on
            // the device before reporting the cancellation (best effort;
            // Backend::cancel() may have sent the same request already).
            cdroid::net::ipp::cancelJob(host, port, path, jobId,
                    cdroid::net::ipp::REQUESTING_USER_NAME);
            if (!localPdf.empty()) std::remove(localPdf.c_str());
            return Backend::ERROR_CANCEL;
        }
        if (!localPdf.empty()) {
            // Upstream leaves the copy for the job-done cleanup; the blocking
            // net conversation is over, so remove it right away.
            std::remove(localPdf.c_str());
        }
        return jobId > 0 ? jobId : Backend::ERROR_UNKNOWN;
    }
    if (status == cdroid::net::ipp::CANCELLED) {
        if (!localPdf.empty()) std::remove(localPdf.c_str());
        return Backend::ERROR_CANCEL;
    }
    if (status == cdroid::net::ipp::BUSY) {
        // Blocked, not failed: Backend keeps the listener armed and
        // LocalPrintJob retries the delivery (framework STATE_BLOCKED).
        if (!localPdf.empty()) std::remove(localPdf.c_str());
        return Backend::ERROR_BUSY;
    }
    if (status == cdroid::net::ipp::UNREACHABLE) {
        // Last resort: the IPP endpoint on 631 could not be reached at all
        // (a connect-level failure, never a job rejection), so try the
        // JetDirect listener on the same host before giving up.
        LOGE("StartJobTask: IPP endpoint %s:%d unreachable; falling back to raw %d "
                "delivery (last resort)", host.c_str(), port,
                cdroid::net::ipp::RAW_PRINT_PORT);
        const cdroid::net::ipp::Status raw = cdroid::net::ipp::rawPrint(host, documentPath);
        if (!localPdf.empty()) {
            std::remove(localPdf.c_str());
        }
        if (raw == cdroid::net::ipp::OK) {
            if (isCancelled()) {
                return Backend::ERROR_CANCEL;
            }
            // Raw 9100 has no job id and no state channel: report the
            // completion through the normal callback so the job finishes
            // like an IPP delivery, and return "success without a job id".
            std::shared_ptr<Backend> backend = backendWeak.lock();
            if (backend != nullptr) {
                cdroid::net::ipp::JobCallbackParams params;
                params.jobState = cdroid::net::ipp::JOB_STATE_DONE;
                params.jobDoneResult = cdroid::net::ipp::JOB_DONE_OK;
                backend->jobCallback(0, params);
            }
            return 0;
        }
        LOGE("StartJobTask: raw %d fallback to %s failed",
                cdroid::net::ipp::RAW_PRINT_PORT, host.c_str());
        return Backend::ERROR_UNKNOWN;
    }
    if (!localPdf.empty()) {
        std::remove(localPdf.c_str());
    }
    return Backend::ERROR_UNKNOWN;
}

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_IPP_STARTJOBTASK_H__ */
