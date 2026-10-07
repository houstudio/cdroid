#ifndef __DESKCLOCK_TIMERTEXTCONTROLLER_H__
#define __DESKCLOCK_TIMERTEXTCONTROLLER_H__
/*********************************************************************************
 * Port of com.android.deskclock.TimerTextController — formats a time in millis
 * (possibly negative for expired timers) into a single TextView.
 *********************************************************************************/
#include <cstdint>   // int64_t / INT64_MIN (self-sufficient header)
#include <widget/textview.h>

namespace cdroid {
namespace deskclock {

class TimerTextController {
private:
    TextView& mTextView;
    int64_t mLastTime = INT64_MIN;   // no-op guard: displayed granularity is seconds

public:
    explicit TimerTextController(TextView& textView) : mTextView(textView) {}

    void setTimeString(int64_t remainingTime);
};

} // namespace deskclock
} // namespace cdroid

#endif // __DESKCLOCK_TIMERTEXTCONTROLLER_H__
