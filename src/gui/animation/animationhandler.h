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
#ifndef __ANIMATION_HANDLER__
#define __ANIMATION_HANDLER__
#include <core/cdroidefs.h>
#include <unordered_map>
#include <core/looper.h>
#include <view/choreographer.h>

namespace cdroid{
class ObjectAnimator;
class CDROID_PUBLIC_API AnimationHandler{
public:
    class CDROID_PUBLIC_API AnimationFrameCallback{
    public:
        virtual bool doAnimationFrame(int64_t)=0;
        virtual void commitAnimationFrame(int64_t)=0;
    };
    class CDROID_PUBLIC_API AnimationFrameCallbackProvider {
    public:
        virtual ~AnimationFrameCallbackProvider()=default;
        virtual void postFrameCallback(const Choreographer::FrameCallback& callback)=0;
        // token = the animator the commit runner captures: removeCommitCallbacks
        // must be able to drop every posted runner for a dying animator before
        // it is freed (a drained runner calling into freed memory is the
        // dangling-commit crash family).
        virtual void postCommitCallback(Runnable& runnable, void* token)=0;
        virtual void removeCommitCallbacks(void* token)=0;
        virtual int64_t getFrameTime()=0;
        virtual long getFrameDelay()=0;
        virtual void setFrameDelay(long delay)=0;
    };
private:
    class CDROID_PUBLIC_API MyFrameCallbackProvider :public AnimationFrameCallbackProvider {
    public:
        void postFrameCallback(const Choreographer::FrameCallback& callback)override;
        void postCommitCallback(Runnable& runnable, void* token)override;
        void removeCommitCallbacks(void* token)override;
        int64_t getFrameTime()override;
        long getFrameDelay()override;
        void setFrameDelay(long delay)override;
    };
    bool mListDirty;
    AnimationFrameCallbackProvider* mProvider;
    Choreographer::FrameCallback mFrameCallback;
    std::list<AnimationFrameCallback*> mAnimationCallbacks;
    std::list<AnimationFrameCallback*> mCommitCallbacks;
    std::unordered_map<AnimationFrameCallback* ,long>mDelayedCallbackStartTime;
    AnimationHandler();
private:
    AnimationFrameCallbackProvider* getProvider();
    ~AnimationHandler();
    void doFrame(int64_t);
    void doAnimationFrame(int64_t frameTime);
    bool isCallbackDue(AnimationFrameCallback* callback, int64_t currentTime);
    void commitAnimationFrame(AnimationFrameCallback* callback, int64_t frameTime);
    void cleanUpList();
    int getCallbackSize()const;
public:
    static AnimationHandler& getInstance();
    void setProvider(const AnimationFrameCallbackProvider* provider);
    void addAnimationFrameCallback(AnimationFrameCallback* callback, long delay);
    void addOneShotCommitCallback(AnimationFrameCallback* callback);
    void removeCallback(AnimationFrameCallback* callback);
    static int getAnimationCount();
    static void setFrameDelay(long delay);
    static long getFrameDelay();
    void autoCancelBasedOn(ObjectAnimator* objectAnimator);
};


}/*endof namespace*/
#endif
