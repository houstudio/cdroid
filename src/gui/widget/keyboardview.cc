#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (internal_R.h is this TU's first cdroid header)
#include <widget/internal_R.h>
#include <core/context.h>
#include <core/systemclock.h>
#include <widget/keyboardview.h>
#include <widget/editorinfo.h>
#include <core/cdroidefs.h>   // CDROID_PUBLIC_API (framework_styleable.h is this TU's first cdroid header)
#include <widget/framework_styleable.h>
#include <text/textutils.h>
#include <text/character.h>
#include <porting/cdlog.h>
#include <widget/popupwindow.h>
#include <view/layoutinflater.h>
#include <view/gravity.h>
#include <fstream>
#include <cstring>
#include <climits>
#include <functional>
#include <float.h>
#if (__cplusplus >= 201703L)&&__has_include(<execution>)
#include <execution>
#endif

namespace cdroid{
using namespace cdroid::internal;

DECLARE_WIDGET2(KeyboardView, "android.inputmethodservice.KeyboardView");

KeyboardView::KeyboardView(Context*ctx)
    :KeyboardView(ctx,nullptr){}

// AOSP ctor chain: the 2-arg form supplies keyboardViewStyle so the theme's
// Widget.*.KeyboardView style (keyBackground/keyTextSize/background/...) applies;
// the 3-arg form adds defStyleRes=0; only the 4-arg form does real work.
KeyboardView::KeyboardView(Context*ctx,const AttributeSet* atts)
    :KeyboardView(ctx,atts, R::attr::keyboardViewStyle){}

KeyboardView::KeyboardView(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr)
    :KeyboardView(ctx,pAttrs,defStyleAttr,0){}

KeyboardView::KeyboardView(Context*ctx,const AttributeSet* pAttrs,int defStyleAttr,int defStyleRes)
  :View(ctx,pAttrs, defStyleAttr, defStyleRes){
    init();
    auto ta = ctx->obtainStyledAttributes(pAttrs, R::styleable::KeyboardView, defStyleAttr, defStyleRes);
    Drawable *dr = ta->getDrawable(R::styleable::KeyboardView_keyBackground);
    mKeyBackground = dr ? dr:new ColorDrawable(0xFF889988);
    // AOSP KeyboardView ctor: mKeyBackground.getPadding(mPadding) — the 9-patch
    // key background's padding insets labels/icons; the classic keyboard's
    // visual key separation lives in the 9-patch's transparent border.
    mKeyBackground->getPadding(mPadding);
    mVerticalCorrection= ta->getDimensionPixelOffset(R::styleable::KeyboardView_verticalCorrection,0);
    mPreviewOffset     = ta->getDimensionPixelOffset(R::styleable::KeyboardView_keyPreviewOffset,0);
    mPreviewHeight     = ta->getDimensionPixelOffset(R::styleable::KeyboardView_keyPreviewHeight,0);
    mKeyTextSize       = ta->getDimensionPixelOffset(R::styleable::KeyboardView_keyTextSize,20);
    mKeyTextColor      = ta->getColor(R::styleable::KeyboardView_keyTextColor,0xFF000000);
    mLabelTextSize     = ta->getDimensionPixelOffset(R::styleable::KeyboardView_labelTextSize,20);
    mPopupLayout       = ta->getResourceId(R::styleable::KeyboardView_popupLayout, 0);
    mPaint.setTextSize(mLabelTextSize);
    mPaint.setTextAlign(Paint::Align::CENTER);
    resetMultiTap();
}

void KeyboardView::init(){
    mLabelTextSize= 20;
    mKeyTextSize  = 28;
    mKeyTextColor = 0xFFFFFFFF;
    mInMultiTap   = false;
    mShowPreview  = false;
    // Expose the keys as virtual a11y views (AOSP KeyboardView TODOs this).
    mTouchHelper = std::make_shared<KeyboardViewTouchHelper>(this);
    setAccessibilityDelegate(mTouchHelper);
    // KeyboardView renders entirely in onDraw (no background drawable, children
    // are drawn manually). Make sure the draw path invokes onDraw instead of
    // taking the WILL_NOT_DRAW / PFLAG_SKIP_DRAW fast path that would skip it.
    setWillNotDraw(false);

    mKeyboard      = nullptr;
    mInvalidatedKey= nullptr;
    mKeyBackground = nullptr;
    //mSwipeTracker= nullptr;

    mVerticalCorrection  = 0;
    mMiniKeyboardOffsetX = 0;
    mMiniKeyboardOffsetY = 0;
    mProximityThreshold  = 0;
    mPadding.set(0,0,0,0);
    mMiniKeyboardOnScreen = false;
    mDistances.resize(MAX_NEARBY_KEYS);
    mKeyIndices.resize(MAX_NEARBY_KEYS);
    std::memset(&mKeyboardActionListener,0,sizeof(mKeyboardActionListener));
    mPopupLayout = 0;
    /* AOSP schedules the long-press popup via a Handler; CDROID's Handler is
     * now usable, so wire it faithfully (replaces the early Runnable workaround
     * and the commented-out scheduling). */
    if(!mHandler){
        mHandler = new Handler([this](Message& msg)->bool{
            if(msg.what == MSG_LONGPRESS){
                /* Only fire while the finger is still down; otherwise a stale
                 * delayed message (if removeMessages is unreliable) would pop up
                 * after release and freeze input behind mMiniKeyboardOnScreen. */
                if(mInLongPress){ openPopupIfRequired(); }
                return true;
            }
            return false;
        });
    }
    if(!mPopupKeyboard){
        mPopupKeyboard = new PopupWindow(0,0);
        mPopupKeyboard->setBackgroundDrawable(nullptr);
    }
}

KeyboardView::~KeyboardView(){
    delete mKeyBackground;
    delete mKeyboard;
    delete mHandler;
    for(auto& kv : mMiniKeyboardCache) delete kv.second;
    mMiniKeyboardCache.clear();
    delete mPopupKeyboard;
}

void KeyboardView::setOnKeyboardActionListener(const OnKeyboardActionListener& listener){
    mKeyboardActionListener=listener;
}

Keyboard* KeyboardView::getKeyboard() {
    return mKeyboard;
}

void KeyboardView::setKeyboard(Keyboard*keyboard){
    if ( mKeyboard && mKeyboard != keyboard ) {
        showPreview(NOT_A_KEY);
        // The view owns the keyboard it was given (AOSP relies on GC here);
        // a layout switch must free the old one or every switch leaks its
        // whole key graph (~6.7K per switch under valgrind). Identity-guarded
        // (survey latent-UAF): re-feeding the live keyboard is a no-op.
        delete mKeyboard;
    }
    // Remove any pending messages
    //removeMessages();
    mKeyboard = keyboard;
    mKeys = mKeyboard->getKeys();
    // The key set was swapped wholesale - the u16 label cache follows it.
    rebuildKeyLabelCache();
    /* A laid-out view KEEPS its size across keyboard switches, so
     * onSizeChanged never fires for the replacement keyboard and its raw
     * load-time geometry would render (every row starting at x=0, the
     * per-key %p rounding residue piled on the right edge — visibly
     * lopsided rows). The first-ever show gets its geometry from the
     * size-change dispatch; every switch on an already-sized view must get
     * it here. resize() is an absolute re-layout (idempotent), so a view
     * that ALSO gets onSizeChanged just runs it twice, harmlessly. */
    if (getWidth() > 0 && getHeight() > 0)
        mKeyboard->resize(getWidth(), getHeight());
    // The key set changed — the a11y virtual tree must be rebuilt.
    if (mTouchHelper) mTouchHelper->invalidateRoot();
    requestLayout();
    // Hint to reallocate the buffer if the size changed
    mKeyboardChanged = true;
    invalidateAllKeys();
    computeProximityThreshold(keyboard);
    //mMiniKeyboardCache.clear(); // Not really necessary to do every time, but will free up views
    // Switching to a different keyboard should abort any pending keys so that the key up
    // doesn't get delivered to the old or new keyboard
    mAbortKey = true; // Until the next ACTION_DOWN
}

bool KeyboardView::setShifted(bool shifted) {
    if (mKeyboard ) {
        if (mKeyboard->setShifted(shifted)) {
            // The whole keyboard probably needs to be redrawn; the shift flip
            // is the only case-morph event on a live key set, so re-case the
            // whole u16 label cache alongside (no-op redraws keep the cache).
            rebuildKeyLabelCache();
            invalidateAllKeys();
            return true;
        }
    }
    return false;
}

bool KeyboardView::isShifted()const{
    return mKeyboard && mKeyboard->isShifted();
}

void KeyboardView::setPreviewEnabled(bool previewEnabled) {
    mShowPreview = previewEnabled;
}

/**Returns the enabled state of the key feedback popup.
 * @return whether or not the key feedback popup is enabled
 * @see #setPreviewEnabled(boolean)*/
bool KeyboardView::isPreviewEnabled()const{
    return mShowPreview;
}

void KeyboardView::setVerticalCorrection(int verticalOffset) {
    mVerticalCorrection = verticalOffset;
}

void KeyboardView::setPopupParent(View* v) {
    mPopupParent = v;
}

void KeyboardView::setPopupOffset(int x, int y) {
    mMiniKeyboardOffsetX = x;
    mMiniKeyboardOffsetY = y;
    /*if (mPreviewPopup.isShowing()) {
        mPreviewPopup.dismiss();
    }*/
}

void KeyboardView::setPopupLayout(int popupLayoutResId) {
    // Runtime product override (InputMethodManager passes a layout resource id;
    // the inflater is id-keyed).
    if(popupLayoutResId == 0) return;
    if(mPopupLayout != popupLayoutResId){
        mPopupLayout = popupLayoutResId;
        // Cached popups were inflated from the old layout; drop them so the next
        // long-press re-inflates with the new container. The map owns the
        // containers (raw pointers), so FREE them — AOSP's plain clear() is a
        // Java-ism (GC reclaims); here it orphaned every cached popup tree.
        // Take the popup down first: the showing container may be one of the
        // cached ones (mMiniKeyboardContainer), and dismissPopupKeyboard is a
        // safe point (no dismiss on this call stack). Members dangle no
        // further than the next long-press, which re-inflates both.
        dismissPopupKeyboard();
        for(auto& kv : mMiniKeyboardCache) delete kv.second;
        mMiniKeyboardCache.clear();
        mMiniKeyboardContainer = nullptr;
        mMiniKeyboard = nullptr;
    }
}

void KeyboardView::setImeAction(int actionId) {
    // AOSP keyboards relabel the enter key with the editor's IME action; an
    // empty label falls back to the key icon (the return arrow).
    if (mKeyboard == nullptr) return;
    int strId = 0;
    switch (actionId) {
    case EditorInfo::IME_ACTION_GO:       strId = R::string::ime_action_go; break;
    case EditorInfo::IME_ACTION_SEARCH:   strId = R::string::ime_action_search; break;
    case EditorInfo::IME_ACTION_SEND:     strId = R::string::ime_action_send; break;
    case EditorInfo::IME_ACTION_NEXT:     strId = R::string::ime_action_next; break;
    case EditorInfo::IME_ACTION_DONE:     strId = R::string::ime_action_done; break;
    case EditorInfo::IME_ACTION_PREVIOUS: strId = R::string::ime_action_previous; break;
    default: strId = 0; break;
    }
    for (size_t i = 0; i < mKeys.size(); i++) {
        Keyboard::Key* key = mKeys[i];
        if (key->codes.empty()) continue;
        /* Only the RETURN key (codes[0]==10) carries the editor's ime action
         * label. The -3 key is the dedicated hide key (inputmethodmanager's
         * KEYCODE_DONE arm) and must keep its own icon regardless of the
         * field's action, or it would advertise an action it never fires. */
        const bool isEnterKey = key->codes[0] == 10 /* KEYCODE_ENTER */;
        if (!isEnterKey) continue;
        key->label = strId != 0 ? getContext()->getString(strId) : std::string();
        invalidateKey((int) i);
    }
    // The relabeled enter keys must reach the u16 draw cache as well.
    rebuildKeyLabelCache();
}

/* When enabled, calls to {@link OnKeyboardActionListener#onKey} will include key
 * codes for adjacent keys.  When disabled, only the primary key code will be
 * reported.
 * @param enabled whether or not the proximity correction is enabled*/
void KeyboardView::setProximityCorrectionEnabled(bool enabled) {
    mProximityCorrectOn = enabled;
}

/* Returns true if proximity correction is enabled. */
bool KeyboardView::isProximityCorrectionEnabled()const{
    return mProximityCorrectOn;
}

void KeyboardView::onClick(View&v){
    dismissPopupKeyboard();
}

/* AOSP KeyboardView.adjustCase (android-36 :599): a shifted keyboard
 * uppercases short lowercase labels - Character.isLowerCase on the
 * first UTF-16 unit, then Character.toUpperCase per unit (the repo's
 * Character wraps myicu, so Cyrillic/Greek/extended-Latin keyboards
 * case-flip too). u16 core: the per-key draw cache is built from it, so
 * the case rule lives once, pool-native. The old port code was byte-wise
 * tolower/islower: a no-op on ASCII (it checked islower, then LOWER-cased)
 * and unable to match a UTF-8 lead byte for any non-ASCII label. */
static std::u16string adjustCaseU16(const std::u16string& label, bool shifted){
    if( shifted && !label.empty() && (label.size()<3) && Character::isLowerCase(label[0]) ){
        std::u16string ups(label.size(), u'\0');
        for(size_t i=0;i<label.size();i++)
            ups[i] = Character::toUpperCase(label[i]);
        return ups;
    }
    return label;
}

std::string KeyboardView::adjustCase(const std::string& label){
    /* utf8 face (getPreviewText only; the draw path reads the u16 cache):
     * convert once at the edge, case rule in adjustCaseU16 above. */
    if( mKeyboard && mKeyboard->isShifted() ){
        const std::u16string u16 = TextUtils::utf8_utf16(label);
        const std::u16string ups = adjustCaseU16(u16, true);
        if( ups != u16 )
            return TextUtils::utf16_utf8(ups);
    }
    return label;
}

/* Case-adjusted u16 label/hint per key, index-aligned with mKeys. Called
 * only from the three doors that morph key text (setKeyboard, setShifted,
 * setImeAction); onDraw then never transcodes. resize() moves keys but
 * never rewrites their text, so geometry changes keep the cache. */
void KeyboardView::rebuildKeyLabelCache(){
    const bool shifted = mKeyboard && mKeyboard->isShifted();
    mKeyLabels.resize(mKeys.size());
    mKeyHints.resize(mKeys.size());
    for (size_t i = 0; i < mKeys.size(); i++) {
        mKeyLabels[i] = adjustCaseU16(TextUtils::utf8_utf16(mKeys[i]->label), shifted);
        mKeyHints [i] = adjustCaseU16(TextUtils::utf8_utf16(mKeys[i]->hintLabel), shifted);
    }
}

void KeyboardView::onMeasure(int widthMeasureSpec, int heightMeasureSpec){
    if (mKeyboard == nullptr) {
        setMeasuredDimension(mPaddingLeft + mPaddingRight, mPaddingTop + mPaddingBottom);
    } else {
        int width = mKeyboard->getMinWidth() + mPaddingLeft + mPaddingRight;
        if (MeasureSpec::getSize(widthMeasureSpec) < width + 10) {
            width = MeasureSpec::getSize(widthMeasureSpec);
        }
        setMeasuredDimension(width, mKeyboard->getHeight() + mPaddingTop + mPaddingBottom);
    }
}

void KeyboardView::computeProximityThreshold(Keyboard* keyboard){
    if ((keyboard == nullptr) || (mKeys.size() == 0)) return;
    const int length = mKeys.size();
    int dimensionSum = 0;
    for (Keyboard::Key*key:mKeys){
        dimensionSum += std::min(key->width, key->height) + key->gap;
    }
    if (dimensionSum < 0 || length == 0) return;
    mProximityThreshold = (int) (dimensionSum * 1.4f / length);
    mProximityThreshold *= mProximityThreshold; // Square it
}

void KeyboardView::onSizeChanged(int w, int h, int oldw, int oldh) {
    View::onSizeChanged(w, h, oldw, oldh);
    if (mKeyboard) mKeyboard->resize(w, h);
    // Release the buffer, if any and it will be reallocated on the next draw
}

static void drawText(Canvas& canvas,const std::u16string& text,const Rect&r,Paint&paint) {
    /* AOSP KeyboardView.onBufferDraw (KeyboardView.java:730-737):
     * canvas.drawText(label, key.width/2 + padding.left, ..., paint) —
     * the paint's Align.CENTER (set at :355) anchors the text at the
     * CENTER of the key. Paint::drawTextRun honors Align the same way
     * (paint.cc: drawTextRun shifts x by -runAdvance/2 for CENTER), so
     * passing the CENTER x here lets the align do its job. The old code
     * passed the computed LEFT edge — drawTextRun then centered on THAT,
     * shifting every label left by half its text width. u16 in, u16 out:
     * the caller feeds the cache directly, zero transcoding per draw. */
    auto fm = paint.getFontMetricsInt();
    auto textHeight = (fm.bottom-fm.top);
    const int x = r.left + r.width / 2;
    int y = r.top + (r.height - textHeight)/2;
    y-=fm.ascent;
    paint.drawTextRun(canvas,text.c_str(),0,text.length(),0,0,x,y,false);
}

void KeyboardView::onDraw(Canvas& canvas) {
    canvas.save();
    //canvas.rectangle(mDirtyRect.left,mDirtyRect.top,mDirtyRect.width,mDirtyRect.height);
    mDirtyRect.setEmpty();
    //canvas.clip();

    // Paint the keyboard background over the whole view BEFORE the (solid) key
    // rects. Without this the slivers between keys keep the previous frame's
    // pixels -- the surface is only re-blitted where onDraw actually draws, so
    // gaps looked correct on the very first show (clean surface) and vanished on
    // every later show (gap pixels still held the previous keyboard's key color).
    // Standard View background painting is not relied on here (setWillNotDraw
    // (false) drives onDraw directly), so fill explicitly.
    canvas.set_color(0xFF112233);
    canvas.rectangle(0, 0, getWidth(), getHeight());
    canvas.fill();

    Paint& paint = mPaint;
    Drawable* keyBackground = mKeyBackground;
    Rect clipRegion = mClipRegion;
    Rect padding = mPadding;
    int kbdPaddingLeft = mPaddingLeft;
    int kbdPaddingTop = mPaddingTop;
    Keyboard::Key* invalidKey = mInvalidatedKey;
    canvas.set_color(mKeyTextColor);
    bool drawSingleKey = false;
    double cx1,cy1,cx2,cy2;
    canvas.get_clip_extents(cx1,cy1,cx2,cy2);
      // Is clipRegion completely contained within the invalidated key?
    if ( invalidKey&& (invalidKey->x + kbdPaddingLeft - 1 <= cx1) && (invalidKey->y + kbdPaddingTop - 1 <= cy1 )&&
          (invalidKey->x + invalidKey->width + kbdPaddingLeft + 1 >= cx2) &&
          (invalidKey->y + invalidKey->height + kbdPaddingTop + 1 >= cy2) ) {
        drawSingleKey = true;
    }
    //canvas.drawColor(0x00000000, PorterDuff.Mode.CLEAR);
    for (size_t keyIndex = 0; keyIndex < mKeys.size(); keyIndex++){
        Keyboard::Key*key = mKeys[keyIndex];
        if (drawSingleKey && invalidKey != key) {
            continue;
        }
        std::vector<int> drawableState = key->getCurrentDrawableState();
        keyBackground->setState(drawableState);

        // Case-adjusted label straight from the u16 cache: per-flip zero transcode.
        const std::u16string& label = mKeyLabels[keyIndex];

        Rect bounds = keyBackground->getBounds();
        if (key->width != bounds.right() ||  key->height != bounds.bottom()) {
            keyBackground->setBounds(0, 0, key->width, key->height);
        }
        canvas.translate(key->x + kbdPaddingLeft, key->y + kbdPaddingTop);
        LOGV("(%d,%d,%d,%d)-%d",key->x,key->y,key->width,key->height,key->gap);
        keyBackground->draw(canvas);
        if (label.empty()==false) {
            // For characters, use large font. For labels like "Done", use small font.
            canvas.set_color(mKeyTextColor);
            /* AOSP KeyboardView.onBufferDraw's label.length() counts UTF-16
             * code units (Java String), so any single-script letter — Latin,
             * Thai, Cyrillic... — is length 1 and keeps the large character
             * font. This port's std::string byte length misclassified every
             * multi-byte script letter (Thai/Khmer/Lao 3 bytes, Cyrillic/
             * Greek/Hebrew/Arabic/Farsi 2) as a multi-character label and
             * shrank it to mLabelTextSize (14sp vs 22sp) — the whole
             * non-Latin fleet rendered 36% smaller than qwerty. Count code
             * units, and ignore the leading spaces of the combining-mark
             * labels (" ุ": the space is the drawability base, a documented
             * flatten hack, not label content). The cached u16 label already
             * counts code units - no substr, no transcode. */
            const size_t firstCodeUnit = label.find_first_not_of(u' ');
            const size_t contentUnits = label.length()
                    - (firstCodeUnit == std::u16string::npos ? 0 : firstCodeUnit);
            if( (contentUnits > 1) && (key->codes.size() < 2)) {
                paint.setTextSize(mLabelTextSize);
            } else {
                paint.setTextSize(mKeyTextSize);
            }
            paint.setColor(mKeyTextColor);
            // Draw a drop shadow for the text
            //paint.setShadowLayer(mShadowRadius, 0, 0, mShadowColor);
            // Draw the text
            Rect rctxt={padding.left,padding.top,key->width-padding.left - padding.width,key->height-padding.top - padding.height};
            drawText(canvas,label,rctxt,paint);
            // Turn off drop shadow
        } else if (key->icon) {
            /* CDROID extension beyond the AOSP framework view (onBufferDraw
             * states only the key background, KeyboardView.java:707): feed
             * the key's drawable state to the icon as well, so a state-list
             * icon (the two-state shift arrow, key_icon_shift) flips with
             * the sticky state. Plain single-image icons ignore the call. */
            key->icon->setState(drawableState);
            const int drawableX = (key->width - padding.left - padding.width
                            - key->icon->getIntrinsicWidth()) / 2 + padding.left;
            const int drawableY = (key->height - padding.top - padding.height
                    - key->icon->getIntrinsicHeight()) / 2 + padding.top;
            /* CDROID's Drawable::setBounds takes (x, y, WIDTH, HEIGHT) — the
             * repo-wide Rect convention, NOT AOSP's (left, top, right,
             * bottom) (drawable.cc:54; the Rect overload forwards
             * left/top/w/h too). AOSP's onBufferDraw gets the same placement
             * via canvas.translate(x, y) + setBounds(0, 0, w, h); feeding
             * AOSP-style right/bottom values here (x+w, y+h) makes them read
             * as WIDTH/HEIGHT and stretches every icon horizontally (wide
             * keys worst — the globe became an ellipse). */
            key->icon->setBounds(drawableX, drawableY,
                    key->icon->getIntrinsicWidth(),
                    key->icon->getIntrinsicHeight());
            key->icon->draw(canvas);
            LOGV("iconsize=%dx%d %d,%d",key->icon->getIntrinsicWidth(), key->icon->getIntrinsicHeight(),drawableX,drawableY);
        }
        /* LatinIME keyHintLabel: the small accent/digit hint at the key's
         * top-right corner (e.g. "ä" on the German "a"), drawn at half the
         * key text size. Follows the shift case like the main label
         * (adjustCase: ä -> Ä). Explicit-only - see Keyboard::Key::hintLabel.
         * Case-adjusted u16 straight from the cache - zero transcode. */
        if (mKeyHints[keyIndex].empty() == false) {
            const std::u16string& u16h = mKeyHints[keyIndex];
            paint.setTextSize(mKeyTextSize / 2);
            paint.setColor(mKeyTextColor);
            paint.setTextAlign(Paint::Align::RIGHT);
            auto fmh = paint.getFontMetricsInt();
            /* 2px inside the key background's padding box: glyph top at
             * padding.top + 2 (fmh.top is negative, so baseline = top + 2 - fmh.top),
             * right edge at padding.width + 2. */
            const float hx = (float)(key->width - padding.width - 2);
            const float hy = (float)(padding.top + 2 - fmh.top);
            paint.drawTextRun(canvas,u16h.c_str(),0,u16h.length(),0,0,hx,hy,false);
            paint.setTextAlign(Paint::Align::CENTER);
        }
        canvas.translate(-key->x - kbdPaddingLeft, -key->y - kbdPaddingTop);
    }
    mInvalidatedKey = nullptr;
    // Overlay a dark rectangle to dim the keyboard
    if (mMiniKeyboardOnScreen) {
        canvas.set_color((int) (mBackgroundDimAmount * 0xFF) << 24);
        canvas.rectangle(0, 0, getWidth(), getHeight());
        canvas.fill();
    }
    canvas.restore();
}

void KeyboardView::invalidateAllKeys() {
    mDirtyRect.Union(0, 0, getWidth(), getHeight());
    invalidate();
}

void KeyboardView::invalidateKey(int keyIndex) {
    if (keyIndex < 0 || keyIndex >= mKeys.size()) {
        return;
    }
    Keyboard::Key* key = mKeys[keyIndex];
    mInvalidatedKey = key;
    mDirtyRect.Union(key->x + mPaddingLeft, key->y + mPaddingTop,key->width, key->height);
    invalidate(key->x + mPaddingLeft, key->y + mPaddingTop,key->width, key->height);
}

bool KeyboardView::openPopupIfRequired(){
    /* Host interception first (the IME's language picker on the globe/space
     * keys) — BEFORE the mPopupLayout gate, so it works even in a chrome
     * whose keyboardViewStyle declares no popupLayout (AOSP subclasses do
     * this inside onLongPress, which sits PAST that gate). */
    if ((mCurrentKey >= 0) && (mCurrentKey < (int)mKeys.size())
            && mKeyboardActionListener.onKeyLongPress
            && mKeyboardActionListener.onKeyLongPress(
                    mKeys[mCurrentKey]->codes.empty() ? 0 : mKeys[mCurrentKey]->codes[0])) {
        mAbortKey = true;   // consumed: abort the base key, like a popup long-press
        showPreview(NOT_A_KEY);
        return true;
    }
    if ((mPopupLayout == 0)||(mCurrentKey < 0) || (mCurrentKey >= mKeys.size())) {
        return false;
    }
    Keyboard::Key* popupKey = mKeys[mCurrentKey];
    const bool result = onLongPress(popupKey);
    if (result) {
        mAbortKey = true;
        showPreview(NOT_A_KEY);
    }
    return result;
}
template<class T>
static void arrayCopy(std::vector<T>&src,int srcPos,std::vector<T>&dst,int destPos,int length){
    for(int i=0;i<length;i++){
        dst[destPos+i]=src[srcPos+i];
    }
}

int KeyboardView::getKeyIndices(int x, int y, std::vector<int>* allKeys){
    int primaryIndex = NOT_A_KEY;
    int closestKey = NOT_A_KEY;
    int closestKeyDist = mProximityThreshold + 1;
    std::vector<Keyboard::Key*>& keys = mKeys;

    std::vector<int> nearestKeyIndices = mKeyboard->getNearestKeys(x, y);
    const int keyCount = nearestKeyIndices.size();

    std::fill(mDistances.begin(),mDistances.end(),INT_MAX);//for(int i=0;i<mDistances.size();i++)mDistances[i]=INT_MAX;

    for (int i = 0; i < keyCount; i++) {
        Keyboard::Key* key = keys[nearestKeyIndices[i]];
        int dist = 0;
        bool isInside = key->isInside(x,y);
        if (isInside) {
            primaryIndex = nearestKeyIndices[i];
        }

        if (((mProximityCorrectOn && (dist = key->squaredDistanceFrom(x, y)) < mProximityThreshold)
                || isInside) && key->codes[0] > 32) {
            // Find insertion point
            const int nCodes = key->codes.size();
            if (dist < closestKeyDist) {
                closestKeyDist = dist;
                closestKey = nearestKeyIndices[i];
            }

            if (allKeys == nullptr) continue;

            for (int j = 0; j < mDistances.size(); j++) {
                if (mDistances[j] > dist) {
                    // Make space for nCodes codes.//arraycopy(Object src, int srcPos, Object dest, int destPos, int length)
                    arrayCopy(mDistances, j, mDistances, j + nCodes, mDistances.size() - j - nCodes);
                    arrayCopy(*allKeys, j, *allKeys, j + nCodes, allKeys->size() - j - nCodes);
                     
                    for (int c = 0; c < nCodes; c++) {
                        (*allKeys)[j + c] = key->codes[c];
                        mDistances[j + c] = dist;
                    }
                    break;
                }
            }
        }
    }
    if (primaryIndex == NOT_A_KEY) {
        primaryIndex = closestKey;
    }
    return primaryIndex;
}

void KeyboardView::detectAndSendKey(int index, int x, int y, long eventTime){
    if (index != NOT_A_KEY && index < mKeys.size()) {
        Keyboard::Key* key = mKeys[index];
        if (key->text.size()) {
            mKeyboardActionListener.onText(key->text);
            /* Same null-guard as the code branch below: a host that only
             * wires onKey/onText (no onRelease) must not crash here. */
            if (mKeyboardActionListener.onRelease)
                mKeyboardActionListener.onRelease(NOT_A_KEY);
        } else {
            int code = key->codes[0];
            std::vector<int>codes;
            codes.resize(MAX_NEARBY_KEYS);
            std::fill(codes.begin(),codes.end(),(int)NOT_A_KEY);
            getKeyIndices(x, y,&codes);
            // Multi-tap
            if (mInMultiTap) {
                if (mTapCount != -1) {
                    mKeyboardActionListener.onKey(Keyboard::KEYCODE_DELETE, {KeyEvent::KEYCODE_DEL});
                } else {
                    mTapCount = 0;
                }
                code = key->codes[mTapCount];
            }
            if(mKeyboardActionListener.onKey)
                mKeyboardActionListener.onKey(code, codes);
            if(mKeyboardActionListener.onRelease)
                mKeyboardActionListener.onRelease(code);
        }
        mLastSentIndex = index;
        mLastTapTime = eventTime;
    }
}

std::string KeyboardView::getPreviewText(Keyboard::Key* key){
    if (mInMultiTap) {
       std::wstring label; 
       label.append(1,key->codes[mTapCount < 0 ? 0 : mTapCount]);
       std::string u8label=TextUtils::unicode2utf8(label);
       return adjustCase(u8label);
    } else {
       return adjustCase(key->label);
    }
}

void KeyboardView::showPreview(int){
}

void KeyboardView::showKey(int keyIndex){
}

/* AOSP KeyboardView.onLongPress: inflate the popup container (mPopupLayout),
 * build a mini-keyboard from the key's popupCharacters (sized by the key's
 * popupResId template), host it in mPopupKeyboard (a PopupWindow) above the
 * key, and forward the mini-keyboard's key events to our own listener. */
bool KeyboardView::onLongPress(Keyboard::Key* popupKey){
    /* AOSP gates on key.popupCharacters != null (the key's
     * android:popupCharacters); the key's popupResId (android:popupKeyboard)
     * only names a TEMPLATE keyboard and is not a precondition. The former
     * port gated on popupResId, which silently killed the accent popups on
     * qwerty.xml (its keys set popupCharacters, never popupKeyboard). */
    if(popupKey->popupCharacters.empty()) return false;

    auto cached = mMiniKeyboardCache.find(popupKey->popupCharacters);
    if(cached != mMiniKeyboardCache.end()){
        mMiniKeyboardContainer = cached->second;
    } else {
        mMiniKeyboardContainer = LayoutInflater::from(getContext())->inflate(mPopupLayout,nullptr);
        mMiniKeyboard = (KeyboardView*)mMiniKeyboardContainer->findViewById(R::id::keyboardview);
        /* Degrade, never crash: a popup layout without @id/keyboardview just
           disables the accent popup (the shipped AOSP layout declared the
           framework-internal capital-V keyboardView against this lowercase
           lookup - the every-long-press-crashes bug). The broken container is
           dropped and nothing cached, so the next try re-validates. */
        if(mMiniKeyboard == nullptr){
            LOGE("popup layout 0x%x has no @id/keyboardview KeyboardView - accent popup disabled",
                 mPopupLayout);
            delete mMiniKeyboardContainer;
            mMiniKeyboardContainer = nullptr;
            return false;
        }
        View* closeButton = mMiniKeyboardContainer->findViewById(R::id::closeButton);
        if(closeButton) closeButton->setOnClickListener(std::bind(&KeyboardView::onClick,this,std::placeholders::_1));

        OnKeyboardActionListener listener;
        listener.onKey = [this](int primaryCode,const std::vector<int>& keyCodes){
            if(mKeyboardActionListener.onKey) mKeyboardActionListener.onKey(primaryCode,keyCodes);
            dismissPopupKeyboard();
        };
        listener.onText = [this](std::string& text){
            if(mKeyboardActionListener.onText) mKeyboardActionListener.onText(text);
            dismissPopupKeyboard();
        };
        listener.onPress = [this](int primaryCode){
            if(mKeyboardActionListener.onPress) mKeyboardActionListener.onPress(primaryCode);
        };
        listener.onRelease = [this](int primaryCode){
            if(mKeyboardActionListener.onRelease) mKeyboardActionListener.onRelease(primaryCode);
        };
        mMiniKeyboard->setOnKeyboardActionListener(listener);

        /* Size the mini keys to match the main keyboard's actual geometry
         * (CDROID resizes the main keyboard, so the AOSP template ctor's
         * display-metric %p would not match). Height = one main row
         * (KeyboardView height / row count), width = the pressed key's width. */
        const int numRows = mKeyboard ? mKeyboard->getRows() : 4;
        const int rowH = (numRows > 0) ? (getHeight() / numRows) : popupKey->height;
        /* Wrap accents into a compact 3-column grid so 5-7 accents form 2-3
         * short rows (less finger travel) instead of one wide strip. */
        Keyboard* keyboard = Keyboard::createMiniKeyboard(
                getContext(), popupKey->popupCharacters, popupKey->width, rowH, 3);
        mMiniKeyboard->setKeyboard(keyboard);
        mMiniKeyboard->setPopupParent(this);
        mMiniKeyboardContainer->measure(
                View::MeasureSpec::makeMeasureSpec(getWidth(), View::MeasureSpec::AT_MOST),
                View::MeasureSpec::makeMeasureSpec(getHeight(), View::MeasureSpec::AT_MOST));
        mMiniKeyboardCache[popupKey->popupCharacters] = mMiniKeyboardContainer;
    }

    mMiniKeyboard = (KeyboardView*)mMiniKeyboardContainer->findViewById(R::id::keyboardview);
    int coords[2] = {0,0};
    /* Screen-absolute: PopupWindow.showAtLocation hands x/y raw to
       WindowManager::moveWindow, which places in DISPLAY coordinates (the
       PORT SEAM note in PopupWindow::findDropDownPosition; the showAsDropDown
       path does this same translation). getLocationInWindow left the accent
       popup near the screen TOP whenever the host window was not at (0,0) —
       exactly the IME window docked at the bottom. */
    getLocationOnScreen(coords);
    /* Center the popup on the long-pressed key, so the finger -- already on the
     * key -- stays at the popup's middle and selecting an accent needs minimal
     * movement. (AOSP right-aligns the popup above the key; centering is the
     * more thumb-friendly layout.) */
    const int cw = mMiniKeyboardContainer->getMeasuredWidth();
    const int ch = mMiniKeyboardContainer->getMeasuredHeight();
    int x = popupKey->x + getPaddingLeft() + (popupKey->width  - cw) / 2 + coords[0];
    int y = popupKey->y + getPaddingTop()  + (popupKey->height - ch) / 2 + coords[1];
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    /* Keep the popup on screen horizontally too (centered-on-key at the row's
       left/right edge pushes half the popup off). */
    if (x + cw > getWidth()) x = getWidth() - cw;
    if (x < 0) x = 0;
    mMiniKeyboard->setPopupOffset(x, y);
    mMiniKeyboard->setShifted(isShifted());
    /* Case-sync the mini keyboard's CODES with its display: adjustCase
       uppercases the labels under shift, but createMiniKeyboard's codes stay
       lowercase -- a shifted popup showed É while committing é. Flip each
       code toward the CURRENT shift state (idempotent: toUpper/toLower of an
       already-flipped code is a no-op, so a cached popup reopens correctly
       with shift off). The same pairing as the main keyboard's
       changeCapital + setShifted. ß has no simple uppercase mapping and
       stays ß both ways (display agrees -- adjustCase's toUpperCase is the
       same simple mapping). */
    if (Keyboard* miniKbd = mMiniKeyboard->getKeyboard()) {
        for (Keyboard::Key* k : miniKbd->getKeys()) {
            if (k->codes.empty() || k->modifier || k->sticky) continue;
            const int c = k->codes[0];
            k->codes[0] = isShifted() ? Character::toUpperCase(c)
                                      : Character::toLowerCase(c);
        }
    }
    mPopupKeyboard->setContentView(mMiniKeyboardContainer);
    mPopupKeyboard->setWidth(mMiniKeyboardContainer->getMeasuredWidth());
    mPopupKeyboard->setHeight(mMiniKeyboardContainer->getMeasuredHeight());
    /* Raise the popup above the IMEWindow (TYPE_SYSTEM_WINDOW=2000). The
     * PopupDecorView defaults to TYPE_APPLICATION(2), so without this the
     * keyboard composites over the popup and hides it. */
    mPopupKeyboard->setWindowLayoutType(Window::TYPE_SYSTEM_ALERT);
    mPopupKeyboard->showAtLocation(this, Gravity::NO_GRAVITY, x, y);
    mMiniKeyboardOnScreen = true;
    invalidateAllKeys();
    return true;
}

bool KeyboardView::onHoverEvent(MotionEvent& event){
    return true;
}

bool KeyboardView::onTouchEvent(MotionEvent& me){
    const int pointerCount = me.getPointerCount();
    const int action = me.getAction();
    bool result = false;
    const int64_t now = me.getEventTime();

    if (pointerCount != mOldPointerCount) {
        if (pointerCount == 1) {
            // Send a down event for the latest pointer
            MotionEvent* down = MotionEvent::obtain(now, now, MotionEvent::ACTION_DOWN,
                    me.getX(), me.getY(), me.getMetaState());
            result = onModifiedTouchEvent(*down, false);
            down->recycle();
            // If it's an up action, then deliver the up as well.
            if (action == MotionEvent::ACTION_UP) {
                result = onModifiedTouchEvent(me, true);
            }
        } else {
            // Send an up event for the last pointer
            MotionEvent* up = MotionEvent::obtain(now, now, MotionEvent::ACTION_UP,
                    mOldPointerX, mOldPointerY, me.getMetaState());
            result = onModifiedTouchEvent(*up, true);
            up->recycle();
        }
    } else {
        if (pointerCount == 1) {
            result = onModifiedTouchEvent(me, false);
            mOldPointerX = me.getX();
            mOldPointerY = me.getY();
        } else {
            // Don't do anything when 2 pointers are down and moving.
            result = true;
        }
    }
    mOldPointerCount = pointerCount;

    return result;
}

bool KeyboardView::onModifiedTouchEvent(MotionEvent& me, bool possiblePoly){
    int touchX = (int) me.getX() - mPaddingLeft;
    int touchY = (int) me.getY() - mPaddingTop;
    if (touchY >= -mVerticalCorrection)
        touchY += mVerticalCorrection;
    const int action = me.getAction();
    const int64_t eventTime = me.getEventTime();
    int keyIndex = getKeyIndices(touchX, touchY, nullptr);
    mPossiblePoly = possiblePoly;

    // Track the last few movements to look for spurious swipes.
    //if (action == MotionEvent::ACTION_DOWN) mSwipeTracker.clear();
    //mSwipeTracker.addMovement(me);

    // Ignore all motion events until a DOWN.
    if (mAbortKey && action != MotionEvent::ACTION_DOWN && action != MotionEvent::ACTION_CANCEL) {
        return true;
    }

    /*if (mGestureDetector.onTouchEvent(me)) {
        showPreview(NOT_A_KEY);
        mHandler.removeMessages(MSG_REPEAT);
        mHandler.removeMessages(MSG_LONGPRESS);
        return true;
    }*/

    // Needs to be called after the gesture detector gets a turn, as it may have
    // displayed the mini keyboard
    if (mMiniKeyboardOnScreen && action != MotionEvent::ACTION_CANCEL) {
        // AOSP blocks the main keyboard while the popup mini-keyboard is up.
        // Also dismiss on a fresh DOWN, so a popup that can't be interacted
        // with (drawn off-screen, or PopupWindow not dispatching touches) never
        // permanently blocks input behind mMiniKeyboardOnScreen.
        if (action == MotionEvent::ACTION_DOWN) dismissPopupKeyboard();
        return true;
    }
    bool continueLongPress=false;
    switch (action) {
    case MotionEvent::ACTION_DOWN:
        mAbortKey = false;
        mStartX = touchX;
        mStartY = touchY;
        mLastCodeX = touchX;
        mLastCodeY = touchY;
        mLastKeyTime = 0;
        mCurrentKeyTime = 0;
        mLastKey = NOT_A_KEY;
        mCurrentKey = keyIndex;
        mDownKey = keyIndex;
        mDownTime = me.getEventTime();
        mLastMoveTime = mDownTime;
        checkMultiTap(eventTime, keyIndex);
        // Old AOSP behavior (dropped by the android-36 deprecated stub): press
        // the key so getCurrentDrawableState() reports state_pressed and the
        // key background shows its pressed state.
        if (keyIndex != NOT_A_KEY) {
            mKeys[keyIndex]->pressed = true;
            invalidateKey(keyIndex);
        }
        if(mKeyboardActionListener.onPress)
            mKeyboardActionListener.onPress(keyIndex != NOT_A_KEY ?  mKeys[keyIndex]->codes[0] : 0);
        if (mCurrentKey >= 0 && mKeys[mCurrentKey]->repeatable) {
            mRepeatKeyIndex = mCurrentKey;
            //Message msg = mHandler.obtainMessage(MSG_REPEAT);
            //mHandler.sendMessageDelayed(msg, REPEAT_START_DELAY);
            repeatKey();
            // Delivering the key could have caused an abort
            if (mAbortKey) {
                mRepeatKeyIndex = NOT_A_KEY;
                break;
            }
        }
        if (mCurrentKey != NOT_A_KEY) {
            mInLongPress = true; // armed while the finger stays down on this key
            Message* msg = mHandler->obtainMessage(MSG_LONGPRESS);
            mHandler->sendMessageDelayed(msg, LONGPRESS_TIMEOUT);
        }
        showPreview(keyIndex);
        break;

    case MotionEvent::ACTION_MOVE:
        if (keyIndex != NOT_A_KEY) {
            if (mCurrentKey == NOT_A_KEY) {
                mCurrentKey = keyIndex;
                mCurrentKeyTime = eventTime - mDownTime;
                mKeys[keyIndex]->pressed = true;
                invalidateKey(keyIndex);
            } else {
                if (keyIndex == mCurrentKey) {
                    mCurrentKeyTime += eventTime - mLastMoveTime;
                    continueLongPress = true;
                } else if (mRepeatKeyIndex == NOT_A_KEY) {
                    resetMultiTap();
                    // Slide onto a different key: swap the pressed state.
                    mKeys[mCurrentKey]->pressed = false;
                    invalidateKey(mCurrentKey);
                    mKeys[keyIndex]->pressed = true;
                    invalidateKey(keyIndex);
                    mLastKey = mCurrentKey;
                    mLastCodeX = mLastX;
                    mLastCodeY = mLastY;
                    mLastKeyTime = mCurrentKeyTime + eventTime - mLastMoveTime;
                    mCurrentKey = keyIndex;
                    mCurrentKeyTime = 0;
                }
            }
        }
        if (!continueLongPress) {
            // Finger moved to a different key: drop the old long-press and
            // re-arm for the new one (mInLongPress gates the callback, so a
            // flaky removeMessages can't fire a stale popup).
            mHandler->removeMessages(MSG_LONGPRESS);
            mInLongPress = (keyIndex != NOT_A_KEY);
            if (mInLongPress) {
                Message* msg = mHandler->obtainMessage(MSG_LONGPRESS);
                mHandler->sendMessageDelayed(msg, LONGPRESS_TIMEOUT);
            }
        }
        showPreview(mCurrentKey);
        mLastMoveTime = eventTime;
        break;

    case MotionEvent::ACTION_UP:
        mInLongPress = false;
        mHandler->removeMessages(MSG_LONGPRESS);
        if (keyIndex == mCurrentKey) {
            mCurrentKeyTime += eventTime - mLastMoveTime;
        } else {
            resetMultiTap();
            mLastKey = mCurrentKey;
            mLastKeyTime = mCurrentKeyTime + eventTime - mLastMoveTime;
            mCurrentKey = keyIndex;
            mCurrentKeyTime = 0;
        }
        if (mCurrentKeyTime < mLastKeyTime && mCurrentKeyTime < DEBOUNCE_TIME
                && mLastKey != NOT_A_KEY) {
            mCurrentKey = mLastKey;
            touchX = mLastCodeX;
            touchY = mLastCodeY;
        }
        showPreview(NOT_A_KEY);
        if (keyIndex != NOT_A_KEY) {
            mKeys[keyIndex]->pressed = false;
            invalidateKey(keyIndex);
        }
        for(int i=0;i<mKeyIndices.size();i++)
            mKeyIndices[i]=NOT_A_KEY;//Arrays.fill(mKeyIndices, NOT_A_KEY);
        // If we're not on a repeating key (which sends on a DOWN event)
        if (mRepeatKeyIndex == NOT_A_KEY && !mMiniKeyboardOnScreen && !mAbortKey) {
            detectAndSendKey(mCurrentKey, touchX, touchY, eventTime);
        }
        invalidateKey(keyIndex);
        mRepeatKeyIndex = NOT_A_KEY;
        break;
    case MotionEvent::ACTION_CANCEL:
        //removeMessages();
        dismissPopupKeyboard();
        mAbortKey = true;
        showPreview(NOT_A_KEY);
        if (mCurrentKey != NOT_A_KEY) {
            mKeys[mCurrentKey]->pressed = false;
        }
        invalidateKey(mCurrentKey);
        break;
    }
    mLastX = touchX;
    mLastY = touchY;
    return true;
}

bool KeyboardView::repeatKey() {
    Keyboard::Key* key = mKeys[mRepeatKeyIndex];
    detectAndSendKey(mCurrentKey, key->x, key->y, mLastTapTime);
    return true;
}

void KeyboardView::resetMultiTap() {
    mLastSentIndex = NOT_A_KEY;
    mTapCount = 0;
    mLastTapTime = -1;
    mInMultiTap = false;
}

void KeyboardView::checkMultiTap(int64_t eventTime, int keyIndex){
    if (keyIndex == NOT_A_KEY) return;
    Keyboard::Key* key = mKeys[keyIndex];
    if (key->codes.size() > 1) {
        mInMultiTap = true;
        if (eventTime < mLastTapTime + MULTITAP_INTERVAL
                && keyIndex == mLastSentIndex) {
            mTapCount = (mTapCount + 1) % key->codes.size();
            return;
        } else {
            mTapCount = -1;
            return;
        }
    }
    if (eventTime > mLastTapTime + MULTITAP_INTERVAL || keyIndex != mLastSentIndex) {
        resetMultiTap();
    }
}

void KeyboardView::closing(){
    
    dismissPopupKeyboard();
}

void KeyboardView::onDetachedFromWindow(){
    View::onDetachedFromWindow();
    closing();
}

void KeyboardView::dismissPopupKeyboard(){
    if(mPopupKeyboard && mPopupKeyboard->isShowing()){
         mPopupKeyboard->dismiss();
         mMiniKeyboardOnScreen = false;
         invalidateAllKeys();
    }
}


///////////////////////////////////////////////////////////////////////////////////////////
void  KeyboardView::SwipeTracker::clear(){
    mPastTime[0] = 0;
}

void  KeyboardView::SwipeTracker::addMovement(MotionEvent&ev){
    const int64_t time = ev.getEventTime();
    /*int N = ev.getHistorySize();
    for (int i=0; i<N; i++) {
        addPoint(ev.getHistoricalX(i), ev.getHistoricalY(i),
                ev.getHistoricalEventTime(i));
    }*/
    addPoint(ev.getX(), ev.getY(), time);
}

void  KeyboardView::SwipeTracker::addPoint(float x,float y,int64_t time){
    int drop = -1;
    int i;
    //final long[] pastTime = mPastTime;
    for (i=0; i<NUM_PAST; i++) {
        if (mPastTime[i] == 0) {
            break;
        } else if (mPastTime[i] < time-LONGEST_PAST_TIME) {
            drop = i;
        }
    }
    if (i == NUM_PAST && drop < 0) {
        drop = 0;
    }
    if (drop == i) drop--;
    //final float[] pastX = mPastX;
    //final float[] pastY = mPastY;
    if (drop >= 0) {
        int start = drop+1;
        int count = NUM_PAST-drop-1;
        /*arrayCopy(mPastX, start, mPastX, 0, count);
        arrayCopy(mPastY, start, mPastY, 0, count);
        arrayCopy(mPastTime, start, mPastTime, 0, count);*/
        i -= (drop+1);
    }
    mPastX[i] = x;
    mPastY[i] = y;
    mPastTime[i] = time;
    i++;
    if (i < NUM_PAST) {
        mPastTime[i] = 0;
    }    
}

void  KeyboardView::SwipeTracker::computeCurrentVelocity(int units){
    computeCurrentVelocity(units,FLT_MAX);
}

void  KeyboardView::SwipeTracker::computeCurrentVelocity(int units,float maxVelocity){
    float oldestX = mPastX[0];
    float oldestY = mPastY[0];
    int64_t oldestTime = mPastTime[0];
    float accumX = 0;
    float accumY = 0;
    int N=0;
    while (N < NUM_PAST) {
        if (mPastTime[N] == 0) {
            break;
        }
        N++;
    }

    for (int i=1; i < N; i++) {
        int dur = (int)(mPastTime[i] - oldestTime);
        if (dur == 0) continue;
        float dist = mPastX[i] - oldestX;
        float vel = (dist/dur) * units;   // pixels/frame.
        if (accumX == 0) accumX = vel;
        else accumX = (accumX + vel) * .5f;

        dist = mPastY[i] - oldestY;
        vel = (dist/dur) * units;   // pixels/frame.
        if (accumY == 0) accumY = vel;
        else accumY = (accumY + vel) * .5f;
    }
    mXVelocity = accumX < 0.0f ? std::max(accumX, -maxVelocity)
            : std::min(accumX, maxVelocity);
    mYVelocity = accumY < 0.0f ? std::max(accumY, -maxVelocity)
            : std::min(accumY, maxVelocity);
}

float KeyboardView::SwipeTracker::getXVelocity()const{
    return mXVelocity;
}

float KeyboardView::SwipeTracker::getYVelocity()const{
    return mYVelocity;
}

}//namespace

