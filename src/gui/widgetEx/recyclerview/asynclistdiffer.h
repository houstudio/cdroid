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
#ifndef __ASYNC_LIST_DIFFER_H__
#define __ASYNC_LIST_DIFFER_H__
#include <core/cdroidefs.h>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>
#include <core/handler.h>
#include <widgetEx/recyclerview/recyclerview.h>
#include <widgetEx/recyclerview/listupdatecallback.h>
#include <widgetEx/recyclerview/diffutil.h>

namespace cdroid {

/**
 * Port of the java.util.concurrent Executor surface these classes need
 * (upstream uses AsyncTask.THREAD_POOL_EXECUTOR / a main-thread Handler).
 */
class CDROID_PUBLIC_API Executor {
public:
    virtual ~Executor() = default;
    virtual void execute(Runnable command) = 0;
};

/**
 * Port of Executors.newFixedThreadPool(n): n process-lived workers draining
 * a shared queue. The pool object is intentionally leaked (never joined:
 * detached workers over immortal memory, PooledInputEventFactory precedent)
 * — upstream pools likewise outlive every differ.
 */
class FixedThreadPool : public Executor {
private:
    std::deque<Runnable> mQueue;
    std::mutex mMutex;
    std::condition_variable mSignal;

    void workerLoop() {
        for (;;) {
            Runnable command;
            {
                std::unique_lock<std::mutex> lock(mMutex);
                mSignal.wait(lock, [this] { return !mQueue.empty(); });
                command = std::move(mQueue.front());
                mQueue.pop_front();
            }
            command();
        }
    }
public:
    explicit FixedThreadPool(int threads) {
        for (int i = 0; i < threads; i++) {
            std::thread(&FixedThreadPool::workerLoop, this).detach();
        }
    }
    void execute(Runnable command) override {
        {
            std::lock_guard<std::mutex> lock(mMutex);
            mQueue.push_back(std::move(command));
        }
        mSignal.notify_one();
    }
};

/**
 * Port of androidx.recyclerview.widget.AsyncDifferConfig<T>: the immutable
 * configuration object handed to AsyncListDiffer.
 */
template <class T>
class AsyncDifferConfig {
public:
    /**
     * Builder for AsyncDifferConfig (upstream AsyncDifferConfig.Builder<T>).
     * Without a background executor, a shared two-worker pool is used
     * (upstream: a static Executors.newFixedThreadPool(2)).
     */
    class CDROID_PUBLIC_API Builder {
    private:
        Executor* mMainThreadExecutor = nullptr;
        Executor* mBackgroundThreadExecutor = nullptr;
        DiffUtil::ItemCallback<T>& mDiffCallback;
    public:
        explicit Builder(DiffUtil::ItemCallback<T>& diffCallback)
            : mDiffCallback(diffCallback) {
        }

        Builder& setMainThreadExecutor(Executor* executor) {
            mMainThreadExecutor = executor;
            return *this;
        }

        Builder& setBackgroundThreadExecutor(Executor* executor) {
            mBackgroundThreadExecutor = executor;
            return *this;
        }

        AsyncDifferConfig<T> build() {
            if (mBackgroundThreadExecutor == nullptr) {
                mBackgroundThreadExecutor = defaultBackgroundExecutor();
            }
            return AsyncDifferConfig<T>(mMainThreadExecutor,
                    mBackgroundThreadExecutor, mDiffCallback);
        }
    };

private:
    friend class Builder;
    Executor* mMainThreadExecutor; // borrowed, may be null
    Executor* mBackgroundThreadExecutor; // borrowed
    DiffUtil::ItemCallback<T>& mDiffCallback; // borrowed

    AsyncDifferConfig(Executor* mainThreadExecutor, Executor* backgroundThreadExecutor,
            DiffUtil::ItemCallback<T>& diffCallback)
        : mMainThreadExecutor(mainThreadExecutor),
          mBackgroundThreadExecutor(backgroundThreadExecutor),
          mDiffCallback(diffCallback) {
    }

    /** Shared default background executor (static, process-lived):
     * upstream AsyncDifferConfig.sDiffExecutor — one pool for every
     * differ, not a thread per diff. Leaked, never joined. */
    static Executor* defaultBackgroundExecutor() {
        static FixedThreadPool* sDiffExecutor = new FixedThreadPool(2);
        return sDiffExecutor;
    }
public:
    AsyncDifferConfig(const AsyncDifferConfig<T>&) = default;
    Executor* getMainThreadExecutor() const { return mMainThreadExecutor; }
    Executor* getBackgroundThreadExecutor() const { return mBackgroundThreadExecutor; }
    DiffUtil::ItemCallback<T>& getDiffCallback() const { return mDiffCallback; }
};

/**
 * Port of androidx.recyclerview.widget.AsyncListDiffer<T>: helper for
 * computing list diffs on a background thread and dispatching them to an
 * adapter / callback on the main thread.
 *
 * Lists are passed as borrowed pointers and compared by identity, exactly
 * like the upstream reference semantics; the caller keeps them alive for
 * the differ's lifetime (submit a fresh list each time, as upstream apps
 * do).
 */
template <class T>
class AsyncListDiffer {
public:
    /** Listener for current-list changes (upstream ListListener<T>). */
    class CDROID_PUBLIC_API ListListener {
    public:
        virtual ~ListListener() = default;
        virtual void onCurrentListChanged(const std::vector<T>& previousList,
                const std::vector<T>& currentList) = 0;
    };

private:
    ListUpdateCallback& mUpdateCallback;
    AsyncDifferConfig<T> mConfig;
    Executor* mMainThreadExecutor;

