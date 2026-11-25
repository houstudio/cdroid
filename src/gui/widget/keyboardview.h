#ifndef __KEYBOARD_VIEW_H__
#define __KEYBOARD_VIEW_H__
#include <core/cdroidefs.h>

#include <widget/edittext.h>
#include <vector>
#include <map>
#include <memory>
#include <core/keyboard.h>
#include <core/handler.h>
#include <widget/explorebytouchhelper.h>

namespace cdroid{

class PopupWindow;

class CDROID_PUBLIC_API KeyboardView:public View{
public:
    class CDROID_PUBLIC_API  OnKeyboardActionListener {
    public:
        /**Called when the user presses a key. This is sent before the {@link #onKey} is called.
         * For keys that repeat, this is only called once.
         * @param primaryCode the unicode of the key being pressed. If the touch is not on a valid
         * key, the value will be zero.*/
        std::function<void(int primaryCode)>onPress;

        /**Called when the user releases a key. This is sent after the {@link #onKey} is called.
         * For keys that repeat, this is only called once.
         * @param primaryCode the code of the key that was released */
        std::function<void(int primaryCode)>onRelease;

        /**Send a key press to the listener.
         * @param primaryCode this is the key that was pressed
         * @param keyCodes the codes for all the possible alternative keys
         * with the primary code being the first. If the primary key code is
         * a single character such as an alphabet or number or symbol, the alternatives
         * will include other characters that may be on the same key or adjacent keys.
         * These codes are useful to correct for accidental presses of a key adjacent to
         * the intended key.*/
        std::function<void(int primaryCode,const std::vector<int>&keyCodes)>onKey;

        /* Sends a sequence of characters to the listener.
         * @param text the sequence of characters to be displayed. */
        std::function<void(std::string&text)>onText;

        /* Container-level long-press interception: consulted BEFORE the
         * popupCharacters mini-keyboard path, so a host (the IME opening the
         * input-method picker from the globe/space keys) can consume a long
         * press even when the key declares no popup of its own. AOSP hosts
         * do this by overriding the protected onLongPress in a subclass;
         * CDROID's IMEWindow owns the KeyboardView, so the seam is a
         * listener instead. Return true when consumed (the key is then
         * aborted, like a popup long-press). */
        std::function<bool(int primaryCode)>onKeyLongPress;

        /* Called when the user quickly moves the finger from right to left. */
        std::function<void()>swipeLeft;

        /* Called when the user quickly moves the finger from left to right. */
        std::function<void()>swipeRight;

        /* Called when the user quickly moves the finger from up to down. */
        std::function<void()>swipeDown;

        /* Called when the user quickly moves the finger from down to up. */
        std::function<void()>swipeUp;
    };
private:
    class KeyboardViewTouchHelper;
    static constexpr int NOT_A_KEY = -1;
    static constexpr int MSG_SHOW_PREVIEW = 1;
    static constexpr int MSG_REMOVE_PREVIEW = 2;
    static constexpr int MSG_REPEAT = 3;
    static constexpr int MSG_LONGPRESS = 4;

    static constexpr int DELAY_BEFORE_PREVIEW= 0;
    static constexpr int DELAY_AFTER_PREVIEW = 70;
    static constexpr int DEBOUNCE_TIME   = 70;
    static constexpr int REPEAT_INTERVAL = 50;
    static constexpr int REPEAT_START_DELAY = 400;
    static constexpr int LONGPRESS_TIMEOUT  = 400; /* AOSP ViewConfiguration.getLongPressTimeout() */
    static constexpr int MAX_NEARBY_KEYS = 12;
    static constexpr int MULTITAP_INTERVAL =800;

    class CDROID_PUBLIC_API SwipeTracker{
    protected:
        static constexpr int NUM_PAST =4 ;
        static constexpr int LONGEST_PAST_TIME = 200;
        float mPastX[NUM_PAST];
        float mPastY[NUM_PAST];
        int64_t mPastTime[NUM_PAST]; 
        float mXVelocity;
        float mYVelocity;
    public:
        void clear();
        void addMovement(MotionEvent&ev);
        void addPoint(float x,float y,int64_t time);
        void computeCurrentVelocity(int units);
        void computeCurrentVelocity(int units,float maxVelocity);
        float getXVelocity()const;
        float getYVelocity()const;
    };
 