// ---------------------------------------------------------------------------
// KeyboardView::KeyboardViewTouchHelper — the keys as virtual a11y views.
// AOSP KeyboardView TODOs this AccessibilityNodeProvider; implemented with the
// same ExploreByTouchHelper pattern SimpleMonthView uses. The virtual view id
// is the key index in the current keyboard (mKeys).
// ---------------------------------------------------------------------------

namespace cdroid {
KeyboardView::KeyboardViewTouchHelper::KeyboardViewTouchHelper(KeyboardView* host)
    :ExploreByTouchHelper(host){
    mHost = host;
}

int KeyboardView::KeyboardViewTouchHelper::getVirtualViewAt(float x, float y) {
    const int keyIndex = mHost->getKeyIndices((int)(x + 0.5f), (int)(y + 0.5f), nullptr);
    if (keyIndex != KeyboardView::NOT_A_KEY) {
        return keyIndex;
    }
    return ExploreByTouchHelper::INVALID_ID;
}

void KeyboardView::KeyboardViewTouchHelper::getVisibleVirtualViews(std::vector<int>& virtualViewIds) {
    const int keyCount = (int)mHost->mKeys.size();
    for (int i = 0; i < keyCount; i++) {
        virtualViewIds.push_back(i);
    }
}

std::string KeyboardView::KeyboardViewTouchHelper::getKeyDescription(int virtualViewId) {
    // Same stale-id guard as onPopulateNodeForVirtualView below: a keyboard
    // switch mid-walk leaves event-path ids pointing past (or into freed keys
    // of) the NEW mKeys — the unguarded path read a wild Key* and died in the
    // std::string ctor (soak48h crash, step 550 'Apps alias' IME query).
    if (virtualViewId < 0 || virtualViewId >= (int)mHost->mKeys.size()
            || mHost->mKeys[virtualViewId] == nullptr) {
        return std::string();
    }
    Keyboard::Key* key = mHost->mKeys[virtualViewId];
    if (key->label.size()) return key->label;
    if (key->text.size()) return key->text;
    // Label-less keys (enter, delete, shift...) — name the keycode.
    return KeyEvent::keyCodeToString(key->codes[0]);
}

void KeyboardView::KeyboardViewTouchHelper::onPopulateEventForVirtualView(int virtualViewId, AccessibilityEvent& event) {
    // A gone key (keyboard switched mid-walk — stale focused/hovered ids ride
    // ExploreByTouchHelper's FOCUS_CLEARED/EXIT sends past the swap) must not
    // violate the helper's populate contract: empty text AND description makes
    // createEventForChild throw (the soak48h-family abort). Describe the
    // keyboard itself so the stale-id event flows harmlessly; pair with the
    // bounds guard in getKeyDescription below.
    if (virtualViewId < 0 || virtualViewId >= (int)mHost->mKeys.size()
            || mHost->mKeys[virtualViewId] == nullptr) {
        event.setContentDescription("keyboard");
        return;
    }
    event.setContentDescription(getKeyDescription(virtualViewId));
}

void KeyboardView::KeyboardViewTouchHelper::onPopulateNodeForVirtualView(int virtualViewId, AccessibilityNodeInfo& node) {
    if (virtualViewId < 0 || virtualViewId >= (int)mHost->mKeys.size()
            || mHost->mKeys[virtualViewId] == nullptr) {
        // The key is gone (keyboard switched mid-walk) — kill the node. Pair
        // with the event-path guard above: describe the keyboard itself so the
        // node populate keeps the helper's text-or-description contract.
        mTempRect.setEmpty();
        node.setContentDescription("keyboard");
        node.setBoundsInParent(mTempRect);
        node.setVisibleToUser(false);
        return;
    }
    Keyboard::Key* key = mHost->mKeys[virtualViewId];
    mTempRect.set(key->x, key->y, key->width, key->height);
    const std::string description = getKeyDescription(virtualViewId);
    node.setText(description);
    node.setContentDescription(description);
    node.setBoundsInParent(mTempRect);
    node.addAction(&AccessibilityNodeInfo::AccessibilityAction::ACTION_CLICK);
    /* A key with a long-press affordance must advertise it (ExploreByTouch
     * Helper pattern): the host interception (the IME's language picker on
     * the globe/space keys) or the popupCharacters accent popup. This is
     * also what lets the semantic UI driver (auto-test's long-click) open
     * those. */
    node.addAction(&AccessibilityNodeInfo::AccessibilityAction::ACTION_LONG_CLICK);
    node.setEnabled(true);
    node.setClickable(true);
    node.setLongClickable(true);
}

bool KeyboardView::KeyboardViewTouchHelper::onPerformActionForVirtualView(int virtualViewId, int action, Bundle* arguments) {
    switch (action) {
        case AccessibilityNodeInfo::ACTION_CLICK: {
            // Same stale-id shape the node/event paths guard: a null slot
            // must not reach key->x below.
            if (virtualViewId < 0 || virtualViewId >= (int)mHost->mKeys.size()
                    || mHost->mKeys[virtualViewId] == nullptr) {
                return false;
            }
            // Same path a real touch takes (press feedback, multi-tap, commit).
            Keyboard::Key* key = mHost->mKeys[virtualViewId];
            mHost->detectAndSendKey(virtualViewId, key->x + key->width / 2, key->y + key->height / 2,
                    SystemClock::uptimeMillis());
            sendEventForVirtualView(virtualViewId, AccessibilityEvent::TYPE_VIEW_CLICKED);
            return true;
        }
        case AccessibilityNodeInfo::ACTION_LONG_CLICK: {
            // Same stale-id shape the node/event paths guard.
            if (virtualViewId < 0 || virtualViewId >= (int)mHost->mKeys.size()
                    || mHost->mKeys[virtualViewId] == nullptr) {
                return false;
            }
            /* Same path a real long-press takes: openPopupIfRequired consults
             * the host interception (the IME's language picker on the
             * globe/space keys) first, then the popupCharacters mini-keyboard.
             * The touch state it reads is set up to the long-press contract
             * (current key + long-press armed) and torn down after — there is
             * no finger to hold it. */
            mHost->mCurrentKey = virtualViewId;
            mHost->mInLongPress = true;
            const bool handled = mHost->openPopupIfRequired();
            mHost->mInLongPress = false;
            if (handled)
                sendEventForVirtualView(virtualViewId, AccessibilityEvent::TYPE_VIEW_LONG_CLICKED);
            return handled;
        }
    }
    return false;
}
}/*endof namespace*/
