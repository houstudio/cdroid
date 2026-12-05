#include <widget/mediacontroller.h>
#include <widget/cdwindow.h>
#include <widget/progressbar.h>
#include <view/layoutinflater.h>
#include <view/gravity.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <cstdio>

namespace cdroid{
using namespace cdroid::internal;

DECLARE_WIDGET2(MediaController, "android.widget.MediaController");

MediaController::MediaController(Context*ctx)
    :MediaController(ctx,true){}

MediaController::MediaController(Context* context,const AttributeSet* attrs)
    :MediaController(context,attrs,0){}

MediaController::MediaController(Context* context,const AttributeSet* pAttrs,int defStyleAttr)
 :FrameLayout(context,pAttrs, defStyleAttr){
    // AOSP (context, attrs, defStyleAttr): the XML-flavored controller has no
    // floating window — show()/hide() are inert on it (the javadoc contract).
    mRoot = this;
    mUseFastForward = true;
    mFromXml = true;
    initListeners();
}

MediaController::MediaController(Context* context, bool useFastForward)
  :FrameLayout(context){
    // (AOSP also stores its own mContext; the base View ctor already did.)
    initListeners();   // AOSP field initializers run before the ctor body
    mUseFastForward = useFastForward;
    initFloatingWindowLayout();
    initFloatingWindow();
}

MediaController::~MediaController(){
    /* AOSP leans on GC for the PhoneWindow; C++ must tear it down. Detach
       `this` from the window FIRST — a Window is a ViewGroup whose dtor
       deletes its children, and this controller IS its content view. Then
       close(): the canonical synchronous teardown (removeWindow + posted
       delete-window/delete-AttachInfo — addWindow's AttachInfo is freed on
       that path; a raw removeWindow+delete leaked it). */
    if (mWindow != nullptr) {
        hide();
        mWindow->removeView(this);
        mWindow->close();
        mWindow = nullptr;
        mDecor = nullptr;
    }
}

/* The AOSP anonymous-class field initializers (MediaController.java:124-137,
   :225-248, :446-461, :574-580, :617-659, :691-714), gathered into one place
   and assigned before any ctor use of them. */
void MediaController::initListeners() {
    mBackCallback = [this]{ hide(); };   // AOSP OnBackInvokedCallback mBackCallback = this::hide

    mAttachStateListener.onViewAttachedToWindow = [this](View&){
        registerOnBackInvokedCallback();
    };
    mAttachStateListener.onViewDetachedFromWindow = [this](View&){
        unregisterOnBackInvokedCallback();
        /* The floating window can be torn down by an external path (the
           App-level zombie cleanup closes stale non-root windows). If ours
           is already gone from the WindowManager list it is dead or dying
           (posted delete pending): drop the raw mWindow/mDecor so hide()
           and the dtor never touch freed memory — the same detach Dialog::
           onDetachedFromWindow takes. Still listed = a normal detach (our
           own hide()/dtor path removes the view first): keep the pointer. */
        if (mWindow != nullptr) {
            std::vector<Window*> current;
            WindowManager::getInstance().getWindows(current);
            bool listed = false;
            for (Window* w : current)
                if (w == mWindow) { listed = true; break; }
            if (!listed) {
                mWindow = nullptr;
                mDecor = nullptr;
            }
        }
    };

    // This is called whenever mAnchor's layout bound changes (java:225-236).
    mLayoutChangeListener = [this](View&, int, int, int, int, int, int, int, int){
        updateFloatingWindowLayout();
        if (mShowing) {
            // AOSP mWindowManager.updateViewLayout(mDecor, mDecorLayoutParams)
            WindowManager::getInstance().moveWindow(mWindow,
                    mDecorLayoutParams.x, mDecorLayoutParams.y,
                    mDecorLayoutParams.width, mDecor->getMeasuredHeight());
        }
    };

    mTouchListener = [this](View&, MotionEvent& event)->bool{
        if (event.getAction() == MotionEvent::ACTION_DOWN) {
            if (mShowing) {
                hide();
            }
        }
        return false;
    };

    mPauseListener = [this](View&){
        doPauseResume();
        show(sDefaultTimeout);
    };

    mRewListener = [this](View&){
        int pos = mPlayer->getCurrentPosition();
        pos -= 5000; // milliseconds
        mPlayer->seekTo(pos);
        setProgress();

        show(sDefaultTimeout);
    };

    mFfwdListener = [this](View&){
        int pos = mPlayer->getCurrentPosition();
        pos += 15000; // milliseconds
        mPlayer->seekTo(pos);
        setProgress();

        show(sDefaultTimeout);
    };

    /* There are two scenarios that can trigger the seekbar listener to trigger:
       The first is the user using the touchpad to adjust the position of the
       seekbar's thumb. In this case onStartTrackingTouch is called followed by
       a number of onProgressChanged notifications, concluded by
       onStopTrackingTouch. We're setting the field "mDragging" to true for the
       duration of the dragging session to avoid jumps in the position in case
       of ongoing playback.
       The second scenario involves the user operating the scroll ball, in this
       case there WON'T BE onStartTrackingTouch/onStopTrackingTouch notifications,
       we will simply apply the updated position without suspending regular
       updates. (java:605-615) */
    mSeekListener.onStartTrackingTouch = [this](SeekBar&){
        show(3600000);

        mDragging = true;

        // By removing these pending progress messages we make sure
        // that a) we won't update the progress while the user adjusts
        // the seekbar and b) once the user is done dragging the thumb
        // we will post one of these messages to the queue again and
        // this ensures that there will be exactly one message queued up.
        removeCallbacks(mShowProgress);
    };
    mSeekListener.onProgressChanged = [this](SeekBar&, int progress, bool fromuser){
        if (!fromuser) {
            // We're not interested in programmatically generated changes to
            // the progress bar's position.
            return;
        }

        long duration = mPlayer->getDuration();
        long newposition = (duration * progress) / 1000L;
        mPlayer->seekTo( (int) newposition);
        if (mCurrentTime != nullptr)
            mCurrentTime->setText(stringForTime( (int) newposition));
    };
    mSeekListener.onStopTrackingTouch = [this](SeekBar&){
        mDragging = false;
        setProgress();
        updatePausePlay();
        show(sDefaultTimeout);

        // Ensure that progress is properly updated in the future,
        // the call to show() does not guarantee this because it is a
        // no-op if we are already showing.
        post(mShowProgress);
    };

    mFadeOut = [this]{ hide(); };

    mShowProgress = [this]{
        int pos = setProgress();
        if (!mDragging && mShowing && mPlayer->isPlaying()) {
            postDelayed(mShowProgress, 1000 - (pos % 1000));
        }
    };
}

void MediaController::onFinishInflate() {
    if (mRoot)
        initControllerView(mRoot);
}

void MediaController::initFloatingWindow() {
    /* AOSP gets the WINDOW_SERVICE WindowManager and a PhoneWindow whose
       decor is added/removed at show()/hide(). A CDROID Window registers
       itself with the WindowManager singleton at construction (it IS the
       decor), so "added" maps to sized+visible and "removed" to invisible —
       the Dialog satellite idiom. Zero geometry keeps it a no-op on screen
       until show() sizes it. */
    mWindow = new Window(mContext, 0, 0, 0, 0,
            WindowManager::LayoutParams::TYPE_APPLICATION_PANEL,
            /*themeWindowAnimations=*/false);   // the bare-window (popup) flavor
    mDecor = mWindow;
    // AOSP: the decor only reaches the screen when show() hands it to
    // WindowManager.addView — stay invisible until then.
    mWindow->setVisibility(View::INVISIBLE);
    mDecor->setOnTouchListener(mTouchListener);
    mDecor->addOnAttachStateChangeListener(mAttachStateListener);
    mWindow->addView(this);   // AOSP mWindow.setContentView(this)
    mWindow->setBackgroundResource(0);   // AOSP transparent window background

    // While the media controller is up, the volume control keys should
    // affect the media stream type — no audio stack in the port.

    setFocusable(true);
    setFocusableInTouchMode(true);
    setDescendantFocusability(ViewGroup::FOCUS_AFTER_DESCENDANTS);
    requestFocus();
}

// Allocate and initialize the static parts of mDecorLayoutParams. Must
// also call updateFloatingWindowLayout() to fill in the dynamic parts
// (y and width) before mDecorLayoutParams can be used.
void MediaController::initFloatingWindowLayout() {
    WindowManager::LayoutParams& p = mDecorLayoutParams;
    p.gravity = Gravity::TOP | Gravity::LEFT;
    p.height = LayoutParams::WRAP_CONTENT;
    p.x = 0;
    p.format = -3;   // PixelFormat.TRANSLUCENT
    p.type = WindowManager::LayoutParams::TYPE_APPLICATION_PANEL;
    p.flags |= WindowManager::LayoutParams::FLAG_ALT_FOCUSABLE_IM
            | WindowManager::LayoutParams::FLAG_NOT_TOUCH_MODAL
            | WindowManager::LayoutParams::FLAG_SPLIT_TOUCH;
    // p.token = null — the port has no window tokens
    p.windowAnimations = 0; // android.R.style.DropDownAnimationDown;
}

// Update the dynamic parts of mDecorLayoutParams
// Must be called with mAnchor != NULL.
void MediaController::updateFloatingWindowLayout() {
    /* The XML-flavored controller owns no floating window (AOSP would NPE on
       its null mDecor here; the javadoc keeps show()/hide() inert instead). */
    if (mDecor == nullptr || mAnchor == nullptr)
        return;

    int anchorPos[2] = {0, 0};
    mAnchor->getLocationOnScreen(anchorPos);

    // we need to know the size of the controller so we can properly position it
    // within its space
    mDecor->measure(MeasureSpec::makeMeasureSpec(mAnchor->getWidth(), MeasureSpec::AT_MOST),
            MeasureSpec::makeMeasureSpec(mAnchor->getHeight(), MeasureSpec::AT_MOST));

    WindowManager::LayoutParams& p = mDecorLayoutParams;
    p.width = mAnchor->getWidth();
    p.x = anchorPos[0] + (mAnchor->getWidth() - p.width) / 2;
    p.y = anchorPos[1] + mAnchor->getHeight() - mDecor->getMeasuredHeight();
    // p.token = mAnchor->getWindowToken(); — no window tokens in the port
}

void MediaController::setMediaPlayer(MediaPlayerControl* player) {
    mPlayer = player;
    updatePausePlay();
}

void MediaController::setAnchorView(View* view) {
    if (mAnchor != nullptr) {
        mAnchor->removeOnLayoutChangeListener(mLayoutChangeListener);
    }
    mAnchor = view;
    if (mAnchor) {
        mAnchor->addOnLayoutChangeListener(mLayoutChangeListener);
    }

    FrameLayout::LayoutParams* frameParams = new FrameLayout::LayoutParams(
            ViewGroup::LayoutParams::MATCH_PARENT,
            ViewGroup::LayoutParams::MATCH_PARENT
    );

    removeAllViews();
    View* v = makeControllerView();
    addView(v, frameParams);
}

View* MediaController::makeControllerView() {
    LayoutInflater* inflate = LayoutInflater::from(mContext);
    mRoot = inflate->inflate(cdroid::internal::R::layout::media_controller, nullptr);

    initControllerView(mRoot);

    return mRoot;
}

void MediaController::initControllerView(View* v) {
    mPlayDescription = mContext->getString(R::string::lockscreen_transport_play_description);
    mPauseDescription = mContext->getString(R::string::lockscreen_transport_pause_description);
    mPauseButton = (ImageButton*)v->findViewById(R::id::pause);
    if (mPauseButton) {
        mPauseButton->requestFocus();
        mPauseButton->setOnClickListener(mPauseListener);
    }

    mFfwdButton = (ImageButton*)v->findViewById(R::id::ffwd);
    if (mFfwdButton) {
        mFfwdButton->setOnClickListener(mFfwdListener);
        if (!mFromXml) {
            mFfwdButton->setVisibility(mUseFastForward ? View::VISIBLE : View::GONE);
        }
    }

    mRewButton = (ImageButton*)v->findViewById(R::id::rew);
    if (mRewButton) {
        mRewButton->setOnClickListener(mRewListener);
        if (!mFromXml) {
            mRewButton->setVisibility(mUseFastForward ? View::VISIBLE : View::GONE);
        }
    }

    // By default these are hidden. They will be enabled when setPrevNextListeners() is called
    mNextButton = (ImageButton*)v->findViewById(R::id::next);
    if (mNextButton && !mFromXml && !mListenersSet) {
        mNextButton->setVisibility(View::GONE);
    }
    mPrevButton = (ImageButton*)v->findViewById(R::id::prev);
    if (mPrevButton && !mFromXml && !mListenersSet) {
        mPrevButton->setVisibility(View::GONE);
    }

    mProgress = (ProgressBar*)v->findViewById(R::id::mediacontroller_progress);
    if (mProgress) {
        if (dynamic_cast<SeekBar*>(mProgress)) {
            SeekBar* seeker = (SeekBar*) mProgress;
            seeker->setOnSeekBarChangeListener(mSeekListener);
        }
        mProgress->setMax(1000);
    }

    mEndTime = (TextView*)v->findViewById(R::id::time);
    mCurrentTime = (TextView*)v->findViewById(R::id::time_current);
    mFormatBuilder.clear();   // AOSP news the StringBuilder/Formatter pair here

    installPrevNextListeners();
}

void MediaController::show() {
    show(sDefaultTimeout);
}

// Disable pause or seek buttons if the stream cannot be paused or seeked.
// This requires the control interface to be a MediaPlayerControlExt
void MediaController::disableUnsupportedButtons() {
    /* AOSP wraps the interface calls in try/catch (IncompatibleClassChangeError
       for pre-Honeycomb MediaPlayerControl impls) — a Java binary-compat
       concern with no C++ equivalent; the calls are direct. */
    if (mPauseButton && !mPlayer->canPause()) {
        mPauseButton->setEnabled(false);
    }
    if (mRewButton && !mPlayer->canSeekBackward()) {
        mRewButton->setEnabled(false);
    }
    if (mFfwdButton && !mPlayer->canSeekForward()) {
        mFfwdButton->setEnabled(false);
    }
    // TODO What we really should do is add a canSeek to the MediaPlayerControl interface;
    // this scheme can break the case when applications want to allow seek through the
    // progress bar but disable forward/backward buttons.
    //
    // However, currently the flags SEEK_BACKWARD_AVAILABLE, SEEK_FORWARD_AVAILABLE,
    // and SEEK_AVAILABLE are all (un)set together; as such the aforementioned issue
    // shouldn't arise in existing applications.
    if (mProgress && !mPlayer->canSeekBackward() && !mPlayer->canSeekForward()) {
        mProgress->setEnabled(false);
    }
}

void MediaController::show(int timeout) {
    if (!mShowing && mAnchor) {
        setProgress();
        if (mPauseButton) {
            mPauseButton->requestFocus();
        }
        disableUnsupportedButtons();
        updateFloatingWindowLayout();
        /* AOSP mWindowManager.addView(mDecor, mDecorLayoutParams): place AND
           size the window from the params. p.height stays WRAP_CONTENT (the
           AOSP WM resolves it) — the measured height from
           updateFloatingWindowLayout is what show() installs. The computed
           flags must ALSO land on the decor Window's own attributes (the
           dispatcher reads getAttributes().flags — the invokePopup note). */
        WindowManager::getInstance().moveWindow(mWindow,
                mDecorLayoutParams.x, mDecorLayoutParams.y,
                mDecorLayoutParams.width, mDecor->getMeasuredHeight());
        mWindow->setFlags(mDecorLayoutParams.flags,
                WindowManager::LayoutParams::FLAG_ALT_FOCUSABLE_IM
                | WindowManager::LayoutParams::FLAG_NOT_TOUCH_MODAL
                | WindowManager::LayoutParams::FLAG_SPLIT_TOUCH);
        mWindow->setVisibility(View::VISIBLE);
        mShowing = true;
    }
    updatePausePlay();

    // cause the progress bar to be updated even if mShowing
    // was already true.  This happens, for example, if we're
    // paused with the progress bar showing the user hits play.
    post(mShowProgress);

    /* AOSP also gates on !mAccessibilityManager.isTouchExplorationEnabled()
       (always keep the timeout — the port has no AccessibilityManager). */
    if (timeout != 0) {
        removeCallbacks(mFadeOut);
        postDelayed(mFadeOut, timeout);
    }
    registerOnBackInvokedCallback();
}

bool MediaController::isShowing()const{
    return mShowing;
}

void MediaController::hide() {
    if (mAnchor == nullptr)
        return;
    if (mShowing) {
        /* AOSP mWindowManager.removeView(mDecor) (guarded against
           "already removed") — the persistent-window mapping is to go
           invisible; show() sizes + re-shows the same window. */
        removeCallbacks(mShowProgress);
        mWindow->setVisibility(View::INVISIBLE);
        mShowing = false;
        unregisterOnBackInvokedCallback();
    }
}

std::string MediaController::stringForTime(int timeMs) {
    int totalSeconds = timeMs / 1000;

    int seconds = totalSeconds % 60;
    int minutes = (totalSeconds / 60) % 60;
    int hours   = totalSeconds / 3600;

    char buffer[16];
    if (hours > 0) {
        snprintf(buffer, sizeof(buffer), "%d:%02d:%02d", hours, minutes, seconds);
    } else {
        snprintf(buffer, sizeof(buffer), "%02d:%02d", minutes, seconds);
    }
    mFormatBuilder = buffer;   // AOSP reuses mFormatBuilder/mFormatter
    return mFormatBuilder;
}

int MediaController::setProgress() {
    if (mPlayer == nullptr || mDragging) {
        return 0;
    }
    const int position = mPlayer->getCurrentPosition();
    const int duration = mPlayer->getDuration();
    if (mProgress) {
        if (duration > 0) {
            // use long to avoid overflow
            const long pos = 1000L * position / duration;
            mProgress->setProgress( (int) pos);
        }
        int percent = mPlayer->getBufferPercentage();
        mProgress->setSecondaryProgress(percent * 10);
    }
    if (mEndTime)
        mEndTime->setText(stringForTime(duration));
    if (mCurrentTime)
        mCurrentTime->setText(stringForTime(position));
    return position;
}

bool MediaController::onTouchEvent(MotionEvent& event) {
    switch (event.getAction()) {
    case MotionEvent::ACTION_DOWN:
         show(0); // show until hide is called
         break;
    case MotionEvent::ACTION_UP:
         show(sDefaultTimeout); // start timeout
          break;
    case MotionEvent::ACTION_CANCEL:
          hide();
          break;
    default:
          break;
    }
    return true;
}

bool MediaController::onTrackballEvent(MotionEvent& ev) {
    show(sDefaultTimeout);
    return false;
}

bool MediaController::dispatchKeyEvent(KeyEvent& event) {
    const int keyCode = event.getKeyCode();
    bool uniqueDown = event.getRepeatCount() == 0
            && event.getAction() == KeyEvent::ACTION_DOWN;
    if (keyCode ==  KeyEvent::KEYCODE_HEADSETHOOK
            || keyCode == KeyEvent::KEYCODE_MEDIA_PLAY_PAUSE
            || keyCode == KeyEvent::KEYCODE_SPACE) {
        if (uniqueDown) {
            doPauseResume();
            show(sDefaultTimeout);
            if (mPauseButton) {
                mPauseButton->requestFocus();
            }
        }
        return true;
    } else if (keyCode == KeyEvent::KEYCODE_MEDIA_PLAY) {
        if (uniqueDown && !mPlayer->isPlaying()) {
            mPlayer->start();
            updatePausePlay();
            show(sDefaultTimeout);
        }
        return true;
    } else if (keyCode ==KeyEvent::KEYCODE_MEDIA_STOP
            || keyCode == KeyEvent::KEYCODE_MEDIA_PAUSE) {
        if (uniqueDown && mPlayer->isPlaying()) {
            mPlayer->pause();
            updatePausePlay();
            show(sDefaultTimeout);
        }
        return true;
    } else if (keyCode == KeyEvent::KEYCODE_VOLUME_DOWN
            || keyCode == KeyEvent::KEYCODE_VOLUME_UP
            || keyCode == KeyEvent::KEYCODE_VOLUME_MUTE
            || keyCode == KeyEvent::KEYCODE_CAMERA) {
        // don't show the controls for volume adjustment
        return FrameLayout::dispatchKeyEvent(event);
    } else if (keyCode == KeyEvent::KEYCODE_BACK || keyCode == KeyEvent::KEYCODE_MENU) {
        if (uniqueDown) {
            hide();
        }
        return true;
    }

    show(sDefaultTimeout);
    return FrameLayout::dispatchKeyEvent(event);
}

void MediaController::updatePausePlay() {
    if (mRoot == nullptr || mPauseButton == nullptr)
        return;

    if (mPlayer->isPlaying()) {
        mPauseButton->setImageResource(R::drawable::ic_media_pause);
        mPauseButton->setContentDescription(mPauseDescription);
    } else {
        mPauseButton->setImageResource(R::drawable::ic_media_play);
        mPauseButton->setContentDescription(mPlayDescription);
    }
}

void MediaController::doPauseResume() {
    if (mPlayer->isPlaying()) {
        mPlayer->pause();
    } else {
        mPlayer->start();
    }
    updatePausePlay();
}

void MediaController::setEnabled(bool enabled) {
    if (mPauseButton) mPauseButton->setEnabled(enabled);
    if (mFfwdButton) mFfwdButton->setEnabled(enabled);
    if (mRewButton) mRewButton->setEnabled(enabled);
    if (mNextButton) mNextButton->setEnabled(enabled && mNextListener != nullptr);
    if (mPrevButton) mPrevButton->setEnabled(enabled && mPrevListener != nullptr);
    if (mProgress) mProgress->setEnabled(enabled);
    disableUnsupportedButtons();
    FrameLayout::setEnabled(enabled);
}

void MediaController::installPrevNextListeners() {
    if (mNextButton) {
        mNextButton->setOnClickListener(mNextListener);
        mNextButton->setEnabled(mNextListener != nullptr);
    }

    if (mPrevButton) {
        mPrevButton->setOnClickListener(mPrevListener);
        mPrevButton->setEnabled(mPrevListener != nullptr);
    }
}

void MediaController::setPrevNextListeners(const OnClickListener& next,const OnClickListener& prev) {
    mNextListener = next;
    mPrevListener = prev;
    mListenersSet = true;

    if (mRoot != nullptr) {
        installPrevNextListeners();
        if (mNextButton && !mFromXml) {
            mNextButton->setVisibility(View::VISIBLE);
        }
        if (mPrevButton && !mFromXml) {
            mPrevButton->setVisibility(View::VISIBLE);
        }
    }
}

void MediaController::unregisterOnBackInvokedCallback() {
    if (!mBackCallbackRegistered) {
        return;
    }
    /* AOSP unregisters mBackCallback through the decor's ViewRootImpl
       OnBackInvokedDispatcher (predictive back, android-13+) — the dispatcher
       is not ported; only the flag bookkeeping keeps the AOSP structure. */
    mBackCallbackRegistered = false;
}

void MediaController::registerOnBackInvokedCallback() {
    if (mBackCallbackRegistered) {
        return;
    }
    /* AOSP registers mBackCallback on the decor's OnBackInvokedDispatcher when
       predictive back is enabled — not ported, so never registers (BACK
       reaches the window's default handling instead). */
}

std::string MediaController::getAccessibilityClassName()const{  // AOSP MediaController.getAccessibilityClassName
    return "MediaController";
}

}/*endof namespace*/