    Keyboard* mKeyboard;
    int  mCurrentKeyIndex = NOT_A_KEY;
    int  mLabelTextSize;
    int  mKeyTextSize;
    int  mKeyTextColor;
    float mShadowRadius;
    int  mShadowColor;
    float mBackgroundDimAmount;

    TextView* mPreviewText;
    //PopupWindow mPreviewPopup;
    int  mPreviewTextSizeLarge;
    int  mPreviewOffset;
    int  mPreviewHeight;
    int  mCoordinates[2];
    View* mPopupParent;
    int  mMiniKeyboardOffsetX;
    int  mMiniKeyboardOffsetY;
    /* The popup-keyboard container layout (AOSP android:popupKeyboard). Empty
     * => no long-press popup. Inflated by onLongPress to host the mini keyboard. */
    int mPopupLayout = 0;
    /* Drives the delayed long-press (AOSP used a Handler; CDROID's Handler is
     * now usable, so we use it faithfully instead of the Runnable workaround). */
    Handler* mHandler = nullptr;
    /* Long-press mini-keyboard state (AOSP KeyboardView: mPopupKeyboard hosts
     * the popup, mMiniKeyboardContainer is the inflated popup layout, mMiniKeyboard
     * is the embedded KeyboardView, mMiniKeyboardCache reuses them per key). */
    PopupWindow* mPopupKeyboard = nullptr;
    View* mMiniKeyboardContainer = nullptr;
    KeyboardView* mMiniKeyboard = nullptr;
    /* Keyed by the key's popupCharacters STRING, not the Key*: setKeyboard
     * (layout switch / 123-ABC) frees the old Keyboard and all its Keys, so
     * Key*-keyed entries dangled -- freed-address reuse could false-hit and
     * show a stale popup for a different key (a cached German "ßš" popping on
     * the French s). The string key also lets identical popups (the German
     * and French e both declare "éèêë") share one cached container. */
    std::map<std::string, View*> mMiniKeyboardCache;
    std::vector<Keyboard::Key*>mKeys;
    /* u16: pool-native, per-flip zero transcode - case-adjusted label/hint
     * per key, parallel to mKeys (same indices). Rebuilt on setKeyboard /
     * setShifted / setImeAction, the only doors that morph key text; onDraw
     * then matches keys to text with no utf8<->utf16 traffic at all. */
    std::vector<std::u16string> mKeyLabels;
    std::vector<std::u16string> mKeyHints;
    OnKeyboardActionListener mKeyboardActionListener;
    int  mVerticalCorrection;
    int  mProximityThreshold;

    bool mMiniKeyboardOnScreen=false;
    bool mPreviewCentered = false;
    bool mShowPreview = true;
    bool mShowTouchPoints = true;
    
    bool mAbortKey=false;
    bool mPossiblePoly = false;
    bool mDisambiguateSwipe = false;
    bool mProximityCorrectOn = false;
    
    bool mInMultiTap=false;
    bool mKeyboardChanged=false;
    bool mInLongPress = false;
    
    int  mPopupPreviewX;
    int  mPopupPreviewY;

    int  mLastX;
    int  mLastY;
    int  mStartX;
    int  mStartY;


    Paint mPaint;
    Rect mPadding;

    int64_t mDownTime;
    int64_t mLastMoveTime;
    int  mLastKey;
    int  mLastCodeX;
    int  mLastCodeY;
    int  mCurrentKey = NOT_A_KEY;
    int  mDownKey = NOT_A_KEY;
    int64_t mLastKeyTime;
    int64_t mCurrentKeyTime;

    std::vector<int>  mKeyIndices;
    int  mPopupX;
    int  mPopupY;
    int  mRepeatKeyIndex = NOT_A_KEY;
    Keyboard::Key* mInvalidatedKey;
    Rect mClipRegion;
    //SwipeTracker *mSwipeTracker;
    int  mSwipeThreshold;

    // Variables for dealing with multiple pointers
    int  mOldPointerCount = 1;
    float mOldPointerX;
    float mOldPointerY;

    Drawable* mKeyBackground;
    std::vector<int> mDistances;//[MAX_NEARBY_KEYS];

    // For multi-tap
    int  mLastSentIndex;
    int  mTapCount;
    int64_t mLastTapTime;
    Rect mDirtyRect;

