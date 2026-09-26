/*********************************************************************************
 * Thin seam between printerdemo and the android.print port (src/print).
 *
 * The app code never #includes print headers directly: when the module is
 * built in (CDROID_PRINT_ENABLED, set by the CMake gate behind
 * CDROID_BUILD_PRINT) the real implementation in printerportal.cc links
 * cdprint/cdprintnet/cdprintbuiltin; otherwise every entry is an inline
 * no-op and available() is false, so the default printerdemo build is
 * byte-for-byte its old self (the extra maintain row hides itself).
 *********************************************************************************/
#ifndef __PRINTER_PORTAL_H__
#define __PRINTER_PORTAL_H__

#include <functional>
#include <string>
#include <vector>

namespace cdroid {
class Context;
class View;
}

namespace printerdemo {

class PrinterViewModel;

class PrinterPortal {
public:
    /* A discovered printer as the picker shows it: the PrinterId localId
     * (uuid-form on real printers) and its display name. */
    struct PrintTarget {
        std::string localId;
        std::string name;
    };

    /* User-adjustable print parameters (the print-screen seam). */
    struct PrintParams {
        std::string printerLocalId;                  // "" = default printer
        int copies = 1;                              // 1..99
        bool color = true;                           // false = monochrome
        int mediaIndex = 0;                          // A4/A5/B4/Letter table
    };

    enum DocKind { DOC_PDF = 0, DOC_IMAGE, DOC_TEXT };
    static DocKind classify(const std::string& path);

    /* True only when the print stack is linked in (gated build). */
    static bool available();

    /* Wires the framework on the main thread (main-handler dispatcher,
     * spool dir under the app files dir, BuiltInPrintService registered)
     * and kicks one mDNS pass to remember the first printer seen as the
     * default. Idempotent; no-op when unavailable. */
    static void init();

    /* Prints the off-screen "device status report" page rendered from the
     * live ViewModel telemetry (ink bars, paper, counters, status) to the
     * default printer through the full PrintManager->bips->IPP pipeline.
     * Returns false (with a toast raised by the caller) when there is no
     * usable printer. */
    static bool printStatusReport(cdroid::Context& context, PrinterViewModel& vm);

    /* Prints an existing local PDF file (byte-exact, PDF-direct) to the
     * default printer through the same pipeline. Returns false when there
     * is no usable printer or the file cannot be opened; the caller raises
     * the toast. */
    static bool printFile(cdroid::Context& context, const std::string& path);

    /* Parameterized variant for the print-options screen: printer picker
     * (localId; "" keeps the default), copies, color mode and media size
     * ride the same pipeline (PrintJobInfo.copies + PrintAttributes). */
    static bool printFile(cdroid::Context& context, const std::string& path,
            const PrintParams& params);

    /* Discovered printers, live (updated by the background discovery
     * session). Empty until the first mDNS pass lands. */
    static std::vector<PrintTarget> getPrinters();

    /* Re-reads Get-Printer-Attributes from the default printer and applies
     * the live telemetry (state / marker levels / media) to the ViewModel;
     * `done` (main thread) fires afterwards. No-op without a printer. */
    static void refreshTelemetry(PrinterViewModel& vm,
            std::function<void(bool)> done = nullptr);
};

} // namespace printerdemo

#ifndef CDROID_PRINT_ENABLED
// !CDROID_PRINT_ENABLED: inline no-ops (default build stays unchanged)
namespace printerdemo {
inline bool PrinterPortal::available() { return false; }
inline void PrinterPortal::init() {}
inline bool PrinterPortal::printStatusReport(cdroid::Context&, PrinterViewModel&) {
    return false;
}
inline bool PrinterPortal::printFile(cdroid::Context&, const std::string&) {
    return false;
}
inline bool PrinterPortal::printFile(cdroid::Context&, const std::string&,
        const PrintParams&) {
    return false;
}
inline std::vector<PrintTarget> PrinterPortal::getPrinters() {
    return std::vector<PrintTarget>();
}
inline DocKind PrinterPortal::classify(const std::string&) {
    return DOC_PDF;
}
inline void PrinterPortal::refreshTelemetry(PrinterViewModel&,
        std::function<void(bool)> done) {
    if (done) done(false);
}
} // namespace printerdemo
#endif  // !CDROID_PRINT_ENABLED

#endif
