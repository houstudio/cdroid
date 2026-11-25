#ifndef __MEDIA_CONTROLLER_H__
#define __MEDIA_CONTROLLER_H__
#include <core/cdroidefs.h>
#include <widget/framelayout.h>
#include <widget/textview.h>
#include <widget/imagebutton.h>
#include <widget/seekbar.h>
#include <core/windowmanager.h>

namespace cdroid{
class CDROID_PUBLIC_API MediaController :public FrameLayout{
public:
    std::string getAccessibilityClassName()const override;
    /* AOSP MediaController.MediaPlayerControl (MediaController.java:772-790):
       an app-implemented player handle. The controller BORROWS it — never
       freed here; null maps to AOSP's null mPlayer (early returns / NPEs). */
    class CDROID_PUBLIC_API MediaPlayerControl {
    public:
        virtual void    start()=0;
        virtual void    pause()=0;
        virtual int     getDuration()=0;
        virtual int     getCurrentPosition()=0;
        virtual void    seekTo(int pos)=0;
        virtual bool    isPlaying()=0;
        virtual int     getBufferPercentage()=0;
        virtual bool    canPause()=0;
        virtual bool    canSeekBackward()=0;
        virtual bool    canSeekForward()=0;
        /** Get the audio session id for the player used by this VideoView. This can be used to
         * apply audio effects to the audio track of a video.
         * @return The audio session, or 0 if there was an error.*/
        virtual int     getAudioSessionId()=0;
        virtual ~MediaPlayerControl()=default;
    };
private:
    static constexpr int sDefaultTimeout = 3000;
    /* In-class defaults mirror Java's field zero-init (null/false) — the
       ctor-time updatePausePlay path guards on these BEFORE inflation wires
       the real views, and uninitialized garbage defeated the guards. */
    MediaPlayerControl* mPlayer = nullptr;
    View* mAnchor = nullptr;
    View* mRoot = nullptr;
    Window* mWindow = nullptr;       // AOSP PhoneWindow; a CDROID Window IS decor+content
    View* mDecor = nullptr;          // == mWindow (the decor face AOSP separates out)
    WindowManager::LayoutParams mDecorLayoutParams;
    ProgressBar* mProgress = nullptr;
    TextView* mEndTime = nullptr;
    TextView* mCurrentTime = nullptr;
    bool mShowing = false;
    bool mDragging = false;
    bool mUseFastForward = false;
    bool mFromXml = false;
    bool mListenersSet = false;
    OnClickListener mNextListener, mPrevListener;
    std::string mFormatBuilder;      // AOSP StringBuilder scratch (stringForTime)
    ImageButton* mPauseButton = nullptr;
    ImageButton* mFfwdButton = nullptr;
    ImageButton* mRewButton = nullptr;
    ImageButton* mNextButton = nullptr;
    ImageButton* mPrevButton = nullptr;
    std::string mPlayDescription;
    std::string mPauseDescription;
    bool mBackCallbackRegistered = false;
    /* AOSP field-initialized anonymous classes (MediaController.java:124-137,
       :225-248, :446-461, :574-714) — assigned once in initListeners(). */
    Runnable mBackCallback;          // AOSP OnBackInvokedCallback = this::hide
    View::OnAttachStateChangeListener mAttachStateListener;
    OnLayoutChangeListener mLayoutChangeListener;
    OnTouchListener mTouchListener;
    OnClickListener mPauseListener;
    OnClickListener mRewListener;
    OnClickListener mFfwdListener;
    SeekBar::OnSeekBarChangeListener mSeekListener;
    Runnable mFadeOut;
    Runnable mShowProgress;
private:
    void initListeners();            // the AOSP field-initializer block
    void initFloatingWindow();
    void initFloatingWindowLayout();
    void updateFloatingWindowLayout();
    void initControllerView(View* v);
    void disableUnsupportedButtons();
    std::string stringForTime(int timeMs);
    int setProgress();
    void updatePausePlay();
    void doPauseResume();
    void installPrevNextListeners();
    void unregisterOnBackInvokedCallback();
    void registerOnBackInvokedCallback();
protected:
    View* makeControllerView();
public:
    MediaController(Context*ctx);   // AOSP MediaController(Context) -> (context, true)
    MediaController(Context* context,const AttributeSet* attrs);
    MediaController(Context* context,const AttributeSet* attrs,int defStyleAttr);
    MediaController(Context* context, bool useFastForward);
    ~MediaController()override;
    void onFinishInflate()override;
    void setMediaPlayer(MediaPlayerControl* player);
    void setAnchorView(View* view);
    void show();
    void show(int timeout);
    bool isShowing()const;
    void hide();
    bool onTouchEvent(MotionEvent& event)override;
    bool onTrackballEvent(MotionEvent& ev)override;
    bool dispatchKeyEvent(KeyEvent& event)override;
    void setEnabled(bool enabled)override;
    void setPrevNextListeners(const OnClickListener& next,const OnClickListener& prev);
};
}/*endof namespace*/
#endif//__MEDIA_CONTROLLER_H__
