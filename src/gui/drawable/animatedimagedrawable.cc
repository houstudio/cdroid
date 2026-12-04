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
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <drawable/animatedimagedrawable.h>
#include <core/systemclock.h>
#include <content/typedarray.h>
#include <content/typedvalue.h>
#include <text/textutils.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <porting/cdlog.h>
#include <view/view.h>
#include <view/gravity.h>
#include <view/choreographer.h>
#include <codecs/imagedecoder.h>
#include <codecs/framesequence.h>
#include <content/asset.h>
#include <content/resources.h>
#include <core/context.h>
#include <porting/cdgraph.h>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <future>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <atomic>
#if HAVE_SYS_PRCTL_H
#include <sys/prctl.h>
#elif HAVE_LINUX_PRCTL_H
#include <linux/prctl.h>
#endif

namespace cdroid{
using namespace cdroid::internal;
#define ENABLE_DMABLIT 0
/*delay (ms) used to re-check whether the decode thread has finished a slow frame;
  everything scheduled with this is posted on the UI thread, never on the decode thread*/

std::queue<AnimatedImageDrawable::DecodeTask> AnimatedImageDrawable::sDecodeQueue;
std::thread AnimatedImageDrawable::sDecodeThread;
std::once_flag AnimatedImageDrawable::sDecodeOnce;
std::mutex AnimatedImageDrawable::sDecodeMutex;
std::condition_variable AnimatedImageDrawable::sDecodeCV;
std::atomic<bool> AnimatedImageDrawable::sDecodeShutdown{false};

AnimatedImageDrawable::AnimatedImageDrawable()
  :AnimatedImageDrawable(std::make_shared<AnimatedImageState>()){
}

AnimatedImageDrawable::AnimatedImageDrawable(std::shared_ptr<AnimatedImageState> state)
   :Drawable(){
    mStarting = false;
    mMutated  = false;
    mRepeated = 0;
    mRepeatCount = state?state->mRepeatCount:REPEAT_UNDEFINED;
    mIntrinsicWidth = mIntrinsicHeight = 0;
    mAnimatedImageState = state;
    mCurrentFrame = -1;
    mNextFrame = 0;
    mAlpha = 1.f;
    mFrameScheduled = false;
    mImageHandler = nullptr;
    mFrameSequenceState = nullptr;
    auto frmSequence = mAnimatedImageState->mFrameSequence;
    LOGD("%p frmSequence=%p",this,frmSequence);

    if(frmSequence){
        mFrameSequenceState = frmSequence->createState();
        mImage = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32,frmSequence->getWidth(),frmSequence->getHeight());
    }

    mRenderImage = mImage;
    mDecodeImage = frmSequence ? Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, frmSequence->getWidth(), frmSequence->getHeight()) : nullptr;
    mDecodeInProgress = false;
    mDecodeFuture = std::shared_future<void>();
    std::call_once(sDecodeOnce, []{ sDecodeThread = std::thread(decodeWorker); });

    /*Animation cadence tick: just request a redraw on the UI thread. draw() promotes the
      next frame (decoded on the decode thread) and reschedules the following tick.*/
    mRunnable = [this](){
        mFrameScheduled = false;
        invalidateSelf();
    };
}

// Shared tail of every source ctor: adopt a created FrameSequence and set up
// the decode surfaces (the old string-ctor body).
void AnimatedImageDrawable::setFrameSequence(FrameSequence* frmSequence,const char* source){
    if(frmSequence==nullptr)return;
    mAnimatedImageState->mFrameSequence.reset(frmSequence);
    
    mRepeatCount = frmSequence->getDefaultLoopCount();
    if(mRepeatCount<=0)
        mRepeatCount = REPEAT_UNDEFINED;
    mFrameSequenceState = frmSequence->createState();
#if ENABLE(DMABLIT)
    GFXCreateSurface(0,&mImageHandler,frmSequence->getWidth(),frmSequence->getHeight(),0,0);
    GFXLockSurface(mImageHandler,(void**)&buffer,&pitch);
    mImage = Cairo::ImageSurface::create(buffer,Cairo::Surface::Format::ARGB32,frmSequence->getWidth(),frmSequence->getHeight(),pitch);
#else
    mImage = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32,frmSequence->getWidth(),frmSequence->getHeight());
