/*
 * C++ port of com.android.bips.DelayedAction plus the bips module
 * EventDispatcher seam.
 *
 * Java: DelayedAction is the cancellable handle returned by
 * BuiltInPrintService.delay(), which wraps Handler.postDelayed() on the main
 * looper. CDROID's bips module has no Handler; a delayed action is a small
 * shared-state object driven by one detached timing thread that hands the
 * runnable to the module EventDispatcher (see below) when the delay elapses.
 *
 * The EventDispatcher type is defined here because every bips translation
 * unit that marshals between threads needs it and this header is the
 * cheapest include in the cluster (same shape as src/print/net/nsd/
 * netdispatcher.h and src/net/wifi/wifimanager.h).
 *
 * Threading: cancel() is safe from any thread; the runnable runs on whatever
 * thread the dispatcher chooses (inline on the timing thread when no
 * dispatcher is installed -- headless mode, documented module-wide).
 */
#ifndef __CDROID_BIPS_DELAYEDACTION_H__
#define __CDROID_BIPS_DELAYEDACTION_H__

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace cdroid {
namespace bips {

/** Canonical EventDispatcher seam (Executor analog) for the bips module. */
using EventDispatcher = std::function<void(std::function<void()>)>;

/**
 * An action that will occur in the future (port of the DelayedAction
 * interface; the concrete posting machinery lives here too because C++ has
 * no lambda-based Handler to piggyback on).
 */
class DelayedAction final {
public:
    /**
     * Run @p toRun through @p dispatcher after @p delayMs milliseconds,
     * unless cancel() is called first. The returned handle keeps the action
     * state alive; dropping it does not cancel the action (Java semantics:
     * the handle is only used for cancel()).
     */
    static std::shared_ptr<DelayedAction> post(const EventDispatcher& dispatcher,
            int delayMs, std::function<void()> toRun);

    /** Cancel this action. No effect after the action has run. */
    void cancel();

private:
    struct State {
        std::mutex lock;
        bool cancelled = false;
        bool finished = false;
        EventDispatcher dispatcher;
        std::function<void()> toRun;
    };

    DelayedAction(std::shared_ptr<State> state) : mState(std::move(state)) {}

    std::shared_ptr<State> mState;
};

} // namespace bips
} // namespace cdroid

#endif /* __CDROID_BIPS_DELAYEDACTION_H__ */
