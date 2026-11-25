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
#ifndef __MESSAGE_THREAD_UTIL_H__
#define __MESSAGE_THREAD_UTIL_H__
#include <core/cdroidefs.h>

#include <atomic>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>
#include <core/handler.h>
#include <widgetEx/recyclerview/threadutil.h>
#include <widgetEx/recyclerview/asynclistdiffer.h> // Executor

namespace cdroid {

/**
 * Port of androidx.recyclerview.widget.MessageThreadUtil<T>: the ThreadUtil
 * implementation that queues calls through a main-thread Handler and a
 * background executor (upstream: AsyncTask.THREAD_POOL_EXECUTOR; the no-GC
 * translation launches one detached worker per drain, see Executor).
 */
template <class T>
class MessageThreadUtil : public ThreadUtil<T> {
private:
    using MainThreadCallback = typename ThreadUtil<T>::MainThreadCallback;
    using BackgroundCallback = typename ThreadUtil<T>::BackgroundCallback;
    using Tile = typename TileList<T>::Tile;

    /** Port of the package-private SyncQueueItem message. */
    struct CDROID_PUBLIC_API SyncQueueItem {
        SyncQueueItem* next = nullptr;
        int what;
        int arg1;
        int arg2;
        int arg3;
        int arg4;
        int arg5;
        void* data = nullptr; // Tile* in flight

        // The upstream pools messages in a static synchronized pool; the
        // translation simply allocates (bounded by queue depth).
        static SyncQueueItem* obtainMessage(int what, int arg1, int arg2) {
            return obtainMessage(what, arg1, arg2, 0, 0, 0, nullptr);
        }
        static SyncQueueItem* obtainMessage(int what, int arg1, void* data) {
            return obtainMessage(what, arg1, 0, 0, 0, 0, data);
        }
        static SyncQueueItem* obtainMessage(int what, int arg1, int arg2,
                int arg3, int arg4, int arg5, void* data) {
            SyncQueueItem* item = new SyncQueueItem();
            item->what = what;
            item->arg1 = arg1;
            item->arg2 = arg2;
            item->arg3 = arg3;
            item->arg4 = arg4;
            item->arg5 = arg5;
            item->data = data;
            return item;
        }
    };

    /** Port of the package-private MessageQueue (synchronized). */
    class CDROID_PUBLIC_API MessageQueue {
    private:
        std::mutex mMutex;
        std::deque<SyncQueueItem*> mItems;
    public:
        SyncQueueItem* next() {
            std::lock_guard<std::mutex> lock(mMutex);
            if (mItems.empty()) {
                return nullptr;
            }
            SyncQueueItem* item = mItems.front();
            mItems.pop_front();
            return item;
        }

        void sendMessage(SyncQueueItem* item) {
            std::lock_guard<std::mutex> lock(mMutex);
            mItems.push_back(item);
        }

        void sendMessageAtFrontOfQueue(SyncQueueItem* item) {
            std::lock_guard<std::mutex> lock(mMutex);
            mItems.push_front(item);
        }

        void removeMessages(int what) {
            std::lock_guard<std::mutex> lock(mMutex);
            for (auto it = mItems.begin(); it != mItems.end();) {
                if ((*it)->what == what) {
                    delete *it;
                    it = mItems.erase(it);
                } else {
                    ++it;
                }
            }
        }

        /** Frees anything still queued (proxy teardown). */
        void clear() {
            std::lock_guard<std::mutex> lock(mMutex);
            for (SyncQueueItem* item : mItems) {
                delete item; // in-flight tiles are the background pool's to free
            }
            mItems.clear();
        }
    };

    class CDROID_PUBLIC_API MainThreadProxy : public MainThreadCallback {
    private:
        static constexpr int UPDATE_ITEM_COUNT = 1;
        static constexpr int ADD_TILE = 2;
        static constexpr int REMOVE_TILE = 3;

        MainThreadCallback& mCallback;
        MessageQueue mQueue;
        Handler mMainThreadHandler;

        void sendMessage(SyncQueueItem* msg) {
            mQueue.sendMessage(msg);
            // Upstream posts a drain runnable per message; extras find an
            // empty queue and no-op.
            mMainThreadHandler.post([this]() { drain(); });
        }

        void drain() {
            SyncQueueItem* msg = mQueue.next();
            while (msg != nullptr) {
                switch (msg->what) {
                case UPDATE_ITEM_COUNT:
                    mCallback.updateItemCount(msg->arg1, msg->arg2);
                    break;
                case ADD_TILE:
                    mCallback.addTile(msg->arg1, (Tile*) msg->data);
                    break;
                case REMOVE_TILE:
                    mCallback.removeTile(msg->arg1, msg->arg2);
                    break;
                default:
                    LOGE("ThreadUtil: Unsupported message, what=%d", msg->what);
                }
                delete msg;
                msg = mQueue.next();
            }
        }
    public:
        explicit MainThreadProxy(MainThreadCallback& callback)
            : mCallback(callback), mMainThreadHandler(Looper::getMainLooper()) {
        }

