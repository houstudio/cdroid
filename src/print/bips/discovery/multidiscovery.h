/*
 * C++ port of com.android.bips.discovery.MultiDiscovery: combines the
 * behavior of multiple child Discovery objects into a single one. Child
 * discoveries stay owned by BuiltInPrintService (upstream: separate fields);
 * this object only observes them.
 */
#ifndef __CDROID_BIPS_DISCOVERY_MULTIDISCOVERY_H__
#define __CDROID_BIPS_DISCOVERY_MULTIDISCOVERY_H__

#include <bips/discovery/discovery.h>

#include <vector>

namespace cdroid {
namespace bips {

class MultiDiscovery final : public Discovery {
public:
    /**
     * Construct an aggregate discovery mechanism, with preferred discovery
     * mechanisms first.
     */
    MultiDiscovery(BuiltInPrintService* printService, Discovery* first,
            const std::vector<Discovery*>& rest = std::vector<Discovery*>());

protected:
    void onStart() override;
    void onStop() override;

    std::vector<Discovery*> getChildren() override;

private:
    /**
     * For a given URI combine and return records with the same printerUri,
     * based on discovery mechanism order.
     */
    DiscoveredPrinter* merged(const std::string& printerUri);

    std::vector<Discovery*> mDiscoveries;
    std::vector<Discovery*> mStartedDiscoveries;

    /** The single child listener (upstream: an anonymous Listener field). */
    struct ChildListener final : Discovery::Listener {
        MultiDiscovery* mMultiDiscovery;

        explicit ChildListener(MultiDiscovery* multiDiscovery)
            : mMultiDiscovery(multiDiscovery) {}

        void onPrinterFound(const DiscoveredPrinter& printer) override;
        void onPrinterLost(const DiscoveredPrinter& printer) override;
    };
    ChildListener mChildListener;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_DISCOVERY_MULTIDISCOVERY_H__ */
