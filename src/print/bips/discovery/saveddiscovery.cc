/* Port of com.android.bips.discovery.SavedDiscovery (PHASE E STUB). */
#include <bips/discovery/saveddiscovery.h>

#include <algorithm>

#include <porting/cdlog.h>

namespace cdroid {
namespace bips {

SavedDiscovery::SavedDiscovery(BuiltInPrintService* printService)
    : Discovery(printService)
{
    // TODO(PHASE E): mSavedPrinters = load() once JSON persistence lands.
    load();
}

SavedDiscovery::~SavedDiscovery() = default;

bool SavedDiscovery::addSavedPrinter(const DiscoveredPrinter& printer) {
    const std::string printerUri = printer.getUri();
    const DiscoveredPrinter* old = findSaved(printerUri);
    if (old != nullptr) {
        if (printer == *old) {
            return false;
        }
        mSavedPrinters.erase(std::find_if(mSavedPrinters.begin(), mSavedPrinters.end(),
                [old](const DiscoveredPrinter& candidate) { return &candidate == old; }));
    }

    mSavedPrinters.insert(mSavedPrinters.begin(), printer);
    save();
    return true;
}

const DiscoveredPrinter* SavedDiscovery::findSaved(const std::string& printerUri) const {
    for (const DiscoveredPrinter& printer : mSavedPrinters) {
        if (printer.getUri() == printerUri) {
            return &printer;
        }
    }
    return nullptr;
}

void SavedDiscovery::removeSavedPrinter(const std::string& printerPath) {
    for (auto it = mSavedPrinters.begin(); it != mSavedPrinters.end(); ++it) {
        if (it->getPath() == printerPath) {
            mSavedPrinters.erase(it);
            save();
            return;
        }
    }
}

std::vector<DiscoveredPrinter> SavedDiscovery::getSavedPrinters() {
    return mSavedPrinters;
}

void SavedDiscovery::load() {
    // DEFERRED: JSON list persistence is not ported (see header).
    LOGW("SavedDiscovery: load() is a stub; saved printers do not persist yet");
}

void SavedDiscovery::save() {
    // DEFERRED: no-op (see header).
}

} // namespace bips
} // namespace cdroid