        ~MainThreadProxy() override {
            mQueue.clear();
        }

        void updateItemCount(int generation, int itemCount) override {
            sendMessage(SyncQueueItem::obtainMessage(UPDATE_ITEM_COUNT, generation, itemCount));
        }

        void addTile(int generation, Tile* tile) override {
            sendMessage(SyncQueueItem::obtainMessage(ADD_TILE, generation, (void*) tile));
        }

        void removeTile(int generation, int position) override {
            sendMessage(SyncQueueItem::obtainMessage(REMOVE_TILE, generation, position));
        }
    };

    class CDROID_PUBLIC_API BackgroundProxy : public BackgroundCallback {
    private:
        static constexpr int REFRESH = 1;
        static constexpr int UPDATE_RANGE = 2;
        static constexpr int LOAD_TILE = 3;
        static constexpr int RECYCLE_TILE = 4;

        BackgroundCallback& mCallback;
        MessageQueue mQueue;
        Executor* mExecutor; // borrowed, process-lived
        std::atomic<bool> mBackgroundRunning{false};

        void maybeExecuteBackgroundRunnable() {
            bool expected = false;
            if (mBackgroundRunning.compare_exchange_strong(expected, true)) {
                mExecutor->execute([this]() { drain(); });
            }
        }

        void drain() {
            while (true) {
                SyncQueueItem* msg = mQueue.next();
                if (msg == nullptr) {
                    break;
                }
                switch (msg->what) {
                case REFRESH:
                    mQueue.removeMessages(REFRESH);
                    mCallback.refresh(msg->arg1);
                    break;
                case UPDATE_RANGE:
                    mQueue.removeMessages(UPDATE_RANGE);
                    mQueue.removeMessages(LOAD_TILE);
                    mCallback.updateRange(
                            msg->arg1, msg->arg2, msg->arg3, msg->arg4, msg->arg5);
                    break;
                case LOAD_TILE:
                    mCallback.loadTile(msg->arg1, msg->arg2);
                    break;
                case RECYCLE_TILE:
                    mCallback.recycleTile((Tile*) msg->data);
                    break;
                default:
                    LOGE("ThreadUtil: Unsupported message, what=%d", msg->what);
                }
                delete msg;
            }
            mBackgroundRunning.store(false);
            // A message may have raced in during the flag reset window; the
            // next sendMessage re-arms the drain, matching upstream's
            // compareAndSet contract.
        }
    public:
        explicit BackgroundProxy(BackgroundCallback& callback)
            : mCallback(callback),
              mExecutor(nullptr) {
            static class DetachExecutor : public Executor {
            public:
                void execute(Runnable command) override {
                    std::thread(command).detach();
                }
            } sExecutor;
            mExecutor = &sExecutor;
        }

        ~BackgroundProxy() override {
            mQueue.clear();
        }

        void refresh(int generation) override {
            mQueue.sendMessageAtFrontOfQueue(
                    SyncQueueItem::obtainMessage(REFRESH, generation, (void*) nullptr));
            maybeExecuteBackgroundRunnable();
        }

        void updateRange(int rangeStart, int rangeEnd,
                int extRangeStart, int extRangeEnd, int scrollHint) override {
            mQueue.sendMessageAtFrontOfQueue(SyncQueueItem::obtainMessage(UPDATE_RANGE,
                    rangeStart, rangeEnd, extRangeStart, extRangeEnd, scrollHint, nullptr));
            maybeExecuteBackgroundRunnable();
        }

        void loadTile(int position, int scrollHint) override {
            mQueue.sendMessage(SyncQueueItem::obtainMessage(LOAD_TILE, position, scrollHint));
            maybeExecuteBackgroundRunnable();
        }

        void recycleTile(Tile* tile) override {
            mQueue.sendMessage(SyncQueueItem::obtainMessage(RECYCLE_TILE, 0, (void*) tile));
            maybeExecuteBackgroundRunnable();
        }
    };
public:
    typename ThreadUtil<T>::MainThreadCallback* getMainThreadProxy(
            MainThreadCallback& callback) override {
        return new MainThreadProxy(callback);
    }

    typename ThreadUtil<T>::BackgroundCallback* getBackgroundProxy(
            BackgroundCallback& callback) override {
        return new BackgroundProxy(callback);
    }
};

} /*endof namespace*/
#endif /*__MESSAGE_THREAD_UTIL_H__*/
