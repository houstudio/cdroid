/* Port of com.android.bips.discovery.SavedDiscovery. */
#include <bips/discovery/saveddiscovery.h>

#include <algorithm>
#include <cstdio>

#include <bips/builtinprintservice.h>
#include <porting/cdlog.h>

namespace cdroid {
namespace bips {

namespace {
const char SAVED_PRINTERS_FILE[] = "saved_printers";

/** Trim trailing newline/carriage-return/space noise from a file line. */
std::string trimLine(const char* line) {
    std::string uri(line);
    while (!uri.empty() && (uri.back() == '\n' || uri.back() == '\r' || uri.back() == ' ')) {
        uri.pop_back();
    }
    return uri;
}

} // namespace

SavedDiscovery::SavedDiscovery(BuiltInPrintService* printService, Discovery* wrapped)
    : SavedDiscovery(printService, std::string(SAVED_PRINTERS_FILE))
{
    mWrapped = wrapped;
}

SavedDiscovery::SavedDiscovery(BuiltInPrintService* printService,
        const std::string& listFileName)
    : Discovery(printService)
    , mFilePath(printService->getDataDir() + "/" + listFileName)
    , mWrappedListener(this)
{
    // Upstream loads the cache file once here; the base knows the file so
    // this needs no virtual dispatch into a partially built subclass.
    std::lock_guard<std::mutex> lock(mSavedMutex);
    load();
}

SavedDiscovery::~SavedDiscovery() = default;

bool SavedDiscovery::addSavedPrinter(const DiscoveredPrinter& printer) {
    std::lock_guard<std::mutex> lock(mSavedMutex);
    return addSavedPrinterLocked(printer);
}

bool SavedDiscovery::addSavedPrinterLocked(const DiscoveredPrinter& printer) {
    const DiscoveredPrinter* old = findSavedLocked(
            DiscoveredPrinter::resolvedIdentity(printer.getPath()));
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

const DiscoveredPrinter* SavedDiscovery::findSaved(const std::string& printerPath) const {
    std::lock_guard<std::mutex> lock(mSavedMutex);
    return findSavedLocked(DiscoveredPrinter::resolvedIdentity(printerPath));
}

const DiscoveredPrinter* SavedDiscovery::findSavedLocked(const std::string& identity) const {
    for (const DiscoveredPrinter& printer : mSavedPrinters) {
        if (DiscoveredPrinter::resolvedIdentity(printer.getPath()) == identity) {
            return &printer;
        }
    }
    return nullptr;
}

void SavedDiscovery::removeSavedPrinter(const std::string& printerPath) {
    std::lock_guard<std::mutex> lock(mSavedMutex);
    const std::string identity = DiscoveredPrinter::resolvedIdentity(printerPath);
    const auto removed = std::remove_if(mSavedPrinters.begin(), mSavedPrinters.end(),
            [&identity](const DiscoveredPrinter& printer) {
                return DiscoveredPrinter::resolvedIdentity(printer.getPath()) == identity;
            });
    if (removed != mSavedPrinters.end()) {
        mSavedPrinters.erase(removed, mSavedPrinters.end());
        save();
    }
}

std::vector<DiscoveredPrinter> SavedDiscovery::getSavedPrinters() {
    std::lock_guard<std::mutex> lock(mSavedMutex);
    return mSavedPrinters;
}

void SavedDiscovery::load() {
    mSavedPrinters.clear();
    std::FILE* file = std::fopen(mFilePath.c_str(), "r");
    if (file == nullptr) {
        return;
    }
    bool duplicated = false;
    char line[512];
    while (std::fgets(line, sizeof(line), file) != nullptr) {
        const std::string uri = trimLine(line);
        if (uri.empty()) {
            continue;
        }
        // Full-record line "uri\tname\tpath" (new) or a bare legacy uri.
        std::string lineUri = uri;
        std::string lineName;
        std::string linePath;
        const size_t tab1 = uri.find('\t');
        if (tab1 != std::string::npos) {
            lineUri = uri.substr(0, tab1);
            const size_t tab2 = uri.find('\t', tab1 + 1);
            if (tab2 != std::string::npos) {
                lineName = uri.substr(tab1 + 1, tab2 - tab1 - 1);
                linePath = uri.substr(tab2 + 1);
            }
        }
        DiscoveredPrinter entry = DiscoveredPrinter::fromManualEntry(lineUri);
        if (tab1 != std::string::npos
                && (!lineName.empty() || !linePath.empty())) {
            // Rebuild with the recorded name and path; the identity form
            // comes from the uri field (urn:uuid: -> uuid identity with the
            // path attached; scheme:// -> path identity).
            std::vector<std::string> paths;
            if (!linePath.empty()) paths.push_back(linePath);
            entry = DiscoveredPrinter(entry.getUuid(),
                    lineName.empty() ? entry.getName() : lineName, paths,
                    entry.getLocation());
        }
        // Dedup by resolved identity, keeping the first (most recent) form.
        const std::string identity = DiscoveredPrinter::resolvedIdentity(
                entry.getPath().empty() ? entry.getUri() : entry.getPath());
        if (findSavedLocked(identity) != nullptr) {
            duplicated = true;
            continue;
        }
        // The file is written most-recently-added first; keep that order.
        mSavedPrinters.push_back(entry);
    }
    std::fclose(file);
    if (duplicated) {
        // Rewrite the file without the duplicate lines.
        save();
    }
}

void SavedDiscovery::save() {
    std::FILE* file = std::fopen(mFilePath.c_str(), "w");
    if (file == nullptr) {
        LOGW("SavedDiscovery: cannot write %s", mFilePath.c_str());
        return;
    }
    for (const DiscoveredPrinter& printer : mSavedPrinters) {
        /* Persist the canonical identity (uuid form when known), not the
         * connect path: the load side is form-preserving now, and a
         * path-only line would strip the uuid on every restart (the V3
         * write-side half of the split-identity bug — forward-fix, new
         * saves self-heal; already-written path lines keep working and get
         * absorbed online by Discovery::printerFound). */
        std::fprintf(file, "%s\n", printer.getUri().c_str());
    }
    std::fclose(file);
}

void SavedDiscovery::replaySavedPrinters() {
    // Re-read the file so a hand-edited or externally duplicated list is
    // deduped before it is replayed.
    {
        std::lock_guard<std::mutex> lock(mSavedMutex);
        load();
    }
    // Notify from a snapshot: a listener may call back into the list.
    for (const DiscoveredPrinter& printer : getSavedPrinters()) {
        printerFound(printer);
    }
}

void SavedDiscovery::onStart() {
    replaySavedPrinters();
    if (mWrapped != nullptr) {
        mWrapped->start(&mWrappedListener);
    }
}

void SavedDiscovery::onStop() {
    if (mWrapped != nullptr) {
        mWrapped->stop(&mWrappedListener);
    }
}

void SavedDiscovery::WrappedListener::onPrinterFound(const DiscoveredPrinter& printer) {
    mSavedDiscovery->handleWrappedFound(printer);
}

void SavedDiscovery::WrappedListener::onPrinterLost(const DiscoveredPrinter& printer) {
    mSavedDiscovery->handleWrappedLost(printer);
}

void SavedDiscovery::handleWrappedFound(const DiscoveredPrinter& printer) {
    // A replayed placeholder for the same endpoint carries a path-keyed
    // uri while the live record may be uuid-keyed; retire it so one
    // endpoint never surfaces as two printers.
    std::string staleUri;
    {
        std::lock_guard<std::mutex> lock(mSavedMutex);
        const DiscoveredPrinter* stale = findSavedLocked(
                DiscoveredPrinter::resolvedIdentity(printer.getPath()));
        if (stale != nullptr && stale->getUri() != printer.getUri()) {
            staleUri = stale->getUri();
            mSavedPrinters.erase(std::find_if(mSavedPrinters.begin(), mSavedPrinters.end(),
                    [stale](const DiscoveredPrinter& candidate) {
                        return &candidate == stale;
                    }));
        }
        addSavedPrinterLocked(printer);
    }
    if (!staleUri.empty()) {
        // Downstream forgets the placeholder before the live record lands.
        printerLost(staleUri);
    }
    printerFound(printer);
}

void SavedDiscovery::handleWrappedLost(const DiscoveredPrinter& printer) {
    // The endpoint stopped answering the wrapped discovery; drop the saved
    // record (all stored forms) and forward the loss.
    removeSavedPrinter(printer.getPath());
    printerLost(printer.getUri());
}

} // namespace bips
} // namespace cdroid
