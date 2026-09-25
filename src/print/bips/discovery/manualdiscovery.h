/*
 * C++ port of com.android.bips.discovery.ManualDiscovery: manage a list of
 * printers manually added by the user.
 *
 * Deviations from upstream (PDF-direct subset):
 *  - Persistence is a simple "<dataDir>/manual_printers" file with one
 *    printer uri per line (upstream: JSON DiscoveredPrinter records under
 *    two legacy file names; the JSON reader/writer is not ported).
 *  - addManualPrinter() does NOT probe the eight candidate IPP_URIS
 *    templates with CapabilitiesCache before adding (upstream
 *    CapabilitiesFinder); this port's entry point is the plain add(uri)
 *    used by host-side settings code, and start() emits everything saved.
 *    The WifiMonitor network-change gating (rescan on connect, allPrinters-
 *    Lost on disconnect) is likewise not ported -- CDROID's wifi monitor
 *    lives outside this library.
 */
#ifndef __CDROID_BIPS_DISCOVERY_MANUALDISCOVERY_H__
#define __CDROID_BIPS_DISCOVERY_MANUALDISCOVERY_H__

#include <bips/discovery/saveddiscovery.h>

#include <string>

namespace cdroid {
namespace bips {

class ManualDiscovery final : public SavedDiscovery {
public:
    explicit ManualDiscovery(BuiltInPrintService* printService);

    /** Add a manually-added printer uri ("ipp://host[:port][/path]"). */
    void add(const std::string& uri);

    /** Remove a manually-added printer by uri. */
    void remove(const std::string& uri);

protected:
    void onStart() override;
    void onStop() override;

    /** Line-based persistence override of the SavedDiscovery stub. */
    void load() override;
    void save() override;

private:
    /** Absolute path of the persisted list (one uri per line). */
    std::string mFilePath;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_DISCOVERY_MANUALDISCOVERY_H__ */
