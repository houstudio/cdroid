/* Port of com.android.bips.discovery.ManualDiscovery. */
#include <bips/discovery/manualdiscovery.h>

#include <bips/builtinprintservice.h>

namespace cdroid {
namespace bips {

namespace {
const char MANUAL_PRINTERS_FILE[] = "manual_printers";
}

ManualDiscovery::ManualDiscovery(BuiltInPrintService* printService)
    : SavedDiscovery(printService, MANUAL_PRINTERS_FILE)
{
}

void ManualDiscovery::onStart() {
    // Emit every saved printer (upstream re-probes on each WifiMonitor
    // connect event; this port reports the persisted list immediately --
    // see the header deviations note).
    replaySavedPrinters();
}

void ManualDiscovery::onStop() {
    allPrintersLost();
}

void ManualDiscovery::add(const std::string& uri) {
    const DiscoveredPrinter printer = DiscoveredPrinter::fromManualEntry(uri);
    // addSavedPrinter() dedups by resolved identity (host+port+path): an
    // existing printer re-added under a different scheme/port spelling
    // replaces its record instead of growing a duplicate file line.
    addSavedPrinter(printer);
    if (isStarted()) {
        // Announce the (possibly deduped) stored record to current
        // listeners right away.
        if (const DiscoveredPrinter* saved = findSaved(printer.getPath())) {
            printerFound(*saved);
        }
    }
}

void ManualDiscovery::remove(const std::string& uri) {
    // Drops every stored form matching the printer's resolved identity.
    removeSavedPrinter(uri);
}

} // namespace bips
} // namespace cdroid
