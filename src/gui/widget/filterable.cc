#include <widget/filterable.h>
#include <algorithm>
#include <cstdio>
#include <core/handlerthread.h>
#include <core/messagequeue.h>
#include <porting/cdlog.h>
namespace cdroid{

Filter::Filter(){
    // AOSP binds ResultsHandler to the CONSTRUCTING thread's looper; this
    // port's Handler() always binds Looper::getMainLooper() (handler.cc), so
    // results publish on the UI thread no matter where the Filter is created
    // (seam).
    mResultHandler = new ResultsHandler();
    mResultHandler->mFilter = this;
    mThreadHandler = nullptr;
    mFilterThread = nullptr;
    mRetiredHandler = nullptr;
    mQueuedArgs = nullptr;
}

Filter::~Filter(){
    /* Teardown order is audited and load-bearing:
     *  1. delete mFilterThread FIRST — its dtor quits the looper and joins
     *     the worker; by the time join() returns, ~Looper ran
     *     onLooperDestroyed, which nulls every handler's mLooper/mQueue, so
     *     the handler deletes below are safe no-ops even for a handler whose
     *     dispatch was on the worker stack.
     *  2. Never take mLock here: the worker's finish sections lock it, and
     *     lock-then-join across threads deadlocks (recursion does not help —
     *     the worker is a different thread).
     *  3. Main/UI thread only, like every other Filter entry point.
     * NOTE the derived-destructor hazard: C++ runs the subclass dtor (and
     * destroys its members) BEFORE this body, so an un-waited in-flight
     * performFiltering would read destroyed state — owners must quiesce()
     * before tearing subclass state down (AOSP is GC-pinned, no such rule). */
    /* Purge undelivered RESULT messages from the MAIN looper BEFORE any
     * free below. A queued Message keeps a raw target (mResultHandler) and
     * obj (RequestArguments*); without the purge a late dispatch ran
     * handleMessage on the freed handler and invoked the freed listener -
     * cross-suite crash (ActvCts -> later pumps), found by the 6-suite
     * regression combo. ~Handler below only recycles its own pool entries;
     * queue purging is the owner's job (the Window::finishClose pattern:
     * removeCallbacksAndMessages(nullptr) before deleting the tree). */
    if (mResultHandler != nullptr && mResultHandler->getLooper() != nullptr) {
        mResultHandler->getLooper()->getQueue()->removeCallbacksAndMessages(mResultHandler, nullptr);
    }
    delete mFilterThread;
    delete mThreadHandler;
    delete mRetiredHandler;
    delete mResultHandler;
    /* Payload trackers cover messages dropped WITHOUT delivery — a FILTER
     * flushed by the quit above, and result messages removed by the ~Handler
     * just run — whose payloads MessageQueue only obj-nulls (Message.obj is
     * an unowned void*; AOSP leans on GC). */
    delete mQueuedArgs;
    mQueuedArgs = nullptr;
    for (RequestArguments* a : mResultArgs) delete a;
    mResultArgs.clear();
    for (RequestArguments* a : mRetiredArgs) delete a;
    mRetiredArgs.clear();
}

void Filter::quiesce(){
    /* C++-only GC substitute (no AOSP counterpart). Stops the worker — the
     * join covers an in-flight performFiltering — and swaps in a fresh
     * result mailbox, so once this returns no round can still touch the
     * subclass. Owners call it BEFORE destroying Filter-subclass state (the
     * derived dtor runs before ~Filter's join). Main thread only; mLock is
     * never held across the join (see ~Filter). */
    RequestHandler* retired;
    HandlerThread* thread;
    {
        std::lock_guard<std::recursive_mutex> lock(mLock);
        if (mThreadHandler != nullptr) {
            // The same retire FINISH_TOKEN performs, forced now.
            mRetiredHandler = mThreadHandler;
            mThreadHandler = nullptr;
            mFilterThread->quit();
        }
        retired = mRetiredHandler;
        mRetiredHandler = nullptr;
        thread = mFilterThread;
        mFilterThread = nullptr;
    }
    delete thread;   // quit (again — harmless) + join: worker drains first
    delete retired;  // safe after join: onLooperDestroyed nulled its queue
    /* Fresh mailbox: ~Handler removes any still-pending result message (its
     * payload is freed via mResultArgs below) — a stale publish would hit
     * dying owner state. Rebuilt on the main looper exactly like the ctor. */
    /* Purge the OLD handler's undelivered result messages BEFORE deleting it
     * — the ~Filter invariant, missing here: a queued Message keeps a raw
     * target, so a post-swap dispatch ran handleMessage on the freed handler
     * and into the freed owner's listener (the flaky ActvCts cross-case
     * crash: DropDownBackground quiesced mid-round, RefreshAutoCompleteResults
     * pumped the stale message). The payloads of purged messages are the
     * mResultArgs entries freed right below. */
    if (mResultHandler != nullptr && mResultHandler->getLooper() != nullptr) {
        mResultHandler->getLooper()->getQueue()->removeCallbacksAndMessages(mResultHandler, nullptr);
    }
    delete mResultHandler;
    mResultHandler = new ResultsHandler();
    mResultHandler->mFilter = this;
    delete mQueuedArgs;
    mQueuedArgs = nullptr;
    for (RequestArguments* a : mResultArgs) delete a;
    mResultArgs.clear();
    /* Post-join frees of the supersede-retired payloads (see filter()). */
    for (RequestArguments* a : mRetiredArgs) delete a;
    mRetiredArgs.clear();
}

void Filter::setDelayer(const Delayer& delayer){
    std::lock_guard<std::recursive_mutex> lock(mLock);
    mDelayer = delayer;
}

void Filter::filter(const std::string& constraint){
    filter(constraint, nullptr);
}

void Filter::filter(const std::string& constraint,const Filter::FilterListener& listener){
    std::lock_guard<std::recursive_mutex> lock(mLock);
    if (mThreadHandler == nullptr) {
        /* Reap the retired pair from a previous idle shutdown BEFORE starting
         * a fresh worker, in the ~Filter invariant order: the HandlerThread
         * dtor joins first (so the retired handler's onLooperDestroyed has
         * already nulled its queue), then the retired handler is freed. */
        delete mFilterThread;
        mFilterThread = nullptr;
        delete mRetiredHandler;
        mRetiredHandler = nullptr;
        // AOSP: new HandlerThread(THREAD_NAME, THREAD_PRIORITY_BACKGROUND);
        // the priority (10) is recorded but not enforced (seam).
        mFilterThread = new HandlerThread("Filter", 10);
        mFilterThread->start();
        mThreadHandler = new RequestHandler(mFilterThread->getLooper());
        mThreadHandler->mFilter = this;
    }

    const long delay = (mDelayer == nullptr) ? 0 : mDelayer(constraint);

    Message* message = mThreadHandler->obtainMessage(FILTER_TOKEN);

    RequestArguments* args = new RequestArguments();
    // make sure we use an immutable copy of the constraint, so that
    // it doesn't change while the filter operation is in progress
    args->constraint =constraint;
    args->listener = listener;
    message->obj = args;

    mThreadHandler->removeMessages(FILTER_TOKEN);
    mThreadHandler->removeMessages(FINISH_TOKEN);
    /* The remove above may have dropped a queued-but-undispatched request
     * (its Message was recycled with obj merely nulled) - or the previous
     * round is IN FLIGHT: the worker dequeues its message and only then
     * takes mLock to claim mQueuedArgs, so freeing here raced the claim
     * (the ActvCts flaky crash: the round completed into freed storage).
     * AOSP leans on GC; the port RETIRES the payload - freed after the
     * worker join in quiesce()/~Filter. */
    if (mQueuedArgs != nullptr) mRetiredArgs.push_back(mQueuedArgs);
    mQueuedArgs = args;
    if (!mThreadHandler->sendMessageDelayed(message, delay)) {
        // The message never queued (no handler queue) — reclaim both halves.
        message->recycle();
        delete args;
        mQueuedArgs = nullptr;
    }
}


Filter::RequestHandler::RequestHandler(Looper*looper)
    :Handler(looper){
}

void Filter::RequestHandler::handleMessage(Message&msg){
    const int32_t what = msg.what;
    switch (what) {
    case Filter::FILTER_TOKEN: {
        RequestArguments* args = (RequestArguments*) msg.obj;
        {   // Ownership handoff: from here the worker owns args — a concurrent
            // filter() must not retire it as "still queued". IDENTITY check:
            // a superseding filter() may already have swapped in a NEWER
            // args - nulling that instead would orphan it. And if a
            // supersede ALREADY retired this round (it was queued when the
            // removeMessages ran, yet the worker did dequeue it): the round
            // now completes and DELIVERY owns its free - drop it from the
            // retired list or quiesce would double-free it.
            std::lock_guard<std::recursive_mutex> lock(mFilter->mLock);
            if (mFilter->mQueuedArgs == args) {
                mFilter->mQueuedArgs = nullptr;
            }
            auto& retired = mFilter->mRetiredArgs;
            retired.erase(std::remove(retired.begin(), retired.end(), args), retired.end());
        }
        try {
            // The shared_ptr takes over the result object AS-IS — no copy:
            // this exact object is what publishResults will receive.
            args->results = mFilter->performFiltering(args->constraint);
        } catch (...) {
            // AOSP catch(Exception): any throw degrades to an empty result
            // (a fresh FilterResults) and delivery still happens (finally
            // parity).
            args->results = std::make_shared<FilterResults>();
            LOGW("An exception occured during performFiltering()!");
        }
        {   /* Track the round and hand it to the UI thread ATOMICALLY. The
             * push alone under mLock left a window: a main-thread quiesce
             * between the push and sendToTarget freed the tracked args and
             * cleared the list — the worker then queued the result message
             * carrying the freed pointer, and the next pump dispatched it
             * into freed listener storage (the flaky ActvCts crash).
             * Holding mLock across the send closes it: quiesce either runs
             * before this block (args untracked, alive; the late-queued
             * message delivers with the requester's alive-guard) or after
             * (message queued AND tracked: the purge inside quiesce removes
             * it before the tracked free). Registered BEFORE sendToTarget
             * either way: the main thread may dispatch and delete args
             * immediately after the send, and a registration racing behind
             * it would push a dangling pointer. */
            std::lock_guard<std::recursive_mutex> lock(mFilter->mLock);
            mFilter->mResultArgs.push_back(args);
            // AOSP finally: zero delay — the 3000ms delay below belongs to
            // FINISH_TOKEN only (idle thread shutdown), not delivery.
            Message* message = mFilter->mResultHandler->obtainMessage(what);
            message->obj = args;
            message->sendToTarget();
        }

        std::lock_guard<std::recursive_mutex> finishLock(mFilter->mLock);
        if (mFilter->mThreadHandler != nullptr) {
            Message* finishMessage = mFilter->mThreadHandler->obtainMessage(FINISH_TOKEN);
            mFilter->mThreadHandler->sendMessageDelayed(finishMessage, 3000);
        }
        break;
    }
    case Filter::FINISH_TOKEN: {
        std::lock_guard<std::recursive_mutex> lock(mFilter->mLock);
        if (mFilter->mThreadHandler != nullptr) {
            /* AOSP quits the looper and drops mThreadHandler (GC reclaims the
             * thread and handler). C++ cannot free `this` handler while its
             * own handleMessage is on the worker stack, and the thread object
             * is owned by Filter — RETIRE the pair here; the next filter() or
             * ~Filter reaps it (join before handler delete, see the invariant
             * on Filter::mRetiredHandler). */
            mFilter->mRetiredHandler = mFilter->mThreadHandler;
            mFilter->mThreadHandler = nullptr;
            mFilter->mFilterThread->quit();
        }
        break;
    }
    }
}

void Filter::ResultsHandler::handleMessage(Message&msg){
    RequestArguments* args = (RequestArguments*) msg.obj;
    {   // Round delivered — drop it from the teardown tracker.
        std::lock_guard<std::recursive_mutex> lock(mFilter->mLock);
        auto& v = mFilter->mResultArgs;
        for (auto it = v.begin(); it != v.end(); ++it) {
            if (*it == args) { v.erase(it); break; }
        }
    }
    /* AOSP hands publishResults whatever the worker produced — including a
     * null reference; a C++ reference cannot be null, so a subclass that
     * returned nullptr gets an EMPTY FilterResults delivered instead (seam;
     * AOSP would crash inside such a consumer, e.g. ArrayAdapter reading
     * results.values). Otherwise the identity chain is exact: the object
     * below IS the one performFiltering returned. */
    if (args->results != nullptr) {
        mFilter->publishResults(args->constraint, *args->results);
    } else {
        FilterResults empty;
        mFilter->publishResults(args->constraint, empty);
    }
    if (args->listener != nullptr) {
        // AOSP: `results != null ? results.count : -1` — the shared_ptr
        // transport makes a null round representable again, so the ternary
        // is restored verbatim (a delivered-but-empty result set still
        // reports 0).
        const int count = (args->results != nullptr) ? args->results->count : -1;
        args->listener(count);
    }
    delete args; // heap-allocated in filter(); AOSP leans on GC here
}

std::string Filter::convertResultToString(void*) const{
    return std::string();
}

}//endof namespace
