/* Port of com.android.bips.discovery.Discovery. */
#include <bips/discovery/discovery.h>

#include <algorithm>

#include <bips/builtinprintservice.h>

namespace cdroid {
namespace bips {

Discovery::Discovery(BuiltInPrintService* printService)
    : mPrintService(printService)
{
}

Discovery::~Discovery() = default;

void Discovery::start(Listener* listener) {
    if (std::find(mListeners.begin(), mListeners.end(), listener) == mListeners.end()) {
        mListeners.push_back(listener);
    }

    // If printers are already present, signal them to the listener
    if (!mPrinters.empty()) {
        if (std::find(mListeners.begin(), mListeners.end(), listener) == mListeners.end()) {
            return;
        }
        for (const auto& entry : mPrinters) {
            listener->onPrinterFound(entry.second);
        }
    }

    start();
}

void Discovery::stop(Listener* listener) {
    mListeners.erase(std::remove(mListeners.begin(), mListeners.end(), listener),
            mListeners.end());
    if (mListeners.empty()) {
        stop();
    }
}

void Discovery::stopAll() {
    mListeners.clear();
    stop();
}

bool Discovery::isStarted() const {
    return mStarted;
}

BuiltInPrintService* Discovery::getPrintService() const {
    return mPrintService;
}

void Discovery::post(const std::function<void()>& action) {
    // Stamp the action with the current generation; stop() bumps it so
    // stale actions from a stopped run are dropped when they surface.
    const int generation = mGeneration;
    // Carry the service alive token into the posted body: this discovery is
    // service-owned (unique_ptr member), the body below captures `this`, and
    // the service may die while the body sits in a dispatcher queue. The
    // token flips in ~BuiltInPrintService before member destruction, so a
    // live token at execution time proves `this` is still intact.
    const std::shared_ptr<std::atomic<bool>> serviceAlive =
            mPrintService->getAliveToken();
    mPrintService->post([this, generation, serviceAlive, action] {
        if (!serviceAlive->load() || !mStarted || generation != mGeneration) {
            return;
        }
        action();
    });
}

std::vector<DiscoveredPrinter> Discovery::getPrinters() const {
    std::vector<DiscoveredPrinter> printers;
    printers.reserve(mPrinters.size());
    for (const auto& entry : mPrinters) {
        printers.push_back(entry.second);
    }
    return printers;
}

const DiscoveredPrinter* Discovery::getPrinter(const std::string& uri) const {
    auto it = mPrinters.find(uri);
    return it == mPrinters.end() ? nullptr : &it->second;
}

std::vector<Discovery*> Discovery::getChildren() {
    return std::vector<Discovery*>{this};
}

std::vector<DiscoveredPrinter> Discovery::getSavedPrinters() {
    std::vector<DiscoveredPrinter> printers;
    for (Discovery* child : getChildren()) {
        if (child != this) {
            std::vector<DiscoveredPrinter> childPrinters = child->getSavedPrinters();
            printers.insert(printers.end(), childPrinters.begin(), childPrinters.end());
        }
    }
    return printers;
}

void Discovery::removeSavedPrinter(const std::string& printerPath) {
    for (Discovery* child : getChildren()) {
        if (child != this) {
            child->removeSavedPrinter(printerPath);
        }
    }
}

void Discovery::start() {
    if (!mStarted) {
        mStarted = true;
        onStart();
    }
}

void Discovery::stop() {
    if (mStarted) {
        mStarted = false;
        onStop();
        mPrinters.clear();
        mGeneration++; // Drop actions posted through post() while running
    }
}

void Discovery::printerFound(const DiscoveredPrinter& printer) {
    auto it = mPrinters.find(printer.getUri());
    if (it != mPrinters.end() && it->second == printer) {
        return; // Already have the reported printer, ignoring
    }
    auto entry = mPrinters.find(printer.getUri());
    if (entry != mPrinters.end()) {
        entry->second = printer;
    } else {
        mPrinters.emplace(printer.getUri(), printer);
    }
    std::vector<Listener*> listeners = mListeners; // CopyOnWrite analog
    for (Listener* listener : listeners) {
        if (std::find(mListeners.begin(), mListeners.end(), listener) != mListeners.end()) {
            listener->onPrinterFound(printer);
        }
    }
}

void Discovery::printerLost(const std::string& printerUri) {
    auto it = mPrinters.find(printerUri);
    if (it == mPrinters.end()) {
        return;
    }
    const DiscoveredPrinter printer = it->second;
    mPrinters.erase(it);
    std::vector<Listener*> listeners = mListeners; // CopyOnWrite analog
    for (Listener* listener : listeners) {
        if (std::find(mListeners.begin(), mListeners.end(), listener) != mListeners.end()) {
            listener->onPrinterLost(printer);
        }
    }
}

void Discovery::allPrintersLost() {
    std::vector<std::string> uris;
    uris.reserve(mPrinters.size());
    for (const auto& entry : mPrinters) {
        uris.push_back(entry.first);
    }
    for (const std::string& uri : uris) {
        printerLost(uri);
    }
}

} // namespace bips
} // namespace cdroid
