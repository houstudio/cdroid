/*********************************************************************************
 * Port of android.print.PrintJobId (android-35). Identifies a print job.
 * Header-only value type; the Parcelable marshalling is not ported.
 *
 * CDROID seam: upstream's default constructor draws a UUID.randomUUID()
 * string. CDROID is a single process, so uniqueness is guaranteed just as
 * well by a process-local atomic counter (prefixed "printjob-" so flattened
 * ids stay greppable in spooler-side logs and persisted state).
 *
 * Note: android-35's PrintJobId has no getServiceName(); that accessor lives
 * on PrinterId (ported there). The flatten/unflatten pair is ported 1:1.
 *********************************************************************************/
#ifndef __CDROID_PRINT_PRINTJOBID_H__
#define __CDROID_PRINT_PRINTJOBID_H__

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

namespace cdroid {
namespace print {

class PrintJobId {
public:
    /** @hide Java: PrintJobId() — UUID.randomUUID().toString(). */
    PrintJobId() : mValue(std::string("printjob-") + std::to_string(nextValue())) {
    }

    /** @hide Creates a new instance from the internal value. */
    explicit PrintJobId(const std::string& value) : mValue(value) {
    }

    /** @hide Flattens this id to a string. */
    const std::string& flattenToString() const {
        return mValue;
    }

    /** @hide Unflattens a print job id from a string. */
    static PrintJobId unflattenFromString(const std::string& string) {
        return PrintJobId(string);
    }

    bool operator==(const PrintJobId& other) const {
        return mValue == other.mValue;
    }
    bool operator!=(const PrintJobId& other) const {
        return mValue != other.mValue;
    }

    /** Java hashCode: 31-prime formula over the value's string hash. */
    int32_t hashCode() const {
        return 31 + static_cast<int32_t>(std::hash<std::string>()(mValue));
    }

private:
    static int64_t nextValue() {
        // Process-local atomic counter, initialized on first use (thread-safe).
        static std::atomic<int64_t> sCounter(0);
        return sCounter.fetch_add(1) + 1;
    }

    std::string mValue;
};

} // namespace print
} // namespace cdroid

#endif // __CDROID_PRINT_PRINTJOBID_H__
