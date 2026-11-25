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
#ifndef __CHOREO_GRAPHER_H__
#define __CHOREO_GRAPHER_H__
#include <core/cdroidefs.h>
#include <core/looper.h>
#include <core/handler.h>
#include <drawable/drawable.h>
#include <atomic>
namespace cdroid{
/**
 * 移植自 android.view.Choreographer (蓝本: android-36 Choreographer.java)。
 *
 * CDROID 取舍: 无硬件 VSYNC/帧回调 (多数芯片无 DRM), 故帧调度为**消息驱动**:
 * postCallback/postFrameCallback → scheduleFrameLocked → 投 MSG_DO_FRAME 到 MessageQueue,
 * 由 Looper::drainMessageQueue 到点抽 → doFrame。已脱离 EventHandler 被动轮询
 * (原 checkEvents 每 33ms 轮询的变通已移除), 动画回调改由消息准点触发 (AnimationHandler 调度更精准)。
 * 实际画帧由 UIEventSource 独立完成, 与本类正交。
 */
class CDROID_PUBLIC_API Choreographer{
public:
    enum CallbackType{
        CALLBACK_INPUT = 0,
        CALLBACK_ANIMATION=1,
        CALLBACK_TRAVERSAL=2,
        CALLBACK_COMMIT= 3,
        CALLBACK_LAST  = CALLBACK_COMMIT
    };
    typedef CallbackBase<void,int64_t>FrameCallback;
    static constexpr long DEFAULT_FRAME_DELAY=33;
private:
    class CDROID_PUBLIC_API CallbackRecord{
    public:
        CallbackRecord*next;
        int64_t dueTime;
        Runnable action;
        FrameCallback frameCallback;
        void* token;
    public:
        CallbackRecord();
        void run(int64_t frameTimeNanos);
        bool compare(void*action,void*token)const;
    };
    class CDROID_PUBLIC_API CallbackQueue{
    public:
        Choreographer*mChoreographer;
        CallbackRecord*mHead;
    public:
        ~CallbackQueue();
        CallbackQueue(Choreographer*choreographer);
        bool hasDueCallbacksLocked(int64_t now)const;
        CallbackRecord* extractDueCallbacksLocked(int64_t now);
        void addCallbackLocked(int64_t dueTime, void* action,void* token);
        int removeCallbacksLocked(void* action, void* token);
        int hasCallbacksLocked(void* action, void* token)const;
    };
    // 内部 FrameHandler 消息 (对标 Android Choreographer.FrameHandler)
    enum {
        MSG_DO_FRAME = 0,
        MSG_DO_SCHEDULE_CALLBACK = 1,
    };
private:
    Looper *mLooper;
    Handler* mHandler;                 // FrameHandler: 接收 MSG_DO_FRAME/MSG_DO_SCHEDULE_CALLBACK
    bool mFrameScheduled;
    bool mCallbacksRunning;
    nsecs_t mLastFrameTimeNanos;
    nsecs_t mFrameIntervalNanos;
    std::atomic<uint64_t> mFrameSequence;   // frame-production counter (FPS banner sampling)
    CallbackRecord* mCallbackPool;
    CallbackQueue* mCallbackQueues[CALLBACK_LAST+1];
    static long sFrameDelay;
    Choreographer();
    ~Choreographer();
    static float getRefreshRate();
    bool onFrameMessage(Message& msg);  // FrameHandler Callback: 派发 MSG_DO_* → doFrame/scheduleFrameLocked
    CallbackRecord* obtainCallbackLocked(int64_t dueTime,void* action,void* token);
    void recycleCallbackLocked(CallbackRecord* callback);
    int removeCallbacksInternal(int callbackType,void* action, void* token);
    void postCallbackDelayedInternal(int callbackType,void* action, void* token, int64_t delayMillis);
    void scheduleFrameLocked(int64_t);
protected:
    void doFrame(nsecs_t frameTimeNanos,int frame);
    void doCallbacks(int callbackType, long frameTimeMillis);
public:
    static Choreographer& getInstance();
    static long getFrameDelay();
    static void setFrameDelay(long frameDelay);
    static int64_t subtractFrameDelay(long delayMillis);
    int64_t getFrameTimeNanos()const;
    int64_t getLastFrameTimeNanos()const;
    int64_t getFrameTime()const;
    int64_t getFrameIntervalNanos()const;
    uint64_t getFrameSequence()const{ return mFrameSequence.load(std::memory_order_relaxed); }
    void postCallback(int callbackType,const Runnable& action, void* token);
    void postCallbackDelayed(int callbackType,const Runnable& action,void*token,long delayMillis);
    int removeCallbacks(int callbackType, const Runnable* action,void*token);
    int removeFrameCallback(const FrameCallback& callback);
    int hasCallbacks(int callbackType, const Runnable* action,void*token)const;
    void postFrameCallbackDelayed(const FrameCallback& callback, long delayMillis);
    void postFrameCallback(const FrameCallback& callback);
};
}

#endif
