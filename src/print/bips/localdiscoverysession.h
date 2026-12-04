/*
 * C++ port of com.android.bips.LocalDiscoverySession: the printservice-side
 * discovery session bridging Discovery results into PrinterInfo records.
 *
 * Deviations from upstream:
 *  - The LocalDiscoverySessionInfo persistence (known-good printer set
 *    surviving restarts) is not ported; the known-good set is
 *    session-scoped (same intra-session semantics as a fresh install).
 *  - PrintServiceRecommendationsChangeListener is not ported (the landed
 *    PrintManager has no recommendation API): mPrintersOfOtherService
 *    stays empty, so no printer is ever suppressed by a recommendation.
 *    The enabled-services bookkeeping is refreshed from
 *    PrintManager::getPrintServices() each time discovery starts, standing
 *    in for PrintServicesChangeListener.
 */
#ifndef __CDROID_BIPS_LOCALDISCOVERYSESSION_H__
#define __CDROID_BIPS_LOCALDISCOVERYSESSION_H__

#include <bips/delayedaction.h>
#include <bips/discovery/discovery.h>
#include <bips/localprinter.h>
#include <printservice/printerdiscoverysession.h>

#include <atomic>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace cdroid {
namespace bips {

class BuiltInPrintService;

class LocalDiscoverySession final : public cdroid::printservice::PrinterDiscoverySession,
                                    public Discovery::Listener {
public:
    // Printers are removed after not being seen for this long
    static const int64_t PRINTER_EXPIRATION_MILLIS = 3000;

    explicit LocalDiscoverySession(BuiltInPrintService* service);

    ~LocalDiscoverySession() override;

    /* PrinterDiscoverySession callbacks. */
    void onStartPrinterDiscovery(
            const std::vector<cdroid::print::PrinterId>& priorityList) override;
    void onStopPrinterDiscovery() override;
    void onValidatePrinters(
            const std::vector<cdroid::print::PrinterId>& printerIds) override;
    void onStartPrinterStateTracking(const cdroid::print::PrinterId& printerId) override;
    void onStopPrinterStateTracking(const cdroid::print::PrinterId& printerId) override;
    void onDestroy() override;

    /* Discovery::Listener. */
    void onPrinterFound(const DiscoveredPrinter& discoveredPrinter) override;
    void onPrinterLost(const DiscoveredPrinter& lostPrinter) override;

    /** A complete printer record is available (package-private upstream). */
    void handlePrinter(LocalPrinter* localPrinter);

    /** True when the PrinterId corresponds to a high-priority printer. */
    bool isPriority(const cdroid::print::PrinterId& printerId) const;

    /** True when the PrinterId corresponds to a known printer. */
    bool isKnown(const cdroid::print::PrinterId& printerId) const;

private:
    void monitorExpiredPrinters();

    /** Refresh mEnabledServices from the registered print services. */
    void onPrintServicesChanged();

    /** Re-evaluate all printers against the (empty) suppression data. */
    void onPrintServicesStateUpdated();

    /** True when the printer should be suppressed (never, this port). */
    bool isHandledByOtherService(LocalPrinter* printer) const;

    bool isKnownGood(const cdroid::print::PrinterId& printerId) const;
    void setKnownGood(const cdroid::print::PrinterId& printerId);

    BuiltInPrintService* mPrintService;
    std::unordered_map<cdroid::print::PrinterId, std::unique_ptr<LocalPrinter>,
            std::hash<cdroid::print::PrinterId>>
            mPrinters;
    std::vector<cdroid::print::PrinterId> mTrackingIds;
    std::vector<cdroid::print::PrinterId> mKnownGood;
    std::vector<std::string> mEnabledServices;
    std::shared_ptr<DelayedAction> mExpirePrinters;

    /** Session alive token; guards posted expiry sweeps (see monitorExpiredPrinters). */
    std::shared_ptr<std::atomic<bool>> mAlive;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_LOCALDISCOVERYSESSION_H__ */