#endif
    LOGD("%p %s %dx%dx%d frmSequence=%p",this,source?source:"?",frmSequence->getWidth(),frmSequence->getHeight(),frmSequence->getFrameCount(),frmSequence);
    mAnimatedImageState->mFrameCount = frmSequence->getFrameCount();
    mRenderImage = mImage;
    mDecodeImage = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, frmSequence->getWidth(), frmSequence->getHeight());
    mDecodeInProgress = false;
    mDecodeFuture = std::shared_future<void>();
    std::call_once(sDecodeOnce, []{ sDecodeThread = std::thread(decodeWorker); });
}

// AOSP setInputStream(InputStream) analog: the drawable itself only consumes a
// decoded source; loading a resource/file is the caller's (ImageDecoder's) job.
// getBuffer() is the zero-copy view for stored pak entries; the sequence
// slurps everything inside create(), so the Asset is closed right here.
AnimatedImageDrawable::AnimatedImageDrawable(cdroid::Asset* asset)
   :AnimatedImageDrawable(){
    if(asset==nullptr)return;
    const void* data = asset->getBuffer(false);
    const size_t size = (size_t)asset->getLength();
    FrameSequence* frmSequence = (data&&size) ? FrameSequence::create(data,size) : nullptr;
    const std::string source = asset->getAssetSource();   // copy: the Asset dies below
    asset->close();
    delete asset;
    setFrameSequence(frmSequence,source.c_str());
}

// AOSP ImageDecoder.createSource(Resources, resId) analog.
AnimatedImageDrawable::AnimatedImageDrawable(cdroid::Context*ctx,int resid)
   :AnimatedImageDrawable(){
    if(ctx==nullptr)return;
    std::unique_ptr<Asset> asset(ctx->getResources().openRawResource(resid));
    if(asset==nullptr)return;
    const void* data = asset->getBuffer(false);
    const size_t size = (size_t)asset->getLength();
    FrameSequence* frmSequence = (data&&size) ? FrameSequence::create(data,size) : nullptr;
    const std::string source = asset->getAssetSource();   // copy: the Asset dies below
    asset->close();
    setFrameSequence(frmSequence,source.c_str());
}

// AOSP ImageDecoder.createSource(File) analog: read through an ACCESS_BUFFER
// Asset (stored files map straight through).
AnimatedImageDrawable::AnimatedImageDrawable(const std::string& path)
   :AnimatedImageDrawable(){
    const int fd = ::open(path.c_str(), O_RDONLY);
    if(fd<0)return;
    std::unique_ptr<Asset> asset(Asset::createFromFd(fd,path.c_str(),Asset::ACCESS_BUFFER));
    if(asset==nullptr)return;
    const void* data = asset->getBuffer(false);
    const size_t size = (size_t)asset->getLength();
    FrameSequence* frmSequence = (data&&size) ? FrameSequence::create(data,size) : nullptr;
    asset->close();
    setFrameSequence(frmSequence,path.c_str());
}

AnimatedImageDrawable::~AnimatedImageDrawable(){
    mStarting = false;
    auto frmSequence = mAnimatedImageState->mFrameSequence;
    LOGD_IF(frmSequence,"%p/%p %dx%dx%d",this,frmSequence,frmSequence->getWidth(),frmSequence->getHeight(),frmSequence->getFrameCount());
    Choreographer::getInstance().removeCallbacks(Choreographer::CALLBACK_ANIMATION,nullptr,this);
    if(mRunnable) unscheduleSelf(mRunnable);
    mRunnable = nullptr;
    std::shared_future<void> running;
    {
        std::lock_guard<std::mutex> lock(sDecodeMutex);
        std::queue<DecodeTask> filteredQueue;
        while(!sDecodeQueue.empty()){
            auto task = sDecodeQueue.front();
            sDecodeQueue.pop();
            if(task.instance != this){
                filteredQueue.push(task);
            } else {
                task.done->set_value();   // dropped here: satisfied, so no waiter hangs
            }
        }
        std::swap(sDecodeQueue, filteredQueue);
        running = mRunningFuture;
    }
    /*If a decode for this instance is currently in flight, block (efficient wait, not a
      busy spin) until the decode thread is done with `this`. The worker clears
      mRunningFuture BEFORE signaling, so a cleared slot means it no longer touches
      this instance; a set slot is exactly the in-flight task's own future — the
      queued ones were removed (and satisfied) above, so this never waits on a
      task that was dropped and would never run.*/
    if(running.valid()){
        running.wait();
    }
    delete mFrameSequenceState;
    if(mImageHandler){
        GFXDestroySurface(mImageHandler);
        mImageHandler = nullptr;
    }
}

