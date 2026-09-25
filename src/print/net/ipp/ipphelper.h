/*
 * C++ re-face of the bips jni/ipphelper layer (ipphelper.c, ipp_print.c,
 * ippstatus_capabilities.c, ippstatus_monitor.c) over the vendored libcups
 * (CUPS 2.2.9) C API, scoped to the PDF-direct path of the android.print
 * port.
 *
 * Thread policy (callers drive threading): getCapabilities, startJob and
 * cancelJob are synchronous and may block for the network exchange;
 * monitorJobs blocks until stopped or a terminal job state and is meant to
 * run on a worker thread.
 *
 * Headless: plain C++14 + libcups C API + pthread; no cdroid includes
 * (cdprintnet invariant).
 */
#ifndef CDROID_NET_IPP_IPPHELPER_H
#define CDROID_NET_IPP_IPPHELPER_H

#include <net/ipp/jobstatus.h>
#include <net/ipp/localjobparams.h>
#include <net/ipp/localprintercapabilities.h>

#include <cups/http.h>
#include <cups/ipp.h>

#include <atomic>
#include <functional>
#include <string>

namespace cdroid {
namespace net {
namespace ipp {

/* bips jni/include/wtypes.h status_t */
enum Status {
    OK = 0,        // request succeeded
    ERROR = -1,    // unspecified error
    CANCELLED = -2,  // cancelled
    CORRUPT = -3,  // corrupt data detected
};

/* bips ipphelper.h constants */
const int DEFAULT_IPP_TIMEOUT = 15 * 1000;      // most operations, ms
const int HTTP_TIMEOUT_MILLIS = 30000;          // connect timeout, ms
const int IPP_SERVICE_ERROR_MAX_RETRIES = 3;
const int IPP_BAD_REQUEST_MAX_RETRIES = 2;
const int IPP_INTERNAL_ERROR_MAX_RETRIES = 1;
const int PAGE_STATUS_MAX = 200;

const char IPP_PREFIX[] = "ipp";
const char IPPS_PREFIX[] = "ipps";
const char DEFAULT_IPP_URI_RESOURCE[] = "/ipp/print";

/* bips jni/include/mime_types.h print formats */
const char PRINT_FORMAT_PDF[] = "application/pdf";
const char PRINT_FORMAT_PCLM[] = "application/PCLm";
const char PRINT_FORMAT_PWG[] = "image/pwg-raster";
const char PRINT_FORMAT_AUTO[] = "application/octet-stream";

/* bips jni/ipphelper/ippstatus.h constants */
const int IPP_PRINT_ORIENTATION_PORTRAIT = 3;
const int IPP_PRINT_ORIENTATION_LANDSCAPE = 4;

const char IPP_SIDES_TAG[] = "sides";
const char IPP_SIDES_ONE_SIDED[] = "one-sided";
const char IPP_SIDES_TWO_SIDED_LONG_EDGE[] = "two-sided-long-edge";
const char IPP_SIDES_TWO_SIDED_SHORT_EDGE[] = "two-sided-short-edge";

const char IPP_OUTPUT_MODE_TAG[] = "print-color-mode";
const char IPP_OUTPUT_MODE_COLOR[] = "color";
const char IPP_OUTPUT_MODE_MONO[] = "monochrome";

/* bips ipphelper.h ipp_version_state */
enum IppVersionState {
    NEW_REQUEST_SEQUENCE,
    IPP_VERSION_RESOLVED,
    IPP_VERSION_UNSUPPORTED,
};

/* bips ipphelper.h ipp_version_supported_t */
struct IppVersionSupported {
    bool supportsIpp10;
    bool supportsIpp11;
    bool supportsIpp20;
};

/* Job progress callback; invoked with the mapped JobCallbackParams. */
typedef std::function<void(const JobCallbackParams&)> JobCallback;

/*
 * TLS server-certificate seam (bips ipp_server_cert_cb + cupsSetServerCertCB).
 * Install a validator to reject printer certificates; return non-zero to
 * fail the connection. No validator installed = accept everything, which is
 * the headless default (CDROID has no credential store yet).
 */
typedef std::function<int(const unsigned char* cert, size_t len)> ServerCertValidator;
void setServerCertValidator(const ServerCertValidator& validator);

/* Port of ipp_cups_connect: opens a CUPS http session. useSecure selects the
 * ipps path (HTTP_ENCRYPTION_ALWAYS with REQUIRED fallback). Returns nullptr
 * on failure; caller closes with httpClose(). Port number 631 is normalized
 * through ippPort() like bips. */
http_t* connect(const std::string& host, int port, bool useSecure = false);

/* httpAssembleURIf port: builds ipp://host:port/path style uris. */
std::string assemblePrinterUri(const std::string& scheme, const std::string& host,
        int port, const std::string& path);

/* getResourceFromURI port: resource part of an ipp uri. */
std::string getResourceFromURI(const std::string& uri);

/* set_ipp_version port: stamps the negotiated IPP version on a request; with
 * IPP_VERSION_UNSUPPORTED it re-probes the printer (1.1, then 1.0, then 2.0
 * like determine_ipp_version). The negotiated version is process-global, as
 * upstream; unlike bips the (major, minor) pair is guarded by an internal
 * mutex so concurrent discovery/job workers never see it torn. */
Status setIppVersion(ipp_t* request, const std::string& printerUri, http_t* http,
        IppVersionState useExistingVersion);

/*
 * Capabilities fetch (port of ippstatus_capabilities.c _get_capabilities +
 * parse_printerAttributes). Builds the Get-Printer-Attributes request,
 * negotiates the IPP version and parses printer state, uris, media, duplex,
 * color, copies, pdl list (canPrintPdf) and marker supplies into a heap
 * LocalPrinterCapabilities owned by the caller. Returns nullptr on failure.
 */
LocalPrinterCapabilities* getCapabilities(const std::string& host, int port,
        const std::string& path);

/*
 * Print a PDF file (port of ipp_print.c): Validate-Job, then a chunked
 * Print-Job (cupsSendRequest + cupsWriteRequestData streaming of the file),
 * reading the job-id from the completion response into params.jobId.
 * cb (when set) receives a RUNNING report once the document is accepted and
 * a final report carrying the JOB_DONE_* result.
 */
Status startJob(const std::string& host, int port, const std::string& path,
        LocalJobParams& params, const std::string& pdfPath, JobCallback cb);

/*
 * Cancel a job (port of the IPP_CANCEL_JOB half of ippstatus_monitor.c
 * _cancel). requestingUser feeds requesting-user-name like bips.
 */
Status cancelJob(const std::string& host, int port, const std::string& path, int jobId,
        const std::string& requestingUser = std::string());

/*
 * Job monitor (single-job variant of ippstatus_monitor.c): polls
 * Get-Jobs(my-jobs) once per second, maps job-state / job-state-reasons to
 * JobCallbackParams and invokes cb on every change, until stop is set or the
 * job reaches a terminal state (canceled / aborted / completed). Blocks.
 */
void monitorJobs(const std::string& host, int port, const std::string& path, int jobId,
        JobCallback cb, std::atomic<bool>& stop);

}  // namespace ipp
}  // namespace net
}  // namespace cdroid

#endif  // CDROID_NET_IPP_IPPHELPER_H
