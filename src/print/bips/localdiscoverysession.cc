/* Port of com.android.bips.LocalDiscoverySession. */
#include <bips/localdiscoverysession.h>

#include <algorithm>

#include <bips/builtinprintservice.h>
#include <porting/cdlog.h>
#include <print/printmanager.h>
#include <print/printerinfo.h>

namespace cdroid {
namespace bips {

LocalDiscoverySession::LocalDiscoverySession(BuiltInPrintService* service)
    : mPrintService(service)
    , mAlive(new std::atomic<bool>(true))
{
}

LocalDiscoverySession::~LocalDiscoverySession() {
    mAlive->store(false);
    if (mExpirePrinters != nullptr) {
        mExpirePrinters->cancel();
        mExpirePrinters = nullptr;
    }
}

void LocalDiscoverySession::onStartPrinterDiscovery(
        const std::vector<cdroid::print::PrinterId>& priorityList) {
    (void)priorityList;

    // Mark all known printers as "not found". They may return shortly or
    // may expire.
    for (auto& entry : mPrinters) {
        entry.second->notFound();
    }
    monitorExpiredPrinters();

    mPrintService->getDiscovery()->start(this);

    onPrintServicesChanged();
}

void LocalDiscoverySession::onStopPrinterDiscovery() {
    mPrintService->getDiscovery()->stop(this);

    if (mExpirePrinters != nullptr) {
        mExpirePrinters->cancel();
        mExpirePrinters = nullptr;
    }
}

void LocalDiscoverySession::onValidatePrinters(
        const std::vector<cdroid::print::PrinterId>& printerIds) {
    (void)printerIds;
}

void LocalDiscoverySession::onStartPrinterStateTracking(
        const cdroid::print::PrinterId& printerId) {
    auto it = mPrinters.find(printerId);
    LocalPrinter* localPrinter = it != mPrinters.end() ? it->second.get() : nullptr;
    if (std::find(mTrackingIds.begin(), mTrackingIds.end(), printerId) == mTrackingIds.end()) {
        mTrackingIds.push_back(printerId);
    }

    // We cannot track the printer yet; wait until it is discovered
    if (localPrinter == nullptr || !localPrinter->isFound()) {
        return;
    }
    localPrinter->track();
}

void LocalDiscoverySession::onStopPrinterStateTracking(
        const cdroid::print::PrinterId& printerId) {
    auto it = mPrinters.find(printerId);
    if (it != mPrinters.end()) {
        it->second->stopTracking();
    }
    auto tracked = std::find(mTrackingIds.begin(), mTrackingIds.end(), printerId);
    if (tracked != mTrackingIds.end()) {
        mTrackingIds.erase(tracked);
    }
}

void LocalDiscoverySession::onDestroy() {
    // Upstream saves LocalDiscoverySessionInfo here; persistence is
    // deferred (see header).
}

void LocalDiscoverySession::onPrinterFound(const DiscoveredPrinter& discoveredPrinter) {
    if (isDestroyed()) {
        LOGW("LocalDiscoverySession: destroyed; ignoring printer found");
        return;
    }

    const cdroid::print::PrinterId printerId =
            discoveredPrinter.getId(mPrintService);
    std::unique_ptr<LocalPrinter>& slot = mPrinters[printerId];
    if (!slot) {
        slot.reset(new LocalPrinter(mPrintService, this, discoveredPrinter));
    }

    slot->found(discoveredPrinter);
    if (std::find(mTrackingIds.begin(), mTrackingIds.end(), printerId) != mTrackingIds.end()) {
        slot->track();
    }
}

void LocalDiscoverySession::onPrinterLost(const DiscoveredPrinter& lostPrinter) {
    mPrintService->getCapabilitiesCache()->remove(lostPrinter.getPath());

    const cdroid::print::PrinterId printerId = lostPrinter.getId(mPrintService);
    auto it = mPrinters.find(printerId);
    if (it == mPrinters.end()) {
        return;
    }

    it->second->notFound();
    handlePrinter(it->second.get());
    monitorExpiredPrinters();
}

void LocalDiscoverySession::monitorExpiredPrinters() {
    if (mExpirePrinters == nullptr && !mPrinters.empty()) {
        std::shared_ptr<std::atomic<bool>> alive = mAlive;
        LocalDiscoverySession* self = this;
        mExpirePrinters = mPrintService->delay(
                static_cast<int>(PRINTER_EXPIRATION_MILLIS), [alive, self] {
                    if (!alive->load()) {
                        return; // The session died before the sweep surfaced
                    }
                    self->mExpirePrinters = nullptr;
                    bool allFound = true;
                    std::vector<cdroid::print::PrinterId> idsToRemove;

                    for (auto& entry : self->mPrinters) {
                        if (entry.second->isExpired()) {
                            idsToRemove.push_back(entry.second->getPrinterId());
                        }
                        if (!entry.second->isFound()) {
                            allFound = false;
                        }
                    }
                    for (const cdroid::print::PrinterId& id : idsToRemove) {
                        self->mPrinters.erase(id);
                    }
                    self->removePrinters(idsToRemove);
                    if (!allFound) {
                        self->monitorExpiredPrinters();
                    }
                });
    }
}

void LocalDiscoverySession::handlePrinter(LocalPrinter* localPrinter) {
    const bool knownGood = isKnownGood(localPrinter->getPrinterId());
    std::unique_ptr<cdroid::print::PrinterInfo> info =
            localPrinter->createPrinterInfo(knownGood);
    if (info == nullptr) {
        return;
    }

    if (info->getStatus() == cdroid::print::PrinterInfo::STATUS_IDLE
            && !localPrinter->getUuid().empty()) {
        // Mark UUID-based printers with IDLE status as known-good
        setKnownGood(localPrinter->getPrinterId());
    }

    for (const cdroid::print::PrinterInfo& knownInfo : getPrinters()) {
        if (knownInfo.getId() == info->getId() && info->getCapabilities() == nullptr) {
            // Ignore update with no caps
            return;
        }
    }

    if (!isHandledByOtherService(localPrinter)) {
        addPrinters(std::vector<cdroid::print::PrinterInfo>{*info});
    }
}

bool LocalDiscoverySession::isPriority(const cdroid::print::PrinterId& printerId) const {
    return std::find(mTrackingIds.begin(), mTrackingIds.end(), printerId) != mTrackingIds.end();
}

bool LocalDiscoverySession::isKnown(const cdroid::print::PrinterId& printerId) const {
    return mPrinters.find(printerId) != mPrinters.end();
}

void LocalDiscoverySession::onPrintServicesChanged() {
    mEnabledServices.clear();

    // The registered in-process services stand in for
    // PrintManager.getPrintServices(ENABLED_SERVICES).
    const std::string ownPackage =
            mPrintService->getComponentName().getPackageName();
    for (cdroid::printservice::PrintService* service :
            cdroid::print::PrintManager::getInstance().getPrintServices()) {
        const std::string packageName = service->getComponentName().getPackageName();
        if (packageName != ownPackage) {
            mEnabledServices.push_back(packageName);
        }
    }

    onPrintServicesStateUpdated();
}

void LocalDiscoverySession::onPrintServicesStateUpdated() {
    std::vector<cdroid::print::PrinterInfo> printersToAdd;
    std::vector<cdroid::print::PrinterId> printersToRemove;
    for (auto& entry : mPrinters) {
        LocalPrinter* printer = entry.second.get();
        const bool knownGood = isKnownGood(printer->getPrinterId());
        std::unique_ptr<cdroid::print::PrinterInfo> info =
                printer->createPrinterInfo(knownGood);

        if (printer->getCapabilities() != nullptr && printer->isFound()
                && !isHandledByOtherService(printer) && info != nullptr) {
            printersToAdd.push_back(*info);
        } else {
            printersToRemove.push_back(printer->getPrinterId());
        }
    }

    removePrinters(printersToRemove);
    addPrinters(printersToAdd);
}

bool LocalDiscoverySession::isHandledByOtherService(LocalPrinter* printer) const {
    (void)printer;
    // Recommendation data is not ported (see header); nothing is suppressed.
    return false;
}

bool LocalDiscoverySession::isKnownGood(const cdroid::print::PrinterId& printerId) const {
    return std::find(mKnownGood.begin(), mKnownGood.end(), printerId) != mKnownGood.end();
}

void LocalDiscoverySession::setKnownGood(const cdroid::print::PrinterId& printerId) {
    if (!isKnownGood(printerId)) {
        mKnownGood.push_back(printerId);
    }
}

} // namespace bips
} // namespace cdroid
