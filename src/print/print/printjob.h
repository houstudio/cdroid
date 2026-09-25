/*********************************************************************************
 * C++ port of android.print.PrintJob.
 * Reference: android-35/android/print/PrintJob.java.
 *
 * A print job from the application's perspective: behavior methods (cancel /
 * restart) plus state queries, backed by a PrintJobInfo snapshot refreshed
 * from the spooler through PrintManager (Android: the PrintSpooler app over
 * binder; CDROID: the in-process PrintSpooler through the PrintManager
 * backpointer).
 *********************************************************************************/
#ifndef __CDROID_PRINT_PRINTJOB_H__
#define __CDROID_PRINT_PRINTJOB_H__

#include <print/printjobid.h>
#include <print/printjobinfo.h>

namespace cdroid {
namespace print {

class PrintManager;

class PrintJob {
public:
    /* Package-private upstream (PrintJob(PrintJobInfo, PrintManager)); kept
     * public here as the in-process seam used by PrintManager. A job over a
     * default PrintJobInfo (null id) is the "refused" result
     * PrintManager::print() hands back on a precondition failure. */
    PrintJob(const PrintJobInfo& info, PrintManager& printManager);

    /* The unique print job id, or null (a refused/default job has none). */
    const PrintJobId* getId() const;

    /* A snapshot of the current print job state; refreshed from the spooler
     * unless the job is in an immutable (terminal) state or has no id. */
    const PrintJobInfo& getInfo();

    /* Cancels a queued/started/blocked/failed job. */
    void cancel();

    /* Restarts a failed job. */
    void restart();

    bool isQueued();
    bool isStarted();
    bool isBlocked();
    bool isCompleted();
    bool isFailed();
    bool isCancelled();

    /* Job identity comparison (upstream equals(): the job ids). */
    bool operator==(const PrintJob& other) const;

private:
    bool isInImmutableState() const;

    PrintJobInfo mCachedInfo;
    PrintManager* mPrintManager;
};

} // namespace print
} // namespace cdroid

#endif /* __CDROID_PRINT_PRINTJOB_H__ */
