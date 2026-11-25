/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#ifndef __FILTERABLE_H__
#define __FILTERABLE_H__
#include <core/cdroidefs.h>
#include <functional>
#include <string>
#include <vector>
#include <mutex>
#include <memory>
#include <core/handler.h>
namespace cdroid{

class HandlerThread; // defined in core/handlerthread.h (kept out of this header)

class CDROID_PUBLIC_API Filter{
public:
    using FilterListener = std::function<void(int)>;//void onFilterComplete(int count)=0;
    using Delayer = std::function<int(const std::string&)>;
private:
    static constexpr int FILTER_TOKEN = 0xD0D0F00D;
    static constexpr int FINISH_TOKEN = 0xDEADBEEF;
    class RequestHandler;
    class ResultsHandler;
    class RequestArguments;
    /* The worker pair below is owned by this Filter. AOSP keeps the
     * HandlerThread alive via GC; here a retired pair is reaped on the next
     * filter() or in ~Filter — always join (delete mFilterThread) BEFORE
     * deleting any retired handler: join guarantees ~Looper's
     * onLooperDestroyed has nulled the handler's queue (see filterable.cc). */
    RequestHandler* mThreadHandler;
    ResultsHandler* mResultHandler;
    HandlerThread* mFilterThread;    // lazily started worker (AOSP THREAD_NAME "Filter")
    RequestHandler* mRetiredHandler; // retired by FINISH_TOKEN; freed only after mFilterThread is joined
    /* Payload ownership (C++-only; AOSP leans on GC): Message.obj is an
     * unowned void*, so MessageQueue drops superseded/flushed messages
     * without freeing payloads — the in-flight round is tracked here and
     * freed on every non-delivery path (supersede in filter(), teardown in
     * ~Filter/quiesce()). mQueuedArgs: the one request still queued but not
     * yet dispatched (the worker clears it, under mLock, when it takes
     * ownership). mResultArgs: rounds whose result message sits on the main
     * looper, not yet handled by ResultsHandler. */
    RequestArguments* mQueuedArgs;
    std::vector<RequestArguments*> mResultArgs;
    /* Superseded request payloads (removed from the worker queue, or the
     * in-flight round a new filter() displaced). NEVER freed on the
     * superseding path: the worker may already hold the pointer between
     * dequeueing the message and taking mLock (the ActvCts flaky crash).
     * Freed after the worker join in quiesce()/~Filter - bounded drift
     * (one payload per superseded round until teardown). */
    std::vector<RequestArguments*> mRetiredArgs;
    // AOSP `synchronized (mLock)` — Java intrinsic locks are REENTRANT, so the
    // faithful translation is a recursive mutex (in-repo precedent:
    // MessageQueue). A plain std::mutex would deadlock a Delayer that
    // re-enters filter() on the same thread, which AOSP permits.
    std::recursive_mutex mLock;
    Delayer mDelayer;
protected:
    class CDROID_PUBLIC_API FilterResults{
    public:
        std::vector<void*>values;
        int count = 0; // AOSP `new FilterResults()` zero-count parity (exception path)
        /* C++-only ownership companion for `values` (AOSP leans on GC for the
         * `Object values` payload): a producer parks a shared-owned payload
         * here so the consumer takes it over with a MOVE and never
         * hand-deletes what it finds in `values` (ArrayAdapter's ArrayFilter
         * is the reference producer/consumer pair). Legacy by-value users
         * leave it null. */
        std::shared_ptr<void> owned;
    };
protected:
    /** Invoked in a worker thread. Contract (AOSP Filter.performFiltering):
     *  a null constraint means "restore the original data" — the C++ seam maps
     *  Java null to the EMPTY std::string, so subclasses must restore their
     *  unfiltered contents when constraint.empty().
     *  IDENTITY (android-36): Java returns a REFERENCE and the framework
     *  hands that SAME object to publishResults; the port transports the
     *  result as a shared_ptr — allocate it once (make_shared), return it,
     *  and publishResults receives that very object, end-to-end. AOSP hands
     *  publishResults a null reference when a subclass returns null; the
     *  port delivers an EMPTY FilterResults instead (a C++ reference cannot
     *  be null). */
    virtual std::shared_ptr<FilterResults> performFiltering(const std::string& constraint) = 0;
    virtual void publishResults(const std::string& constraint, FilterResults& results) = 0;
public:
    Filter();
    virtual ~Filter();
    /** C++-only GC substitute (no AOSP counterpart): stop the worker (the
     *  join covers an in-flight performFiltering) and swap in a fresh result
     *  mailbox so no pending round remains. Owners MUST call this before
     *  destroying Filter-subclass state — C++ runs the derived destructor
     *  (and its members) BEFORE ~Filter's join, so an un-waited worker would
     *  otherwise execute performFiltering/publishResults against destroyed
     *  state (AOSP is GC-pinned and needs no such rule). Main thread only. */
    void quiesce();
    void setDelayer(const Delayer& delayer);
    /** Filtering pattern; constraint.empty() == Java null (restore original data). */
    void filter(const std::string& constraint);
    void filter(const std::string& constraint,const FilterListener& listener);
    /** AOSP: `resultValue == null ? "" : resultValue.toString()`. A void*
     *  carries no reflection hook, so typed subclasses override this
     *  (ArrayAdapter's ArrayFilter bridges through AdapterItemText<T>);
     *  span-styled results are flattened to plain text by this std::string
     *  port (seam). */
    virtual std::string convertResultToString(void* resultValue) const;
};

class CDROID_PUBLIC_API Filter::RequestHandler:public Handler{
public:
    Filter*mFilter;
public:
    RequestHandler(Looper*looper);
    void handleMessage(Message&msg)override;
};

class CDROID_PUBLIC_API Filter::ResultsHandler:public Handler{
public:
    Filter*mFilter;
public:
    void handleMessage(Message&msg)override;
};

class CDROID_PUBLIC_API Filter::RequestArguments{
public:
    std::string constraint;
    FilterListener listener;
    /* AOSP `FilterResults results` is a Java reference traveling from the
     * worker to the UI thread; the shared_ptr keeps the ONE result object
     * alive across the message hop WITHOUT copying — object identity
     * survives end-to-end (performFiltering's return IS what publishResults
     * receives). */
    std::shared_ptr<FilterResults> results;
};

class CDROID_PUBLIC_API Filterable {
public:
    /**
     * <p>Returns a filter that can be used to constrain data with a filtering
     * pattern.</p>
     *
     * <p>This method is usually implemented by {@link android.widget.Adapter}
     * classes.</p>
     *
     * @return a filter used to constrain data
     */
    virtual Filter* getFilter() = 0;
};

}//endof namespace
#endif
