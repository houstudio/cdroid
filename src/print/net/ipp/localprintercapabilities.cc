/*
 * Port of ipphelper.c debuglist_printerCapabilities for the PDF-direct
 * LocalPrinterCapabilities subset.
 */
#include <net/ipp/localprintercapabilities.h>

#include <cstdarg>
#include <cstdio>

namespace cdroid {
namespace net {
namespace ipp {

namespace {

/* Logging switch shared by the cdprintnet sources: compile with
 * -DNET_IPP_DEBUG to trace the IPP conversations on stderr (the headless
 * invariant forbids porting/cdlog.h here). */
#ifdef NET_IPP_DEBUG
void log(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(stderr, fmt, ap);
    va_end(ap);
    std::fputc('\n', stderr);
}
#else
void log(const char*, ...) {}
#endif

}  // namespace

void debugListPrinterCapabilities(const LocalPrinterCapabilities& capabilities) {
    log("printer make: %s", capabilities.make.c_str());
    log("printer name: %s", capabilities.name.c_str());
    log("printer uuid: %s", capabilities.uuid.c_str());
    log("printer uri: %s", capabilities.printerUri.c_str());
    log("printer default media: %s", capabilities.mediaDefault.c_str());
    log("canPrintPDF: %d", capabilities.canPrintPdf ? 1 : 0);
    log("duplex: %d", capabilities.duplex ? 1 : 0);
    log("color: %d", capabilities.color ? 1 : 0);
    log("canCopy: %d", capabilities.canCopy ? 1 : 0);
    log("printer-state: %d", capabilities.printerState);
    log("ippVersionMajor: %d", capabilities.ippVersionMajor);
    log("ippVersionMinor: %d", capabilities.ippVersionMinor);
    for (size_t i = 0; i < capabilities.supportedMediaNames.size(); ++i) {
        log("supported media: %s", capabilities.supportedMediaNames[i].c_str());
    }
    for (size_t i = 0; i < capabilities.supportedDocumentFormats.size(); ++i) {
        log("document format: %s", capabilities.supportedDocumentFormats[i].c_str());
    }
}

}  // namespace ipp
}  // namespace net
}  // namespace cdroid