    static Executor* mainThreadExecutor() {
        static class MainThreadExecutor : public Executor {
        private:
            Handler mHandler{Looper::getMainLooper()};
        public:
            void execute(Runnable command) override {
                mHandler.post(command);
            }
        } sMainThreadExecutor;
        return &sMainThreadExecutor;
    }

    std::vector<T>* mList = nullptr; // borrowed (upstream reference)
    std::vector<T> mEmpty;
    std::vector<T>* mReadOnlyList = &mEmpty;

    // Max generation of currently scheduled runnable
    int mMaxScheduledGeneration = 0;

    std::vector<ListListener*> mListeners;

    // Owned when constructed through the Adapter convenience ctor (upstream
    // allocates both the callback wrapper and the config there and lets GC
    // absorb them).
    ListUpdateCallback* mOwnedUpdateCallback = nullptr;

    void latchList(std::vector<T>* newList, DiffUtil::DiffResult& diffResult,
            Runnable commitCallback) {
        std::vector<T>& previousList = *mReadOnlyList;
        mList = newList;
        // notify last, after list is updated
        mReadOnlyList = newList;
        diffResult.dispatchUpdatesTo(mUpdateCallback);
        onCurrentListChanged(previousList, commitCallback);
    }

    void onCurrentListChanged(std::vector<T>& previousList, Runnable commitCallback) {
        // current list is always mReadOnlyList
        for (ListListener* listener : mListeners) {
            listener->onCurrentListChanged(previousList, *mReadOnlyList);
        }
        if (commitCallback) {
            commitCallback();
        }
    }
public:
    AsyncListDiffer(RecyclerView::Adapter& adapter, DiffUtil::ItemCallback<T>& diffCallback)
        : mOwnedUpdateCallback(new AdapterListUpdateCallback(adapter)),
          mUpdateCallback(*mOwnedUpdateCallback),
          mConfig(AsyncDifferConfig<T>::Builder(diffCallback).build()),
          mMainThreadExecutor(mConfig.getMainThreadExecutor() != nullptr
                  ? mConfig.getMainThreadExecutor() : mainThreadExecutor()) {
    }

    ~AsyncListDiffer() {
        delete mOwnedUpdateCallback;
    }

    AsyncListDiffer(ListUpdateCallback& listUpdateCallback, AsyncDifferConfig<T> config)
        : mUpdateCallback(listUpdateCallback),
          mConfig(config),
          mMainThreadExecutor(config.getMainThreadExecutor() != nullptr
                  ? config.getMainThreadExecutor() : mainThreadExecutor()) {
    }

    /** The current list - a read-only borrow of the submitted vector. */
    const std::vector<T>& getCurrentList() const {
        return *mReadOnlyList;
    }

    void submitList(std::vector<T>* newList) {
        submitList(newList, nullptr);
    }

