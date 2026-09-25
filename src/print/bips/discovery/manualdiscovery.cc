/* Port of com.android.bips.discovery.ManualDiscovery. */
#include <bips/discovery/manualdiscovery.h>

#include <cstdio>

#include <bips/builtinprintservice.h>
#include <porting/cdlog.h>

namespace cdroid {
namespace bips {

namespace {
const char MANUAL_PRINTERS_FILE[] = "manual_printers";
}

ManualDiscovery::ManualDiscovery(BuiltInPrintService* printService)
    : SavedDiscovery(printService)
    , mFilePath(printService->getDataDir() + "/" + MANUAL_PRINTERS_FILE)
{
    // load() ran inside the SavedDiscovery constructor; the base stub
    // logged and returned, so re-load through our override here.
    load();
}

void ManualDiscovery::onStart() {
    // Emit every saved printer (upstream re-probes on each WifiMonitor
    // connect event; this port reports the persisted list immediately --
    // see the header deviations note).
    for (const DiscoveredPrinter& printer : mSavedPrinters) {
        printerFound(printer);
    }
}

void ManualDiscovery::onStop() {
    allPrintersLost();
}

void ManualDiscovery::add(const std::string& uri) {
    const DiscoveredPrinter printer = DiscoveredPrinter::fromManualEntry(uri);
    const std::string printerUri = printer.getUri();
    addSavedPrinter(printer);
    if (isStarted()) {
        // Announce the new printer to current listeners right away.
        const DiscoveredPrinter* saved = findSaved(printerUri);
        if (saved != nullptr) {
            printerFound(*saved);
        }
    }
}

void ManualDiscovery::remove(const std::string& uri) {
    removeSavedPrinter(uri);
}

void ManualDiscovery::load() {
    mSavedPrinters.clear();
    std::FILE* file = std::fopen(mFilePath.c_str(), "r");
    if (file == nullptr) {
        return;
    }
    char line[512];
    while (std::fgets(line, sizeof(line), file) != nullptr) {
        std::string uri(line);
        while (!uri.empty() && (uri.back() == '\n' || uri.back() == '\r' || uri.back() == ' ')) {
            uri.pop_back();
        }
        if (!uri.empty()) {
            mSavedPrinters.insert(mSavedPrinters.begin(),
                    DiscoveredPrinter::fromManualEntry(uri));
        }
    }
    std::fclose(file);
}

void ManualDiscovery::save() {
    std::FILE* file = std::fopen(mFilePath.c_str(), "w");
    if (file == nullptr) {
        LOGW("ManualDiscovery: cannot write %s", mFilePath.c_str());
        return;
    }
    for (const DiscoveredPrinter& printer : mSavedPrinters) {
        std::fprintf(file, "%s\n", printer.getPath().c_str());
    }
    std::fclose(file);
}

} // namespace bips
} // namespace cdroid
