/*
 * C++ port of com.android.bips.discovery.SavedDiscovery: a Discovery
 * subclass managing a list of DiscoveredPrinter objects, persisted between
 * service runs.
 *
 * Deviations from upstream:
 *  - Persistence is a simple "<dataDir>/saved_printers" file with one
 *    printer path per line instead of JSON DiscoveredPrinter records named
 *    after the concrete class. A reloaded record is therefore a path-only
 *    placeholder; uuid/name/location return when the printer answers again
 *    (upstream replays the full record for the same reason).
 *  - The concrete SavedDiscovery(printService, wrapped) constructor is a
 *    recording wrapper around another discovery (upstream keeps
 *    persistence inside ManualDiscovery only):
 *    printers found by the wrapped discovery are appended to the persisted
 *    list and lost ones are dropped, and onStart() replays the persisted
 *    list as found placeholders before starting the wrapped discovery, so
 *    a printer seen once stays selectable on later sessions.
 *  - Saved entries are deduped by resolved endpoint identity
 *    (DiscoveredPrinter::resolvedIdentity: host+port+path, scheme
 *    insensitive) both when adding and when loading, and
 *    removeSavedPrinter() drops every stored form of the printer (upstream
 *    removes the first uri match only).
 *  - Upstream confines the list to the main-looper thread; this port locks
 *    mSavedMutex because the wrapper is mutated from the EventDispatcher
 *    thread while host code may call add/remove concurrently.
 */
#ifndef __CDROID_BIPS_DISCOVERY_SAVEDDISCOVERY_H__
#define __CDROID_BIPS_DISCOVERY_SAVEDDISCOVERY_H__

#include <bips/discovery/discovery.h>

#include <mutex>
#include <string>
#include <vector>

namespace cdroid {
namespace bips {

class SavedDiscovery : public Discovery {
public:
    /**
     * Concrete replay-and-record discovery wrapping @p wrapped (normally
     * the mDNS subtree): wrapped finds are persisted, wrapped losses are
     * dropped, and each start replays the persisted list as found
     * placeholders the session refreshes.
     */
    SavedDiscovery(BuiltInPrintService* printService, Discovery* wrapped);

    /** Public for the fan-out holder (see BuiltInPrintService wiring). */
    ~SavedDiscovery() override;

protected:
    /**
     * Base for subclasses owning their own list file (ManualDiscovery
     * passes "manual_printers"); no wrapped discovery, no replay hook --
     * the subclass drives onStart()/onStop() itself.
     */
    SavedDiscovery(BuiltInPrintService* printService, const std::string& listFileName);

    /** Add a persisted printer, returning true if a change occurred. */
    bool addSavedPrinter(const DiscoveredPrinter& printer);

    /**
     * Return the saved printer matching a printer path by resolved
     * identity, or nullptr.
     */
    const DiscoveredPrinter* findSaved(const std::string& printerPath) const;

    /** Remove every saved printer matching the supplied printer path. */
    void removeSavedPrinter(const std::string& printerPath) override;

    /** Return a snapshot of the saved printers. */
    std::vector<DiscoveredPrinter> getSavedPrinters() override;

    /**
     * Load the list from storage, deduplicating the file content (the
     * first -- most recent -- form of a printer wins; a file carrying
     * duplicate lines is rewritten clean). Contract: caller holds
     * mSavedMutex.
     */
    virtual void load();

    /** Save the current list to storage. Contract: caller holds mSavedMutex. */
    virtual void save();

    /**
     * Emit every saved printer as found, re-reading the file first
     * (placeholders the session refreshes; upstream replays them on each
     * WifiMonitor connect event).
     */
    void replaySavedPrinters();

    void onStart() override;
    void onStop() override;

    /** Most-recently-added first (upstream add(0, printer)). */
    std::vector<DiscoveredPrinter> mSavedPrinters;

    /** Guards mSavedPrinters and the list file (see header note). */
    mutable std::mutex mSavedMutex;

private:
    /** findSaved() with the caller-held lock; @p identity is a resolvedIdentity() key. */
    const DiscoveredPrinter* findSavedLocked(const std::string& identity) const;

    /** addSavedPrinter() with the caller-held lock. */
    bool addSavedPrinterLocked(const DiscoveredPrinter& printer);

    /** Persist @p printer, retire a stale same-endpoint placeholder, forward as found. */
    void handleWrappedFound(const DiscoveredPrinter& printer);

    /** Drop the persisted record, forward the loss. */
    void handleWrappedLost(const DiscoveredPrinter& printer);

    /** Listener standing between this discovery and the wrapped one. */
    struct WrappedListener final : Discovery::Listener {
        SavedDiscovery* mSavedDiscovery;

        explicit WrappedListener(SavedDiscovery* savedDiscovery)
            : mSavedDiscovery(savedDiscovery) {}

        void onPrinterFound(const DiscoveredPrinter& printer) override;
        void onPrinterLost(const DiscoveredPrinter& printer) override;
    };

    /** Absolute path of the persisted list (one printer path per line). */
    std::string mFilePath;

    /** The discovery whose finds/losses are recorded (null for subclasses). */
    Discovery* mWrapped = nullptr;

    WrappedListener mWrappedListener;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_DISCOVERY_SAVEDDISCOVERY_H__ */
