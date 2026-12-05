/* Port of android.printservice.PrinterDiscoverySession (android-35). */
#include <printservice/printerdiscoverysession.h>

#include <algorithm>
#include <atomic>

#include <porting/cdlog.h>

namespace cdroid {
namespace printservice {

namespace {
/* Upstream sIdCounter; distinguishes session instances for the reuse check. */
std::atomic<int> sIdCounter(0);
}

PrinterDiscoverySession::PrinterDiscoverySession()
    : mId(sIdCounter++)
    , mObserver(nullptr)
    , mIsDestroyed(false)
    , mIsDiscoveryStarted(false)
{
}

PrinterDiscoverySession::~PrinterDiscoverySession() = default;

std::vector<cdroid::print::PrinterInfo> PrinterDiscoverySession::getPrinters() const
{
    if (mIsDestroyed) {
        return std::vector<cdroid::print::PrinterInfo>();
    }
    return mPrinters;
}

void PrinterDiscoverySession::addPrinters(const std::vector<cdroid::print::PrinterInfo>& printers)
{
    // If the session is destroyed - nothing to do.
    if (mIsDestroyed) {
        LOGW("Not adding printers - session destroyed.");
        return;
    }

    // If during discovery, add the new printers and send them. (The
    // out-of-discovery buffering branch of upstream collapses into this
    // one -- see the header comment.)
    std::vector<cdroid::print::PrinterInfo> addedPrinters;
    for (const auto& addedPrinter : printers) {
        auto it = findPrinter(addedPrinter.getId());
        if (it == mPrinters.end()) {
            mPrinters.push_back(addedPrinter);
            addedPrinters.push_back(addedPrinter);
        } else if (!(*it == addedPrinter)) {
            *it = addedPrinter;
            addedPrinters.push_back(addedPrinter);
        }
    }

    // Send the added printers, if such.
    if (!addedPrinters.empty() && mObserver) {
        mObserver->onPrintersAdded(addedPrinters);
    }
}

void PrinterDiscoverySession::removePrinters(const std::vector<cdroid::print::PrinterId>& printerIds)
{
    // If the session is destroyed - nothing to do.
    if (mIsDestroyed) {
        LOGW("Not removing printers - session destroyed.");
        return;
    }

    std::vector<cdroid::print::PrinterId> removedPrinterIds;
    for (const auto& removedPrinterId : printerIds) {
        auto it = findPrinter(removedPrinterId);
        if (it != mPrinters.end()) {
            mPrinters.erase(it);
            removedPrinterIds.push_back(removedPrinterId);
        }
    }

    // Send the removed printers, if such.
    if (!removedPrinterIds.empty() && mObserver) {
        mObserver->onPrintersRemoved(removedPrinterIds);
    }
}

std::vector<cdroid::print::PrinterId> PrinterDiscoverySession::getTrackedPrinters() const
{
    if (mIsDestroyed) {
        return std::vector<cdroid::print::PrinterId>();
    }
    return mTrackedPrinters;
}

bool PrinterDiscoverySession::isDestroyed() const
{
    return mIsDestroyed;
}

bool PrinterDiscoverySession::isPrinterDiscoveryStarted() const
{
    return mIsDiscoveryStarted;
}

void PrinterDiscoverySession::setObserver(Observer* observer)
{
    mObserver = observer;
    // If some printers were added in the method that created the session,
    // send them over.
    if (!mPrinters.empty() && mObserver) {
        mObserver->onPrintersAdded(mPrinters);
    }
}

int PrinterDiscoverySession::getId() const
{
    return mId;
}

void PrinterDiscoverySession::startPrinterDiscovery(
        const std::vector<cdroid::print::PrinterId>& priorityList)
{
    if (!mIsDestroyed) {
        mIsDiscoveryStarted = true;
        onStartPrinterDiscovery(priorityList);
    }
}

void PrinterDiscoverySession::stopPrinterDiscovery()
{
    if (!mIsDestroyed) {
        mIsDiscoveryStarted = false;
        onStopPrinterDiscovery();
    }
}

void PrinterDiscoverySession::validatePrinters(
        const std::vector<cdroid::print::PrinterId>& printerIds)
{
    if (!mIsDestroyed && mObserver) {
        onValidatePrinters(printerIds);
    }
}

void PrinterDiscoverySession::startPrinterStateTracking(const cdroid::print::PrinterId& printerId)
{
    if (!mIsDestroyed && mObserver
            && std::find(mTrackedPrinters.begin(), mTrackedPrinters.end(), printerId)
                    == mTrackedPrinters.end()) {
        mTrackedPrinters.push_back(printerId);
        onStartPrinterStateTracking(printerId);
    }
}

void PrinterDiscoverySession::stopPrinterStateTracking(const cdroid::print::PrinterId& printerId)
{
    if (!mIsDestroyed && mObserver) {
        auto it = std::find(mTrackedPrinters.begin(), mTrackedPrinters.end(), printerId);
        if (it != mTrackedPrinters.end()) {
            mTrackedPrinters.erase(it);
            onStopPrinterStateTracking(printerId);
        }
    }
}

void PrinterDiscoverySession::destroy()
{
    if (!mIsDestroyed) {
        mIsDestroyed = true;
        mIsDiscoveryStarted = false;
        mPrinters.clear();
        mObserver = nullptr;
        onDestroy();
    }
}

std::vector<cdroid::print::PrinterInfo>::iterator PrinterDiscoverySession::findPrinter(
        const cdroid::print::PrinterId& printerId)
{
    return std::find_if(mPrinters.begin(), mPrinters.end(),
            [&printerId](const cdroid::print::PrinterInfo& printer) {
                return printer.getId() == printerId;
            });
}

} // namespace printservice
} // namespace cdroid
