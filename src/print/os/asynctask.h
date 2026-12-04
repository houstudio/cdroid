/*
 * C++ port of android.os.AsyncTask<Params, Progress, Result> (android-35;
 * deprecated upstream, but the BuiltInPrintService backend is written
 * against it), header-only.
 *
 * Java-to-C++ type mapping used throughout the print port:
 *   - Java `Void` in the Params or Result position maps to `void*`
 *     (zero-argument tasks / a null result), so e.g. bips
 *     GetCapabilitiesTask extends AsyncTask<void*, void, LocalPrinterCapabilities*>.
 *   - Java `Void` in the Progress position maps to literal `void`, which
 *     selects a specialization without the progress plumbing (`const void&`
 *     is ill-formed, so the two dimensions need separate flavors).
 *
 * Supported param arities: 0 (Params = void*) and 1 (any other Params
 * type). Tasks needing 2-3 arguments pass std::tuple<A, B(, C)> as Params
 * and unpack it inside doInBackground -- documented limitation.
 *
 * Deviations from upstream (android-35 AsyncTask.java):
 *   - execute() must be called on a task owned by a std::shared_ptr (the
 *     returned Handle shares that ownership; the detached worker holds one
 *     too, so fire-and-forget tasks stay alive until they finish). Java
 *     tasks are GC-owned; shared_ptr is the closest deterministic analog.
 *   - cancel(mayInterruptIfRunning) only sets the cancelled flag; C++ has
 *     no thread interruption, so mayInterruptIfRunning is accepted and
 *     ignored -- workers cooperate via isCancelled(), as upstream code
 *     already does.
 *   - get() on a cancelled or failed task returns a value-initialized
 *     Result instead of throwing CancellationException/ExecutionException;
 *     a throwing doInBackground is caught, logged, and finishes the task
 *     without invoking onPostExecute (upstream stores the exception in the
 *     FutureTask and skips the completion callback -- same observable
 *     outcome minus the rethrow).
 *   - The serial executor and the thread-pool executors are gone: every
 *     execute() spawns one detached std::thread (bips tasks are short,
 *     socket-bound operations).
 */
#ifndef __CDROID_OS_ASYNCTASK_H__
#define __CDROID_OS_ASYNCTASK_H__

#include <condition_variable>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>

#include <porting/cdlog.h>

namespace cdroid {
namespace os {
namespace detail {

/** Lifecycle state machine + dispatch seam shared by every AsyncTask flavor. */
class AsyncTaskEngine {
public:
    /** AsyncTask.Status (AsyncTask.java:206-215). */
    enum class Status : int32_t {
        PENDING = 0,
        RUNNING = 1,
        FINISHED = 2,
    };

    /** Canonical EventDispatcher seam (see src/net/wifi/wifimanager.h). */
    using EventDispatcher = std::function<void(std::function<void()>)>;

    explicit AsyncTaskEngine(const EventDispatcher& dispatcher = nullptr)
        : mDispatcher(dispatcher)
    {
    }

    bool isCancelled() const
    {
        std::lock_guard<std::mutex> lock(mMutex);
        return mCancelled;
    }

    Status getStatus() const
    {
        std::lock_guard<std::mutex> lock(mMutex);
        return mStatus;
    }

    /** Installs the dispatcher used for onPostExecute/onProgressUpdate. Call before execute(). */
    void setEventDispatcher(const EventDispatcher& dispatcher)
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mDispatcher = dispatcher;
    }

    /**
     * FutureTask.cancel semantics: false only when the task already
     * completed normally; otherwise marks it cancelled and returns true.
     */
    bool cancel(bool mayInterruptIfRunning)
    {
        (void)mayInterruptIfRunning; /* no thread interruption in C++ */
        std::lock_guard<std::mutex> lock(mMutex);
        if (mStatus == Status::FINISHED && !mCancelled) {
            return false;
        }
        mCancelled = true;
        return true;
    }

