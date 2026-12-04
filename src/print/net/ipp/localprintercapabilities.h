/*
 * Port of com.android.bips.jni.LocalPrinterCapabilities, stripped to the
 * PDF-direct subset this module prints with (the Java class also ferries a
 * marshalled printer_capabilities_t blob; here the parsed fields live
 * directly and the PCLm/PWG-only members are dropped).
 *
 * Headless: plain C++14, no cdroid types (cdprintnet invariant).
 */
#ifndef CDROID_NET_IPP_LOCALPRINTERCAPABILITIES_H
#define CDROID_NET_IPP_LOCALPRINTERCAPABILITIES_H

#include <string>
#include <vector>

namespace cdroid {
namespace net {
namespace ipp {

struct LocalPrinterCapabilities {
    /* Addressing (Java: path; printer_capabilities_t: printerUri/httpResource) */
    std::string printerUri;   // ipp://host:port/path picked from printer-uri-supported
    std::string httpResource; // resource path of printerUri
    std::string path;         // uri path as discovered (mirrors httpResource)
    int port = 631;

    /* printer-make-and-model / identity attributes */
    std::string make;
    std::string name;
    std::string uuid;
    std::string location;

    /* printer-state (ipp_pstate_t value: 3 idle, 4 processing, 5 stopped) */
    int printerState = 0;

    /* Feature switches */
    bool duplex = false;
    bool borderless = false;
    bool color = false;
    bool canCopy = false;      // copies-supported upper bound > 1

    /* Job-attribute hardening (CDROID addition over the bips struct): send
     * media-col / printer-resolution only when the printer advertised them —
     * upstream derived both unconditionally from a fully-populated caps
     * struct; minimal devices reject the defaults. */
    bool mediaColSupported = false;  // any media-col-* collection present
    int resolutionDpi = 0;           // printer-resolution-default (0 = none)

    /* Page description languages (document-format-supported) */
    std::vector<std::string> supportedDocumentFormats;
    bool canPrintPdf = false;  // "application/pdf" (or "image/pdf") advertised

    /* Some advertised PDL is one we can actually send (PDF-direct: PDF) */
    bool isSupported = false;

    /* Supported media sizes as pwg names ("na_letter_8.5x11in", ...) */
    std::vector<std::string> supportedMediaNames;
    std::string mediaDefault;

    /* Supplies (marker-names / marker-levels / marker-colors) */
    std::vector<std::string> markerNames;
    std::vector<int> markerLevels;
    std::vector<std::string> markerColors;

    /* IPP version (0 major = not reported) */
    int ippVersionMajor = 0;
    int ippVersionMinor = 0;
};

/* Port of ipphelper.c debuglist_printerCapabilities: dumps the parsed state,
 * gated by the NET_IPP_DEBUG logging switch. */
void debugListPrinterCapabilities(const LocalPrinterCapabilities& capabilities);

}  // namespace ipp
}  // namespace net
}  // namespace cdroid

#endif  // CDROID_NET_IPP_LOCALPRINTERCAPABILITIES_H
