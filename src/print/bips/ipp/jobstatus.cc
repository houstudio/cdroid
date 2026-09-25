/* Port of com.android.bips.ipp.JobStatus. */
#include <bips/ipp/jobstatus.h>

#include <algorithm>

#include <net/ipp/jobstatus.h>

namespace cdroid {
namespace bips {

namespace {

using cdroid::net::ipp::BLOCKED_REASON__BAD_CERTIFICATE;
using cdroid::net::ipp::BLOCKED_REASON__BUSY;
using cdroid::net::ipp::BLOCKED_REASON__DOOR_OPEN;
using cdroid::net::ipp::BLOCKED_REASON__JAMMED;
using cdroid::net::ipp::BLOCKED_REASON__LOW_ON_INK;
using cdroid::net::ipp::BLOCKED_REASON__LOW_ON_TONER;
using cdroid::net::ipp::BLOCKED_REASON__OFFLINE;
using cdroid::net::ipp::BLOCKED_REASON__OUT_OF_INK;
using cdroid::net::ipp::BLOCKED_REASON__OUT_OF_PAPER;
using cdroid::net::ipp::BLOCKED_REASON__OUT_OF_TONER;
using cdroid::net::ipp::BLOCKED_REASON__REALLY_LOW_ON_INK;
using cdroid::net::ipp::BLOCKED_REASON__SERVICE_REQUEST;

/*
 * Backend blocked reason wire strings -> user labels. Upstream maps to
 * R.string ids; this port carries plain English strings (see header).
 */
const std::pair<const char*, const char*> kBlockReasonsMap[] = {
    { BLOCKED_REASON__DOOR_OPEN, "Printer door is open" },
    { BLOCKED_REASON__JAMMED, "Printer is jammed" },
    { BLOCKED_REASON__OUT_OF_PAPER, "Printer is out of paper" },
    { BLOCKED_REASON__SERVICE_REQUEST, "Check printer" },
    { BLOCKED_REASON__OUT_OF_INK, "Printer is out of ink" },
    { BLOCKED_REASON__OUT_OF_TONER, "Printer is out of toner" },
    { BLOCKED_REASON__LOW_ON_INK, "Printer is low on ink" },
    { BLOCKED_REASON__REALLY_LOW_ON_INK, "Printer is low on ink" },
    { BLOCKED_REASON__LOW_ON_TONER, "Printer is low on toner" },
    { BLOCKED_REASON__BUSY, "Printer is busy" },
    { BLOCKED_REASON__OFFLINE, "Printer is offline" },
    { BLOCKED_REASON__BAD_CERTIFICATE, "Bad printer certificate" },
};

} // namespace

JobStatus::JobStatus()
    : mId(ID_UNKNOWN)
{
}

JobStatus::JobStatus(const JobStatus& other)
    : mId(other.mId)
    , mJobState(other.mJobState)
    , mJobResult(other.mJobResult)
    , mBlockedReasons(other.mBlockedReasons)
    , mCertificate(other.mCertificate)
{
}

JobStatus& JobStatus::operator=(const JobStatus& other) {
    if (this != &other) {
        mId = other.mId;
        mJobState = other.mJobState;
        mJobResult = other.mJobResult;
        mBlockedReasons = other.mBlockedReasons;
        mCertificate = other.mCertificate;
    }
    return *this;
}

std::string JobStatus::getBlockedReason() const {
    for (const std::string& reason : mBlockedReasons) {
        for (const auto& entry : kBlockReasonsMap) {
            if (reason == entry.first) {
                return entry.second;
            }
        }
    }
    return std::string();
}

const std::string& JobStatus::getJobState() const {
    return mJobState;
}

const std::string& JobStatus::getJobResult() const {
    return mJobResult;
}

int JobStatus::getId() const {
    return mId;
}

bool JobStatus::isJobDone() const {
    return !mJobResult.empty();
}

const std::vector<unsigned char>& JobStatus::getCertificate() const {
    return mCertificate;
}

std::string JobStatus::toString() const {
    std::string s = "JobStatus{id=";
    s += std::to_string(mId);
    s += ", jobState=";
    s += mJobState;
    s += ", jobResult=";
    s += mJobResult;
    s += ", blockedReasons=";
    for (const std::string& reason : mBlockedReasons) {
        s += reason;
        s += " ";
    }
    s += ", certificate=";
    s += mCertificate.empty() ? "false" : "true";
    s += "}";
    return s;
}

JobStatus::Builder::Builder()
    : mPrototype(new JobStatus())
{
}

JobStatus::Builder::Builder(const JobStatus& from)
    : mPrototype(new JobStatus(from))
{
}

JobStatus::Builder::~Builder() {
    delete mPrototype;
}

JobStatus::Builder& JobStatus::Builder::setId(int id) {
    mPrototype->mId = id;
    return *this;
}

JobStatus::Builder& JobStatus::Builder::setJobState(const std::string& jobState) {
    mPrototype->mJobState = jobState;
    return *this;
}

JobStatus::Builder& JobStatus::Builder::setJobResult(const std::string& jobResult) {
    mPrototype->mJobResult = jobResult;
    return *this;
}

JobStatus::Builder& JobStatus::Builder::setCertificate(
        const std::vector<unsigned char>& certificate) {
    mPrototype->mCertificate = certificate;
    return *this;
}

JobStatus::Builder& JobStatus::Builder::clearBlockedReasons() {
    mPrototype->mBlockedReasons.clear();
    return *this;
}

JobStatus::Builder& JobStatus::Builder::addBlockedReason(const std::string& blockedReason) {
    if (std::find(mPrototype->mBlockedReasons.begin(), mPrototype->mBlockedReasons.end(),
                blockedReason) == mPrototype->mBlockedReasons.end()) {
        mPrototype->mBlockedReasons.push_back(blockedReason); // LinkedHashSet semantics
    }
    return *this;
}

JobStatus JobStatus::Builder::build() const {
    return JobStatus(*mPrototype);
}

} // namespace bips
} // namespace cdroid