AnimatedImageDrawable*AnimatedImageDrawable::mutate(){
    if (!mMutated && Drawable::mutate() == this) {
        mAnimatedImageState = std::make_shared<AnimatedImageState>(*mAnimatedImageState);
        mMutated = true;
    }
    return this;
}

std::shared_ptr<Drawable::ConstantState>AnimatedImageDrawable::getConstantState(){
    // Sync the instance changing configurations into the state snapshot before handing it out
    // (mirrors VectorDrawable — callers re-fetching getConstantState expect to see the current
    // drawable config; without this the snapshot stays stale).
    mAnimatedImageState->mChangingConfigurations = getChangingConfigurations();
    return std::dynamic_pointer_cast<ConstantState>(mAnimatedImageState);
}

int AnimatedImageDrawable::getChangingConfigurations()const{
    return Drawable::getChangingConfigurations() | mAnimatedImageState->getChangingConfigurations();
}

void AnimatedImageDrawable::setRepeatCount(int repeatCount){
    if (repeatCount < REPEAT_INFINITE) {
        LOGE("invalid value passed to setRepeatCount %d",repeatCount);
    }
    if (mRepeatCount != repeatCount) {
        mRepeatCount = repeatCount;
        // AOSP writes the STATE's repeat count; clones from the constant
        // state must see the value (the instance field alone left XML
        // android:repeatCount unapplied to clones).
        mAnimatedImageState->mRepeatCount = repeatCount;
    }
}

int AnimatedImageDrawable::getRepeatCount()const{
    return mRepeatCount;
}

int AnimatedImageDrawable::getIntrinsicWidth() {
    auto frameSequence = mAnimatedImageState->mFrameSequence;
    return frameSequence ? frameSequence->getWidth():mIntrinsicWidth;
}

int AnimatedImageDrawable::getIntrinsicHeight() {
    auto frameSequence = mAnimatedImageState->mFrameSequence;
    return frameSequence ? frameSequence->getHeight():mIntrinsicHeight;
}

void AnimatedImageDrawable::setAlpha(int alpha){
    mAnimatedImageState->mAlpha = alpha&0xFF;
    mAlpha = float(alpha&0xFF)/255.f;
    invalidateSelf();
}

int AnimatedImageDrawable::getAlpha()const{
    return mAnimatedImageState->mAlpha;
}

int AnimatedImageDrawable::getOpacity()const{
    return PixelFormat::TRANSLUCENT;
}

void AnimatedImageDrawable::setAutoMirrored(bool mirrored) {
    if (mAnimatedImageState->mAutoMirrored != mirrored) {
        mAnimatedImageState->mAutoMirrored = mirrored;
        if (getLayoutDirection() == LayoutDirection::RTL) {
            //nSetMirrored(mState.mNativePtr, mirrored);
            invalidateSelf();
        }
    }
}

bool AnimatedImageDrawable::isAutoMirrored() const{
    return mAnimatedImageState->mAutoMirrored;
}

bool AnimatedImageDrawable::onLayoutDirectionChanged(int layoutDirection) {
    if (!mAnimatedImageState->mAutoMirrored) {
        return false;
    }

    const bool mirror = layoutDirection == LayoutDirection::RTL;
    mAnimatedImageState->mAutoMirrored= mirror;
    return true;
}

