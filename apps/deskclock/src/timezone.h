#ifndef __DESKCLOCK_TIMEZONE_H__
#define __DESKCLOCK_TIMEZONE_H__
/*********************************************************************************
 * App-local java.util.TimeZone facade (subset used by DeskClock).
 *
 * Delegates to the framework zone engine (core/timezone.cc over the
 * raw/tzdata.dat blob): Olson ids resolve with full DST rules. Custom
 * "GMT±hh[:mm]" ids keep the local shortcut; unknown ids fall back to the
 * host's local zone offset (engine returns GMT for those, AOSP-style).
 *********************************************************************************/
#include <string>
#include <climits>

#include <core/timezone.h> /* framework zone engine */

namespace cdroid {
namespace deskclock {

class TimeZone {
private:
    std::string mId;
    int mRawOffsetMillis;
    /* Borrowed from the framework's process-wide zone cache (never null when
     * the id resolved through the engine). */
    cdroid::TimeZone* mEngine;

    explicit TimeZone(const std::string& id, int rawOffsetMillis,
                      cdroid::TimeZone* engine = nullptr)
        : mId(id), mRawOffsetMillis(rawOffsetMillis), mEngine(engine) {}

public:
    /** java.util.TimeZone.getTimeZone(id) — engine-backed, DST-aware. */
    static TimeZone getTimeZone(const std::string& id);

    /** java.util.TimeZone.getDefault(). */
    static TimeZone getDefault();

    const std::string& getID() const { return mId; }

    /** Returns the amount of time in milliseconds to add to UTC to get standard time. */
    int getRawOffset() const { return mEngine ? mEngine->getRawOffset() : mRawOffsetMillis; }

    /** Returns the offset (raw + DST) at the given time. */
    int getOffset(int64_t date) const { return mEngine ? mEngine->getOffset(date) : mRawOffsetMillis; }
};

} // namespace deskclock
} // namespace cdroid

#endif // __DESKCLOCK_TIMEZONE_H__
