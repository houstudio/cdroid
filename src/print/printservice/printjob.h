/*
 * C++ port of android.printservice.PrintJob / PrintDocument
 * (android-35), the print-service-side faces of a spooled job.
 *
 * The framework side is cdroid::print::PrintServiceClient
 * (<print/printmanager.h>; upstream's IPrintServiceClient, implemented
 * by the in-process PrintSpooler): the spooler builds a PrintJob as
 * (service, printJobInfo, client) -- exactly the Java
 * new PrintJob(PrintService.this, printJobInfo, mClient) -- and every
 * state query/transition below lands on that client.
 *
 * Document data: upstream getData() builds a pipe and has the spooler
 * writePrintJobData() into it. In-process the spooler owns the spooled
 * file, so PrintDocumentSource below is the fd hand-off seam
 * (PrintSpooler implements it: openDocumentFd/closeDocumentFd/
 * getDocumentPath). The source is reached through the owning PrintService
 * (setDocumentSource), which is why the Java constructor's Context
 * argument survives as a real pointer here.
 *
 * All methods run under the framework's EventDispatcher thread (the
 * upstream "@MainThread / main application thread" contract).
 */
#ifndef __CDROID_PRINTSERVICE_PRINTJOB_H__
#define __CDROID_PRINTSERVICE_PRINTJOB_H__

#include <string>
#include <vector>

#include <print/printdocumentinfo.h>
#include <print/printjobid.h>
#include <print/printjobinfo.h>
#include <print/printmanager.h>

namespace cdroid {
namespace printservice {

class PrintService;

/**
 * Spooled-document access for the service side. Implemented by the
 * framework (the spooler); openDocumentFd/closeDocumentFd/getDocumentPath
 * match PrintSpooler's methods one to one.
 */
struct PrintDocumentSource {
    /**
     * Opens the spooled document for reading; -1 when nothing is spooled.
     * DUP-PER-OPEN: every call returns a fresh descriptor with its own
     * file offset; the caller owns it and must close it — balance each
     * successful open with closeDocumentFd(fd) (a plain ::close is
     * equivalent). Never share one fd between readers: they would
     * overwrite each other's file positions.
     */
    virtual int openDocumentFd(const cdroid::print::PrintJobId& printJobId) = 0;
    virtual void closeDocumentFd(int fd) = 0;
    /** Path of the spooled file, or "" when nothing is spooled. */
    virtual std::string getDocumentPath(const cdroid::print::PrintJobId& printJobId) = 0;
    virtual ~PrintDocumentSource() = default;
};

/**
 * Port of android.printservice.PrintDocument: the printed document as the
 * service sees it. getDataFd() opens a private copy of the spooled fd
 * (own file offset) -- read it fully, then balance it with
 * PrintDocumentSource::closeDocumentFd (upstream makes closing the
 * caller's job too).
 */
class PrintDocument {
public:
    PrintDocument(const cdroid::print::PrintJobId& printJobId,
            const cdroid::print::PrintDocumentInfo& info, PrintDocumentSource* source);

    /** The document info (page count, content type, ...). */
    const cdroid::print::PrintDocumentInfo& getInfo() const;

    /**
     * Read side of the spooled document data: opens it (Java getData())
     * or returns -1 when nothing is spooled / no source is wired.
     */
    int getDataFd() const;

    /** Path of the spooled file -- CDROID convenience for direct copying. */
    std::string getDataPath() const;

private:
    cdroid::print::PrintJobId mPrintJobId;
    cdroid::print::PrintDocumentInfo mInfo;
    PrintDocumentSource* mSource;
};

/**
 * Port of android.printservice.PrintJob: a print job from the perspective
 * of a print service. Copyable so services can keep lists of them (the
 * client pointer stays framework-owned).
 */
class PrintJob {
public:
    /**
     * Framework wiring (the spooler's construction site):
     * @param service The service this job was dispatched to (upstream:
     *        the Context that created the object; also the
     *        document-source holder).
     * @param jobInfo The spooled snapshot.
     * @param client The spooler face for queries/transitions; may be null
     *        in headless tests -- transitions then fail, reads fall back
     *        to the snapshot.
     */
    PrintJob(PrintService* service, const cdroid::print::PrintJobInfo& jobInfo,
            cdroid::print::PrintServiceClient* client);

    /** The unique print job id. */
    cdroid::print::PrintJobId getId() const;

    /**
     * A snapshot of the current print job state. Re-fetches from the
     * spooler unless the job is in a final state.
     */
    const cdroid::print::PrintJobInfo& getInfo();

    /** The document to print. */
    PrintDocument& getDocument();

    bool isQueued();
    bool isStarted();
    bool isBlocked();
    bool isCompleted();
    bool isFailed();
    bool isCancelled();

    /** Starts (or resumes) a queued/blocked job; resets the status. */
    bool start();

    /** Blocks a started/blocked job with a human readable reason. */
    bool block(const std::string& reason);

    /** Completes a started job. Final state. */
    bool complete();

    /** Fails a queued/started/blocked job. Final state. */
    bool fail(const std::string& error);

    /** Cancels a queued/started/blocked job. Final state. */
    bool cancel();

    /** Progress of the job as a fraction of 1 (up to the spooler to fan out). */
    void setProgress(float progress);

    /** Overrides the status string (empty clears it). */
    void setStatus(const std::string& status);

    /** Sets a service-scoped tag; false in a final state or when refused. */
    bool setTag(const std::string& tag);

    /** The tag or "" (upstream: null when unset). */
    std::string getTag();

    /** Advanced (printer specific) options carried on the job info. */
    bool hasAdvancedOption(const std::string& key);
    const std::string* getAdvancedStringOption(const std::string& key);
    int32_t getAdvancedIntOption(const std::string& key);

    /** Job identity comparison (upstream equals(): the job ids). */
    bool operator==(const PrintJob& other) const;
    bool operator!=(const PrintJob& other) const;

private:
    /* STATE_COMPLETED / STATE_CANCELED / STATE_FAILED. */
    bool isInImmutableState() const;

    bool setState(int state, const std::string& error);

    PrintService* mContext;                                /* upstream field name kept */
    cdroid::print::PrintJobInfo mCachedInfo;
    PrintDocument mDocument;
    cdroid::print::PrintServiceClient* mPrintServiceClient;  /* ditto */
};

} // namespace printservice
} // namespace cdroid

#endif /* __CDROID_PRINTSERVICE_PRINTJOB_H__ */