void AnimatedImageDrawable::draw(Canvas& canvas){
    if(mRenderImage == nullptr)return;
    const int frameCount = mAnimatedImageState->mFrameCount;
    /*one-shot: onAnimationStart fires exactly once, on the first draw after start()
      (mirrors Android's "if (mStarting) { mStarting = false; postOnAnimationStart(); }").*/
    if(mStarting){
        mStarting = false;
        postOnAnimationStart();
    }
    bool promoted = false;

    /*Show the frame mNextFrame. This runs whether or not the animation is running, so the
      drawable displays its current frame as a poster — the original on-demand draw() decoded
      frame 0 on the first draw with no mRunning guard, and we keep that behavior. Only the
      advance/schedule step below is gated on mRunning. The decode thread stays the sole
      caller of drawFrame().*/
    if(frameCount > 0 && mCurrentFrame != mNextFrame){
        if(!mDecodeFuture.valid()){
            submitDecodeTask(mNextFrame, mCurrentFrame);
        }
        if(mDecodeFuture.valid()){
            /*For the first frame after start()/restart() (mCurrentFrame == -1) block until
              the decode thread finishes, so frame 0 shows on this draw. After that only
              promote when the prefetch is already ready, polling otherwise, so a slow
              decode never stalls the UI thread.*/
            const bool ready = (mCurrentFrame == -1)
                ? (mDecodeFuture.wait(), true)
                : (mDecodeFuture.wait_for(std::chrono::seconds(0)) == std::future_status::ready);
            if(ready){
                if(mDecodeImage){
                    std::lock_guard<std::mutex> lock(mFrameSequenceMutex);
                    const int stride = mRenderImage->get_stride();
                    const int height = mRenderImage->get_height();
                    std::memcpy(mRenderImage->get_data(), mDecodeImage->get_data(), (size_t)stride * height);
                    mFrameDelay = mDecodedFrameDelay;
                    mCurrentFrame = mNextFrame;
                    mRenderImage->mark_dirty();
                }
                mDecodeFuture = std::shared_future<void>();
                promoted = true;

                /*Natural end: a full play just completed (its last frame was shown). Android
                  fires onAnimationEnd exactly once when the repeat count is exhausted (or on
                  stop()), never once per loop. repeatCount==N plays N+1 times; REPEAT_INFINITE
                  (<0) never ends. The just-shown last frame stays displayed, matching Android.*/
                if(mRunning && mCurrentFrame == frameCount - 1){
                    mRepeated ++;
                    if((mRepeatCount >= 0) && (mRepeated > mRepeatCount)){
                        mRunning = false;
                        postOnAnimationEnd();
                    }
                }
                /*advance + prefetch the next frame only while still running*/
                if(mRunning){
                    mNextFrame = (mNextFrame + 1) % frameCount;
                    submitDecodeTask(mNextFrame, mCurrentFrame);
                }
            }
        }
    }

    LOGV("%p draw Frame %d/%d running=%d repeat=%d/%d nextDelay=%d",this,mCurrentFrame,
          frameCount,mRunning,mRepeated,mRepeatCount,mFrameDelay);

    canvas.save();
    void *handler = canvas.getHandler();
    if( (mImageHandler == nullptr) || (handler == nullptr) ){
        const bool isOpaque = mAnimatedImageState->mFrameSequence->isOpaque();
        canvas.set_source(mRenderImage,mBounds.left,mBounds.top);
        canvas.set_operator(isOpaque?Cairo::Context::Operator::SOURCE:Cairo::Context::Operator::OVER);
        canvas.translate(mBounds.left,mBounds.top);
        if(mAnimatedImageState->mAutoMirrored && (getLayoutDirection() == View::LAYOUT_DIRECTION_RTL)){
            canvas.scale(-1,1);
        }
        canvas.rectangle(0,0,mBounds.width,mBounds.height);
        canvas.paint_with_alpha(mAlpha);
    }else{
#if ENABLE(DMABLIT)
        Rect rd = {0,0,mBounds.width,mBounds.height};
        Cairo::Matrix mtx = canvas.get_matrix();
        double angle = std::atan2(mtx.xx,-mtx.xy)*180.0/M_PI;
        LOGD("canvas.angle = %d",(int(angle) - 90) % 360);
        GFXBlit(handler,nullptr,mImageHandler,nullptr,nullptr);
#endif
    }
    canvas.restore();

    /*Drive the cadence on the UI thread. After a promotion, schedule the next frame using
      mFrameDelay — the per-frame delay returned by drawFrame() (captured by the decode
      thread into mDecodedFrameDelay), which differs per frame. Never substitute a fixed/
      default value. While waiting for a slow decode, poll briefly so we promote as soon as
      the decode thread is done. None of this is ever invoked from the decode thread.
      Gated on mRunning: once the repeat count is exhausted (or stop() is called) mRunning
      becomes false and no more frames are scheduled.*/
    if(mRunning){
        if(!mFrameScheduled){
            int64_t delay;
            if(promoted){
                /*per-frame delay from drawFrame(); a <=0 return (rare 0-delay frame)
                  advances on the next tick instead of stalling or using a fixed value*/
                delay = (mFrameDelay > 0) ? mFrameDelay : 0;
            } else if(mDecodeFuture.valid()){
                /*still decoding the next frame: re-check shortly*/
                delay = 10;
            } else {
                delay = -1;/*nothing pending — do not schedule*/
            }
            if(delay >= 0){
                unscheduleSelf(mRunnable);
                scheduleSelf(mRunnable, SystemClock::uptimeMillis() + delay);
                LOGV("%p schedule next frame %d in %lld ms",this,mNextFrame,(long long)delay);
                mFrameScheduled = true;
            }
        }
    }
}

