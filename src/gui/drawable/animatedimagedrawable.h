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
#ifndef __ANIMATED_IMAGE_DRAWABLE_H__
#define __ANIMATED_IMAGE_DRAWABLE_H__
#include <core/cdroidefs.h>
#include <drawable/drawable.h>
#include <core/handler.h>
#include <future>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <atomic>
namespace cdroid{
class Asset;
class FrameSequence;
class FrameSequenceState;
/*for drawing animated images (like GIFi/apng/webp)*/
class CDROID_PUBLIC_API AnimatedImageDrawable:public Drawable,public Animatable2{
private:
    class CDROID_PUBLIC_API AnimatedImageState:public std::enable_shared_from_this<AnimatedImageState>,public ConstantState{
    public:
        bool mAutoMirrored;
        int mFrameCount;
        int mRepeatCount;
        int mAlpha;
        int mChangingConfigurations;
        // Shared with every state copy (mutate()/newDrawable()): AOSP leans on
        // GC here — any state keeps the decoder alive. A raw pointer + an
        // "owner" flag can't express that under refcounting: mutate()'s
        // copy-on-write dropped the LAST owning state and freed the sequence
        // out from under the borrowing copies (kaidu_ms7 startup crash in
        // DrawableContainer::addChild's mutate()). The shared_ptr IS the GC.
        std::shared_ptr<FrameSequence>mFrameSequence;
        AnimatedImageState();
        AnimatedImageState(const AnimatedImageState& state);
        ~AnimatedImageState();
        AnimatedImageDrawable* newDrawable()override;
        int getChangingConfigurations()const override;
        // Pixel-heavy: every decoded frame is w*h*4 (ARGB32), the whole
        // sequence rides the state — the DrawableCache byte budget must see
        // it (a 50-frame WEBP is tens of MB; the 64B base default left the
        // budget blind to it).
        uint64_t estimateMemoryBytes()const override;
    };
    
    int mIntrinsicWidth;
    int mIntrinsicHeight;
    bool mRunning;/*animation is actively playing (advancing frames)*/
    bool mStarting;/*one-shot: fire onAnimationStart on the next draw, mirroring Android*/
    bool mFrameScheduled;
    bool mMutated;
    int mCurrentFrame;
    int mNextFrame;
    int mFrameDelay = 0;
    int mDecodedFrameDelay;/*frame delay reported by the decode thread*/
    int mRepeatCount;
    int mRepeated;/*repeated played rounds*/
    float mAlpha;
    std::shared_ptr<AnimatedImageState> mAnimatedImageState;
    Cairo::RefPtr<Cairo::ImageSurface>mImage;
    FrameSequenceState*mFrameSequenceState;
    Runnable mRunnable;
    ColorFilter* mColorFilter;
    std::vector<Animatable2::AnimationCallback> mAnimationCallbacks;
    void* mImageHandler;
    std::shared_future<void> mDecodeFuture;
    std::shared_ptr<Cairo::ImageSurface> mRenderImage;
    std::shared_ptr<Cairo::ImageSurface> mDecodeImage;
    std::atomic<bool> mDecodeInProgress;
    // The IN-FLIGHT task's future, stored by decodeWorker at pop time and
    // cleared (under sDecodeMutex) BEFORE its promise is satisfied, so the
    // detach path can wait for exactly the decode that still touches `this`.
    std::shared_future<void> mRunningFuture;
    std::mutex mFrameSequenceMutex;
    // Completion travels WITH the task: start()/restart() invalidate
    // mDecodeFuture without draining the queue, so a stale queued task must
    // not satisfy (or double-satisfy, the VM future_error crash) a promise it
    // was never submitted with. The worker sets each task's own promise
    // exactly once; a task dropped by a purge is satisfied on drop so no
    // waiter can hang.
    struct CDROID_PUBLIC_API DecodeTask{
        AnimatedImageDrawable* instance;
        int frameIndex;
        int prevFrame;
        std::shared_ptr<std::promise<void>> done;
        std::shared_future<void> ready;   // done's future, taken once at submit
    };
    static std::queue<DecodeTask> sDecodeQueue;
    static std::thread sDecodeThread;
    static std::once_flag sDecodeOnce;
    static std::mutex sDecodeMutex;
    static std::condition_variable sDecodeCV;
    static std::atomic<bool> sDecodeShutdown;   // process-exit reaper flips this (see the .cc)
    void postOnAnimationStart();
    void postOnAnimationEnd();
    void updateStateFromTypedArray(Resources&r,const AttributeSet&atts,const Resources::Theme* theme,int srcDensityOverride);
    void submitDecodeTask(int frameIndex, int prevFrame);
    static void decodeWorker();
    // Shared tail of the source ctors: adopt a sequence, build the surfaces.
    void setFrameSequence(FrameSequence* frmSequence, const char* source);
private:
    // ImageDecoder's factories (the AOSP decodeDrawable internals): resource
    // id / decoded-source Asset / plain file. Not for app use.
    friend class ImageDecoder;
    /** Zero-copy consume of a decoded source held by an Asset (getBuffer is a
        view for stored pak entries; compressed entries inflate once). The
        Asset is closed before returning — the frame-sequence backends slurp
        the whole stream inside FrameSequence::create(), nothing borrows it. */
    AnimatedImageDrawable(cdroid::Asset* asset);
    /** AOSP ImageDecoder.createSource(Resources, resId) analog. */
    AnimatedImageDrawable(cdroid::Context*, int resid);
    /** AOSP ImageDecoder.createSource(File) analog. */
    AnimatedImageDrawable(const std::string& path);
    AnimatedImageDrawable(std::shared_ptr<AnimatedImageState> state);
protected:
    void onBoundsChange(const Rect& bounds)override;
public:
    static constexpr int REPEAT_INFINITE=-1;
    static constexpr int LOOP_INFINITE = REPEAT_INFINITE;
    static constexpr int REPEAT_UNDEFINED = -2;
    // Process-exit hook for the shared decode daemon (AOSP relies on the JVM
    // reaping daemon threads; C++ must collect the thread itself). The .cc's
    // file-scope reaper calls this while the sDecode* statics are still alive.
    static void stopDecodeWorker();
public:
    // AOSP surface: a public no-arg ctor only. Loading is ImageDecoder's job
    // ("Created by ImageDecoder#decodeDrawable" — the P-era setInputStream is
    // long gone); these loading ctors are ImageDecoder's private factories.
    AnimatedImageDrawable();
    ~AnimatedImageDrawable();
    std::shared_ptr<ConstantState>getConstantState()override;
    int getChangingConfigurations()const override;
    void setRepeatCount(int repeatCount);
    int getRepeatCount()const;
    int getIntrinsicWidth() override;
    int getIntrinsicHeight() override;
    void setAlpha(int alpha)override;
    int getAlpha()const override;
    int getOpacity()const override;
    void setAutoMirrored(bool)override;
    bool isAutoMirrored()const override;
    bool onLayoutDirectionChanged(int layoutDirection)override;
    void draw(Canvas& canvas)override;
    bool isRunning()override;
    void start()override;
    void stop()override;
    void restart(int fromFrame=0);
    AnimatedImageDrawable*mutate()override;
    void registerAnimationCallback(const Animatable2::AnimationCallback& callback)override;
    bool unregisterAnimationCallback(const Animatable2::AnimationCallback& callback)override;
    void clearAnimationCallbacks();
    void inflate(Resources& r,XmlPullParser&,const AttributeSet&atts,const Resources::Theme* theme)override;
};

}//end namespace
#endif
