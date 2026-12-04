/*
 * C++ port of com.android.bips.ipp.JobStatus: the bips-side job status
 * vocabulary carried between Backend and LocalPrintJob.
 *
 * Deviation from upstream: Java maps blocked-reason wire strings to
 * R.string resource ids (getBlockedReasonId); CDROID's framework resources
 * are not extended for this port, so the map goes straight to plain
 * English label strings (getBlockedReason, "" when unmapped = upstream's
 * 0). The certificate field is kept for shape but is always empty (the TLS
 * seam is disabled in this port).
 */
#ifndef __CDROID_BIPS_IPP_JOBSTATUS_H__
#define __CDROID_BIPS_IPP_JOBSTATUS_H__

#include <string>
#include <vector>

namespace cdroid {
namespace bips {

class JobStatus final {
public:
    static const int ID_UNKNOWN = -1;

    JobStatus();

    /** Create a copy of another object. */
    JobStatus(const JobStatus& other);

    JobStatus& operator=(const JobStatus& other);

    ~JobStatus() = default;

    /**
     * Returns a human-readable label for the first known blocked reason
     * (upstream: a string resource id, or 0 if none found).
     */
    std::string getBlockedReason() const;

    /** Returns a job state (net::ipp JOB_STATE_*) or "" if not known. */
    const std::string& getJobState() const;

    /** Returns a job result (net::ipp JOB_DONE_*) or "" if not known. */
    const std::string& getJobResult() const;

    /** Return the job's identifier or ID_UNKNOWN. */
    int getId() const;

    /** Return true if the job is in a completion state. */
    bool isJobDone() const;

    /** Return certificate if supplied as part of this status (always empty). */
    const std::vector<unsigned char>& getCertificate() const;

    std::string toString() const;

    class Builder final {
    public:
        Builder();
        explicit Builder(const JobStatus& from);

        Builder(const Builder& other) = delete;
        Builder& operator=(const Builder& other) = delete;

        ~Builder();

        Builder& setId(int id);
        Builder& setJobState(const std::string& jobState);
        Builder& setJobResult(const std::string& jobResult);
        Builder& setCertificate(const std::vector<unsigned char>& certificate);
        Builder& clearBlockedReasons();
        Builder& addBlockedReason(const std::string& blockedReason);

        JobStatus build() const;

    private:
        /* Held by pointer: JobStatus is incomplete inside its own nest
         * (same pattern as the landed print value types). */
        JobStatus* mPrototype;
    };

private:
    int mId;
    std::string mJobState;
    std::string mJobResult;
    std::vector<std::string> mBlockedReasons; // LinkedHashSet upstream: ordered, unique
    std::vector<unsigned char> mCertificate;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_IPP_JOBSTATUS_H__ */
