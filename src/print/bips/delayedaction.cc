/* Port of com.android.bips.DelayedAction (see delayedaction.h). */
#include <bips/delayedaction.h>

#include <porting/cdlog.h>

namespace cdroid {
namespace bips {

std::shared_ptr<DelayedAction> DelayedAction::post(const EventDispatcher& dispatcher,
        int delayMs, std::function<void()> toRun) {
    auto state = std::make_shared<State>();
    state->dispatcher = dispatcher;
    state->toRun = std::move(toRun);

    // The timing half of Handler.postDelayed: one detached thread per
    // action (bips schedules a handful of timeouts at most -- the 2-minute
    // job discovery timeout and the 3-second printer expiry sweep).
    std::thread([state, delayMs] {
        std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));

        std::function<void()> toRun;
        {
            std::lock_guard<std::mutex> lock(state->lock);
            state->finished = true;
            if (state->cancelled) {
                return;
            }
            toRun = state->toRun;
            state->toRun = nullptr;
        }

        if (toRun) {
            if (state->dispatcher) {
                state->dispatcher(toRun);
            } else {
                // No dispatcher installed: headless inline execution.
                toRun();
            }
        }
    }).detach();

    return std::shared_ptr<DelayedAction>(new DelayedAction(std::move(state)));
}

void DelayedAction::cancel() {
    std::lock_guard<std::mutex> lock(mState->lock);
    if (!mState->finished) {
        mState->cancelled = true;
    }
    mState->toRun = nullptr;
}

} // namespace bips
} // namespace cdroid