bool AnimatedImageDrawable::isRunning(){
    return mRunning;
}

void AnimatedImageDrawable::start(){
    if (mAnimatedImageState->mFrameSequence == nullptr) {
        LOGE("called start on empty AnimatedImageDrawable");
        return ;
    }

    if ((!mRunning) && (mAnimatedImageState->mFrameCount > 1)){
        mRunning = true;
        mRepeated = 0;
        mCurrentFrame = -1;
        mNextFrame = 0;
        mFrameScheduled = false;
        /*one-shot: draw() fires onAnimationStart on the next draw, like Android*/
        mStarting = true;
        /*drop any stale decode from a previous run; draw() kicks off a fresh prefetch*/
        if(mDecodeFuture.valid())
            mDecodeFuture = std::shared_future<void>();
        invalidateSelf();
    }
}

void AnimatedImageDrawable::restart(int fromFrame){
    mCurrentFrame = -1;
    mNextFrame = fromFrame;
    mFrameScheduled = false;
    mRepeated = 0;
    if(mDecodeFuture.valid())
        mDecodeFuture = std::shared_future<void>();
    if((!mRunning) && mAnimatedImageState->mFrameCount){
        mRunning = true;
        mStarting = true;/*one-shot start callback, fires on next draw*/
    }
    invalidateSelf();
}

void AnimatedImageDrawable::stop(){
    if (mAnimatedImageState->mFrameSequence == nullptr) {
        LOGE("called stop on empty AnimatedImageDrawable");
        return;
    }
    if(mRunnable)unscheduleSelf(mRunnable);
    if (mRunning){
        mRunning = false;
        mStarting = false;
        mFrameScheduled = false;
        postOnAnimationEnd();
    }
}

void AnimatedImageDrawable::registerAnimationCallback(const Animatable2::AnimationCallback& callback){
    mAnimationCallbacks.push_back(callback);
}

static bool operator==(const Animatable2::AnimationCallback&a,const Animatable2::AnimationCallback&b){
    return (a.onAnimationStart==b.onAnimationStart) && (a.onAnimationEnd==b.onAnimationEnd);
}

bool AnimatedImageDrawable::unregisterAnimationCallback(const Animatable2::AnimationCallback& callback){
    auto it = std::find(mAnimationCallbacks.begin(),mAnimationCallbacks.end(),callback);
    const bool rc = (it!=mAnimationCallbacks.end());
    if(rc)
        mAnimationCallbacks.erase(it);
    return rc;
}