    /* Exposes the keys as virtual a11y views (see KeyboardViewTouchHelper). */
    std::shared_ptr<KeyboardViewTouchHelper> mTouchHelper;
private:
    void init();
    std::string adjustCase(const std::string& label);
    void rebuildKeyLabelCache();
    void computeProximityThreshold(Keyboard* keyboard);
    std::string getPreviewText(Keyboard::Key* key);
    void showPreview(int keyIndex);
    void showKey(int keyIndex);
    int  getKeyIndices(int x, int y, std::vector<int>* allKeys);
    void detectAndSendKey(int index, int x, int y, long eventTime);
    bool openPopupIfRequired();
    bool onModifiedTouchEvent(MotionEvent& me, bool possiblePoly);
    bool repeatKey();
    void resetMultiTap();
    void checkMultiTap(int64_t eventTime, int keyIndex);
    void dismissPopupKeyboard();
protected:
    bool onLongPress(Keyboard::Key* popupKey);
public:
    KeyboardView(Context*ctx);   // AOSP KeyboardView(Context)
    KeyboardView(Context*context,const AttributeSet*atts);
    KeyboardView(Context*context,const AttributeSet* attrs,int defStyleAttr);
    KeyboardView(Context*context,const AttributeSet* attrs,int defStyleAttr,int defStyleRes);
    ~KeyboardView()override;
    void setOnKeyboardActionListener(const OnKeyboardActionListener& listener);
    Keyboard*getKeyboard();
    void setKeyboard(Keyboard*k);
    /* True while the long-press accent popup is on screen. Lets the IME tell a
     * popup accent selection (which should commit) from a normal key press. */
    bool isMiniKeyboardOnScreen()const{ return mMiniKeyboardOnScreen; }
    bool setShifted(bool shifted);
    bool isShifted()const;
    void setPreviewEnabled(bool previewEnabled);
    bool isPreviewEnabled()const;
    void setVerticalCorrection(int verticalOffset);
    void setPopupParent(View* v);
    void setPopupOffset(int x, int y);
    /* Override the long-press accent popup's container layout (the window that
     * hosts the mini KeyboardView). The active InputMethod's getKeyboardLayout
     * (POPUP) feeds this so a product can customize the popup appearance. 0
     * keeps the layout declared via android:popupLayout. */
    void setPopupLayout(int popupLayoutResId);
    /* AOSP keyboards relabel the enter key with the focused editor's IME action
     * (Go/Search/Send/Next/Done/Previous). 0 restores the plain return icon. */
    void setImeAction(int actionId);
    void setProximityCorrectionEnabled(bool enabled);
    bool isProximityCorrectionEnabled()const;
    void onClick(View&v);
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    void onSizeChanged(int w, int h, int oldw, int oldh)override;
    void onDraw(Canvas& canvas)override;
    void invalidateAllKeys();
    void invalidateKey(int keyIndex);
    bool onHoverEvent(MotionEvent& event)override;
    bool onTouchEvent(MotionEvent& me)override;
    void closing();
    void onDetachedFromWindow()override;
};

/**
 * Exposes the keyboard's keys as a virtual view hierarchy for accessibility.
 * AOSP KeyboardView leaves this as a TODO ("We need to implement
 * AccessibilityNodeProvider for this view"); implemented here with the same
 * ExploreByTouchHelper pattern SimpleMonthView uses. The virtual view id is
 * the key index in the current keyboard.
 */
class CDROID_PUBLIC_API KeyboardView::KeyboardViewTouchHelper:public ExploreByTouchHelper {
private:
    KeyboardView* mHost;
    Rect mTempRect;

    /**
     * Generates a description for a given key: its label when it has one,
     * its output text otherwise, else the keycode name (delete/enter/...).
     */
    std::string getKeyDescription(int virtualViewId);
protected:
    int getVirtualViewAt(float x, float y)override;
    void getVisibleVirtualViews(std::vector<int>& virtualViewIds)override;
    void onPopulateEventForVirtualView(int virtualViewId, AccessibilityEvent& event)override;
    void onPopulateNodeForVirtualView(int virtualViewId, AccessibilityNodeInfo& node)override;
    bool onPerformActionForVirtualView(int virtualViewId, int action, Bundle* arguments)override;
public:
    KeyboardViewTouchHelper(KeyboardView* host);
};
}//namespace
#endif
