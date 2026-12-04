/* Port of com.android.bips.discovery.Discovery. */
#include <bips/discovery/discovery.h>

#include <algorithm>
#include <iterator>
#include <strings.h>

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

    // If printers are already present, signal them to the listener.
    // Deliver from a SNAPSHOT: a synchronous listener (LocalPrintJob's
    // onPrinterFound) can call stop() on its match, whose mPrinters.clear()
    // would otherwise run under this range-for (UB -- review P1-4).
    if (!mPrinters.empty()) {
        if (std::find(mListeners.begin(), mListeners.end(), listener) == mListeners.end()) {
            return;
        }
        std::vector<DiscoveredPrinter> present;
        present.reserve(mPrinters.size());
        for (const auto& entry : mPrinters) {
            present.push_back(entry.second);
        }
        for (const DiscoveredPrinter& printer : present) {
            listener->onPrinterFound(printer);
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
    if (it != mPrinters.end()) {
        return &it->second;
    }
    // Alias lookup: a path from before a uuid-merge still resolves to the
    // surviving entry (caps/start paths hold pre-merge path forms).
    for (const auto& entry : mPrinters) {
        if (std::find(entry.second.getPaths().begin(), entry.second.getPaths().end(), uri)
                != entry.second.getPaths().end()) {
            return &entry.second;
        }
    }
    return nullptr;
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

namespace {
/* Same-physical test: one printer may be reported once with its uuid and
 * once path-only (a saved/manual replay). The endpoint identity
 * (host:port/resource, scheme-insensitive so the ipp:// and ipps://
 * spellings collapse) proves physical sameness; the uuid alone proves
 * nothing about placement. */
bool sharesEndpoint(const DiscoveredPrinter& a, const DiscoveredPrinter& b) {
    for (const std::string& pa : a.getPaths()) {
        if (pa.empty()) continue;
        for (const std::string& pb : b.getPaths()) {
            if (!pb.empty()
                    && DiscoveredPrinter::resolvedIdentity(pa)
                            == DiscoveredPrinter::resolvedIdentity(pb)) {
                return true;
            }
        }
    }
    return false;
}

/* Field-wise union of two same-identity printers: uuid/name/location
 * prefer the non-empty spelling, paths are the set union in order. */
DiscoveredPrinter unionOf(const DiscoveredPrinter& a, const DiscoveredPrinter& b) {
    std::vector<std::string> paths = a.getPaths();
    for (const std::string& p : b.getPaths()) {
        if (std::find(paths.begin(), paths.end(), p) == paths.end()) {
            paths.push_back(p);
        }
    }
    const std::string uuid = !a.getUuid().empty() ? a.getUuid() : b.getUuid();
    const std::string name = !a.getName().empty() ? a.getName() : b.getName();
    const std::string location =
            !a.getLocation().empty() ? a.getLocation() : b.getLocation();
    return DiscoveredPrinter(uuid, name, paths, location);
}
} // namespace

void Discovery::printerFound(const DiscoveredPrinter& printer) {
    const auto entry = mPrinters.find(printer.getUri());
    if (entry != mPrinters.end() && entry->second == printer) {
        return; // Already have the reported printer, ignoring
    }

    /* Stage 1 -- insert or UNION-merge the report under its own key. A
     * re-report of an entry that has gained aliases since must never
     * REPLACE it (that would drop the aliases and resurrect the split
     * identity), so same-key updates union. */
    if (entry != mPrinters.end()) {
        entry->second = unionOf(entry->second, printer);
    } else {
        mPrinters.emplace(printer.getUri(), printer);
    }

    /* Stage 2 -- order-independent consolidation: merge every pair sharing
     * a uuid or an endpoint into one uuid-keyed entry holding the union of
     * paths. Running this after every insert makes the replay ORDER of the
     * saved/manual lines irrelevant. One house, TWO keys: the survivor
     * keeps the uuid identity and every known path as an alias. Swallowed
     * keys get an onPrinterLost so the session side retires their
     * LocalPrinter (a forever-found zombie there would keep serving the
     * dead id -- review F2). */
    std::vector<std::string> swallowedKeys;
    for (bool merged = true; merged;) {
        merged = false;
        for (auto i = mPrinters.begin(); i != mPrinters.end() && !merged; ++i) {
            for (auto j = std::next(i); j != mPrinters.end(); ++j) {
                const bool sameUuid = !i->second.getUuid().empty()
                        && i->second.getUuid() == j->second.getUuid();
                if (!sameUuid && !sharesEndpoint(i->second, j->second)) {
                    continue;
                }
                const DiscoveredPrinter survivor = unionOf(i->second, j->second);
                if (i->first != survivor.getUri()) swallowedKeys.push_back(i->first);
                if (j->first != survivor.getUri()) swallowedKeys.push_back(j->first);
                mPrinters.erase(i);
                mPrinters.erase(j);
                mPrinters.emplace(survivor.getUri(), survivor);
                merged = true;
                break;
            }
        }
    }

    /* Stage 3 -- notify: the surviving entry for this report (primary
     * view), then one uuid-less view per alias path, so jobs latched to a
     * path-form PrinterId (a pre-merge latch) keep matching. */
    const DiscoveredPrinter* live = getPrinter(printer.getUri());
    const DiscoveredPrinter& primary = live != nullptr ? *live : printer;

    std::vector<Listener*> listeners = mListeners; // CopyOnWrite analog
    auto notify = [this, &listeners](const DiscoveredPrinter& reported) {
        for (Listener* listener : listeners) {
            if (std::find(mListeners.begin(), mListeners.end(), listener) != mListeners.end()) {
                listener->onPrinterFound(reported);
            }
        }
    };
    notify(primary);
    if (primary.getUuid().empty()) {
        return; // path-keyed entry: the primary view IS the path view
    }
    for (const std::string& alias : primary.getPaths()) {
        if (alias == primary.getPath()) {
            continue; // the primary path view was notified as part of the primary
        }
        notify(DiscoveredPrinter(std::string(), primary.getName(), alias,
                primary.getLocation()));
    }
    // Review F2: every swallowed twin key retires its session-side printer.
    for (const std::string& key : swallowedKeys) {
        const bool uuidForm = key.size() >= 9 && strncasecmp(key.c_str(), "urn:uuid:", 9) == 0;
        for (Listener* listener : listeners) {
            if (std::find(mListeners.begin(), mListeners.end(), listener) != mListeners.end()) {
                listener->onPrinterLost(uuidForm
                        ? DiscoveredPrinter(key, primary.getName(), primary.getPath(),
                                primary.getLocation())
                        : DiscoveredPrinter(std::string(), primary.getName(), key,
                                primary.getLocation()));
            }
        }
    }
}

void Discovery::printerLost(const std::string& printerUri) {
    auto it = mPrinters.find(printerUri);
    if (it == mPrinters.end()) {
        /* An alias path going away: find the entry that carries it and drop
         * just the alias -- even the last one (the uuid-keyed entry stays
         * alive, unreachable until a path returns; leaving a sole dead
         * alias behind would misresolve getPrinter() after another printer
         * takes over the endpoint). */
        for (auto aliasIt = mPrinters.begin(); aliasIt != mPrinters.end(); ++aliasIt) {
            const std::vector<std::string>& paths = aliasIt->second.getPaths();
            if (std::find(paths.begin(), paths.end(), printerUri) != paths.end()) {
                std::vector<std::string> kept;
                for (const std::string& p : paths) {
                    if (p != printerUri) kept.push_back(p);
                }
                const DiscoveredPrinter updated(aliasIt->second.getUuid(),
                        aliasIt->second.getName(), kept,
                        aliasIt->second.getLocation());
                aliasIt->second = updated;
                std::vector<Listener*> listeners = mListeners; // CopyOnWrite analog
                for (Listener* listener : listeners) {
                    if (std::find(mListeners.begin(), mListeners.end(), listener)
                            != mListeners.end()) {
                        listener->onPrinterLost(DiscoveredPrinter(std::string(),
                                updated.getName(), printerUri, updated.getLocation()));
                    }
                }
                return;
            }
        }
        return;
    }
    const DiscoveredPrinter printer = it->second;
    if (!printer.getUuid().empty() && !printer.getPaths().empty()) {
        /* The uuid form went away (a transient mDNS loss) while
         * saved/manual paths still back the printer: DOWNGRADE to the
         * path-keyed entry instead of deleting -- the saved/manual child
         * still reports it and jobs may be latched to the path form. */
        mPrinters.erase(it);
        const std::string pathKey = printer.getPath();
        mPrinters.emplace(pathKey, DiscoveredPrinter(std::string(), printer.getName(),
                printer.getPaths(), printer.getLocation()));
        std::vector<Listener*> listeners = mListeners; // CopyOnWrite analog
        for (Listener* listener : listeners) {
            if (std::find(mListeners.begin(), mListeners.end(), listener)
                    != mListeners.end()) {
                listener->onPrinterLost(DiscoveredPrinter(printer.getUuid(),
                        printer.getName(), printer.getPath(), printer.getLocation()));
                listener->onPrinterFound(DiscoveredPrinter(std::string(),
                        printer.getName(), pathKey, printer.getLocation()));
            }
        }
        return;
    }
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