void AnimatedImageDrawable::postOnAnimationStart(){
    if (mAnimationCallbacks.size() == 0) {
        return;
    }
    Runnable r([this](){
        // snapshot-then-dispatch: a callback may register/unregister (or swap this
        // drawable out as a background, freeing it) mid-walk.
        std::vector<Animatable2::AnimationCallback> callbacks = mAnimationCallbacks;
        for (Animatable2::AnimationCallback& callback : callbacks) {
            if(callback.onAnimationStart)callback.onAnimationStart(*this);
        }
    });
    Choreographer::getInstance().postCallback(Choreographer::CALLBACK_ANIMATION,r,this);
}

void AnimatedImageDrawable::postOnAnimationEnd(){
    if (mAnimationCallbacks.size()==0) {
        return;
    }
    Runnable r([this]{
        // snapshot-then-dispatch: a callback may register/unregister (or swap this
        // drawable out as a background, freeing it) mid-walk.
        std::vector<Animatable2::AnimationCallback> callbacks = mAnimationCallbacks;
        for (Animatable2::AnimationCallback& callback : callbacks) {
            if(callback.onAnimationEnd)callback.onAnimationEnd(*this);
        }
    });
    Choreographer::getInstance().postCallback(Choreographer::CALLBACK_ANIMATION,r,this);
}

void AnimatedImageDrawable::clearAnimationCallbacks(){
    mAnimationCallbacks.clear();
}

void AnimatedImageDrawable::onBoundsChange(const Rect& bounds) {
    /*if (mAnimatedImageState.mNativePtr != 0) {
        nSetBounds(mState.mNativePtr, bounds);
    }*/
}

void AnimatedImageDrawable::inflate(Resources& r,XmlPullParser&parser,const AttributeSet&atts, const Resources::Theme* theme){
    Drawable::inflate(r,parser,atts, theme);
    updateStateFromTypedArray(r, atts, theme, mSrcDensityOverride);
}

void AnimatedImageDrawable::updateStateFromTypedArray(Resources&r,const AttributeSet&atts,const Resources::Theme* theme,int srcDensityOverride){
    // AOSP obtainAttributes(r, theme, attrs, ...): resolving through the theme
    // lets ?attr values on <animated-image> resolve (the plain Context call
    // dropped the inflate theme).
    auto ta = Drawable::obtainAttributes(r, theme, atts, R::styleable::AnimatedImageDrawable);
    const int srcResId = ta->getResourceId(R::styleable::AnimatedImageDrawable_src, 0);
    if(srcResId != 0){
        // The id path decodes straight from the asset's zero-copy buffer
        // (the old resolve-to-path + string reopen is gone).
        if(true){
        Drawable* drawable = nullptr;
        /*const int repeatCount = mState->mRepeatCount;
        // Transfer the state of other to this one. other will be discarded.
        AnimatedImageDrawable* other = (AnimatedImageDrawable*) drawable;
        mState = other.mState;
        other.mState = null;
        mIntrinsicWidth =  other.mIntrinsicWidth;
        mIntrinsicHeight = other.mIntrinsicHeight;
        if (repeatCount != REPEAT_UNDEFINED) {
            this.setRepeatCount(repeatCount);
        }*/
        auto frmSequence = FrameSequence::create(r.getContext(),srcResId);
        if(frmSequence==nullptr)return;
        mAnimatedImageState->mFrameSequence.reset(frmSequence);
        
        mAnimatedImageState->mFrameCount = frmSequence->getFrameCount();
        mIntrinsicWidth = frmSequence->getWidth();
        mIntrinsicHeight= frmSequence->getHeight();
        mRepeatCount = frmSequence->getDefaultLoopCount();
        if(mRepeatCount<=0)
            mRepeatCount = REPEAT_UNDEFINED;
        this->mFrameSequenceState = frmSequence->createState();
        /*The state ctor runs before the frame sequence is known, so it leaves the pixel
          buffers null; (re)create them here. Idempotent — skipped if already allocated
          (e.g. the buffers created by the Context ctor or by newDrawable).*/
        if(mImage == nullptr){
            mImage = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, frmSequence->getWidth(), frmSequence->getHeight());
            mRenderImage = mImage;
            mDecodeImage = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, frmSequence->getWidth(), frmSequence->getHeight());
        }
        }
    }
    mAnimatedImageState->mAutoMirrored = ta->getBoolean(R::styleable::AnimatedImageDrawable_autoMirrored, false);
    const int repeatCount = ta->getInt(R::styleable::AnimatedImageDrawable_repeatCount, REPEAT_UNDEFINED);
    const bool autoStart = ta->getBoolean(R::styleable::AnimatedImageDrawable_autoStart, false);
    if(repeatCount!=REPEAT_UNDEFINED)
        setRepeatCount(repeatCount);
    if(autoStart && mFrameSequenceState){
        start();
    }
}

