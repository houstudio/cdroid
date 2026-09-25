/*
 * C++ port of com.android.bips.discovery.SavedDiscovery -- PHASE E STUB.
 *
 * Upstream: a Discovery subclass managing a list of DiscoveredPrinter
 * objects persisted as JSON in the service cache dir. This port keeps the
 * class shape (the in-memory list, addSavedPrinter/getSavedPrinters/
 * removeSavedPrinter) but replays nothing yet:
 *
 *   TODO(PHASE E): load()/save() JSON persistence is DEFERRED -- the base
 *   list starts empty and survives only for the process lifetime, matching
 *   the house style for stubbed framework seams (see InsertModeTransformation-
 *   Method). The only current subclass, ManualDiscovery, implements its own
 *   simple line-based persistence (see manualdiscovery.h).
 */
#ifndef __CDROID_BIPS_DISCOVERY_SAVEDDISCOVERY_H__
#define __CDROID_BIPS_DISCOVERY_SAVEDDISCOVERY_H__

#include <bips/discovery/discovery.h>

#include <string>
#include <vector>

namespace cdroid {
namespace bips {

class SavedDiscovery : public Discovery {
protected:
    explicit SavedDiscovery(BuiltInPrintService* printService);

    /** Add a persisted printer, returning true if a change occurred. */
    bool addSavedPrinter(const DiscoveredPrinter& printer);

    /** Return a DiscoveredPrinter having the specified URI, or nullptr. */
    const DiscoveredPrinter* findSaved(const std::string& printerUri) const;

    /** Remove the first saved printer matching the supplied printer path. */
    void removeSavedPrinter(const std::string& printerPath) override;

    /** Return a snapshot of the saved printers. */
    std::vector<DiscoveredPrinter> getSavedPrinters() override;

    /** Load the list from storage; DEFERRED (returns nothing, see header). */
    virtual void load();

    /** Save the current list to storage; DEFERRED (no-op). */
    virtual void save();

    ~SavedDiscovery() override;

    /** Most-recently-added first (upstream add(0, printer)). */
    std::vector<DiscoveredPrinter> mSavedPrinters;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_DISCOVERY_SAVEDDISCOVERY_H__ */
