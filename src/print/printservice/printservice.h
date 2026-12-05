/*
 * C++ port of android.printservice.PrintService (android-35): the base
 * class for implementing print services.
 *
 * CDROID seam: upstream extends android.app.Service and receives the
 * framework through an IPrintService binder stub whose every call is
 * marshalled onto the main thread by a ServiceHandler. CDROID has no
 * services and no binder -- this is a plain class. The framework
 * (PrintManager/PrintSpooler) drives it through the public callbacks and
 * entry points below, already marshalled onto the framework's
 * EventDispatcher thread (the upstream "executed on the main
 * application thread" contract); the ServiceHandler collapses into
 * plain method bodies with the same logic and ordering.
 *
 * Wiring (PrintManager::registerPrintService): setClient() with the
 * spooler's PrintServiceClient face and setDocumentSource() with its
 * spooled-document face (behind PrintJob::getDocument()). Sessions
 * created afterwards attach the client as their observer automatically
 * (upstream: session.setObserver(mClient)). Jobs arrive as
 * onPrintJobQueued(PrintJob&); cancellations as
 * onRequestCancelPrintJob(PrintJob&). The session returned by
 * onCreatePrinterDiscoverySession() is owned by this service and
 * destroyed by destroyPrinterDiscoverySession() (upstream's single
 * tracked session, mDiscoverySession). generatePrinterId() needs the
 * service identity that upstream derives from Context/getClass(), so
 * the constructor takes the ComponentName explicitly.
 */
#ifndef __CDROID_PRINTSERVICE_PRINTSERVICE_H__
#define __CDROID_PRINTSERVICE_PRINTSERVICE_H__

#include <stdexcept>
#include <string>
#include <vector>

#include <content/componentname.h>
#include <print/printjobinfo.h>
#include <print/printerid.h>
#include <printservice/printjob.h>
#include <printservice/printerdiscoverysession.h>

namespace cdroid {
namespace printservice {

class PrintService {
public:
    /**
     * The Intent action that must be declared as handled by a service in
     * its manifest for the system to recognize it as a print service.
     * Kept as a string for fidelity (in-process resolution does not
     * filter on it).
     */
    static constexpr const char* SERVICE_INTERFACE = "android.printservice.PrintService";

    /** Name under which a PrintService publishes additional information about itself. */
    static constexpr const char* SERVICE_META_DATA = "android.printservice";

    /** Advanced print options extras (see PrintService.java:228-271). */
    static constexpr const char* EXTRA_PRINT_JOB_INFO =
            "android.intent.extra.print.PRINT_JOB_INFO";
    static constexpr const char* EXTRA_PRINTER_INFO =
            "android.intent.extra.print.EXTRA_PRINTER_INFO";
    static constexpr const char* EXTRA_PRINT_DOCUMENT_INFO =
            "android.printservice.extra.PRINT_DOCUMENT_INFO";
    static constexpr const char* EXTRA_CAN_SELECT_PRINTER =
            "android.printservice.extra.CAN_SELECT_PRINTER";
    static constexpr const char* EXTRA_SELECT_PRINTER =
            "android.printservice.extra.SELECT_PRINTER";

    /**
     * @param componentName This service's identity (upstream derives it
     *        from the Context package and getClass().getName()).
     */
    explicit PrintService(const cdroid::ComponentName& componentName);
    virtual ~PrintService();

    PrintService(const PrintService&) = delete;
    PrintService& operator=(const PrintService&) = delete;

    const cdroid::ComponentName& getComponentName() const;

    /**
     * The active print jobs for the printers managed by this service
     * (queued or started -- not in a final state). Empty when no client
     * is set.
     */
    std::vector<PrintJob> getActivePrintJobs();

    /** The system has connected to this service. */
    virtual void onConnected();

    /** The system has disconnected from this service. */
    virtual void onDisconnected();

    /** Callback asking you to create a new PrinterDiscoverySession. */
    virtual PrinterDiscoverySession* onCreatePrinterDiscoverySession() = 0;

    /**
     * Called when cancellation of a print job is requested (the spooler's
     * requestCancelPrintJob). Best effort; then mark the job cancelled
     * via PrintJob::cancel().
     */
    virtual void onRequestCancelPrintJob(PrintJob& printJob) = 0;

    /**
     * Called when there is a queued print job for one of the printers
     * managed by this print service (the spooler's dispatch).
     */
    virtual void onPrintJobQueued(PrintJob& printJob) = 0;

    /*
     * Framework wiring and discovery entry points (upstream: the
     * IPrintService binder stub surface; PrintManager/PrintSpooler call
     * these under the EventDispatcher).
     */

    /** Sets/clears the spooler client; a transition to null means disconnected. */
    void setClient(cdroid::print::PrintServiceClient* client);

    /** Sets/clears the spooled-document source behind PrintJob::getDocument(). */
    void setDocumentSource(PrintDocumentSource* source);
    PrintDocumentSource* getDocumentSource() const;