////////////////////////////////////////////////////////////////////////////////////////////////
AnimatedImageDrawable::AnimatedImageState::AnimatedImageState(){
    mAutoMirrored= false;
    mFrameCount  = 0;
    mRepeatCount = REPEAT_UNDEFINED;
    mAlpha       = 255;  // AOSP default: a decoded AnimatedImageDrawable is fully opaque; init so
                         // getAlpha() on a default-constructed instance is deterministic (not garbage).
    mChangingConfigurations = 0;
    mFrameSequence = nullptr;
}

AnimatedImageDrawable::AnimatedImageState::AnimatedImageState(const AnimatedImageState& state){
    mAutoMirrored = state.mAutoMirrored;
    mFrameCount = state.mFrameCount;
    mRepeatCount= state.mRepeatCount;
    mAlpha      = state.mAlpha;  // was missing — copying state lost the alpha
    mChangingConfigurations = state.mChangingConfigurations;
    // Shares the sequence refcount — see the member comment (the GC role).
    mFrameSequence = state.mFrameSequence;
}

AnimatedImageDrawable::AnimatedImageState::~AnimatedImageState(){
}

uint64_t AnimatedImageDrawable::AnimatedImageState::estimateMemoryBytes()const{
    if (mFrameSequence) {
        return (uint64_t)mFrameSequence->getWidth() * mFrameSequence->getHeight() * 4
                * mFrameSequence->getFrameCount();
    }
    return (uint64_t)sizeof(AnimatedImageState);
}

AnimatedImageDrawable* AnimatedImageDrawable::AnimatedImageState::newDrawable(){
    return new AnimatedImageDrawable(std::dynamic_pointer_cast<AnimatedImageState>(shared_from_this()));
}

int AnimatedImageDrawable::AnimatedImageState::getChangingConfigurations()const{
    return mChangingConfigurations;
}

void AnimatedImageDrawable::submitDecodeTask(int frameIndex, int prevFrame) {
    auto done = std::make_shared<std::promise<void>>();
    const std::shared_future<void> ready = done->get_future().share();
    mDecodeFuture = ready;
    {
        std::lock_guard<std::mutex> lock(sDecodeMutex);
        // Drop stale queued tasks of this instance (start()/restart() may have
        // invalidated their future without draining the queue): satisfy them
        // on drop so a waiter never blocks on a task that will not run.
        std::queue<DecodeTask> filteredQueue;
        while (!sDecodeQueue.empty()) {
            auto stale = sDecodeQueue.front();
            sDecodeQueue.pop();
            if (stale.instance != this) filteredQueue.push(stale);
            else stale.done->set_value();
        }
        std::swap(sDecodeQueue, filteredQueue);
        sDecodeQueue.push({this, frameIndex, prevFrame, done, ready});
    }
    sDecodeCV.notify_one();
}