    /** Waits until the task reaches FINISHED. */
    void wait()
    {
        std::unique_lock<std::mutex> lock(mMutex);
        mDone.wait(lock, [this] { return mStatus == Status::FINISHED; });
    }

protected:
    /** PENDING -> RUNNING gate; throws like executeOnExecutor does upstream. */
    void prepareExecution()
    {
        std::lock_guard<std::mutex> lock(mMutex);
        if (mStatus == Status::RUNNING) {
            throw std::logic_error("Cannot execute task: the task is already running.");
        }
        if (mStatus == Status::FINISHED) {
            throw std::logic_error("Cannot execute task: the task has already been executed "
                    "(a task can be executed only once)");
        }
        mStatus = Status::RUNNING;
    }

    /** Posts through the installed dispatcher; unset dispatcher runs inline. */
    void dispatch(std::function<void()> fn)
    {
        EventDispatcher dispatcher;
        {
            std::lock_guard<std::mutex> lock(mMutex);
            dispatcher = mDispatcher;
        }
        if (dispatcher) {
            dispatcher(fn);
        } else {
            fn();
        }
    }

    void markFinished()
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mStatus = Status::FINISHED;
        mDone.notify_all();
    }

    mutable std::mutex mMutex;
    std::condition_variable mDone;
    Status mStatus = Status::PENDING;
    bool mCancelled = false;
    EventDispatcher mDispatcher;
};

/** Result-typed half: storage, completion dispatch, worker spawning. */
template <typename Result>
class AsyncTaskCore : public AsyncTaskEngine {
public:
    using AsyncTaskEngine::AsyncTaskEngine;

    /**
     * Waits if necessary for the computation to complete, then retrieves
     * the result. A cancelled or failed task yields a value-initialized
     * Result (upstream throws -- see header comment).
     */
    Result get()
    {
        wait();
        std::lock_guard<std::mutex> lock(mMutex);
        return mResult;
    }

protected:
    /**
     * Spawns the detached worker for @p work. @p self keeps the task alive
     * across the whole run, including the queued completion dispatch, so
     * fire-and-forget callers may drop their handle at any time.
     */
    void runBody(std::shared_ptr<AsyncTaskCore> self, std::function<Result()> work)
    {
        std::thread([self, work] {
            if (self->isCancelled()) {
                // FutureTask semantics: a task cancelled before the worker
                // picks it up never runs doInBackground, but the completion
                // still fires -- with a null result, into onCancelled.
                Result result = Result();
                self->dispatch([self, result] { self->finish(result); });
                return;
            }
            Result result = Result();
            bool failed = false;
            try {
                result = work();
            } catch (const std::exception& e) {
                failed = true;
                LOGE("AsyncTask doInBackground threw: %s", e.what());
            } catch (...) {
                failed = true;
                LOGE("AsyncTask doInBackground threw an unknown exception");
            }
            if (failed) {
                // Upstream: the FutureTask completes exceptionally and
                // onPostExecute/onCancelled are skipped.
                self->markFinished();
                return;
            }
            self->dispatch([self, result] { self->finish(result); });
        }).detach();
    }

    /** AsyncTask.finish (AsyncTask.java:766-772): result then status. */
    void finish(Result result)
    {
        {
            std::lock_guard<std::mutex> lock(mMutex);
            mResult = result;
        }
        if (isCancelled()) {
            onCancelled(result);
        } else {
            onPostExecute(result);
        }
        markFinished();
    }

    /** Runs on the caller thread before the worker starts. Default no-op. */
    virtual void onPreExecute()
    {
    }

    /** Runs through the dispatcher after doInBackground. Not called when cancelled. */
    virtual void onPostExecute(Result /*result*/)
    {
    }

    /** Runs through the dispatcher after doInBackground of a cancelled task. */
    virtual void onCancelled(Result /*result*/)
    {
    }

private:
    Result mResult = Result();
};

} // namespace detail

/**
 * Primary flavor: one Params argument, progress reporting enabled.
 * Subclass and override doInBackground(const Params&); call
 * execute(const Params&) exactly once, from a shared_ptr-owned instance.
 */
