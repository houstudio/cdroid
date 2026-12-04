/* Port of com.android.bips.discovery.MultiDiscovery. */
#include <bips/discovery/multidiscovery.h>

#include <algorithm>
#include <memory>

#include <porting/cdlog.h>

namespace cdroid {
namespace bips {

MultiDiscovery::MultiDiscovery(BuiltInPrintService* printService, Discovery* first,
        const std::vector<Discovery*>& rest)
    : Discovery(printService)
    , mChildListener(this)
{
    mDiscoveries.push_back(first);
    mDiscoveries.insert(mDiscoveries.end(), rest.begin(), rest.end());
}

void MultiDiscovery::ChildListener::onPrinterFound(const DiscoveredPrinter& printer) {
    std::unique_ptr<DiscoveredPrinter> merged(mMultiDiscovery->merged(printer.getUri()));
    if (merged != nullptr) {
        mMultiDiscovery->printerFound(*merged);
    }
}

void MultiDiscovery::ChildListener::onPrinterLost(const DiscoveredPrinter& printer) {
    // Merge remaining printer records, if any
    std::unique_ptr<DiscoveredPrinter> remaining(
            mMultiDiscovery->merged(printer.getUri()));
    if (remaining == nullptr) {
        mMultiDiscovery->printerLost(printer.getUri());
    } else {
        mMultiDiscovery->printerFound(*remaining);
    }
}

DiscoveredPrinter* MultiDiscovery::merged(const std::string& printerUri) {
    DiscoveredPrinter* combined = nullptr;

    for (Discovery* discovery : getChildren()) {
        const DiscoveredPrinter* discovered = discovery->getPrinter(printerUri);
        if (discovered != nullptr) {
            if (combined == nullptr) {
                combined = new DiscoveredPrinter(*discovered);
            } else {
                // Merge all paths found, in order, without duplicates
                std::vector<std::string> allPaths = combined->getPaths();
                for (const std::string& path : discovered->getPaths()) {
                    if (std::find(allPaths.begin(), allPaths.end(), path) == allPaths.end()) {
                        allPaths.push_back(path);
                    }
                }
                // Assemble a new printer containing the merged paths.
                const std::string uuid = discovered->getUuid().empty()
                        ? combined->getUuid()
                        : discovered->getUuid();
                const std::string location = discovered->getLocation().empty()
                        ? combined->getLocation()
                        : discovered->getLocation();
                delete combined;
                combined = new DiscoveredPrinter(uuid, discovered->getName(), allPaths,
                        location);
            }
        }
    }

    return combined;
}

void MultiDiscovery::onStart() {
    for (Discovery* discovery : mDiscoveries) {
        discovery->start(&mChildListener);
        mStartedDiscoveries.push_back(discovery);
    }
}

void MultiDiscovery::onStop() {
    for (Discovery* discovery : mStartedDiscoveries) {
        discovery->stop(&mChildListener);
    }
    mStartedDiscoveries.clear();
    allPrintersLost();
}

std::vector<Discovery*> MultiDiscovery::getChildren() {
    std::vector<Discovery*> children;
    for (Discovery* child : mDiscoveries) {
        std::vector<Discovery*> childChildren = child->getChildren();
        children.insert(children.end(), childChildren.begin(), childChildren.end());
    }
    return children;
}

} // namespace bips
} // namespace cdroid