void AnimatedImageDrawable::decodeWorker() {
#if HAVE_PRCTL
    prctl(PR_SET_NAME,"AniImageDecoder",0,0,0);
#elif HAVE_PTHREAD_SETNAME_NP
    pthread_setname_np(pthread_self(), "AniImageDecoder");
#endif
    while(true) {
        DecodeTask task;
        {
            std::unique_lock<std::mutex> lock(sDecodeMutex);
            // Bounded wait: the shutdown sentinel below flips sDecodeShutdown and
            // notify_all's, but the timeout is the belt-and-suspenders exit path —
            // the thread must never permanently reside in the cv's waiter set,
            // or the process-exit static destruction of sDecodeCV deadlocks
            // (glibc pthread_cond_destroy spins while waiters remain).
            sDecodeCV.wait_for(lock, std::chrono::milliseconds(200),
                               []{ return !sDecodeQueue.empty(); });
            if (sDecodeQueue.empty()) {
                if (sDecodeShutdown.load()) return;   // idle + shutdown: daemon exits
                continue;                             // spurious/timeout: re-park
            }
            task = sDecodeQueue.front();
            sDecodeQueue.pop();
            task.instance->mDecodeInProgress = true;
            task.instance->mRunningFuture = task.ready;
        }
        AnimatedImageDrawable* instance = task.instance;
        const int frameIndex = task.frameIndex;
        /*The decode thread is the SOLE caller of drawFrame(). prevFrame is supplied by
          the UI thread and equals the frame currently held in mDecodeImage, so delta
          decoding stays correct. mDecodedFrameDelay is read back by the UI thread under
          the same mutex when it copies the finished frame. Nothing here touches
          Choreographer/scheduleSelf/invalidateSelf (UI-thread-only APIs).*/
        if(instance->mFrameSequenceState && instance->mDecodeImage){
            std::lock_guard<std::mutex> lock(instance->mFrameSequenceMutex);
            instance->mDecodedFrameDelay = instance->mFrameSequenceState->drawFrame(
                frameIndex,
                (uint32_t*)instance->mDecodeImage->get_data(),
                instance->mDecodeImage->get_stride()>>2,
                task.prevFrame);
            instance->mDecodeImage->mark_dirty();
        }
        LOGV("%p decode frame %d completed cpuid=%d",instance,frameIndex,sched_getcpu());
        /*Clear the in-flight slot BEFORE signaling: the detach path grabs
          mRunningFuture under sDecodeMutex — once it observes it cleared, the
          worker no longer touches the instance; if it observed it set, the
          wait below returns only after this task's promise fires. Satisfying
          the task's OWN promise is exactly-once by construction (worker vs
          purge touch disjoint task sets).*/
        {
            std::lock_guard<std::mutex> lock(sDecodeMutex);
            instance->mDecodeInProgress = false;
            instance->mRunningFuture = std::shared_future<void>();
        }
        task.done->set_value();
    }
}

void AnimatedImageDrawable::stopDecodeWorker() {
    sDecodeShutdown.store(true);
    {
        std::lock_guard<std::mutex> lock(sDecodeMutex);
        sDecodeCV.notify_all();   // wake the parked worker now, not via the 200ms timeout
    }
    if (sDecodeThread.joinable()) sDecodeThread.join();
}

/*Process-exit reaping for the decode daemon. AOSP's AnimatedImageDrawable
  decodes on framework threads the JVM reclaims at process death (daemon
  threads never block exit); a raw C++ thread must be collected explicitly.
  Defined AFTER the sDecode* statics it touches: same-TU static destruction
  runs in REVERSE definition order, so this destructor runs FIRST — the
  thread is stopped and joined while sDecodeMutex/sDecodeCV/sDecodeThread are
  still alive. Without it, ~sDecodeCV (glibc pthread_cond_destroy) waits for
  the parked waiter forever: the main thread hangs in _dl_fini after the last
  test (full-suite exit hang, gdb: cond_destroy <-> cond_wait deadlock).*/
static struct DecodeThreadReaper {
    ~DecodeThreadReaper() {
        AnimatedImageDrawable::stopDecodeWorker();
    }
} sDecodeThreadReaper;


// DrawableInflater class-name registry (see drawable.h).
REGISTER_DRAWABLE(AnimatedImageDrawable, "animated-image")

}