    void createPrinterDiscoverySession();
    void destroyPrinterDiscoverySession();
    void startPrinterDiscovery(const std::vector<cdroid::print::PrinterId>& priorityList);
    void stopPrinterDiscovery();
    void validatePrinters(const std::vector<cdroid::print::PrinterId>& printerIds);
    void startPrinterStateTracking(const cdroid::print::PrinterId& printerId);
    void stopPrinterStateTracking(const cdroid::print::PrinterId& printerId);

protected:
    /** Generates a global printer id given the printer's locally unique one. */
    cdroid::print::PrinterId generatePrinterId(const std::string& localId);

private:
    cdroid::ComponentName mComponentName;
    cdroid::print::PrintServiceClient* mClient = nullptr;
    PrintDocumentSource* mDocumentSource = nullptr;
    int mLastSessionId = -1;
    PrinterDiscoverySession* mDiscoverySession = nullptr;
};

inline PrintService::PrintService(const cdroid::ComponentName& componentName)
    : mComponentName(componentName)
{
}

inline PrintService::~PrintService()
{
    destroyPrinterDiscoverySession();
}

inline const cdroid::ComponentName& PrintService::getComponentName() const
{
    return mComponentName;
}

inline void PrintService::onConnected()
{
    /* do nothing */
}

inline void PrintService::onDisconnected()
{
    /* do nothing */
}

inline std::vector<PrintJob> PrintService::getActivePrintJobs()
{
    if (!mClient) {
        return std::vector<PrintJob>();
    }
    const std::vector<cdroid::print::PrintJobInfo> printJobInfos = mClient->getPrintJobInfos();
    std::vector<PrintJob> printJobs;
    printJobs.reserve(printJobInfos.size());
    for (const auto& info : printJobInfos) {
        // Active = not in a final state (upstream's STATE_ANY_ACTIVE
        // filter; the spooler pre-filters but the guard stays cheap).
        const int state = info.getState();
        if (info.getId() == nullptr
                || state == cdroid::print::PrintJobInfo::STATE_COMPLETED
                || state == cdroid::print::PrintJobInfo::STATE_FAILED
                || state == cdroid::print::PrintJobInfo::STATE_CANCELED) {
            continue;
        }
        printJobs.push_back(PrintJob(this, info, mClient));
    }
    return printJobs;
}

inline cdroid::print::PrinterId PrintService::generatePrinterId(const std::string& localId)
{
    return cdroid::print::PrinterId(mComponentName, localId);
}

inline void PrintService::setClient(cdroid::print::PrintServiceClient* client)
{
    mClient = client;
    if (mDiscoverySession) {
        /* A session created in the connect window (registerPrintService's
         * wiring post not drained yet) picks the client up here instead of
         * staying observer-less; on disconnect this only silences a
         * session that is about to be torn down anyway. */
        mDiscoverySession->setObserver(mClient);
    }
    if (mClient) {
        onConnected();
    } else {
        onDisconnected();
    }
}

inline void PrintService::setDocumentSource(PrintDocumentSource* source)
{
    mDocumentSource = source;
}

inline PrintDocumentSource* PrintService::getDocumentSource() const
{
    return mDocumentSource;
}

inline void PrintService::createPrinterDiscoverySession()
{
    PrinterDiscoverySession* session = onCreatePrinterDiscoverySession();
    if (!session) {
        throw std::invalid_argument("session cannot be null");
    }
    if (session->getId() == mLastSessionId) {
        throw std::logic_error("cannot reuse session instances");
    }
    if (mDiscoverySession) {
        /* The previous session must not leak when a new one replaces it:
         * tear it down exactly like destroyPrinterDiscoverySession()
         * would (upstream simply drops the reference; the GC does this). */
        mDiscoverySession->destroy();
        delete mDiscoverySession;
        mDiscoverySession = nullptr;
    }
    mDiscoverySession = session;
    mLastSessionId = session->getId();
    session->setObserver(mClient);
}

inline void PrintService::destroyPrinterDiscoverySession()
{
    if (mDiscoverySession) {
        mDiscoverySession->destroy();
        delete mDiscoverySession;
        mDiscoverySession = nullptr;
    }
}

inline void PrintService::startPrinterDiscovery(
        const std::vector<cdroid::print::PrinterId>& priorityList)
{
    if (mDiscoverySession) {
        mDiscoverySession->startPrinterDiscovery(priorityList);
    }
}

inline void PrintService::stopPrinterDiscovery()
{
    if (mDiscoverySession) {
        mDiscoverySession->stopPrinterDiscovery();
    }
}

inline void PrintService::validatePrinters(const std::vector<cdroid::print::PrinterId>& printerIds)
{
    if (mDiscoverySession) {
        mDiscoverySession->validatePrinters(printerIds);
    }
}

inline void PrintService::startPrinterStateTracking(const cdroid::print::PrinterId& printerId)
{
    if (mDiscoverySession) {
        mDiscoverySession->startPrinterStateTracking(printerId);
    }
}

inline void PrintService::stopPrinterStateTracking(const cdroid::print::PrinterId& printerId)
{
    if (mDiscoverySession) {
        mDiscoverySession->stopPrinterStateTracking(printerId);
    }
}

} // namespace printservice
} // namespace cdroid

#endif /* __CDROID_PRINTSERVICE_PRINTSERVICE_H__ */