    void submitList(std::vector<T>* newList, Runnable commitCallback) {
        // incrementing generation means any currently-running diffs are discarded when they finish
        const int runGeneration = ++mMaxScheduledGeneration;

        if (newList == mList) {
            // nothing to do (Note - still had to inc generation, since may have ongoing work)
            if (commitCallback) {
                commitCallback();
            }
            return;
        }

        std::vector<T>& previousList = *mReadOnlyList;

        // fast simple remove all
        if (newList == nullptr) {
            const int countRemoved = (int)mList->size();
            mList = nullptr;
            mReadOnlyList = &mEmpty;
            // notify last, after list is updated
            mUpdateCallback.onRemoved(0, countRemoved);
            onCurrentListChanged(previousList, commitCallback);
            return;
        }

        // fast simple first insert
        if (mList == nullptr) {
            mList = newList;
            mReadOnlyList = newList;
            // notify last, after list is updated
            mUpdateCallback.onInserted(0, (int)newList->size());
            onCurrentListChanged(previousList, commitCallback);
            return;
        }

        std::vector<T>* oldList = mList;
        std::vector<T>* newListLocal = newList;
        Runnable commitLocal = commitCallback;
        mConfig.getBackgroundThreadExecutor()->execute(
        [this, oldList, newListLocal, runGeneration, commitLocal]() {
            class ListDiffCallback : public DiffUtil::Callback {
            private:
                const std::vector<T>* mOldList;
                const std::vector<T>* mNewList;
                DiffUtil::ItemCallback<T>& mDiffCallback;
            public:
                ListDiffCallback(const std::vector<T>* oldList, const std::vector<T>* newList,
                        DiffUtil::ItemCallback<T>& diffCallback)
                    : mOldList(oldList), mNewList(newList), mDiffCallback(diffCallback) {
                }
                int getOldListSize() override { return (int)mOldList->size(); }
                int getNewListSize() override { return (int)mNewList->size(); }
                bool areItemsTheSame(int oldItemPosition, int newItemPosition) override {
                    const T& oldItem = mOldList->at(oldItemPosition);
                    const T& newItem = mNewList->at(newItemPosition);
                    return mDiffCallback.areItemsTheSame(oldItem, newItem);
                }
                bool areContentsTheSame(int oldItemPosition, int newItemPosition) override {
                    const T& oldItem = mOldList->at(oldItemPosition);
                    const T& newItem = mNewList->at(newItemPosition);
                    return mDiffCallback.areContentsTheSame(oldItem, newItem);
                }
                void* getChangePayload(int oldItemPosition, int newItemPosition) override {
                    const T& oldItem = mOldList->at(oldItemPosition);
                    const T& newItem = mNewList->at(newItemPosition);
                    return mDiffCallback.getChangePayload(oldItem, newItem);
                }
            };
            ListDiffCallback cb(oldList, newListLocal, mConfig.getDiffCallback());
            DiffUtil::DiffResult result = DiffUtil::calculateDiff(cb);

            mMainThreadExecutor->execute([this, newListLocal, runGeneration, commitLocal,
                    result(std::move(result))]() mutable {
                if (mMaxScheduledGeneration == runGeneration) {
                    latchList(newListLocal, result, commitLocal);
                }
            });
        });
    }

    void addListListener(ListListener* listener) {
        mListeners.push_back(listener);
    }

    void removeListListener(ListListener* listener) {
        for (auto it = mListeners.begin(); it != mListeners.end(); ++it) {
            if (*it == listener) {
                mListeners.erase(it);
                return;
            }
        }
    }
};

/**
 * Port of androidx.recyclerview.widget.ListAdapter<T>: an Adapter base that
 * is backed by an AsyncListDiffer. Defined at RecyclerView:: scope - the
 * bare ListAdapter name is reserved by the android.widget typedef.
 */
template <class T>
class RecyclerView::ListAdapter : public RecyclerView::Adapter {
private:
    AsyncListDiffer<T>* mDiffer;
    // Keeps the update callback alive for the differ's lifetime.
    AdapterListUpdateCallback mUpdater;

    class CDROID_PUBLIC_API ForwardingListener : public AsyncListDiffer<T>::ListListener {
    private:
        ListAdapter<T>& mOwner;
    public:
        explicit ForwardingListener(ListAdapter<T>& owner) : mOwner(owner) {
        }
        void onCurrentListChanged(const std::vector<T>& previousList,
                const std::vector<T>& currentList) override {
            mOwner.onCurrentListChanged(previousList, currentList);
        }
    };
    ForwardingListener mListener;
public:
    explicit ListAdapter(DiffUtil::ItemCallback<T>& diffCallback)
        : mDiffer(nullptr), mUpdater(*this), mListener(*this) {
        using ConfigBuilder = typename AsyncDifferConfig<T>::Builder;
        mDiffer = new AsyncListDiffer<T>(mUpdater,
                ConfigBuilder(diffCallback).build());
        mDiffer->addListListener(&mListener);
    }

    explicit ListAdapter(AsyncDifferConfig<T> config)
        : mDiffer(nullptr), mUpdater(*this), mListener(*this) {
        mDiffer = new AsyncListDiffer<T>(mUpdater, config);
        mDiffer->addListListener(&mListener);
    }

    ~ListAdapter() override {
        delete mDiffer;
    }

    void submitList(std::vector<T>* list) {
        mDiffer->submitList(list);
    }

    void submitList(std::vector<T>* list, Runnable commitCallback) {
        mDiffer->submitList(list, commitCallback);
    }

protected:
    const T& getItem(int position) const {
        return mDiffer->getCurrentList().at(position);
    }

public:
    int getItemCount() override {
        return (int)mDiffer->getCurrentList().size();
    }

    const std::vector<T>& getCurrentList() const {
        return mDiffer->getCurrentList();
    }

protected:
    virtual void onCurrentListChanged(const std::vector<T>& previousList,
            const std::vector<T>& currentList) {
        (void) previousList; (void) currentList;
    }
};

} /*endof namespace*/
#endif /*__ASYNC_LIST_DIFFER_H__*/
