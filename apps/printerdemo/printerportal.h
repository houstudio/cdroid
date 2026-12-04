/*********************************************************************************
 * Thin seam between printerdemo and the android.print port (src/print).
 *
 * The app code never #includes print headers directly: when the module is
 * built in (CDROID_PRINT_ENABLED, set by the CMake gate behind
 * ENABLE_PRINT) the real implementation in printerportal.cc links
 * cdprint/cdprintnet/cdprintbuiltin; otherwise every entry is an inline
 * no-op and available() is false, so the default printerdemo build is
 * byte-for-byte its old self (the extra maintain row hides itself).
 *********************************************************************************/
#ifndef __PRINTER_PORTAL_H__
#define __PRINTER_PORTAL_H__

#include <cstdint>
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
     * (uuid-form on real printers), its display name, and the description
     * bips fills with the host ("host (location)" upstream). */
    struct PrintTarget {
        std::string localId;
        std::string name;
        std::string description;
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

    /* Registers a callback fired on the main thread whenever the live list
     * above changes (session merge, manual add, rescan). Returns a ticket
     * for removePrintersChangedListener(); 0 when the stack is absent. */
    static int64_t addPrintersChangedListener(std::function<void()> listener);
    static void removePrintersChangedListener(int64_t ticket);

    /* Kick a fresh discovery pass on the persistent session (stop + start:
     * the mDNS browse restarts and the saved/manual lists replay, like the
     * system print picker re-requesting discovery on a stale list). */
    static void rescan();

    /* Manually add a printer uri "ipp://host[:port][/path]" (persisted in
     * the bips manual list; announced into the live list immediately).
     * Returns false when the uri is not ipp://-shaped. */
    static bool addManualPrinter(const std::string& uri);

    /* Make the live printer with this localId the default print target
     * (what printFile()/printStatusReport() submit to). Returns false when
     * no live printer matches. Note the home-page telemetry still follows
     * the nsd-latched printer path until the next resolve updates it. */
    static bool setDefaultPrinter(const std::string& localId);

    /* localId / display name of the current default printer ("" until one
     * latches or the user picks one). */
    static std::string getDefaultPrinter();
    static std::string getDefaultPrinterName();

    /* True once a discovery pass has gone quiet with an empty list (5s after
     * the last change event) — the cue to show "未发现打印机" instead of the
     * eternal "正在搜索打印机…" (mDNS browse has no completion signal).
     * Flips back to false on every rescan. */
    static bool isSearchSettled();

    /* Re-reads Get-Printer-Attributes from the default printer and applies
     * the live telemetry (state / marker levels / media) to the ViewModel;
     * `done` (main thread) fires afterwards. No-op without a printer.
     * The worker is joinable; call joinTelemetryWorker() on the main thread
     * during teardown, while the main looper still drains. */
    static void refreshTelemetry(PrinterViewModel& vm,
            std::function<void(bool)> done = nullptr);
    static void joinTelemetryWorker();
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
inline std::vector<PrinterPortal::PrintTarget> PrinterPortal::getPrinters() {
    return std::vector<PrinterPortal::PrintTarget>();
}
inline int64_t PrinterPortal::addPrintersChangedListener(std::function<void()>) {
    return 0;
}
inline void PrinterPortal::removePrintersChangedListener(int64_t) {}
inline void PrinterPortal::rescan() {}
inline bool PrinterPortal::addManualPrinter(const std::string&) {
    return false;
}
inline bool PrinterPortal::setDefaultPrinter(const std::string&) {
    return false;
}
inline std::string PrinterPortal::getDefaultPrinter() {
    return std::string();
}
inline std::string PrinterPortal::getDefaultPrinterName() {
    return std::string();
}
inline bool PrinterPortal::isSearchSettled() {
    return true;   // nothing is ever searching without the print stack
}
inline PrinterPortal::DocKind PrinterPortal::classify(const std::string&) {
    return PrinterPortal::DOC_PDF;
}
inline void PrinterPortal::refreshTelemetry(PrinterViewModel&,
        std::function<void(bool)> done) {
    if (done) done(false);
}
inline void PrinterPortal::joinTelemetryWorker() {}
} // namespace printerdemo
#endif  // !CDROID_PRINT_ENABLED

#endif
