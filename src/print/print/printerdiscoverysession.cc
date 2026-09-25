#include <print/printerdiscoverysession.h>

#include <porting/cdlog.h>
#include <print/printmanager.h>
#include <printservice/printservice.h>

#include <stdexcept>

namespace cdroid {
namespace print {

PrinterDiscoverySession::PrinterDiscoverySession(PrintManager& printManager)
    : mPrintManager(&printManager) {
    // Register with the manager BEFORE creating any service-side sessions:
    // those attach the spooler as their observer and may replay printers
    // immediately, and PrintManager routes such deltas only to tracked
    // sessions — a live-but-untracked window here would drop the updates
    // (they cannot be recovered; the merged list starts empty).
    printManager.registerDiscoverySession(this);
    // PrintManagerService.createPrinterDiscoverySession: attach one
    // service-side session per enabled service. The service owns the session
    // object; createPrinterDiscoverySession() wires the spooler in as its
    // observer (setObserver(mClient)), replaying printers added early.
    const std::vector<printservice::PrintService*> services = printManager.getPrintServices();
    for (printservice::PrintService* service : services) {
        try {
            service->createPrinterDiscoverySession();
        } catch (const std::exception& e) {
            LOGE("PrinterDiscoverySession: error creating printer discovery"
                    " session: %s", e.what());
            continue;
        }
        mServiceSessions.push_back(service);
    }
}

PrinterDiscoverySession::~PrinterDiscoverySession() {
    if (!mDestroyed) {
        LOGE("PrinterDiscoverySession: destroying leaked printer discovery session");
        destroyNoCheck();
    }
}

void PrinterDiscoverySession::start() {
    startPrinterDiscovery(std::vector<PrinterId>());
}

void PrinterDiscoverySession::stop() {
    stopPrinterDiscovery();
}

void PrinterDiscoverySession::startPrinterDiscovery(const std::vector<PrinterId>& priorityList) {
    if (mDestroyed) {
        LOGW("PrinterDiscoverySession: ignoring start printers discovery - session destroyed");
        return;
    }
    if (!mIsPrinterDiscoveryStarted) {
        mIsPrinterDiscoveryStarted = true;
        for (printservice::PrintService* service : mServiceSessions) {
            service->startPrinterDiscovery(priorityList);
        }
    }
}

void PrinterDiscoverySession::stopPrinterDiscovery() {
    if (mDestroyed) {
        LOGW("PrinterDiscoverySession: ignoring stop printers discovery - session destroyed");
        return;
    }
    if (mIsPrinterDiscoveryStarted) {
        mIsPrinterDiscoveryStarted = false;
        for (printservice::PrintService* service : mServiceSessions) {
            service->stopPrinterDiscovery();
        }
    }
}

void PrinterDiscoverySession::startPrinterStateTracking(const PrinterId& printerId) {
    if (mDestroyed) {
        LOGW("PrinterDiscoverySession: ignoring start printer state tracking -"
                " session destroyed");
        return;
    }
    for (printservice::PrintService* service : mServiceSessions) {
        service->startPrinterStateTracking(printerId);
    }
}

void PrinterDiscoverySession::stopPrinterStateTracking(const PrinterId& printerId) {
    if (mDestroyed) {
        LOGW("PrinterDiscoverySession: ignoring stop printer state tracking -"
                " session destroyed");
        return;
    }
    for (printservice::PrintService* service : mServiceSessions) {
        service->stopPrinterStateTracking(printerId);
    }
}

void PrinterDiscoverySession::validatePrinters(const std::vector<PrinterId>& printerIds) {
    if (mDestroyed) {
        LOGW("PrinterDiscoverySession: ignoring validate printers - session destroyed");
        return;
    }
    for (printservice::PrintService* service : mServiceSessions) {
        service->validatePrinters(printerIds);
    }
}

void PrinterDiscoverySession::destroy() {
    if (mDestroyed) {
        LOGW("PrinterDiscoverySession: ignoring destroy - session destroyed");
    }
    destroyNoCheck();
}

std::vector<PrinterInfo> PrinterDiscoverySession::getPrinters() {
    if (mDestroyed) {
        LOGW("PrinterDiscoverySession: ignoring get printers - session destroyed");
        return std::vector<PrinterInfo>();
    }
    std::vector<PrinterInfo> printers;
    printers.reserve(mPrinters.size());
    for (const auto& entry : mPrinters) {
        printers.push_back(entry.second);
    }
    return printers;
}

bool PrinterDiscoverySession::isDestroyed() {
    return mDestroyed;
}

bool PrinterDiscoverySession::isPrinterDiscoveryStarted() {
    return mIsPrinterDiscoveryStarted;
}

void PrinterDiscoverySession::setOnPrintersUpdatedListener(
        const OnPrintersUpdatedListener& listener) {
    mListener = listener;
}

void PrinterDiscoverySession::destroyNoCheck() {
    stopPrinterDiscovery();
    for (printservice::PrintService* service : mServiceSessions) {
        // The service owns its session object; this is its teardown notice.
        service->destroyPrinterDiscoverySession();
    }
    mServiceSessions.clear();
    mPrinters.clear();
    mDestroyed = true;
    // Stop tracking before the owner frees us, so queued printer
    // dispatches cannot reach a dead session.
    mPrintManager->forgetDiscoverySession(this);
}

void PrinterDiscoverySession::handlePrintersAdded(const std::vector<PrinterInfo>& addedPrinters) {
    if (mDestroyed) return;

    if (mPrinters.empty()) {
        // No old printers - do not bother keeping their position.
        for (const PrinterInfo& printer : addedPrinters) {
            mPrinters.push_back(std::make_pair(printer.getId(), printer));
        }
        notifyOnPrintersChanged();
        return;
    }

    // Update printers we already have (keeps position) ...
    for (auto& entry : mPrinters) {
        for (const PrinterInfo& printer : addedPrinters) {
            if (entry.first == printer.getId()) {
                entry.second = printer;
                break;
            }
        }
    }
    // ... then append the new ones (what is left).
    for (const PrinterInfo& printer : addedPrinters) {
        bool known = false;
        for (const auto& entry : mPrinters) {
            if (entry.first == printer.getId()) {
                known = true;
                break;
            }
        }
        if (!known) {
            mPrinters.push_back(std::make_pair(printer.getId(), printer));
        }
    }

    notifyOnPrintersChanged();
}

void PrinterDiscoverySession::handlePrintersRemoved(const std::vector<PrinterId>& printerIds) {
    if (mDestroyed) return;
    bool printersChanged = false;
    for (const PrinterId& removedPrinterId : printerIds) {
        for (size_t i = 0; i < mPrinters.size(); i++) {
            if (mPrinters[i].first == removedPrinterId) {
                mPrinters.erase(mPrinters.begin() + i);
                printersChanged = true;
                break;
            }
        }
    }
    if (printersChanged) {
        notifyOnPrintersChanged();
    }
}

void PrinterDiscoverySession::notifyOnPrintersChanged() {
    if (mListener) {
        // Listener gets the merged list (CDROID payload; upstream the app
        // re-queries getPrinters() from its no-arg callback).
        std::vector<PrinterInfo> printers;
        printers.reserve(mPrinters.size());
        for (const auto& entry : mPrinters) {
            printers.push_back(entry.second);
        }
        mListener(printers);
    }
}

void PrinterDiscoverySession::forgetService(printservice::PrintService* service) {
    for (size_t i = 0; i < mServiceSessions.size(); i++) {
        if (mServiceSessions[i] == service) {
            service->destroyPrinterDiscoverySession();
            mServiceSessions.erase(mServiceSessions.begin() + i);
            return;
        }
    }
}

} // namespace print
} // namespace cdroid