template <typename Params, typename Progress, typename Result>
class AsyncTask : public detail::AsyncTaskCore<Result>,
                  public std::enable_shared_from_this<AsyncTask<Params, Progress, Result>> {
public:
    using Handle = std::shared_ptr<AsyncTask>;
    using Status = detail::AsyncTaskEngine::Status;

    AsyncTask() = default;

    explicit AsyncTask(const typename detail::AsyncTaskEngine::EventDispatcher& dispatcher)
        : detail::AsyncTaskCore<Result>(dispatcher)
    {
    }

    /** execute(Params...) -- onPreExecute inline, then the worker thread. */
    Handle execute(const Params& params)
    {
        Handle self = this->shared_from_this();
        this->prepareExecution();
        this->onPreExecute();
        this->runBody(std::shared_ptr<detail::AsyncTaskCore<Result>>(self),
                [self, params] { return self->doInBackground(params); });
        return self;
    }

    virtual Result doInBackground(const Params& params) = 0;

    /** Worker-side progress publication; dropped when cancelled. */
    void publishProgress(const Progress& value)
    {
        if (this->isCancelled()) {
            return;
        }
        Handle self = this->shared_from_this();
        this->dispatch([self, value] { self->onProgressUpdate(value); });
    }

    virtual void onProgressUpdate(const Progress& /*value*/)
    {
    }
};

/** One-argument flavor without progress (Java Progress = Void -> void). */
template <typename Params, typename Result>
class AsyncTask<Params, void, Result> : public detail::AsyncTaskCore<Result>,
        public std::enable_shared_from_this<AsyncTask<Params, void, Result>> {
public:
    using Handle = std::shared_ptr<AsyncTask>;
    using Status = detail::AsyncTaskEngine::Status;

    AsyncTask() = default;

    explicit AsyncTask(const typename detail::AsyncTaskEngine::EventDispatcher& dispatcher)
        : detail::AsyncTaskCore<Result>(dispatcher)
    {
    }

    Handle execute(const Params& params)
    {
        Handle self = this->shared_from_this();
        this->prepareExecution();
        this->onPreExecute();
        this->runBody(std::shared_ptr<detail::AsyncTaskCore<Result>>(self),
                [self, params] { return self->doInBackground(params); });
        return self;
    }

    virtual Result doInBackground(const Params& params) = 0;
};

/** Zero-argument flavor with progress (Java Params = Void -> void*). */
template <typename Progress, typename Result>
class AsyncTask<void*, Progress, Result> : public detail::AsyncTaskCore<Result>,
        public std::enable_shared_from_this<AsyncTask<void*, Progress, Result>> {
public:
    using Handle = std::shared_ptr<AsyncTask>;
    using Status = detail::AsyncTaskEngine::Status;

    AsyncTask() = default;

    explicit AsyncTask(const typename detail::AsyncTaskEngine::EventDispatcher& dispatcher)
        : detail::AsyncTaskCore<Result>(dispatcher)
    {
    }

    Handle execute()
    {
        Handle self = this->shared_from_this();
        this->prepareExecution();
        this->onPreExecute();
        this->runBody(std::shared_ptr<detail::AsyncTaskCore<Result>>(self),
                [self] { return self->doInBackground(); });
        return self;
    }

    virtual Result doInBackground() = 0;

    void publishProgress(const Progress& value)
    {
        if (this->isCancelled()) {
            return;
        }
        Handle self = this->shared_from_this();
        this->dispatch([self, value] { self->onProgressUpdate(value); });
    }

    virtual void onProgressUpdate(const Progress& /*value*/)
    {
    }
};

/** Zero-argument, no-progress flavor -- the BuiltInPrintService workhorse. */
template <typename Result>
class AsyncTask<void*, void, Result> : public detail::AsyncTaskCore<Result>,
        public std::enable_shared_from_this<AsyncTask<void*, void, Result>> {
public:
    using Handle = std::shared_ptr<AsyncTask>;
    using Status = detail::AsyncTaskEngine::Status;

    AsyncTask() = default;

    explicit AsyncTask(const typename detail::AsyncTaskEngine::EventDispatcher& dispatcher)
        : detail::AsyncTaskCore<Result>(dispatcher)
    {
    }

    Handle execute()
    {
        Handle self = this->shared_from_this();
        this->prepareExecution();
        this->onPreExecute();
        this->runBody(std::shared_ptr<detail::AsyncTaskCore<Result>>(self),
                [self] { return self->doInBackground(); });
        return self;
    }

    virtual Result doInBackground() = 0;
};

} // namespace os
} // namespace cdroid

#endif /* __CDROID_OS_ASYNCTASK_H__ */
