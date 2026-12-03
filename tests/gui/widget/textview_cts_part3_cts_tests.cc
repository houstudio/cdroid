// Port of AOSP CTS TextViewTest — PART 3 (methods testQ* through testZ*, plus
// the two non-`test`-prefixed @Test methods at the file tail: measureConsistency
// and setGetShiftDrawingOffsetForStartOverhang).
// (cts/tests/tests/widget/src/android/widget/cts/TextViewTest.java,
//  android-16.0.0_r4 tree.) Sibling files carry the other two slices:
// part 1 = testA*–testG* (suite TextViewCts), part 2 = testH*–testP*
// (suite TextViewCts2).
//
// The CTS drives its fixture through ActivityTestRule + the shared
// TextViewCtsActivity layout. This port rebuilds the fixture in code on the
// shared stage (part2's idiom): the R.id.textview_text arm is a plain
// TextView with "Hello! Text view!", breakStrategy=simple, wrap/wrap
// (res/layout/textview_layout.xml:68); runOnUiThread+waitForIdleSync pairs
// collapse to inline calls + pumpUntilIdle on the single-threaded port.
//
// ---------------------------------------------------------------------------
// Dispositions.
//
// A. User-adjudicated permanent skips (2026-10-15, same class as the
//    parcel/IME adjudications) — the undo/redo family. onTextContextMenuItem
//    is ported for selectAll/cut/copy/paste only; the undo stack behind
//    android.R.id.undo/redo is not ported and never will be:
//      testUndo_insert / _delete / _imeInsertLatin / _imeInsertJapanese /
//      _imeInsertAndDeleteLatin / _imeAutoCorrection / _imeAutoCompletion /
//      _imeCancel / _imeEmptyBatch / _setText / _directAppend / _directInsert /
//      _noCursor / _textWatcher / _textWatcherDirectAppend / _shortcuts /
//      _saveInstanceState / _saveInstanceStateEmpty and testRedo_setText.
//
// B. Missing framework surface, GTEST_SKIP with the android-36 signatures
//    (~/Android/Sdk/sources/android-36/android/widget/TextView.java):
//      - getTextMetricsParams/setTextMetricsParams (:5405/:5418) —
//        testSetText_PrecomputedText, testTextLayoutParam.
//      - setFreezesText/getFreezesText (:7197/:7210) — now ported:
//        AccessFreezesText + the SaveInstanceState family run live.
//      - setOnEditorActionListener (:8288) — testSetOnEditorActionListener.
//      - setExtractedText (:10233, IME family) — testSetExtractedText.
//      - getFontVariationSettings/setFontVariationSettings (:5213/:5538, also
//        needs the multiaxis.ttf variation-axis test font) —
//        testSetGetFontVariationSettings{,_Api35}.
//      - setTextSelectHandle{,Left,Right} + getters (:3944-4097) — the six
//        testSelectHandleDrawable_* cannot-arms.
//      - get/setShiftDrawingOffsetForStartOverhang (:5023/:5003) —
//        testShiftDrawingOffsetForStartOverhang_ByXml_{false,true} and the
//        tail setGetShiftDrawingOffsetForStartOverhang.
//      - setTextClassifier (:15457; android.view.textclassifier not ported) —
//        testSmartSelection{,_dragSelection,_resetSelection} and
//        testTextActionModeCallback_loadsHandleDrawables (also rides the
//        missing select-handle drawables + a11y ACTION_SET_SELECTION).
//      - set/getCustomSelectionActionModeCallback (:15402/:15412) and
//        setCustomInsertionActionModeCallback (:15440) — NOW PORTED (the
//        ActionMode callback family landed); testSetAndGetCustomInsertionActionMode
//        runs live below, testSetAndGetCustomSelectionActionModeCallback still
//        needs its a11y ACTION_SET_SELECTION driver.
//      - setLineHeight(int unit, float size) (:6584) — testSetLineHeightInUnits
//        and the negativeSp/Dp/Px trio (only setLineHeight(int) is ported).
//      - testSendAccessibilityContentChangeTypeErrorAndInvalid — a11y-family
//        standard skip (UiAutomation event subscription).
//
// C. XML/style fixture cases. The fixture pak wave (f137b377d) landed the
//    aapt2-compiled layouts/styles; this batch opened what runs green live:
//    testXmlIsSingleLineTrue (layout/textview_singleline) and
//    testXmlTextAppearance (layout/textview_textappearance, the full
//    style-vs-textAppearance override matrix incl. shadow layers and the
//    monospace/serif identity checks) inflate their fixtures through the
//    binary XmlBlock::Parser.
//    testTextAttr (layout/textview_textattr, the XML-attribute battery incl.
//    the null-typeface contract) and testSetTextAppearance (the
//    TextAppearance_All/Colors/NotColors/Style style battery) also run live
//    since the 1128 gap fix: readTextAppearance's tail no longer fabricates a
//    DEFAULT face for an unset fontFamily, so setTypefaceFromAttrs'
//    both-null branch lands setTypeface(nullptr) exactly as AOSP
//    (TextView.java:2415) — both ran as one-assert reds against the old
//    fabricator (textview.cc:217-219) on 2026-11-28.
//    Still skipped on plain test-asset gaps (no android-36 signature):
//    testTextAttr_zeroTextSize (the textview_textAttr_zeroTextSize block is
//    not in the pak), testXmlIsSingleLineFalse (the fixture is in the pak, a
//    one-line mirror of the live true arm, unclaimed),
//    testUseBoundsForWidth_ByXml_{false,true},
//    testUseLocalePreferredLineHeightForMinimum{True,False}{TextView,EditText}.
//    The DEFAULT halves of the useLocalePreferredLineHeightForMinimum family
//    are ported live (they assert the no-attr default, which a code-built
//    view represents exactly).
//
// Known expected reds carried by live cases (framework gaps, listed for the
// review wave; NOT pre-disabled):
//  - SetText2: the three IndexOutOfBoundsException arms — the port's
//    TextView::setText(vector<char16_t>, start, len) does not validate
//    start/len (CharWrapper stores them verbatim, textview.cc).
//  - SetText3 / SetText: the setText(-1) NotFoundException arm —
//    ResourcesImpl::getString returns "" for an unknown id (resourcesimpl.cc:298),
//    no throw.
//  - SetTextAppearance: n/a (runs live since the 1128 readTextAppearance
//    fix; part 1's testDeprecatedSetTextAppearance still skips on the same
//    fixed seam — its skip body documents the tail that no longer exists).
//  - SetFirstBaselineToTopHeight_negative / SetLastBaselineToBottomHeight_negative /
//    SetLineHeight_negative: the port setters have no IllegalArgumentException
//    validation (textview.cc:3106 setLineHeight, setFirstBaselineToTopHeight).
//  - TextLocales: the setTextLocale(null)/setTextLocales(null-or-empty)
//    IllegalArgumentException arms — the port setters have no validation.
//  - SetGetBreakStrategy: the port's plain-TextView default is
//    BREAK_STRATEGY_SIMPLE (textview.h:110); CTS expects the theme default
//    HIGH_QUALITY (the textViewStyle item). EditText default matches.
//  - SetSpannableFactory: the port's setSpannableFactory/setEditableFactory
//    immediately re-runs setText(mText) (textview.cc:6277), so a fresh
//    fixture may report one extra factory call vs the Mockito `never()`
//    expectation right after installing the factory.
//  - TextIsSelectableFocusAndOnClick: leans on touch-mode focus semantics
//    (first tap focuses vs clicks); the headless stage is not in touch mode,
//    so the isInTouchMode/isFocused legs may diverge.
// ---------------------------------------------------------------------------

#include <gtest/gtest.h>

#include <climits>
#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include <core/app.h>                    // fine-grained (no umbrella cdroid.h)
#include <core/systemclock.h>
#include <core/typeface.h>
#include <content/LocaleList.h>
#include <content/typedvalue.h>
#include <widget/editorinfo.h>
#include <app/uiautomation.h>
#include <view/accessibility/accessibilitynodeinfo.h>   // ACTION_SET_SELECTION args
#include <core/bundle.h>
#include <widget/edittext.h>
#include <text/String.h>
#include <text/editable.h>
#include <text/parcelablespan.h>          // make_span_filter<T>
#include <text/style/clickablespan.h>     // URLSpan
#include <text/style/characterstyles.h>   // UnderlineSpan
#include <view/extractedtext.h>
#include <text/inputtype.h>
#include <text/layout.h>
#include <text/linebreakconfig.h>
#include <text/selection.h>
#include <text/spannablestring.h>
#include <text/spannablestringbuilder.h>
#include <text/textutils.h>
#include <text/textwatcher.h>
#include <text/method/keylistener.h>
#include <text/method/linkmovementmethod.h>
#include <text/method/qwertykeylistener.h>
#include <text/method/textkeylistener.h>
#include <text/method/singlelinetransformationmethod.h>
#include <text/method/transformationmethod.h>
#include <text/method/digitskeylistener.h>
#include <text/style/replacementspan.h>
#include <drawable/colordrawable.h>
#include <view/gravity.h>
#include <view/keyevent.h>
#include <view/layoutinflater.h>
#include <view/motionevent.h>
#include <view/view.h>
#include <view/viewconfiguration.h>
#include <view/viewgroup.h>
#include <widget/framelayout.h>
#include <widget/linearlayout.h>
#include <widget/scroller.h>
#include <widget/textview.h>
#include <widget/edittext.h>
#include <widget/internal_R.h>

#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

// CTS TextViewTest.java:208.
const std::string LONG_TEXT =
        "This is a really long string which exceeds "
        "the width of the view. New devices have a much larger screen which "
        "actually enables long strings to be displayed with no fading. "
        "I have made this string longer to fix this case. If you are correcting "
        "this text, I would love to see the kind of devices you guys now use!";
// CTS TextViewTest.java:213.
constexpr long TIMEOUT_MS = 5000;

// CTS MockTextView (android.widget.cts.MockTextView): a TextView that lifts
// the protected hooks the tests observe back into public view. Only the
// hooks this slice needs are lifted.
class CtsMockTextView : public TextView {
public:
    explicit CtsMockTextView(Context* context) : TextView(context) {}

    // testSetShadowLayer (protected in View).
    bool isPaddingOffsetRequiredPublic() const { return TextView::isPaddingOffsetRequired(); }
    int leftPaddingOffsetPublic() { return TextView::getLeftPaddingOffset(); }
    int topPaddingOffsetPublic() { return TextView::getTopPaddingOffset(); }
    int rightPaddingOffsetPublic() { return TextView::getRightPaddingOffset(); }
    int bottomPaddingOffsetPublic() { return TextView::getBottomPaddingOffset(); }

    // The text-direction / hyphenation legs call onPreDraw() to freeze the
    // layout (protected in TextView).
    bool onPreDrawPublic() { return TextView::onPreDraw(); }

    // testSetFrame / testVerifyDrawable (protected).
    // NOTE: the port's View::setFrame is (x, y, width, height) — the AOSP
    // (left, top, right, bottom) quad is translated at the call sites below.
    bool setFramePublic(int left, int top, int width, int height) {
        return TextView::setFrame(left, top, width, height);
    }
    bool verifyDrawablePublic(Drawable* who) const { return TextView::verifyDrawable(who); }
};

// CTS MockTextWatcher (TextViewTest.java:9946): flag-per-callback recorder.
// The port's TextWatcher carries std::function members; the flags live on
// this object and the lambdas capture it (addTextChangedListener stores a
// copy whose lambdas still target the original, spannable_core_tests idiom).
class MockTextWatcher : public TextWatcher {
private:
    bool mHasCalledAfterTextChanged = false;
    bool mHasCalledBeforeTextChanged = false;
    bool mHasOnTextChanged = false;
public:
    MockTextWatcher() {
        beforeTextChanged = [this](CharSequence&, int, int, int) {
            mHasCalledBeforeTextChanged = true;
        };
        onTextChanged = [this](CharSequence&, int, int, int) {
            mHasOnTextChanged = true;
        };
        afterTextChanged = [this](Editable&) {
            mHasCalledAfterTextChanged = true;
        };
    }
    void reset() {
        mHasCalledAfterTextChanged = false;
        mHasCalledBeforeTextChanged = false;
        mHasOnTextChanged = false;
    }
    bool hasCalledAfterTextChanged() const { return mHasCalledAfterTextChanged; }
    bool hasCalledBeforeTextChanged() const { return mHasCalledBeforeTextChanged; }
    bool hasCalledOnTextChanged() const { return mHasOnTextChanged; }
};

class TextViewCts3 : public testing::Test {
protected:
    TextView* mTextView = nullptr;  // the R.id.textview_text fixture

    void SetUp() override {
        mTextView = newTextViewFixture();
        GUIEnvironment::content()->addView(mTextView, 0);
        pumpFor(100);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mTextView);
        pumpFor(50);
        delete mTextView;
        pumpFor(50);
    }

    // The CTS's R.id.textview_text arm (res/layout/textview_layout.xml:68):
    // a plain TextView with "Hello! Text view!", breakStrategy=simple, wrap/wrap.
    static TextView* newTextViewFixture() {
        TextView* tv = new TextView(&App::getInstance());
        tv->setText("Hello! Text view!");
        tv->setBreakStrategy(Layout::BREAK_STRATEGY_SIMPLE);
        tv->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        return tv;
    }

    // CTS createTextView (TextViewTest.java:10013): forces the roboto
    // typeface (the port falls back to the default family when roboto is
    // absent). Not attached to the stage unless a test adds it.
    static TextView* createTextView() {
        TextView* textView = new TextView(&App::getInstance());
        textView->setTypeface(Typeface::create("roboto", Typeface::NORMAL));
        return textView;
    }

    // createTextView on the mock subclass — for the cases that must also
    // reach the protected onPreDraw() to freeze the layout.
    static CtsMockTextView* createMockTextView() {
        CtsMockTextView* textView = new CtsMockTextView(&App::getInstance());
        textView->setTypeface(Typeface::create("roboto", Typeface::NORMAL));
        return textView;
    }

    // The CTS set*(pixels) helpers (TextViewTest.java:9809+): run on the UI
    // thread + waitForIdleSync — on the single-threaded port that is set +
    // drain the shared looper so the relayout lands.
    void setWidth(int pixels) { mTextView->setWidth(pixels); pumpUntilIdle(); }
    void setMinWidth(int pixels) { mTextView->setMinWidth(pixels); pumpUntilIdle(); }
    void setMaxWidth(int pixels) { mTextView->setMaxWidth(pixels); pumpUntilIdle(); }
    void setHeight(int pixels) { mTextView->setHeight(pixels); pumpUntilIdle(); }
    void setMinHeight(int pixels) { mTextView->setMinHeight(pixels); pumpUntilIdle(); }
    void setMaxHeight(int pixels) { mTextView->setMaxHeight(pixels); pumpUntilIdle(); }
    void setMinLines(int minLines) { mTextView->setMinLines(minLines); pumpUntilIdle(); }
    void setLines(int lines) { mTextView->setLines(lines); pumpUntilIdle(); }
    void setMaxLines(int lines) { mTextView->setMaxLines(lines); pumpUntilIdle(); }
    void setMinEms(int ems) { mTextView->setMinEms(ems); pumpUntilIdle(); }
    void setMaxEms(int ems) { mTextView->setMaxEms(ems); pumpUntilIdle(); }
    void setEms(int ems) { mTextView->setEms(ems); pumpUntilIdle(); }
    void setLineSpacing(float add, float mult) {
        mTextView->setLineSpacing(add, mult);
        pumpUntilIdle();
    }
    void setHorizontallyScrolling(bool whether) {
        mTextView->setHorizontallyScrolling(whether);
        pumpUntilIdle();
    }

    // CTS setSpannableText (TextViewTest.java:9831).
    void setSpannableText(TextView* tv, const std::string& content) {
        tv->setText(new String(content), TextView::BufferType::SPANNABLE);
        pumpUntilIdle();
    }

    // CTS initTextViewForTyping (TextViewTest.java:254): promote the fixture
    // to editable and focus it so simulated typing lands. The CTS also
    // disables smart selection via setTextClassifier(NO_OP) — TextClassifier
    // is not ported (android-36 TextView.java:15457).
    void initTextViewForTyping() {
        mTextView->setKeyListener(
                QwertyKeyListener::getInstance(false, TextKeyListener::Capitalize::NONE));
        mTextView->setText(new String(""), TextView::BufferType::EDITABLE);
        mTextView->requestFocus();
        pumpUntilIdle();
    }

    // One injected pointer event (Instrumentation.sendPointerSync): dispatch
    // through the view itself, view-local coordinates (abslistview_cts idiom).
    static void dispatchTouch(TextView* view, int action, float x, float y,
            nsecs_t downTime, nsecs_t eventTime) {
        MotionEvent* event = MotionEvent::obtain(downTime, eventTime, action, x, y, 0);
        view->dispatchTouchEvent(*event);
        event->recycle();
    }

    // CtsTouchUtils.emulateTapOnViewCenter: DOWN at the center, a
    // within-slop MOVE, and an UP with the DOWN's event time.
    static void emulateTapOnViewCenter(TextView* view) {
        const int touchSlop = ViewConfiguration::get(view->getContext())
                .getScaledTouchSlop();
        const float x = view->getWidth() / 2.f;
        const float y = view->getHeight() / 2.f;
        const nsecs_t downTime = SystemClock::uptimeMillis();
        dispatchTouch(view, MotionEvent::ACTION_DOWN, x, y, downTime, downTime);
        dispatchTouch(view, MotionEvent::ACTION_MOVE, x + touchSlop / 2.f,
                y + touchSlop / 2.f, downTime, downTime);
        dispatchTouch(view, MotionEvent::ACTION_UP, x, y, downTime, downTime);
        pumpFor(100);
    }

    // The same tap routed through the owning window — the pipeline
    // Instrumentation.sendPointerSync actually rides (the event enters at
    // the root window, ViewRootImpl.processPointerEvent, where AOSP enters
    // touch mode on ACTION_DOWN before the tree sees the event). Tests that
    // observe isInTouchMode()/touch-mode focus semantics must tap this way.
    static void emulateTapOnViewCenterThroughWindow(TextView* view) {
        const float x = view->getWidth() / 2.f;
        const float y = view->getHeight() / 2.f;
        int pos[2] = {0, 0};
        view->getLocationInWindow(pos);
        const float wx = pos[0] + x;
        const float wy = pos[1] + y;
        const nsecs_t downTime = SystemClock::uptimeMillis();
        MotionEvent* event = MotionEvent::obtain(downTime, downTime,
                MotionEvent::ACTION_DOWN, wx, wy, 0);
        view->getRootView()->dispatchPointerEvent(*event);
        event->recycle();
        event = MotionEvent::obtain(downTime, downTime, MotionEvent::ACTION_MOVE,
                wx + 1, wy + 1, 0);
        view->getRootView()->dispatchPointerEvent(*event);
        event->recycle();
        event = MotionEvent::obtain(downTime, downTime, MotionEvent::ACTION_UP,
                wx, wy, 0);
        view->getRootView()->dispatchPointerEvent(*event);
        event->recycle();
        pumpFor(100);
    }

    // CtsTouchUtils.emulateLongPressOnViewCenter: DOWN at the center held
    // past the long-press timeout, then UP.
    static void emulateLongPressOnViewCenter(TextView* view) {
        const float x = view->getWidth() / 2.f;
        const float y = view->getHeight() / 2.f;
        const nsecs_t downTime = SystemClock::uptimeMillis();
        dispatchTouch(view, MotionEvent::ACTION_DOWN, x, y, downTime, downTime);
        pumpFor(ViewConfiguration::getLongPressTimeout() + 100);
        dispatchTouch(view, MotionEvent::ACTION_UP, x, y, downTime,
                SystemClock::uptimeMillis());
        pumpFor(100);
    }

    // Java Math.round(float): floor(x + 0.5) as an int.
    static int javaRound(float value) {
        return (int) std::floor(value + 0.5f);
    }

    // Spannable handle for the CTS's `(Spannable) mTextView.getText()` casts.
    static Spannable* spannableOf(TextView* tv) {
        return dynamic_cast<Spannable*>(&tv->getText());
    }
};

// ---------------------------------------------------------------------------
// testS* (file order from here on)
// ---------------------------------------------------------------------------

// CTS testSetShadowLayer (TextViewTest.java:878).
TEST_F(TextViewCts3, SetShadowLayer) {
    // test values
    CtsMockTextView mockTextView(&App::getInstance());

    mockTextView.setShadowLayer(1.0f, 0.3f, 0.4f, 0xFF00FFFF /* Color.CYAN */);
    EXPECT_EQ(0xFF00FFFF, mockTextView.getShadowColor());
    EXPECT_NEAR(0.3f, mockTextView.getShadowDx(), 0.0f);
    EXPECT_NEAR(0.4f, mockTextView.getShadowDy(), 0.0f);
    EXPECT_NEAR(1.0f, mockTextView.getShadowRadius(), 0.0f);

    // shadow is placed to the left and below the text
    mockTextView.setShadowLayer(1.0f, 0.3f, 0.3f, 0xFF00FFFF);
    EXPECT_TRUE(mockTextView.isPaddingOffsetRequiredPublic());
    EXPECT_EQ(0, mockTextView.leftPaddingOffsetPublic());
    EXPECT_EQ(0, mockTextView.topPaddingOffsetPublic());
    EXPECT_EQ(1, mockTextView.rightPaddingOffsetPublic());
    EXPECT_EQ(1, mockTextView.bottomPaddingOffsetPublic());

    // shadow is placed to the right and above the text
    mockTextView.setShadowLayer(1.0f, -0.8f, -0.8f, 0xFF00FFFF);
    EXPECT_TRUE(mockTextView.isPaddingOffsetRequiredPublic());
    EXPECT_EQ(-1, mockTextView.leftPaddingOffsetPublic());
    EXPECT_EQ(-1, mockTextView.topPaddingOffsetPublic());
    EXPECT_EQ(0, mockTextView.rightPaddingOffsetPublic());
    EXPECT_EQ(0, mockTextView.bottomPaddingOffsetPublic());

    // no shadow
    mockTextView.setShadowLayer(0.0f, 0.0f, 0.0f, 0xFF00FFFF);
    EXPECT_FALSE(mockTextView.isPaddingOffsetRequiredPublic());
    EXPECT_EQ(0, mockTextView.leftPaddingOffsetPublic());
    EXPECT_EQ(0, mockTextView.topPaddingOffsetPublic());
    EXPECT_EQ(0, mockTextView.rightPaddingOffsetPublic());
    EXPECT_EQ(0, mockTextView.bottomPaddingOffsetPublic());
}

// CTS testSetSelectAllOnFocus (TextViewTest.java:915). The CTS loads
// R.layout.textview_selectallonfocus; this rebuilds the two arms the test
// touches in code: selectAllOnFocus_default (textIsSelectable + focusable,
// no selectAllOnFocus attr) and selectAllOnFocus_placeholder (same). Both
// XML arms are match_parent x wrap_content (like the root LinearLayout) —
// match_parent width matters: an empty-text arm at wrap_content measures
// 0-wide and a laid-out 0-size view can't take focus (View.canTakeFocus,
// View.java:18481), so the CTS's focus ping-pong would stall.
TEST_F(TextViewCts3, SetSelectAllOnFocus) {
    LinearLayout* top = new LinearLayout(&App::getInstance());
    top->setOrientation(LinearLayout::VERTICAL);
    TextView* target = new TextView(&App::getInstance());
    target->setTextIsSelectable(true);
    target->setFocusable(true);
    TextView* placeholder = new TextView(&App::getInstance());
    placeholder->setTextIsSelectable(true);
    placeholder->setFocusable(true);
    top->addView(target, ViewGroup::LayoutParams::MATCH_PARENT,
                 ViewGroup::LayoutParams::WRAP_CONTENT);
    top->addView(placeholder, ViewGroup::LayoutParams::MATCH_PARENT,
                 ViewGroup::LayoutParams::WRAP_CONTENT);
    GUIEnvironment::content()->removeView(mTextView);
    GUIEnvironment::content()->addView(top, 0);
    pumpFor(100);

    TextView*& mTv = target;  // the CTS's mTextView
    const std::string content = "This is the content";
    const std::string blank = "";
    mTv->setText(new String(blank), TextView::BufferType::SPANNABLE);
    // change the focus
    placeholder->requestFocus();
    pumpUntilIdle();
    EXPECT_FALSE(mTv->isFocused());
    mTv->requestFocus();
    pumpUntilIdle();
    EXPECT_TRUE(mTv->isFocused());

    EXPECT_EQ(mTv->getSelectionStart(), mTv->getSelectionEnd());

    mTv->setText(new String(content), TextView::BufferType::SPANNABLE);
    mTv->setSelectAllOnFocus(true);
    // change the focus
    placeholder->requestFocus();
    pumpUntilIdle();
    EXPECT_FALSE(mTv->isFocused());
    mTv->requestFocus();
    pumpUntilIdle();
    EXPECT_TRUE(mTv->isFocused());

    EXPECT_EQ(0, mTv->getSelectionStart());
    EXPECT_EQ((int) content.length(), mTv->getSelectionEnd());

    Selection::setSelection(spannableOf(mTv), 0);
    mTv->setSelectAllOnFocus(false);
    // change the focus
    placeholder->requestFocus();
    pumpUntilIdle();
    EXPECT_FALSE(mTv->isFocused());
    mTv->requestFocus();
    pumpUntilIdle();
    EXPECT_TRUE(mTv->isFocused());

    EXPECT_EQ(mTv->getSelectionStart(), mTv->getSelectionEnd());

    mTv->setText(new String(blank), TextView::BufferType::SPANNABLE);
    mTv->setSelectAllOnFocus(true);
    // change the focus
    placeholder->requestFocus();
    pumpUntilIdle();
    EXPECT_FALSE(mTv->isFocused());
    mTv->requestFocus();
    pumpUntilIdle();
    EXPECT_TRUE(mTv->isFocused());

    EXPECT_EQ(0, mTv->getSelectionStart());
    EXPECT_EQ((int) blank.length(), mTv->getSelectionEnd());

    Selection::setSelection(spannableOf(mTv), 0);
    mTv->setSelectAllOnFocus(false);
    // change the focus
    placeholder->requestFocus();
    pumpUntilIdle();
    EXPECT_FALSE(mTv->isFocused());
    mTv->requestFocus();
    pumpUntilIdle();
    EXPECT_TRUE(mTv->isFocused());

    EXPECT_EQ(mTv->getSelectionStart(), mTv->getSelectionEnd());

    GUIEnvironment::content()->removeView(top);
    delete top;
}

// CTS testSetMaxLines_toZero_shouldNotDisplayAnyLines (TextViewTest.java:1172).
TEST_F(TextViewCts3, SetMaxLinesToZeroShouldNotDisplayAnyLines) {
    mTextView->setPadding(0, 0, 0, 0);
    mTextView->setText(new String("Single"));
    mTextView->setMaxLines(0);
    pumpUntilIdle();

    const int expectedHeight = mTextView->getTotalPaddingBottom()
            + mTextView->getTotalPaddingTop();

    EXPECT_EQ(expectedHeight, mTextView->getHeight());

    mTextView->setText(new String("Two\nLines"));
    pumpUntilIdle();
    EXPECT_EQ(expectedHeight, mTextView->getHeight());

    mTextView->setTextIsSelectable(true);
    pumpUntilIdle();
    EXPECT_EQ(expectedHeight, mTextView->getHeight());
}

// CTS testWidth (TextViewTest.java:1196).
TEST_F(TextViewCts3, Width) {
    const int originalWidth = mTextView->getWidth();

    int newWidth = mTextView->getWidth() / 8;
    setWidth(newWidth);
    EXPECT_EQ(newWidth, mTextView->getWidth());
    EXPECT_EQ(newWidth, mTextView->getMaxWidth());
    EXPECT_EQ(newWidth, mTextView->getMinWidth());

    // Min Width
    newWidth = originalWidth + 1;
    setMinWidth(newWidth);
    EXPECT_EQ(1, mTextView->getLineCount());
    EXPECT_EQ(newWidth, mTextView->getWidth());
    EXPECT_EQ(newWidth, mTextView->getMinWidth());

    newWidth = originalWidth - 1;
    setMinWidth(originalWidth - 1);
    EXPECT_EQ(2, mTextView->getLineCount());
    EXPECT_EQ(newWidth, mTextView->getWidth());
    EXPECT_EQ(newWidth, mTextView->getMinWidth());

    // Width
    newWidth = originalWidth + 1;
    setWidth(newWidth);
    EXPECT_EQ(1, mTextView->getLineCount());
    EXPECT_EQ(newWidth, mTextView->getWidth());
    EXPECT_EQ(newWidth, mTextView->getMaxWidth());
    EXPECT_EQ(newWidth, mTextView->getMinWidth());

    newWidth = originalWidth - 1;
    setWidth(newWidth);
    EXPECT_EQ(2, mTextView->getLineCount());
    EXPECT_EQ(newWidth, mTextView->getWidth());
    EXPECT_EQ(newWidth, mTextView->getMaxWidth());
    EXPECT_EQ(newWidth, mTextView->getMinWidth());

    // setting ems should cause getMaxWidth/getMinWidth to return -1
    setEms(1);
    EXPECT_EQ(-1, mTextView->getMaxWidth()) << "Setting ems should return -1 for maxWidth";
    EXPECT_EQ(-1, mTextView->getMinWidth()) << "Setting ems should return -1 for maxWidth";
}

// CTS testSetMinEms (TextViewTest.java:1241).
TEST_F(TextViewCts3, SetMinEms) {
    EXPECT_EQ(1, mTextView->getLineCount());

    const int originalWidth = mTextView->getWidth();
    const int originalEms = originalWidth / mTextView->getLineHeight();

    setMinEms(originalEms + 1);
    EXPECT_EQ((originalEms + 1) * mTextView->getLineHeight(), mTextView->getWidth());
    EXPECT_EQ(-1, mTextView->getMinWidth());
    EXPECT_EQ(originalEms + 1, mTextView->getMinEms());

    setMinEms(originalEms - 1);
    EXPECT_EQ(originalWidth, mTextView->getWidth());
    EXPECT_EQ(-1, mTextView->getMinWidth());
    EXPECT_EQ(originalEms - 1, mTextView->getMinEms());

    setMinWidth(1);
    EXPECT_EQ(-1, mTextView->getMinEms());
}

// CTS testSetMaxEms (TextViewTest.java:1263).
TEST_F(TextViewCts3, SetMaxEms) {
    EXPECT_EQ(1, mTextView->getLineCount());

    const int originalWidth = mTextView->getWidth();
    const int originalEms = originalWidth / mTextView->getLineHeight();

    setMaxEms(originalEms + 1);
    EXPECT_EQ(1, mTextView->getLineCount());
    EXPECT_EQ(originalWidth, mTextView->getWidth());
    EXPECT_EQ(-1, mTextView->getMaxWidth());
    EXPECT_EQ(originalEms + 1, mTextView->getMaxEms());

    setMaxEms(originalEms - 1);
    EXPECT_LT(1, mTextView->getLineCount());
    EXPECT_EQ((originalEms - 1) * mTextView->getLineHeight(), mTextView->getWidth());
    EXPECT_EQ(-1, mTextView->getMaxWidth());
    EXPECT_EQ(originalEms - 1, mTextView->getMaxEms());

    setMaxWidth(originalWidth);
    EXPECT_EQ(-1, mTextView->getMaxEms());
}

// CTS testSetEms (TextViewTest.java:1287).
TEST_F(TextViewCts3, SetEms) {
    EXPECT_EQ(1, mTextView->getLineCount()) << "check height";
    const int originalWidth = mTextView->getWidth();
    const int originalEms = originalWidth / mTextView->getLineHeight();

    setEms(originalEms + 1);
    EXPECT_EQ(1, mTextView->getLineCount());
    EXPECT_EQ((originalEms + 1) * mTextView->getLineHeight(), mTextView->getWidth());
    EXPECT_EQ(-1, mTextView->getMinWidth());
    EXPECT_EQ(-1, mTextView->getMaxWidth());
    EXPECT_EQ(originalEms + 1, mTextView->getMinEms());
    EXPECT_EQ(originalEms + 1, mTextView->getMaxEms());

    setEms(originalEms - 1);
    EXPECT_LT(1, mTextView->getLineCount());
    EXPECT_EQ((originalEms - 1) * mTextView->getLineHeight(), mTextView->getWidth());
    EXPECT_EQ(-1, mTextView->getMinWidth());
    EXPECT_EQ(-1, mTextView->getMaxWidth());
    EXPECT_EQ(originalEms - 1, mTextView->getMinEms());
    EXPECT_EQ(originalEms - 1, mTextView->getMaxEms());
}

// CTS testSetLineSpacing (TextViewTest.java:1311).
TEST_F(TextViewCts3, SetLineSpacing) {
    TextView* tv = new TextView(&App::getInstance());
    GUIEnvironment::content()->addView(tv, 1);
    pumpUntilIdle();
    const int originalLineHeight = tv->getLineHeight();

    // normal
    float add = 1.2f;
    float mult = 1.4f;
    tv->setLineSpacing(add, mult);
    pumpUntilIdle();
    EXPECT_EQ(javaRound(originalLineHeight * mult + add), tv->getLineHeight());
    add = 0.0f;
    mult = 1.4f;
    tv->setLineSpacing(add, mult);
    pumpUntilIdle();
    EXPECT_EQ(javaRound(originalLineHeight * mult + add), tv->getLineHeight());

    // abnormal
    add = -1.2f;
    mult = 1.4f;
    tv->setLineSpacing(add, mult);
    pumpUntilIdle();
    EXPECT_EQ(javaRound(originalLineHeight * mult + add), tv->getLineHeight());
    add = -1.2f;
    mult = -1.4f;
    tv->setLineSpacing(add, mult);
    pumpUntilIdle();
    EXPECT_EQ(javaRound(originalLineHeight * mult + add), tv->getLineHeight());
    add = 1.2f;
    mult = 0.0f;
    tv->setLineSpacing(add, mult);
    pumpUntilIdle();
    EXPECT_EQ(javaRound(originalLineHeight * mult + add), tv->getLineHeight());

    // edge
    add = 1.4e-45f /* Float.MIN_VALUE */;
    mult = 1.4e-45f;
    tv->setLineSpacing(add, mult);
    pumpUntilIdle();
    EXPECT_EQ(javaRound(originalLineHeight * mult + add), tv->getLineHeight());

    // edge case where the behavior of Math.round() deviates from
    // FastMath.round(), requiring us to use an explicit 0 value
    add = 3.4e38f /* Float.MAX_VALUE */;
    mult = 3.4e38f;
    tv->setLineSpacing(add, mult);
    pumpUntilIdle();
    EXPECT_EQ(0, tv->getLineHeight());

    GUIEnvironment::content()->removeView(tv);
    delete tv;
}

// CTS testSetEditableFactory (TextViewTest.java:1426). Mockito
// spy/verify(never()/times(1)) becomes a call-counting factory closure.
// The CTS's setEditableFactory(null) NPE arm is adapted out: the port's
// factory seam is a std::function reference with no null form.
TEST_F(TextViewCts3, SetEditableFactory) {
    TextView* tv = createTextView();
    const std::string text = "sample";
    int newEditableCalls = 0;

    tv->setEditableFactory([&newEditableCalls](CharSequence* cs) -> Editable* {
        newEditableCalls++;
        return new SpannableStringBuilder(cs);
    });

    tv->setText(new String(text));
    EXPECT_EQ(0, newEditableCalls);

    tv->setText(new String(text), TextView::BufferType::SPANNABLE);
    EXPECT_EQ(0, newEditableCalls);

    tv->setText(new String(text), TextView::BufferType::NORMAL);
    EXPECT_EQ(0, newEditableCalls);

    tv->setText(new String(text), TextView::BufferType::EDITABLE);
    EXPECT_EQ(1, newEditableCalls);

    tv->setKeyListener(DigitsKeyListener::getInstance());
    newEditableCalls = 0;
    tv->setText(new String(text), TextView::BufferType::EDITABLE);
    EXPECT_EQ(1, newEditableCalls);

    delete tv;
}

// CTS testSetSpannableFactory (TextViewTest.java:1463). Same counting
// adaptation; the NPE arm is adapted out (std::function seam).
TEST_F(TextViewCts3, SetSpannableFactory) {
    TextView* tv = createTextView();
    const std::string text = "sample";
    int newSpannableCalls = 0;

    tv->setSpannableFactory([&newSpannableCalls](CharSequence* cs) -> Spannable* {
        newSpannableCalls++;
        return new SpannableString(cs, false);  // the port default factory's form
    });

    tv->setText(new String(text));
    EXPECT_EQ(0, newSpannableCalls);

    tv->setText(new String(text), TextView::BufferType::EDITABLE);
    EXPECT_EQ(0, newSpannableCalls);

    tv->setText(new String(text), TextView::BufferType::NORMAL);
    EXPECT_EQ(0, newSpannableCalls);

    tv->setText(new String(text), TextView::BufferType::SPANNABLE);
    EXPECT_EQ(1, newSpannableCalls);

    tv->setMovementMethod(LinkMovementMethod::getInstance());
    newSpannableCalls = 0;
    tv->setText(new String(text), TextView::BufferType::NORMAL);
    EXPECT_EQ(1, newSpannableCalls);

    delete tv;
}

// CTS testTextChangedListener (TextViewTest.java:1500).
TEST_F(TextViewCts3, TextChangedListener) {
    MockTextWatcher watcher0;
    MockTextWatcher watcher1;

    mTextView->addTextChangedListener(watcher0);
    mTextView->addTextChangedListener(watcher1);

    watcher0.reset();
    watcher1.reset();
    mTextView->setText(new String("Changed"));
    pumpUntilIdle();
    EXPECT_TRUE(watcher0.hasCalledBeforeTextChanged());
    EXPECT_TRUE(watcher0.hasCalledOnTextChanged());
    EXPECT_TRUE(watcher0.hasCalledAfterTextChanged());
    EXPECT_TRUE(watcher1.hasCalledBeforeTextChanged());
    EXPECT_TRUE(watcher1.hasCalledOnTextChanged());
    EXPECT_TRUE(watcher1.hasCalledAfterTextChanged());

    watcher0.reset();
    watcher1.reset();
    // BeforeTextChanged and OnTextChanged are called though the strings are same
    mTextView->setText(new String("Changed"));
    pumpUntilIdle();
    EXPECT_TRUE(watcher0.hasCalledBeforeTextChanged());
    EXPECT_TRUE(watcher0.hasCalledOnTextChanged());
    EXPECT_TRUE(watcher0.hasCalledAfterTextChanged());
    EXPECT_TRUE(watcher1.hasCalledBeforeTextChanged());
    EXPECT_TRUE(watcher1.hasCalledOnTextChanged());
    EXPECT_TRUE(watcher1.hasCalledAfterTextChanged());

    watcher0.reset();
    watcher1.reset();
    // BeforeTextChanged and OnTextChanged are called twice (The text is not
    // Editable, so in Append() it calls setText() first)
    mTextView->append(String("and appended"));
    pumpUntilIdle();
    EXPECT_TRUE(watcher0.hasCalledBeforeTextChanged());
    EXPECT_TRUE(watcher0.hasCalledOnTextChanged());
    EXPECT_TRUE(watcher0.hasCalledAfterTextChanged());
    EXPECT_TRUE(watcher1.hasCalledBeforeTextChanged());
    EXPECT_TRUE(watcher1.hasCalledOnTextChanged());
    EXPECT_TRUE(watcher1.hasCalledAfterTextChanged());

    watcher0.reset();
    watcher1.reset();
    // Methods are not called if the string does not change
    mTextView->append(String(""));
    pumpUntilIdle();
    EXPECT_FALSE(watcher0.hasCalledBeforeTextChanged());
    EXPECT_FALSE(watcher0.hasCalledOnTextChanged());
    EXPECT_FALSE(watcher0.hasCalledAfterTextChanged());
    EXPECT_FALSE(watcher1.hasCalledBeforeTextChanged());
    EXPECT_FALSE(watcher1.hasCalledOnTextChanged());
    EXPECT_FALSE(watcher1.hasCalledAfterTextChanged());

    watcher0.reset();
    watcher1.reset();
    mTextView->removeTextChangedListener(watcher1);
    mTextView->setText("");  // CTS: setText(null)
    pumpUntilIdle();
    EXPECT_TRUE(watcher0.hasCalledBeforeTextChanged());
    EXPECT_TRUE(watcher0.hasCalledOnTextChanged());
    EXPECT_TRUE(watcher0.hasCalledAfterTextChanged());
    EXPECT_FALSE(watcher1.hasCalledBeforeTextChanged());
    EXPECT_FALSE(watcher1.hasCalledOnTextChanged());
    EXPECT_FALSE(watcher1.hasCalledAfterTextChanged());
}

// CTS testSetTextKeepState1 (TextViewTest.java:1566). The CTS's 1-arg
// setTextKeepState(text) is not ported (android-36 TextView.java:7301
// delegates to setTextKeepState(text, mBufferType)); the preceding
// SPANNABLE setText in every arm means mBufferType == SPANNABLE at the call,
// so the 2-arg form with SPANNABLE is the identical call.
TEST_F(TextViewCts3, SetTextKeepState1) {
    TextView* tv = createTextView();

    const std::string longString = "very long content";
    const std::string shortString = "short";

    // selection is at the exact place which is inside the short string
    tv->setText(new String(longString), TextView::BufferType::SPANNABLE);
    Selection::setSelection(spannableOf(tv), 3);
    tv->setTextKeepState(new String(shortString), TextView::BufferType::SPANNABLE);
    EXPECT_EQ(shortString, std::string(tv->getText()));
    EXPECT_EQ(3, tv->getSelectionStart());
    EXPECT_EQ(3, tv->getSelectionEnd());

    // selection is at the exact place which is outside the short string
    tv->setText(new String(longString));
    Selection::setSelection(spannableOf(tv), (int) shortString.length() + 1);
    tv->setTextKeepState(new String(shortString), TextView::BufferType::SPANNABLE);
    EXPECT_EQ(shortString, std::string(tv->getText()));
    EXPECT_EQ((int) shortString.length(), tv->getSelectionStart());
    EXPECT_EQ((int) shortString.length(), tv->getSelectionEnd());

    // select the sub string which is inside the short string
    tv->setText(new String(longString));
    Selection::setSelection(spannableOf(tv), 1, 4);
    tv->setTextKeepState(new String(shortString), TextView::BufferType::SPANNABLE);
    EXPECT_EQ(shortString, std::string(tv->getText()));
    EXPECT_EQ(1, tv->getSelectionStart());
    EXPECT_EQ(4, tv->getSelectionEnd());

    // select the sub string which ends outside the short string
    tv->setText(new String(longString));
    Selection::setSelection(spannableOf(tv), 2, (int) shortString.length() + 1);
    tv->setTextKeepState(new String(shortString), TextView::BufferType::SPANNABLE);
    EXPECT_EQ(shortString, std::string(tv->getText()));
    EXPECT_EQ(2, tv->getSelectionStart());
    EXPECT_EQ((int) shortString.length(), tv->getSelectionEnd());

    // select the sub string which is outside the short string
    tv->setText(new String(longString));
    Selection::setSelection(spannableOf(tv),
            (int) shortString.length() + 1, (int) shortString.length() + 3);
    tv->setTextKeepState(new String(shortString), TextView::BufferType::SPANNABLE);
    EXPECT_EQ(shortString, std::string(tv->getText()));
    EXPECT_EQ((int) shortString.length(), tv->getSelectionStart());
    EXPECT_EQ((int) shortString.length(), tv->getSelectionEnd());

    delete tv;
}

// CTS testSetText2 (TextViewTest.java:1643): the char-array overload. The
// three IndexOutOfBounds arms are expected reds (the port does not validate
// start/len) and are carried verbatim.
TEST_F(TextViewCts3, SetText2) {
    const std::string string = "This is a test for setting text content by char array";
    const std::u16string u16 = TextUtils::utf8_utf16(string);
    const std::vector<char16_t> input(u16.begin(), u16.end());

    mTextView->setText(input, 0, (int) input.size());
    EXPECT_EQ(string, std::string(mTextView->getText()));

    mTextView->setText(input, 0, 5);
    EXPECT_EQ(string.substr(0, 5), std::string(mTextView->getText()));

    try {
        mTextView->setText(input, -1, (int) input.size());
        FAIL() << "Should throw exception if the start position is negative!";
    } catch (const std::exception&) {
    }

    try {
        mTextView->setText(input, 0, -1);
        FAIL() << "Should throw exception if the length is negative!";
    } catch (const std::exception&) {
    }

    try {
        mTextView->setText(input, 1, (int) input.size());
        FAIL() << "Should throw exception if the end position is out of index!";
    } catch (const std::exception&) {
    }

    mTextView->setText(input, 1, 0);
    EXPECT_EQ("", std::string(mTextView->getText()));
}

// CTS testSetText1 (TextViewTest.java:1678).
TEST_F(TextViewCts3, SetText1) {
    const std::string longString = "very long content";
    const std::string shortString = "short";

    // selection is at the exact place which is inside the short string
    mTextView->setText(new String(longString), TextView::BufferType::SPANNABLE);
    Selection::setSelection(spannableOf(mTextView), 3);
    mTextView->setTextKeepState(new String(shortString), TextView::BufferType::EDITABLE);
    EXPECT_NE(nullptr, dynamic_cast<Editable*>(&mTextView->getText()));
    EXPECT_EQ(shortString, std::string(mTextView->getText()));
    EXPECT_EQ(shortString, std::string(*mTextView->getEditableText()));
    EXPECT_EQ(3, mTextView->getSelectionStart());
    EXPECT_EQ(3, mTextView->getSelectionEnd());

    mTextView->setText(new String(shortString), TextView::BufferType::EDITABLE);
    EXPECT_NE(nullptr, dynamic_cast<Editable*>(&mTextView->getText()));
    EXPECT_EQ(shortString, std::string(mTextView->getText()));
    EXPECT_EQ(shortString, std::string(*mTextView->getEditableText()));
    // there is no selection.
    EXPECT_EQ(-1, mTextView->getSelectionStart());
    EXPECT_EQ(-1, mTextView->getSelectionEnd());

    // selection is at the exact place which is outside the short string
    mTextView->setText(new String(longString));
    Selection::setSelection(spannableOf(mTextView), (int) longString.length());
    mTextView->setTextKeepState(new String(shortString), TextView::BufferType::EDITABLE);
    EXPECT_NE(nullptr, dynamic_cast<Editable*>(&mTextView->getText()));
    EXPECT_EQ(shortString, std::string(mTextView->getText()));
    EXPECT_EQ(shortString, std::string(*mTextView->getEditableText()));
    EXPECT_EQ((int) shortString.length(), mTextView->getSelectionStart());
    EXPECT_EQ((int) shortString.length(), mTextView->getSelectionEnd());

    mTextView->setText(new String(shortString), TextView::BufferType::EDITABLE);
    EXPECT_NE(nullptr, dynamic_cast<Editable*>(&mTextView->getText()));
    EXPECT_EQ(shortString, std::string(mTextView->getText()));
    EXPECT_EQ(shortString, std::string(*mTextView->getEditableText()));
    // there is no selection.
    EXPECT_EQ(-1, mTextView->getSelectionStart());
    EXPECT_EQ(-1, mTextView->getSelectionEnd());

    // select the sub string which is inside the short string
    mTextView->setText(new String(longString));
    Selection::setSelection(spannableOf(mTextView), 1, (int) shortString.length() - 1);
    mTextView->setTextKeepState(new String(shortString), TextView::BufferType::EDITABLE);
    EXPECT_NE(nullptr, dynamic_cast<Editable*>(&mTextView->getText()));
    EXPECT_EQ(shortString, std::string(mTextView->getText()));
    EXPECT_EQ(shortString, std::string(*mTextView->getEditableText()));
    EXPECT_EQ(1, mTextView->getSelectionStart());
    EXPECT_EQ((int) shortString.length() - 1, mTextView->getSelectionEnd());

    mTextView->setText(new String(shortString), TextView::BufferType::EDITABLE);
    EXPECT_NE(nullptr, dynamic_cast<Editable*>(&mTextView->getText()));
    EXPECT_EQ(shortString, std::string(mTextView->getText()));
    EXPECT_EQ(shortString, std::string(*mTextView->getEditableText()));
    // there is no selection.
    EXPECT_EQ(-1, mTextView->getSelectionStart());
    EXPECT_EQ(-1, mTextView->getSelectionEnd());

    // select the sub string which ends outside the short string
    mTextView->setText(new String(longString));
    Selection::setSelection(spannableOf(mTextView), 2, (int) longString.length());
    mTextView->setTextKeepState(new String(shortString), TextView::BufferType::EDITABLE);
    EXPECT_NE(nullptr, dynamic_cast<Editable*>(&mTextView->getText()));
    EXPECT_EQ(shortString, std::string(mTextView->getText()));
    EXPECT_EQ(shortString, std::string(*mTextView->getEditableText()));
    EXPECT_EQ(2, mTextView->getSelectionStart());
    EXPECT_EQ((int) shortString.length(), mTextView->getSelectionEnd());

    mTextView->setText(new String(shortString), TextView::BufferType::EDITABLE);
    EXPECT_NE(nullptr, dynamic_cast<Editable*>(&mTextView->getText()));
    EXPECT_EQ(shortString, std::string(mTextView->getText()));
    EXPECT_EQ(shortString, std::string(*mTextView->getEditableText()));
    // there is no selection.
    EXPECT_EQ(-1, mTextView->getSelectionStart());
    EXPECT_EQ(-1, mTextView->getSelectionEnd());

    // select the sub string which is outside the short string
    mTextView->setText(new String(longString));
    Selection::setSelection(spannableOf(mTextView),
            (int) shortString.length() + 1, (int) shortString.length() + 3);
    mTextView->setTextKeepState(new String(shortString), TextView::BufferType::EDITABLE);
    EXPECT_NE(nullptr, dynamic_cast<Editable*>(&mTextView->getText()));
    EXPECT_EQ(shortString, std::string(mTextView->getText()));
    EXPECT_EQ(shortString, std::string(*mTextView->getEditableText()));
    EXPECT_EQ((int) shortString.length(), mTextView->getSelectionStart());
    EXPECT_EQ((int) shortString.length(), mTextView->getSelectionEnd());

    mTextView->setText(new String(shortString), TextView::BufferType::EDITABLE);
    EXPECT_NE(nullptr, dynamic_cast<Editable*>(&mTextView->getText()));
    EXPECT_EQ(shortString, std::string(mTextView->getText()));
    EXPECT_EQ(shortString, std::string(*mTextView->getEditableText()));
    // there is no selection.
    EXPECT_EQ(-1, mTextView->getSelectionStart());
    EXPECT_EQ(-1, mTextView->getSelectionEnd());
}

// CTS testSetText3 (TextViewTest.java:1778): setText(resId). The CTS reads
// R.string.text_view_hint; the framework string `ok` stands in (the value is
// round-tripped through getString, so identity is all that matters). The
// setText(-1) NotFoundException arm is an expected red (getString returns ""
// for unknown ids).
TEST_F(TextViewCts3, SetText3) {
    const int resId = internal::R::string::ok;
    const std::string result = App::getInstance().getString(resId);

    mTextView->setText(resId);
    EXPECT_EQ(result, std::string(mTextView->getText()));

    try {
        mTextView->setText(-1);
        FAIL() << "Should throw exception with illegal id";
    } catch (const std::exception&) {
    }
}

// CTS testSetText_PrecomputedText (TextViewTest.java:1796-1802). Opened:
// getTextMetricsParams landed; PrecomputedText.create rides it.
TEST_F(TextViewCts3, SetTextPrecomputedText) {
    TextView* tv = createTextView();
    PrecomputedText* measured = PrecomputedText::create(
            new String(u"This is an example text."), tv->getTextMetricsParams());
    tv->setText(measured);
    EXPECT_EQ(u"This is an example text.", tv->getText().toUTF16());
}

// CTS testSetTextUpdatesHeightAfterRemovingImageSpan (TextViewTest.java:1805).
// The CTS re-sets the SAME Spannable after each mutation; the port's
// setText(CharSequence*) transfers ownership, so each re-set hands the view a
// fresh deep copy (new SpannableString(text, false)) — the span mutations
// stay on the locally-owned original, exactly like the CTS object.
TEST_F(TextViewCts3, SetTextUpdatesHeightAfterRemovingImageSpan) {
    // Height calculation had problems when TextView had width: match_parent
    const int spanHeight = 100;
    SpannableString* text = new SpannableString(std::u16string(u"some text"));

    // prepare TextView, width: MATCH_PARENT
    TextView* tv = new TextView(&App::getInstance());
    tv->setSingleLine(true);
    tv->setTextSize(TypedValue::COMPLEX_UNIT_SP, 2);
    tv->setPadding(0, 0, 0, 0);
    tv->setIncludeFontPadding(false);
    tv->setText(new SpannableString(text, false));
    FrameLayout* layout = new FrameLayout(&App::getInstance());
    ViewGroup::LayoutParams* layoutParams = new ViewGroup::LayoutParams(
            ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::WRAP_CONTENT);
    // addView CONSUMES the explicit LayoutParams (addViewInner deletes the
    // caller's object and hands the child a copy - a port invention; 36
    // installs the argument itself). The CTS Java idiom reuses one LP for
    // addView + setLayoutParams; here the second use must be a fresh object
    // (reviewer 56, round 5).
    layout->addView(tv, layoutParams);
    layout->setLayoutParams(new ViewGroup::LayoutParams(*layoutParams));
    layout->setFitsSystemWindows(true);
    GUIEnvironment::content()->removeView(mTextView);
    GUIEnvironment::content()->addView(layout, 0);
    pumpUntilIdle();

    // measure height of text with no span
    const int heightWithoutSpan = tv->getHeight();
    EXPECT_LT(heightWithoutSpan, spanHeight) << "Text height should be smaller than span height";

    // add ImageSpan to text
    ColorDrawable* drawable = new ColorDrawable(0xFFFF0000);
    drawable->setBounds(0, 0, spanHeight, spanHeight);
    ImageSpan* span = new ImageSpan(drawable);
    text->setSpan(span, 0, 1, Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    tv->setText(new SpannableString(text, false));
    pumpUntilIdle();

    // measure height with span
    const int heightWithSpan = tv->getHeight();
    EXPECT_GE(heightWithSpan, spanHeight)
            << "Text height should be greater or equal than span height";

    // remove the span
    text->removeSpan(span);
    tv->setText(new SpannableString(text, false));
    pumpUntilIdle();

    const int heightAfterRemoveSpan = tv->getHeight();
    EXPECT_EQ(heightWithoutSpan, heightAfterRemoveSpan)
            << "Text height should be same after removing the span";

    GUIEnvironment::content()->removeView(layout);
    delete layout;
    delete drawable;
    delete text;
}

// CTS testRemoveSelectionWithSelectionHandles (TextViewTest.java:1857). The
// CTS long-press goes through CtsTouchUtils; the injected DOWN/UP pair held
// past the long-press timeout is the same gesture (abslistview_cts idiom).
TEST_F(TextViewCts3, RemoveSelectionWithSelectionHandles) {
    initTextViewForTyping();

    EXPECT_FALSE(mTextView->isTextSelectable());
    mTextView->setTextIsSelectable(true);
    mTextView->setText(new String("abcd"), TextView::BufferType::EDITABLE);
    pumpUntilIdle();
    EXPECT_TRUE(mTextView->isTextSelectable());

    // Long click on the text selects all text and shows selection handlers. The view has an
    // attribute layout_width="wrap_content", so clicked location (the center of the view)
    // should be on the text.
    emulateLongPressOnViewCenter(mTextView);

    Selection::removeSelection(spannableOf(mTextView));
    pumpUntilIdle();

    String abcd("abcd");
    EXPECT_TRUE(TextUtils::equals(&abcd, &mTextView->getText()));
}

// ---------------------------------------------------------------------------
// Undo/Redo family — user-adjudicated permanent skips (2026-10-15).
// ---------------------------------------------------------------------------

// CTS testUndo_insert (TextViewTest.java:1880).
TEST_F(TextViewCts3, UndoInsert) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_delete (TextViewTest.java:1911).
TEST_F(TextViewCts3, UndoDelete) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_imeInsertLatin (TextViewTest.java:1967).
TEST_F(TextViewCts3, UndoImeInsertLatin) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_imeInsertJapanese (TextViewTest.java:1988).
TEST_F(TextViewCts3, UndoImeInsertJapanese) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_imeInsertAndDeleteLatin (TextViewTest.java:2012).
TEST_F(TextViewCts3, UndoImeInsertAndDeleteLatin) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_imeAutoCorrection (TextViewTest.java:2036).
TEST_F(TextViewCts3, UndoImeAutoCorrection) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_imeAutoCompletion (TextViewTest.java:2065).
TEST_F(TextViewCts3, UndoImeAutoCompletion) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_imeCancel (TextViewTest.java:2092).
TEST_F(TextViewCts3, UndoImeCancel) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_imeEmptyBatch (TextViewTest.java:2113).
TEST_F(TextViewCts3, UndoImeEmptyBatch) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_setText (TextViewTest.java:2129).
TEST_F(TextViewCts3, UndoSetText) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testRedo_setText (TextViewTest.java:2151).
TEST_F(TextViewCts3, RedoSetText) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_directAppend (TextViewTest.java:2169).
TEST_F(TextViewCts3, UndoDirectAppend) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_directInsert (TextViewTest.java:2191).
TEST_F(TextViewCts3, UndoDirectInsert) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_noCursor (TextViewTest.java:2218).
TEST_F(TextViewCts3, UndoNoCursor) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_textWatcher (TextViewTest.java:2233).
TEST_F(TextViewCts3, UndoTextWatcher) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_textWatcherDirectAppend (TextViewTest.java:2254).
TEST_F(TextViewCts3, UndoTextWatcherDirectAppend) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_shortcuts (TextViewTest.java:2270).
TEST_F(TextViewCts3, UndoShortcuts) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_saveInstanceState (TextViewTest.java:2292).
TEST_F(TextViewCts3, UndoSaveInstanceState) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// CTS testUndo_saveInstanceStateEmpty (TextViewTest.java:2327).
TEST_F(TextViewCts3, UndoSaveInstanceStateEmpty) {
    GTEST_SKIP() << "user-adjudicated: copy/paste and undo/redo interfaces "
                    "are not planned (2026-10-15)";
}

// ---------------------------------------------------------------------------
// testS* (continued)
// ---------------------------------------------------------------------------

// CTS testSaveInstanceState (TextViewTest.java:2624): with freezesText the
// text survives the save/restore round trip.
TEST_F(TextViewCts3, SaveInstanceState) {
    TextView* original = createTextView();
    const std::string text = "This is a string";
    original->setText(text);
    original->setFreezesText(true);   // needed to actually save state
    std::unique_ptr<Parcelable> state(original->onSaveInstanceState());

    TextView* restored = createTextView();
    restored->onRestoreInstanceState(*state);
    EXPECT_EQ(text, restored->getText().toUTF8());
    delete restored;
    delete original;
}

// CTS testOnSaveInstanceState_whenFreezesTextIsFalse (TextViewTest.java:
// 2665): no text on the wire while freezesText=false — and textIsSelectable
// alone does not force a save either.
TEST_F(TextViewCts3, OnSaveInstanceState_WhenFreezesTextIsFalse) {
    const std::string text = "This is a string";
    {   // should not save text when freezesText=false
        TextView* textView1 = createTextView();
        textView1->setFreezesText(false);
        textView1->setText(text);

        TextView* textView2 = createTextView();
        textView2->setFreezesText(false);

        std::unique_ptr<Parcelable> state(textView1->onSaveInstanceState());
        textView2->onRestoreInstanceState(*state);
        EXPECT_EQ("", textView2->getText().toUTF8());
        delete textView2;
        delete textView1;
    }

    {   // should not save text even when textIsSelectable=true
        TextView* textView1 = createTextView();
        textView1->setFreezesText(false);
        textView1->setTextIsSelectable(true);
        textView1->setText(text);

        TextView* textView2 = createTextView();
        textView2->setFreezesText(false);
        textView2->setTextIsSelectable(true);

        std::unique_ptr<Parcelable> state(textView1->onSaveInstanceState());
        textView2->onRestoreInstanceState(*state);
        EXPECT_EQ("", textView2->getText().toUTF8());
        delete textView2;
        delete textView1;
    }
}

// CTS testOnSaveInstanceState_doesNotSaveSelectionWhenDoesNotExist
// (TextViewTest.java:2673): a plain freezesText view carries no selection.
TEST_F(TextViewCts3, OnSaveInstanceState_DoesNotSaveSelectionWhenDoesNotExist) {
    const std::string text = "This is a string";
    TextView* textView1 = createTextView();
    textView1->setFreezesText(true);
    textView1->setText(text);

    TextView* textView2 = createTextView();
    textView2->setFreezesText(true);

    std::unique_ptr<Parcelable> state(textView1->onSaveInstanceState());
    textView2->onRestoreInstanceState(*state);
    EXPECT_EQ(-1, textView2->getSelectionStart());
    EXPECT_EQ(-1, textView2->getSelectionEnd());
    delete textView2;
    delete textView1;
}

// CTS testOnSaveInstanceState_doesNotRestoreSelectionWhenTextIsAbsent
// (TextViewTest.java:2694): a selection saved without the text (selectable
// view, freezesText=false) drops on restore into a textless view —
// textIsSelectable initializes the selection to 0 and the out-of-range
// restore leaves it there.
TEST_F(TextViewCts3, OnSaveInstanceState_DoesNotRestoreSelectionWhenTextIsAbsent) {
    const std::string text = "This is a string";
    TextView* textView1 = createTextView();
    textView1->setFreezesText(false);
    textView1->setTextIsSelectable(true);
    textView1->setText(text);
    Selection::setSelection(dynamic_cast<Spannable*>(&textView1->getText()),
            2, (int)text.length() - 2);

    TextView* textView2 = createTextView();
    textView2->setFreezesText(false);
    textView2->setTextIsSelectable(true);

    std::unique_ptr<Parcelable> state(textView1->onSaveInstanceState());
    textView2->onRestoreInstanceState(*state);
    EXPECT_EQ("", textView2->getText().toUTF8());
    // when textIsSelectable, selection start and end are initialized to 0
    EXPECT_EQ(0, textView2->getSelectionStart());
    EXPECT_EQ(0, textView2->getSelectionEnd());
    delete textView2;
    delete textView1;
}

// CTS testOnSaveInstanceState_savesSelectionWhenExists (TextViewTest.java:
// 2722): a selectable view's selection round-trips with the text.
TEST_F(TextViewCts3, OnSaveInstanceState_SavesSelectionWhenExists) {
    const std::string text = "This is a string";
    TextView* textView1 = createTextView();
    textView1->setFreezesText(true);
    textView1->setTextIsSelectable(true);
    textView1->setText(text);
    Selection::setSelection(dynamic_cast<Spannable*>(&textView1->getText()),
            2, (int)text.length() - 2);

    TextView* textView2 = createTextView();
    textView2->setFreezesText(true);
    textView2->setTextIsSelectable(true);

    std::unique_ptr<Parcelable> state(textView1->onSaveInstanceState());
    textView2->onRestoreInstanceState(*state);
    EXPECT_EQ(textView1->getSelectionStart(), textView2->getSelectionStart());
    EXPECT_EQ(textView1->getSelectionEnd(), textView2->getSelectionEnd());
    delete textView2;
    delete textView1;
}

// CTS testAccessError (TextViewTest.java:2800): the inline error contract —
// getError mirrors setError, a key the listener REJECTS leaves the error
// standing (no text change -> the flag never resets), and a key that edits
// the text takes the error down (hideErrorIfUnchanged).
TEST_F(TextViewCts3, AccessError) {
    ASSERT_EQ(nullptr, mTextView->getError());

    const std::string errorText = "Oops! There is an error";

    mTextView->setError(nullptr);
    pumpFor(40);
    ASSERT_EQ(nullptr, mTextView->getError());

    mTextView->setError(errorText, nullptr);
    pumpFor(40);
    ASSERT_NE(nullptr, mTextView->getError());
    EXPECT_EQ(errorText, mTextView->getError()->toUTF8());

    mTextView->setError((CharSequence*)nullptr, nullptr);
    pumpFor(40);
    ASSERT_EQ(nullptr, mTextView->getError());

    // A listener that rejects every character: the text never changes, so
    // the error survives the keystroke.
    mTextView->setKeyListener(DigitsKeyListener::getInstance(u""));
    mTextView->setText(new String(""), TextView::BufferType::EDITABLE);
    mTextView->setError(errorText);
    mTextView->requestFocus();
    pumpFor(40);

    KeyEvent* down = KeyEvent::obtain(0, 0, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_A, 0,
            0, 0, 0, 0, InputDevice::SOURCE_KEYBOARD);
    GUIEnvironment::stage()->processKeyEvent(*down);
    delete down;
    KeyEvent* up = KeyEvent::obtain(0, 10, KeyEvent::ACTION_UP, KeyEvent::KEYCODE_A, 0,
            0, 0, 0, 0, InputDevice::SOURCE_KEYBOARD);
    GUIEnvironment::stage()->processKeyEvent(*up);
    delete up;
    pumpFor(40);
    // a key event that will not change the TextView's text
    EXPECT_EQ("", mTextView->getText().toUTF8());
    // The icon and error message will not be reset to null
    ASSERT_NE(nullptr, mTextView->getError());
    EXPECT_EQ(errorText, mTextView->getError()->toUTF8());

    // A listener that accepts digits: the edit resets the flag and the
    // error comes down after the key.
    mTextView->setKeyListener(DigitsKeyListener::getInstance());
    mTextView->setText(new String(""), TextView::BufferType::EDITABLE);
    mTextView->setError(errorText);
    mTextView->requestFocus();
    pumpFor(40);

    down = KeyEvent::obtain(0, 0, KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_1, 0,
            0, 0, 0, 0, InputDevice::SOURCE_KEYBOARD);
    GUIEnvironment::stage()->processKeyEvent(*down);
    delete down;
    up = KeyEvent::obtain(0, 10, KeyEvent::ACTION_UP, KeyEvent::KEYCODE_1, 0,
            0, 0, 0, 0, InputDevice::SOURCE_KEYBOARD);
    GUIEnvironment::stage()->processKeyEvent(*up);
    delete up;
    pumpFor(40);
    // a key event causes changes to the TextView's text
    EXPECT_EQ("1", mTextView->getText().toUTF8());
    // the error message and icon will be cleared.
    EXPECT_EQ(nullptr, mTextView->getError());
}

// CTS testAccessFreezesText (TextViewTest.java:1355) — code-built
// adaptation: the layout-fixture arms (freezesText_default/true/false from
// textview_hint_linksclickable_freezestext) reduce to set/get on a bare
// TextView, and the ActivityMonitor/URLSpan activity-launch tail is harness
// the port has no face for (adapted out; the AutoSizeNotSupported precedent).
TEST_F(TextViewCts3, AccessFreezesText) {
    EXPECT_FALSE(mTextView->getFreezesText());

    mTextView->setFreezesText(true);
    EXPECT_TRUE(mTextView->getFreezesText());

    mTextView->setFreezesText(false);
    EXPECT_FALSE(mTextView->getFreezesText());

    const std::string text = "Hello, TextView.";
    mTextView->setText(text);
    mTextView->setFreezesText(true);
    EXPECT_TRUE(mTextView->getFreezesText());
    EXPECT_EQ(text, mTextView->getText().toUTF8());
}

// CTS testSetText (TextViewTest.java:2744): setText(resId, BufferType). Same
// string stand-in as SetText3; the -1 arm is an expected red.
TEST_F(TextViewCts3, SetText) {
    const int resId = internal::R::string::ok;
    const std::string result = App::getInstance().getString(resId);

    mTextView->setText(resId, TextView::BufferType::EDITABLE);
    EXPECT_EQ(result, std::string(mTextView->getText()));
    EXPECT_NE(nullptr, dynamic_cast<Editable*>(&mTextView->getText()));

    mTextView->setText(resId, TextView::BufferType::SPANNABLE);
    EXPECT_EQ(result, std::string(mTextView->getText()));
    EXPECT_NE(nullptr, dynamic_cast<Spannable*>(&mTextView->getText()));

    try {
        mTextView->setText(-1, TextView::BufferType::EDITABLE);
        FAIL() << "Should throw exception with illegal id";
    } catch (const std::exception&) {
    }
}

// CTS testSetIncludeFontPadding (TextViewTest.java:3126).
TEST_F(TextViewCts3, SetIncludeFontPadding) {
    EXPECT_TRUE(mTextView->getIncludeFontPadding());
    mTextView->setWidth(mTextView->getWidth() / 3);
    mTextView->setPadding(1, 2, 3, 4);
    mTextView->setGravity(Gravity::BOTTOM);
    pumpUntilIdle();

    const int oldHeight = mTextView->getHeight();
    mTextView->setIncludeFontPadding(false);
    pumpUntilIdle();

    EXPECT_LT(mTextView->getHeight(), oldHeight);
    EXPECT_FALSE(mTextView->getIncludeFontPadding());
}

// CTS testScroll (TextViewTest.java:3146).
TEST_F(TextViewCts3, Scroll) {
    TextView* tv = createTextView();
    GUIEnvironment::content()->addView(tv, 1);
    pumpUntilIdle();

    EXPECT_EQ(0, tv->getScrollX());
    EXPECT_EQ(0, tv->getScrollY());

    // don't set the Scroller, nothing changed.
    tv->computeScroll();
    EXPECT_EQ(0, tv->getScrollX());
    EXPECT_EQ(0, tv->getScrollY());

    // set the Scroller
    Scroller* s = new Scroller(&App::getInstance());
    ASSERT_NE(nullptr, s);
    s->startScroll(0, 0, 320, 480, 0);
    s->abortAnimation();
    s->forceFinished(false);
    tv->setScroller(s);

    tv->computeScroll();
    EXPECT_EQ(320, tv->getScrollX());
    EXPECT_EQ(480, tv->getScrollY());

    GUIEnvironment::content()->removeView(tv);
    delete tv;
}

// CTS testSelection (TextViewTest.java:3186).
TEST_F(TextViewCts3, Selection) {
    TextView* tv = createTextView();
    const std::string text = "This is the content";
    tv->setText(new String(text), TextView::BufferType::SPANNABLE);
    EXPECT_FALSE(tv->hasSelection());

    Selection::selectAll(spannableOf(tv));
    EXPECT_EQ(0, tv->getSelectionStart());
    EXPECT_EQ((int) text.length(), tv->getSelectionEnd());
    EXPECT_TRUE(tv->hasSelection());

    const int selectionStart = 5;
    const int selectionEnd = 7;
    Selection::setSelection(spannableOf(tv), selectionStart);
    EXPECT_EQ(selectionStart, tv->getSelectionStart());
    EXPECT_EQ(selectionStart, tv->getSelectionEnd());
    EXPECT_FALSE(tv->hasSelection());

    Selection::setSelection(spannableOf(tv), selectionStart, selectionEnd);
    EXPECT_EQ(selectionStart, tv->getSelectionStart());
    EXPECT_EQ(selectionEnd, tv->getSelectionEnd());
    EXPECT_TRUE(tv->hasSelection());

    delete tv;
}

// CTS testTextAttr (TextViewTest.java:3493): the R.id.textview_textAttr block
// of res/layout/textview_layout.xml:31-44 (fixture pak f137b377d lifts it into
// layout/textview_textattr) — the XML-attribute battery read back after
// inflation. Ran 2026-11-28 as a one-assert red: readTextAppearance's tail
// materialized a DEFAULT face for the unset fontFamily (the old
// textview.cc:217-219 fabricator) where AOSP resolves null. That tail is gone
// (the 1128 gap fix): with typeface=normal, fontFamily=@null (aapt2 compiles
// it to a TYPE_REFERENCE data=0, which TypedArray::getString reads back as
// the empty family) and textStyle=normal, setTypefaceFromAttrs takes the
// both-null branch -> setTypeface(nullptr) — the CTS comment's null contract
// (TextView.java:2415). All other arms were green then and stay untouched.
TEST_F(TextViewCts3, TextAttr) {
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::textview_textattr, nullptr, false));
    ASSERT_NE(nullptr, root.get());
    TextView* tv = dynamic_cast<TextView*>(
            root->findViewById(gui_test::R::id::textview_textAttr));
    ASSERT_NE(nullptr, tv);

    // getText
    EXPECT_EQ(App::getInstance().getString(gui_test::R::string::text_view_hello),
              std::string(tv->getText()));

    // getCurrentTextColor
    EXPECT_EQ(App::getInstance().getResources().getColor(gui_test::R::drawable::black),
              tv->getCurrentTextColor());
    EXPECT_EQ(App::getInstance().getResources().getColor(gui_test::R::drawable::red),
              tv->getCurrentHintTextColor());
    EXPECT_EQ(App::getInstance().getResources().getColor(gui_test::R::drawable::red),
              (int) tv->getHintTextColors()->getDefaultColor());
    EXPECT_EQ(App::getInstance().getResources().getColor(gui_test::R::drawable::blue),
              (int) tv->getLinkTextColors()->getDefaultColor());

    // getTextScaleX
    EXPECT_NEAR(1.2f, tv->getTextScaleX(), 0.01f);

    // setTextScaleX
    tv->setTextScaleX(2.4f);
    EXPECT_NEAR(2.4f, tv->getTextScaleX(), 0.01f);

    tv->setTextScaleX(0.f);
    EXPECT_NEAR(0.f, tv->getTextScaleX(), 0.01f);

    tv->setTextScaleX(-2.4f);
    EXPECT_NEAR(-2.4f, tv->getTextScaleX(), 0.01f);

    // getTextSize
    EXPECT_NEAR(20.f, tv->getTextSize(), 0.01f);

    // getTypeface: null if android:typeface is set to normal, and
    // android:style is not set or is set to normal, and
    // android:fontFamily is not set (the CTS comment's null contract).
    EXPECT_EQ(nullptr, tv->getTypeface());

    tv->setTypeface(Typeface::DEFAULT);
    EXPECT_EQ(Typeface::DEFAULT, tv->getTypeface());
    // null type face
    tv->setTypeface(nullptr);
    EXPECT_EQ(nullptr, tv->getTypeface());

    // default type face, bold style; note: the type face changes after the
    // set call.
    tv->setTypeface(Typeface::DEFAULT, Typeface::BOLD);
    ASSERT_NE(nullptr, tv->getTypeface());
    EXPECT_EQ(Typeface::BOLD, tv->getTypeface()->getStyle());

    // null type face, BOLD style
    tv->setTypeface(nullptr, Typeface::BOLD);
    ASSERT_NE(nullptr, tv->getTypeface());
    EXPECT_EQ(Typeface::BOLD, tv->getTypeface()->getStyle());

    // old type face, null style
    tv->setTypeface(Typeface::DEFAULT, 0);
    ASSERT_NE(nullptr, tv->getTypeface());
    EXPECT_EQ(Typeface::NORMAL, tv->getTypeface()->getStyle());
}

// CTS testTextAttr_zeroTextSize (TextViewTest.java:3552).
TEST_F(TextViewCts3, TextAttrZeroTextSize) {
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::textview_textattr, nullptr, false));
    ASSERT_NE(nullptr, root.get());

    TextView* tv = dynamic_cast<TextView*>(root->findViewById(
            gui_test::R::id::textview_textAttr_zeroTextSize));
    ASSERT_NE(nullptr, tv);
    EXPECT_NEAR(0.f, tv->getTextSize(), 0.01f);

    tv->setTextSize(20.f);
    EXPECT_GT(tv->getTextSize(), 0.f);
    tv->setTextSize(0.f);
    EXPECT_NEAR(0.f, tv->getTextSize(), 0.01f);
}

// CTS testSetLetterSpacingChangesTextWidth (TextViewTest.java:3751).
TEST_F(TextViewCts3, SetLetterSpacingChangesTextWidth) {
    TextView* tv = createTextView();
    tv->setText(new String("aa"));
    tv->setLetterSpacing(0.0f);
    tv->setTextSize(8.0f);

    FrameLayout* layout = new FrameLayout(&App::getInstance());
    ViewGroup::LayoutParams* layoutParams = new ViewGroup::LayoutParams(
            ViewGroup::LayoutParams::WRAP_CONTENT, ViewGroup::LayoutParams::MATCH_PARENT);
    // Same consumptive-addView trap as SetTextUpdatesHeightAfterRemoving
    // ImageSpan above - second use needs a fresh LayoutParams (56, round 5).
    layout->addView(tv, layoutParams);
    layout->setLayoutParams(new ViewGroup::LayoutParams(*layoutParams));
    layout->setFitsSystemWindows(true);

    GUIEnvironment::content()->removeView(mTextView);
    GUIEnvironment::content()->addView(layout, 0);
    pumpUntilIdle();

    // measure text with zero letter spacing
    ASSERT_NE(nullptr, tv->getLayout());
    const float zeroSpacing = tv->getLayout()->getLineWidth(0);

    tv->setLetterSpacing(1.0f);
    pumpUntilIdle();

    // measure text with single letter spacing
    const float singleSpacing = tv->getLayout()->getLineWidth(0);

    tv->setLetterSpacing(2.0f);
    pumpUntilIdle();

    // measure text with double letter spacing
    const float doubleSpacing = tv->getLayout()->getLineWidth(0);

    EXPECT_NEAR(2.f * (singleSpacing - zeroSpacing), doubleSpacing - zeroSpacing, 2.f)
            << "Double spacing should have two times the spacing of single spacing";

    GUIEnvironment::content()->removeView(layout);
    delete layout;
}

// CTS testSetGetFontVariationSettings_Api35 (TextViewTest.java:3803). The
// settings-string contract against multiaxis.ttf, whose four declared axes
// are "aaaa", "BBBB", "a b " and " C D" (case- and whitespace-sensitive).
TEST_F(TextViewCts3, SetGetFontVariationSettingsApi35) {
    TextView* textView = createTextView();
    Typeface* typeface = Typeface::createFromAsset("font/multiaxis.ttf");
    ASSERT_NE(nullptr, typeface);
    textView->setTypeface(typeface);

    // The default variation settings should be null (port: empty).
    EXPECT_TRUE(textView->getFontVariationSettings().empty());

    const std::vector<std::string> invalidFormatSettings = {
            "invalid syntax",
            "'aaa' 1.0",  // tag is not 4 ascii chars
    };
    for (const std::string& settings : invalidFormatSettings) {
        EXPECT_ANY_THROW(textView->setFontVariationSettings(settings));
        EXPECT_TRUE(textView->getFontVariationSettings().empty())
                << "Must not change settings for " << settings;
    }

    const std::vector<std::string> nonEffectiveSettings = {
            "'bbbb' 1.0",  // unsupported tag
            "'    ' 1.0",  // unsupported tag
            "'AAAA' 0.7",  // unsupported tag (case sensitive)
            "' a b' 1.3",  // unsupported tag (white space should not be ignored)
            "'C D ' 1.3",  // unsupported tag (white space should not be ignored)
            "'bbbb' 1.0, 'cccc' 2.0",  // none of them are supported.
    };
    for (const std::string& notEffectiveSetting : nonEffectiveSettings) {
        EXPECT_FALSE(textView->setFontVariationSettings(notEffectiveSetting))
                << "Must return false for " << notEffectiveSetting;
        EXPECT_TRUE(textView->getFontVariationSettings().empty())
                << "Must not change settings for " << notEffectiveSetting;
    }

    const std::string retainSettings = "'aaaa' 1.0";
    EXPECT_TRUE(textView->setFontVariationSettings(retainSettings));
    for (const std::string& notEffectiveSetting : nonEffectiveSettings) {
        EXPECT_FALSE(textView->setFontVariationSettings(notEffectiveSetting));
        EXPECT_EQ(retainSettings, textView->getFontVariationSettings())
                << "Must not change settings for " << notEffectiveSetting;
    }

    // At least one axis is supported, the settings should be applied.
    const std::vector<std::string> effectiveSettings = {
            "'aaaa' 1.0",  // supported tag
            "'a b ' .7",  // supported tag (contains whitespace)
            "'aaaa' 1.0, 'BBBB' 0.5",  // both are supported
            "'aaaa' 1.0, ' C D' 0.5",  // both are supported
            "'aaaa' 1.0, 'bbbb' 0.4",  // 'bbbb' is unspported.
    };
    for (const std::string& effectiveSetting : effectiveSettings) {
        EXPECT_TRUE(textView->setFontVariationSettings(effectiveSetting));
        EXPECT_EQ(effectiveSetting, textView->getFontVariationSettings());
    }
    delete textView;
}

// CTS testSetGetFontVariationSettings (TextViewTest.java:3873): the same
// contract plus the empty-string clear.
TEST_F(TextViewCts3, SetGetFontVariationSettings) {
    TextView* textView = createTextView();
    Typeface* typeface = Typeface::createFromAsset("font/multiaxis.ttf");
    ASSERT_NE(nullptr, typeface);
    textView->setTypeface(typeface);

    EXPECT_TRUE(textView->getFontVariationSettings().empty());

    const std::vector<std::string> invalidFormatSettings = {
            "invalid syntax",
            "'aaa' 1.0",  // tag is not 4 ascii chars
    };
    for (const std::string& settings : invalidFormatSettings) {
        EXPECT_ANY_THROW(textView->setFontVariationSettings(settings));
        EXPECT_TRUE(textView->getFontVariationSettings().empty())
                << "Must not change settings for " << settings;
    }

    const std::vector<std::string> varSettingsList = {
            "'aaaa' 1.0",  // supported tag
            "'a b ' .7",  // supported tag (contains whitespace)
            "'aaaa' 1.0, 'BBBB' 0.5",  // both are supported
            "'aaaa' 1.0, ' C D' 0.5",  // both are supported
            "'aaaa' 1.0, 'bbbb' 0.4",  // 'bbbb' is unspported.
    };
    for (const std::string& varSettings : varSettingsList) {
        EXPECT_TRUE(textView->setFontVariationSettings(varSettings));
        EXPECT_EQ(varSettings, textView->getFontVariationSettings());
    }

    textView->setFontVariationSettings("");
    EXPECT_TRUE(textView->getFontVariationSettings().empty());
    delete textView;
}

// CTS testSetIsTextSelectable (TextViewTest.java:4138).
TEST_F(TextViewCts3, SetIsTextSelectable) {
    TextView* textView = createTextView();

    EXPECT_FALSE(textView->isTextSelectable());
    EXPECT_FALSE(textView->isFocusable());
    EXPECT_FALSE(textView->isFocusableInTouchMode());
    EXPECT_FALSE(textView->isClickable());
    EXPECT_FALSE(textView->isLongClickable());

    textView->setTextIsSelectable(true);

    EXPECT_TRUE(textView->isTextSelectable());
    EXPECT_TRUE(textView->isFocusable());
    EXPECT_TRUE(textView->isFocusableInTouchMode());
    EXPECT_TRUE(textView->isClickable());
    EXPECT_TRUE(textView->isLongClickable());
    EXPECT_NE(nullptr, textView->getMovementMethod());

    delete textView;
}

// CTS testSelectHandleDrawable_cannotBeSetToNull (TextViewTest.java:4425).
// Opened: the six select-handle setters landed — the @NonNull faces throw
// std::invalid_argument (the port's Preconditions NPE), the resId faces on 0.
TEST_F(TextViewCts3, SelectHandleDrawableCannotBeSetToNull) {
    TextView textView(&App::getInstance());
    EXPECT_THROW(textView.setTextSelectHandle(nullptr), std::invalid_argument);
}

// CTS testSelectHandleDrawable_cannotBeSetToZeroResId (TextViewTest.java:4431).
TEST_F(TextViewCts3, SelectHandleDrawableCannotBeSetToZeroResId) {
    TextView textView(&App::getInstance());
    EXPECT_THROW(textView.setTextSelectHandle(0), std::invalid_argument);
}

// CTS testSelectHandleDrawableLeft_cannotBeSetToNull (TextViewTest.java:4437).
TEST_F(TextViewCts3, SelectHandleDrawableLeftCannotBeSetToNull) {
    TextView textView(&App::getInstance());
    EXPECT_THROW(textView.setTextSelectHandleLeft(nullptr), std::invalid_argument);
}

// CTS testSelectHandleDrawableLeft_cannotBeSetToZeroResId (TextViewTest.java:4443).
TEST_F(TextViewCts3, SelectHandleDrawableLeftCannotBeSetToZeroResId) {
    TextView textView(&App::getInstance());
    EXPECT_THROW(textView.setTextSelectHandleLeft(0), std::invalid_argument);
}

// CTS testSelectHandleDrawableRight_cannotBeSetToNull (TextViewTest.java:4449).
TEST_F(TextViewCts3, SelectHandleDrawableRightCannotBeSetToNull) {
    TextView textView(&App::getInstance());
    EXPECT_THROW(textView.setTextSelectHandleRight(nullptr), std::invalid_argument);
}

// CTS testSelectHandleDrawableRight_cannotBeSetToZeroResId (TextViewTest.java:4455).
TEST_F(TextViewCts3, SelectHandleDrawableRightCannotBeSetToZeroResId) {
    TextView textView(&App::getInstance());
    EXPECT_THROW(textView.setTextSelectHandleRight(0), std::invalid_argument);
}

// CTS testTextActionModeCallback_loadsHandleDrawables (TextViewTest.java:4514).
TEST_F(TextViewCts3, TextActionModeCallbackLoadsHandleDrawables) {
    /* CTS testTextActionModeCallback_loadsHandleDrawables (TextViewTest.java:4514).
     * Adaptation: setTextClassifier(TextClassifier.NO_OP) is unported (no
     * TextClassifier surface) — it only feeds smart selection, not the handle
     * drawables. The case's real contract is "starting the selection ActionMode
     * through ACTION_SET_SELECTION must not trip over unloaded handle drawables",
     * i.e. it must not crash; no explicit assertion follows in the CTS either. */
    EditText* editText = new EditText(&App::getInstance());
    GUIEnvironment::content()->addView(editText, 0);
    editText->setFitsSystemWindows(true);
    editText->setText(new String(u"abcde"), TextView::BufferType::SPANNABLE);
    editText->setTextIsSelectable(true);
    editText->requestFocus();
    editText->setSelected(true);
    pumpFor(100);

    Bundle args;
    args.putInt(AccessibilityNodeInfo::ACTION_ARGUMENT_SELECTION_START_INT, 0);
    args.putInt(AccessibilityNodeInfo::ACTION_ARGUMENT_SELECTION_END_INT, 5);
    editText->performAccessibilityAction(AccessibilityNodeInfo::ACTION_SET_SELECTION, &args);
    pumpFor(150);

    GUIEnvironment::content()->removeView(editText);
    delete editText;
    SUCCEED();
}

// CTS testSingleLine (TextViewTest.java:4558). The CTS's no-arg
// mTextView.setSingleLine() is adapted to setSingleLine(true) (the AOSP
// no-arg is exactly that; the port has only the bool overload).
TEST_F(TextViewCts3, SingleLine) {
    TextView* tv = new TextView(&App::getInstance());

    setSpannableText(tv, "This is a really long sentence"
            " which can not be placed in one line on the screen.");

    // Narrow layout assures that the text will get wrapped.
    FrameLayout* innerLayout = new FrameLayout(&App::getInstance());
    innerLayout->setLayoutParams(new ViewGroup::LayoutParams(100, 100));
    innerLayout->addView(tv);

    FrameLayout* layout = new FrameLayout(&App::getInstance());
    layout->addView(innerLayout);
    layout->setFitsSystemWindows(true);

    GUIEnvironment::content()->removeView(mTextView);
    GUIEnvironment::content()->addView(layout, 0);
    pumpUntilIdle();

    tv->setSingleLine(true);
    pumpUntilIdle();
    EXPECT_EQ((void*) SingleLineTransformationMethod::getInstance(),
              (void*) tv->getTransformationMethod());

    int singleLineWidth = 0;
    int singleLineHeight = 0;

    if (tv->getLayout() != nullptr) {
        singleLineWidth = tv->getLayout()->getWidth();
        singleLineHeight = tv->getLayout()->getHeight();
    }

    tv->setSingleLine(false);
    pumpUntilIdle();
    EXPECT_EQ(nullptr, tv->getTransformationMethod());

    if (tv->getLayout() != nullptr) {
        EXPECT_LT(singleLineHeight, tv->getLayout()->getHeight());
        EXPECT_GT(singleLineWidth, tv->getLayout()->getWidth());
    }

    // same behaviours as setSingleLine(true)
    tv->setSingleLine(true);
    pumpUntilIdle();
    EXPECT_EQ((void*) SingleLineTransformationMethod::getInstance(),
              (void*) tv->getTransformationMethod());

    if (tv->getLayout() != nullptr) {
        EXPECT_EQ(singleLineHeight, tv->getLayout()->getHeight());
        EXPECT_EQ(singleLineWidth, tv->getLayout()->getWidth());
    }

    GUIEnvironment::content()->removeView(layout);
    delete layout;
}

// CTS testXmlIsSingleLineTrue (TextViewTest.java:4633): the singleLine=true
// arm of layout/textview_singleline (fixture pak f137b377d).
TEST_F(TextViewCts3, XmlIsSingleLineTrue) {
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::textview_singleline, nullptr, false));
    ASSERT_NE(nullptr, root.get());

    TextView* tv = dynamic_cast<TextView*>(
            root->findViewById(gui_test::R::id::textview_singleline_true));
    ASSERT_NE(nullptr, tv);
    EXPECT_TRUE(tv->isSingleLine());
}

// CTS testXmlIsSingleLineFalse (TextViewTest.java:4644).
TEST_F(TextViewCts3, XmlIsSingleLineFalse) {
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::textview_singleline, nullptr, false));
    ASSERT_NE(nullptr, root.get());

    TextView* tv = dynamic_cast<TextView*>(
            root->findViewById(gui_test::R::id::textview_singleline_false));
    ASSERT_NE(nullptr, tv);
    EXPECT_FALSE(tv->isSingleLine());
}

// CTS testSetMaxLinesException (TextViewTest.java:4746) — a regression guard:
// setMaxLines(-1) on a laid-out, narrow view must not throw.
TEST_F(TextViewCts3, SetMaxLinesException) {
    TextView* tv = createTextView();
    tv->setFitsSystemWindows(true);
    GUIEnvironment::content()->addView(tv, 1);
    pumpUntilIdle();
    tv->setWidth(tv->getWidth() >> 3);
    pumpUntilIdle();
    tv->setMaxLines(-1);
    pumpUntilIdle();

    GUIEnvironment::content()->removeView(tv);
    delete tv;
}

// CTS testSetLines (TextViewTest.java:4772).
TEST_F(TextViewCts3, SetLines) {
    // make it multiple lines
    setWidth(mTextView->getWidth() >> 3);
    const int originalLines = mTextView->getLineCount();

    setLines(originalLines - 1);
    EXPECT_LE((originalLines - 1) * mTextView->getLineHeight(), mTextView->getHeight());

    setLines(originalLines + 1);
    EXPECT_LE((originalLines + 1) * mTextView->getLineHeight(), mTextView->getHeight());
}

// CTS testSetLinesException (TextViewTest.java:4787) — same regression-guard
// shape as SetMaxLinesException for setLines(-1).
TEST_F(TextViewCts3, SetLinesException) {
    TextView* tv = createTextView();
    tv->setFitsSystemWindows(true);
    GUIEnvironment::content()->addView(tv, 1);
    pumpUntilIdle();
    tv->setWidth(tv->getWidth() >> 3);
    pumpUntilIdle();
    tv->setLines(-1);
    pumpUntilIdle();

    GUIEnvironment::content()->removeView(tv);
    delete tv;
}

// CTS testSetPadding (TextViewTest.java:4960).
TEST_F(TextViewCts3, SetPadding) {
    TextView* tv = createTextView();

    tv->setPadding(0, 1, 2, 4);
    EXPECT_EQ(0, tv->getPaddingLeft());
    EXPECT_EQ(1, tv->getPaddingTop());
    EXPECT_EQ(2, tv->getPaddingRight());
    EXPECT_EQ(4, tv->getPaddingBottom());

    tv->setPadding(10, 20, 30, 40);
    EXPECT_EQ(10, tv->getPaddingLeft());
    EXPECT_EQ(20, tv->getPaddingTop());
    EXPECT_EQ(30, tv->getPaddingRight());
    EXPECT_EQ(40, tv->getPaddingBottom());

    delete tv;
}

// CTS testSetFirstBaselineToTopHeight (TextViewTest.java:4995).
TEST_F(TextViewCts3, SetFirstBaselineToTopHeight) {
    TextView* tv = createTextView();
    tv->setText(new String("This is some random text"));
    const int padding = 100;
    tv->setPadding(padding, padding, padding, padding);

    const Paint::FontMetricsInt fontMetrics = tv->getPaint().getFontMetricsInt();
    const int fontMetricsTop = std::max(std::abs(fontMetrics.top),
                                        std::abs(fontMetrics.ascent));

    int firstBaselineToTopHeight = fontMetricsTop + 10;
    tv->setFirstBaselineToTopHeight(firstBaselineToTopHeight);
    EXPECT_EQ(firstBaselineToTopHeight, tv->getFirstBaselineToTopHeight());
    EXPECT_NE(padding, tv->getPaddingTop());

    firstBaselineToTopHeight = fontMetricsTop + 40;
    tv->setFirstBaselineToTopHeight(firstBaselineToTopHeight);
    EXPECT_EQ(firstBaselineToTopHeight, tv->getFirstBaselineToTopHeight());

    tv->setPadding(padding, padding, padding, padding);
    EXPECT_EQ(padding, tv->getPaddingTop());

    delete tv;
}

// CTS testSetFirstBaselineToTopHeight_tooSmall (TextViewTest.java:5020).
TEST_F(TextViewCts3, SetFirstBaselineToTopHeightTooSmall) {
    TextView* tv = createTextView();
    tv->setText(new String("This is some random text"));
    const int padding = 100;
    tv->setPadding(padding, padding, padding, padding);

    const Paint::FontMetricsInt fontMetrics = tv->getPaint().getFontMetricsInt();
    const int fontMetricsTop = std::min(std::abs(fontMetrics.top),
                                        std::abs(fontMetrics.ascent));

    const int firstBaselineToTopHeight = fontMetricsTop - 1;
    tv->setFirstBaselineToTopHeight(firstBaselineToTopHeight);
    EXPECT_NE(firstBaselineToTopHeight, tv->getFirstBaselineToTopHeight());
    EXPECT_EQ(padding, tv->getPaddingTop());

    delete tv;
}

// CTS testSetFirstBaselineToTopHeight_negative (TextViewTest.java:5038) —
// expects IllegalArgumentException; the port setter has no validation
// (expected red, listed).
TEST_F(TextViewCts3, SetFirstBaselineToTopHeightNegative) {
    TextView* tv = new TextView(&App::getInstance());
    EXPECT_ANY_THROW(tv->setFirstBaselineToTopHeight(-1));
    delete tv;
}

// CTS testSetLastBaselineToBottomHeight (TextViewTest.java:5044).
TEST_F(TextViewCts3, SetLastBaselineToBottomHeight) {
    TextView* tv = createTextView();
    tv->setText(new String("This is some random text"));
    const int padding = 100;
    tv->setPadding(padding, padding, padding, padding);

    const Paint::FontMetricsInt fontMetrics = tv->getPaint().getFontMetricsInt();
    const int fontMetricsBottom = std::max(std::abs(fontMetrics.bottom),
                                           std::abs(fontMetrics.descent));

    int lastBaselineToBottomHeight = fontMetricsBottom + 20;
    tv->setLastBaselineToBottomHeight(lastBaselineToBottomHeight);
    EXPECT_EQ(lastBaselineToBottomHeight, tv->getLastBaselineToBottomHeight());
    EXPECT_NE(padding, tv->getPaddingBottom());

    lastBaselineToBottomHeight = fontMetricsBottom + 30;
    tv->setLastBaselineToBottomHeight(lastBaselineToBottomHeight);
    EXPECT_EQ(lastBaselineToBottomHeight, tv->getLastBaselineToBottomHeight());

    tv->setPadding(padding, padding, padding, padding);
    EXPECT_EQ(padding, tv->getPaddingBottom());

    delete tv;
}

// CTS testSetLastBaselineToBottomHeight_tooSmall (TextViewTest.java:5069).
TEST_F(TextViewCts3, SetLastBaselineToBottomHeightTooSmall) {
    TextView* tv = createTextView();
    tv->setText(new String("This is some random text"));
    const int padding = 100;
    tv->setPadding(padding, padding, padding, padding);

    const Paint::FontMetricsInt fontMetrics = tv->getPaint().getFontMetricsInt();
    const int fontMetricsBottom = std::min(std::abs(fontMetrics.bottom),
                                           std::abs(fontMetrics.descent));

    const int lastBaselineToBottomHeight = fontMetricsBottom - 1;
    tv->setLastBaselineToBottomHeight(lastBaselineToBottomHeight);
    EXPECT_NE(lastBaselineToBottomHeight, tv->getLastBaselineToBottomHeight());
    EXPECT_EQ(padding, tv->getPaddingBottom());

    delete tv;
}

// CTS testSetLastBaselineToBottomHeight_negative (TextViewTest.java:5087) —
// expects IllegalArgumentException; no validation in the port (expected red).
TEST_F(TextViewCts3, SetLastBaselineToBottomHeightNegative) {
    TextView* tv = new TextView(&App::getInstance());
    EXPECT_ANY_THROW(tv->setLastBaselineToBottomHeight(-1));
    delete tv;
}

// CTS testSetLineHeight (TextViewTest.java:5093).
TEST_F(TextViewCts3, SetLineHeight) {
    TextView* tv = createTextView();
    tv->setText(new String("This is some random text"));

    // The line height of RobotoFont is (1900 + 500) / 2048 em.
    // Not to accidentally divide the line height into half, use the small text size.
    tv->setTextSize(10.0f);

    const float lineSpacingExtra = 50;
    const float lineSpacingMultiplier = 0.2f;
    tv->setLineSpacing(lineSpacingExtra, lineSpacingMultiplier);

    tv->setLineHeight(100);
    EXPECT_EQ(100, tv->getLineHeight());
    EXPECT_NE(lineSpacingExtra, tv->getLineSpacingExtra());
    EXPECT_NE(lineSpacingMultiplier, tv->getLineSpacingMultiplier());

    tv->setLineHeight(200);
    EXPECT_EQ(200, tv->getLineHeight());

    tv->setLineSpacing(lineSpacingExtra, lineSpacingMultiplier);
    EXPECT_EQ(lineSpacingExtra, tv->getLineSpacingExtra());
    EXPECT_EQ(lineSpacingMultiplier, tv->getLineSpacingMultiplier());

    delete tv;
}

// CTS testSetLineHeightInUnits (TextViewTest.java:5120).
TEST_F(TextViewCts3, SetLineHeightInUnits) {
    TextView* tv = createTextView();
    tv->setText(new String("This is some random text"));
    tv->setTextSize(TypedValue::COMPLEX_UNIT_SP, 10.f);

    tv->setLineSpacing(50.f, 0.2f);
    tv->setLineHeight(TypedValue::COMPLEX_UNIT_PX, 200.f);
    EXPECT_EQ(200, tv->getLineHeight());

    tv->setLineHeight(TypedValue::COMPLEX_UNIT_SP, 200.f);
    const float spHeight = applyDimension(TypedValue::COMPLEX_UNIT_SP, 200.f,
            App::getInstance().getDisplayMetrics());
    EXPECT_NEAR(spHeight, tv->getLineHeight(), 0.5f);

    tv->setLineHeight(TypedValue::COMPLEX_UNIT_DIP, 200.f);
    const float dipHeight = applyDimension(TypedValue::COMPLEX_UNIT_DIP, 200.f,
            App::getInstance().getDisplayMetrics());
    EXPECT_NEAR(dipHeight, tv->getLineHeight(), 0.5f);

    delete tv;
}

// CTS testSetLineHeight_negative (TextViewTest.java:5176) — expects
// IllegalArgumentException; no validation in the port (expected red, listed).
TEST_F(TextViewCts3, SetLineHeightNegative) {
    TextView* tv = new TextView(&App::getInstance());
    EXPECT_ANY_THROW(tv->setLineHeight(-1));
    delete tv;
}

// CTS testSetLineHeight_negativeSp (TextViewTest.java:5182).
TEST_F(TextViewCts3, SetLineHeightNegativeSp) {
    TextView* tv = createTextView();
    EXPECT_ANY_THROW(tv->setLineHeight(TypedValue::COMPLEX_UNIT_SP, -1.f));
    delete tv;
}

// CTS testSetLineHeight_negativeDp (TextViewTest.java:5188).
TEST_F(TextViewCts3, SetLineHeightNegativeDp) {
    TextView* tv = createTextView();
    EXPECT_ANY_THROW(tv->setLineHeight(TypedValue::COMPLEX_UNIT_DIP, -1.f));
    delete tv;
}

// CTS testSetLineHeight_negativePx (TextViewTest.java:5194).
TEST_F(TextViewCts3, SetLineHeightNegativePx) {
    TextView* tv = createTextView();
    EXPECT_ANY_THROW(tv->setLineHeight(TypedValue::COMPLEX_UNIT_PX, -1.f));
    delete tv;
}

// CTS testSetTextAppearance (TextViewTest.java:5231): setTextAppearance(int)
// over the values/styles.xml TextAppearance_* family (fixture pak f137b377d);
// the "colors" are the CTS's <drawable> color values, compared exactly as the
// CTS does — through Resources.getColor. Ran 2026-11-28 as a one-assert red:
// every arm was green except the TextAppearance_Style tail — the old
// readTextAppearance fabricator (textview.cc:217-219) materialized a DEFAULT
// face for the family-less style where AOSP's setTypefaceFromAttrs(null, "",
// -1, NORMAL) -> setTypeface(null, 0) leaves null. The fabricator is gone
// (the 1128 gap fix), so the tail reads back null and the full AOSP body runs
// verbatim. Same root cause as TextAttr's typeface arm above (and once part
// 1's testDeprecatedSetTextAppearance is re-opened against the same fix, its
// last leg will read the same way).
TEST_F(TextViewCts3, SetTextAppearance) {
    TextView* tv = createTextView();

    tv->setTextAppearance(gui_test::R::style::TextAppearance_All);
    EXPECT_EQ(App::getInstance().getResources().getColor(gui_test::R::drawable::black),
              tv->getCurrentTextColor());
    EXPECT_NEAR(20.f, tv->getTextSize(), 0.01f);
    ASSERT_NE(nullptr, tv->getTypeface());
    EXPECT_EQ(Typeface::BOLD, tv->getTypeface()->getStyle());
    EXPECT_EQ(App::getInstance().getResources().getColor(gui_test::R::drawable::red),
              tv->getCurrentHintTextColor());
    EXPECT_EQ(App::getInstance().getResources().getColor(gui_test::R::drawable::blue),
              (int) tv->getLinkTextColors()->getDefaultColor());
    EXPECT_EQ(App::getInstance().getResources().getColor(gui_test::R::drawable::yellow),
              tv->getHighlightColor());

    tv->setTextAppearance(gui_test::R::style::TextAppearance_Colors);
    EXPECT_EQ(App::getInstance().getResources().getColor(gui_test::R::drawable::black),
              tv->getCurrentTextColor());
    EXPECT_EQ(App::getInstance().getResources().getColor(gui_test::R::drawable::blue),
              tv->getCurrentHintTextColor());
    EXPECT_EQ(App::getInstance().getResources().getColor(gui_test::R::drawable::yellow),
              (int) tv->getLinkTextColors()->getDefaultColor());
    EXPECT_EQ(App::getInstance().getResources().getColor(gui_test::R::drawable::red),
              tv->getHighlightColor());

    tv->setTextAppearance(gui_test::R::style::TextAppearance_NotColors);
    EXPECT_NEAR(17.f, tv->getTextSize(), 0.01f);
    ASSERT_NE(nullptr, tv->getTypeface());
    EXPECT_EQ(Typeface::NORMAL, tv->getTypeface()->getStyle());

    tv->setTextAppearance(gui_test::R::style::TextAppearance_Style);
    EXPECT_EQ(nullptr, tv->getTypeface());

    delete tv;
}

// CTS testXmlTextAppearance (TextViewTest.java:5265): the
// textview_textappearance_attrs1-4 arms of res/layout/textview_layout.xml
// (fixture pak f137b377d lifts them into layout/textview_textappearance) —
// the style-vs-textAppearance override matrix.
TEST_F(TextViewCts3, XmlTextAppearance) {
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::textview_textappearance, nullptr, false));
    ASSERT_NE(nullptr, root.get());

    // attrs1: textAppearance=@style/TextAppearance.Xml1 (22px italic sans +
    // allCaps + letterSpacing + fontFeatureSettings).
    TextView* tv = dynamic_cast<TextView*>(
            root->findViewById(gui_test::R::id::textview_textappearance_attrs1));
    ASSERT_NE(nullptr, tv);
    EXPECT_NEAR(22.f, tv->getTextSize(), 0.01f);
    Typeface* italicSans = Typeface::create(Typeface::SANS_SERIF, Typeface::ITALIC);
    ASSERT_NE(nullptr, tv->getTypeface());
    EXPECT_EQ(italicSans, tv->getTypeface());
    EXPECT_EQ(Typeface::ITALIC, tv->getTypeface()->getStyle());
    EXPECT_TRUE(tv->isAllCaps());
    EXPECT_NEAR(2.4f, tv->getLetterSpacing(), 0.01f);
    EXPECT_EQ("smcp", tv->getFontFeatureSettings());

    // attrs2: textAppearance=@style/TextAppearance.Xml2 (monospace family +
    // shadow layer).
    tv = dynamic_cast<TextView*>(
            root->findViewById(gui_test::R::id::textview_textappearance_attrs2));
    ASSERT_NE(nullptr, tv);
    EXPECT_EQ(Typeface::MONOSPACE, tv->getTypeface());
    EXPECT_EQ(App::getInstance().getResources().getColor(gui_test::R::drawable::red),
              tv->getShadowColor());
    EXPECT_NEAR(10.3f, tv->getShadowDx(), 0.01f);
    EXPECT_NEAR(0.5f, tv->getShadowDy(), 0.01f);
    EXPECT_NEAR(3.3f, tv->getShadowRadius(), 0.01f);

    // This TextView has both a TextAppearance and a style, so the style
    // should override.
    tv = dynamic_cast<TextView*>(
            root->findViewById(gui_test::R::id::textview_textappearance_attrs3));
    ASSERT_NE(nullptr, tv);
    EXPECT_NEAR(32.f, tv->getTextSize(), 0.01f);
    Typeface* boldSerif = Typeface::create(Typeface::SERIF, Typeface::BOLD);
    ASSERT_NE(nullptr, tv->getTypeface());
    EXPECT_EQ(boldSerif, tv->getTypeface());
    EXPECT_EQ(Typeface::BOLD, tv->getTypeface()->getStyle());
    EXPECT_FALSE(tv->isAllCaps());
    EXPECT_NEAR(2.6f, tv->getLetterSpacing(), 0.01f);
    EXPECT_EQ(App::getInstance().getResources().getColor(gui_test::R::drawable::blue),
              tv->getShadowColor());
    EXPECT_NEAR(1.3f, tv->getShadowDx(), 0.01f);
    EXPECT_NEAR(10.5f, tv->getShadowDy(), 0.01f);
    EXPECT_NEAR(5.3f, tv->getShadowRadius(), 0.01f);

    // This TextView has no TextAppearance and has a style, so the style
    // should be applied.
    tv = dynamic_cast<TextView*>(
            root->findViewById(gui_test::R::id::textview_textappearance_attrs4));
    ASSERT_NE(nullptr, tv);
    EXPECT_NEAR(32.f, tv->getTextSize(), 0.01f);
    ASSERT_NE(nullptr, tv->getTypeface());
    EXPECT_EQ(boldSerif, tv->getTypeface());
    EXPECT_EQ(Typeface::BOLD, tv->getTypeface()->getStyle());
    EXPECT_FALSE(tv->isAllCaps());
    EXPECT_NEAR(2.6f, tv->getLetterSpacing(), 0.01f);
    EXPECT_EQ(App::getInstance().getResources().getColor(gui_test::R::drawable::blue),
              tv->getShadowColor());
    EXPECT_NEAR(1.3f, tv->getShadowDx(), 0.01f);
    EXPECT_NEAR(10.5f, tv->getShadowDy(), 0.01f);
    EXPECT_NEAR(5.3f, tv->getShadowRadius(), 0.01f);

    // Note: text, link and hint colors can't be tested due to the default
    // style overriding values b/63923542 (CTS comment, verbatim).
}

// CTS testXmlTypefaceFontFamilyHierarchy (TextViewTest.java:5315).
TEST_F(TextViewCts3, XmlTypefaceFontFamilyHierarchy) {
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::textview_textappearance, nullptr, false));
    ASSERT_NE(nullptr, root.get());

    // The view's typeface=serif takes precedence over the fontFamily on its
    // TextAppearance, as in the CTS fixture.
    TextView* tv = dynamic_cast<TextView*>(root->findViewById(
            gui_test::R::id::textview_textappearance_attrs_serif_fontfamily));
    ASSERT_NE(nullptr, tv);
    ASSERT_NE(nullptr, Typeface::SERIF);
    EXPECT_EQ(Typeface::SERIF, tv->getTypeface());
}

// CTS testSetHorizontallyScrolling (TextViewTest.java:5388).
TEST_F(TextViewCts3, SetHorizontallyScrolling) {
    // make the text view has more than one line
    setWidth(mTextView->getWidth() >> 1);
    EXPECT_LT(1, mTextView->getLineCount());

    setHorizontallyScrolling(true);
    EXPECT_EQ(1, mTextView->getLineCount());

    setHorizontallyScrolling(false);
    EXPECT_LT(1, mTextView->getLineCount());
}

// CTS testSetFrame (TextViewTest.java:5469). The port's setFrame is
// (x, y, width, height); the CTS's (left, top, right, bottom) quads are
// translated (r-l / b-t), preserving the resulting l/t/r/b corners exactly.
TEST_F(TextViewCts3, SetFrame) {
    CtsMockTextView textView(&App::getInstance());

    // Assign a new size to this view
    EXPECT_TRUE(textView.setFramePublic(0, 0, 320, 480));
    EXPECT_EQ(0, textView.getLeft());
    EXPECT_EQ(0, textView.getTop());
    EXPECT_EQ(320, textView.getRight());
    EXPECT_EQ(480, textView.getBottom());

    // Assign a same size to this view
    EXPECT_FALSE(textView.setFramePublic(0, 0, 320, 480));

    // negative input (CTS quad (-1,-1,-1,-1) -> x=-1,y=-1,w=0,h=0)
    EXPECT_TRUE(textView.setFramePublic(-1, -1, 0, 0));
    EXPECT_EQ(-1, textView.getLeft());
    EXPECT_EQ(-1, textView.getTop());
    EXPECT_EQ(-1, textView.getRight());
    EXPECT_EQ(-1, textView.getBottom());
}

// CTS testVerifyDrawable (TextViewTest.java:5833). The CTS loads
// R.drawable.pass; a code-built ColorDrawable is the same observer-free
// stand-in.
TEST_F(TextViewCts3, VerifyDrawable) {
    CtsMockTextView textView(&App::getInstance());

    // setCompoundDrawables TAKES OWNERSHIP (~Drawables deletes the owned
    // slots - a GC-vs-manual seam): a stack drawable would be deleted at
    // teardown = vtable crash. Heap, like every other site in this trilogy
    // (reviewer 56, round 6).
    auto* d = new ColorDrawable(0xFF00FF00);
    EXPECT_FALSE(textView.verifyDrawablePublic(d));

    textView.setCompoundDrawables(nullptr, d, nullptr, nullptr);
    EXPECT_TRUE(textView.verifyDrawablePublic(d));
}

// CTS testSetOnEditorActionListener (TextViewTest.java:5856). Opened: the
// public setter landed (lazy Editor + InputContentType), the fire path was
// already in TextView::onEditorAction(int).
TEST_F(TextViewCts3, SetOnEditorActionListener) {
    TextView* textView = createTextView();

    int calls = 0;
    int seenAction = -1;
    TextView::OnEditorActionListener listener =
            [&calls, &seenAction](TextView&, int actionCode, KeyEvent&) {
        calls++;
        seenAction = actionCode;
        return false;
    };
    EXPECT_EQ(0, calls);

    textView->setOnEditorActionListener(listener);
    EXPECT_EQ(0, calls);

    textView->onEditorAction(EditorInfo::IME_ACTION_DONE);
    EXPECT_EQ(1, calls);
    EXPECT_EQ(EditorInfo::IME_ACTION_DONE, seenAction);

    delete textView;
}

// CTS testSetImeHintLocalesChangesInputType (TextViewTest.java:5923).
TEST_F(TextViewCts3, SetImeHintLocalesChangesInputType) {
    TextView* textView = createTextView();
    textView->setText(new String(""), TextView::BufferType::EDITABLE);

    textView->setInputType(InputType::TYPE_CLASS_NUMBER);
    EXPECT_EQ(InputType::TYPE_CLASS_NUMBER, textView->getInputType());

    const LocaleList localeList = LocaleList::forLanguageTags("fa-IR");
    textView->setImeHintLocales(localeList);
    const int textType = InputType::TYPE_CLASS_TEXT | InputType::TYPE_TEXT_VARIATION_NORMAL;
    // Setting IME hint locales to Persian must change the input type to a full text IME,
    // since the typical number input IME may not have localized digits.
    EXPECT_EQ(textType, textView->getInputType());

    // Changing the input type to datetime should keep the full text IME, since the IME hint
    // is still set to Persian, which needs advanced input.
    const int dateType = InputType::TYPE_CLASS_DATETIME
            | InputType::TYPE_DATETIME_VARIATION_DATE;
    textView->setInputType(dateType);
    EXPECT_EQ(textType, textView->getInputType());

    // Changing the input type to number password should keep the full text IME, since the IME
    // hint is still set to Persian, which needs advanced input. But it also needs to set the
    // text password flag.
    const int numberPasswordType = InputType::TYPE_CLASS_NUMBER
            | InputType::TYPE_NUMBER_VARIATION_PASSWORD;
    const int textPasswordType = InputType::TYPE_CLASS_TEXT
            | InputType::TYPE_TEXT_VARIATION_PASSWORD;
    textView->setInputType(numberPasswordType);
    EXPECT_EQ(textPasswordType, textView->getInputType());

    // Setting the IME hint locales to null should reset the type to number password, since we
    // no longer need internationalized input. (The port's null LocaleList is
    // the default-constructed empty list.)
    textView->setImeHintLocales(LocaleList());
    EXPECT_EQ(numberPasswordType, textView->getInputType());

    delete textView;
}

// CTS testSetImeHintLocalesDoesntLoseInputType (TextViewTest.java:5961).
TEST_F(TextViewCts3, SetImeHintLocalesDoesntLoseInputType) {
    TextView* textView = createTextView();
    textView->setText(new String(""), TextView::BufferType::EDITABLE);
    const int inputType = InputType::TYPE_CLASS_TEXT
            | InputType::TYPE_TEXT_VARIATION_WEB_EDIT_TEXT
            | InputType::TYPE_TEXT_FLAG_CAP_CHARACTERS
            | InputType::TYPE_TEXT_FLAG_MULTI_LINE
            | InputType::TYPE_TEXT_FLAG_NO_SUGGESTIONS;
    textView->setInputType(inputType);
    textView->setImeHintLocales(LocaleList(Locale("en", "US"), nullptr));  // CTS: new LocaleList(Locale.US)
    EXPECT_EQ(inputType, textView->getInputType());

    delete textView;
}

// CTS testSetExtractedText (TextViewTest.java:5976).
TEST_F(TextViewCts3, SetExtractedText) {
    /* android-36 TextView.setExtractedText (:10233): a full push replaces the text,
     * a partial push replaces only the covered range, and a push whose range
     * already equals the incoming text relocates that text's spans instead. The
     * fixture text is the CTS fixture's "Hello! Text view!" string. */
    ASSERT_EQ("Hello! Text view!", mTextView->getText().toUTF8());

    // Update text and selection.
    ExtractedText et;
    String first(u"test");
    et.text = &first;
    et.selectionStart = 0;
    et.selectionEnd = 2;
    mTextView->setExtractedText(&et);
    ASSERT_EQ("test", mTextView->getText().toUTF8());
    ASSERT_EQ(0, mTextView->getSelectionStart());
    ASSERT_EQ(2, mTextView->getSelectionEnd());

    // Partial update: [2,3) of "test" replaced by "x" stays "text".
    String second(u"x");
    et.text = &second;
    et.partialStartOffset = 2;
    et.partialEndOffset = 3;
    et.selectionStart = 2;
    et.selectionEnd = 3;
    mTextView->setExtractedText(&et);
    ASSERT_EQ("text", mTextView->getText().toUTF8());
    ASSERT_EQ(2, mTextView->getSelectionStart());
    ASSERT_EQ(3, mTextView->getSelectionEnd());

    // Update text with spans: the pushed "ex" equals [1,3) of "text", so the
    // spans are relocated by the range offset rather than re-replacing the text.
    SpannableString pushed(std::u16string(u"ex"));
    pushed.setSpan(new UnderlineSpan(), 0, 2, Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    pushed.setSpan(new URLSpan("ctstest://TextView/test"), 1, 2, Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    et.text = &pushed;
    et.partialStartOffset = 1;
    et.partialEndOffset = 3;
    mTextView->setExtractedText(&et);
    ASSERT_EQ("text", mTextView->getText().toUTF8());

    Editable* editable = mTextView->getEditableText();
    ASSERT_NE(nullptr, editable);
    const std::vector<const ParcelableSpan*> underlines =
            editable->getSpans(0, (int) editable->length(), make_span_filter<UnderlineSpan>());
    ASSERT_EQ(1u, underlines.size());
    ASSERT_EQ(1, editable->getSpanStart(underlines[0]));
    ASSERT_EQ(3, editable->getSpanEnd(underlines[0]));

    const std::vector<const ParcelableSpan*> urls =
            editable->getSpans(0, (int) editable->length(), make_span_filter<URLSpan>());
    ASSERT_EQ(1u, urls.size());
    ASSERT_EQ(2, editable->getSpanStart(urls[0]));
    ASSERT_EQ(3, editable->getSpanEnd(urls[0]));
    ASSERT_EQ("ctstest://TextView/test", dynamic_cast<const URLSpan*>(urls[0])->getURL());
}

// CTS testSelectAllJustAfterTap (TextViewTest.java:6245).
TEST_F(TextViewCts3, SelectAllJustAfterTap) {
    /* Was parked for an order-dependent crash (standalone green, died in
     * full-sequence runs around the IMM applyKeyboard teardown). The selection
     * ActionMode / cursor-controller fixes landed since; this run is the
     * re-check. If the sequence crash returns, the case goes back to SKIP with
     * the failing sequence recorded. */
    // Retire the shared fixture (the CTS replaces the activity content view).
    GUIEnvironment::content()->removeView(mTextView);
    delete mTextView;

    // Prepare an EditText with focus.
    LinearLayout* top = new LinearLayout(&App::getInstance());
    top->setOrientation(LinearLayout::VERTICAL);
    // Make a placeholder focusable so that initial focus doesn't go to our test textview
    TextView* placeholder = createTextView();
    placeholder->setFocusableInTouchMode(true);
    top->addView(placeholder, ViewGroup::LayoutParams::WRAP_CONTENT,
                 ViewGroup::LayoutParams::WRAP_CONTENT);
    mTextView = new EditText(&App::getInstance());
    top->addView(mTextView, ViewGroup::LayoutParams::WRAP_CONTENT,
                 ViewGroup::LayoutParams::WRAP_CONTENT);
    top->setFitsSystemWindows(true);
    GUIEnvironment::content()->addView(top, 0);
    pumpUntilIdle();

    EXPECT_FALSE(mTextView->didTouchFocusSelect());
    mTextView->setFocusable(true);
    mTextView->requestFocus();
    pumpUntilIdle();
    EXPECT_TRUE(mTextView->didTouchFocusSelect());

    mTextView->setText(new String("Hello, World."), TextView::BufferType::SPANNABLE);
    pumpUntilIdle();

    // Tap the view to show InsertPointController.
    emulateTapOnViewCenter(mTextView);
    // bad workaround for waiting onStartInputView of LeanbackIme.apk done
    pumpFor(1000);

    // Execute SelectAll context menu.
    mTextView->onTextContextMenuItem(internal::R::id::selectAll);
    pumpUntilIdle();

    // The selection must be whole of the text contents.
    EXPECT_EQ(0, mTextView->getSelectionStart());
    EXPECT_EQ("Hello, World.", std::string(mTextView->getText()));
    EXPECT_EQ(mTextView->length(), mTextView->getSelectionEnd());

    GUIEnvironment::content()->removeView(top);
    delete top;
    mTextView = nullptr;  // the fixture member now dangles into TearDown's removeView (no-op)
}

// CTS testTextDirectionDefault (TextViewTest.java:6316).
TEST_F(TextViewCts3, TextDirectionDefault) {
    TextView* tv = createTextView();
    EXPECT_EQ(View::TEXT_DIRECTION_INHERIT, tv->getRawTextDirection());
    delete tv;
}

// CTS testSetGetTextDirection (TextViewTest.java:6323).
TEST_F(TextViewCts3, SetGetTextDirection) {
    TextView* tv = createTextView();

    tv->setTextDirection(View::TEXT_DIRECTION_FIRST_STRONG);
    EXPECT_EQ(View::TEXT_DIRECTION_FIRST_STRONG, tv->getRawTextDirection());

    tv->setTextDirection(View::TEXT_DIRECTION_ANY_RTL);
    EXPECT_EQ(View::TEXT_DIRECTION_ANY_RTL, tv->getRawTextDirection());

    tv->setTextDirection(View::TEXT_DIRECTION_INHERIT);
    EXPECT_EQ(View::TEXT_DIRECTION_INHERIT, tv->getRawTextDirection());

    tv->setTextDirection(View::TEXT_DIRECTION_LTR);
    EXPECT_EQ(View::TEXT_DIRECTION_LTR, tv->getRawTextDirection());

    tv->setTextDirection(View::TEXT_DIRECTION_RTL);
    EXPECT_EQ(View::TEXT_DIRECTION_RTL, tv->getRawTextDirection());

    tv->setTextDirection(View::TEXT_DIRECTION_LOCALE);
    EXPECT_EQ(View::TEXT_DIRECTION_LOCALE, tv->getRawTextDirection());

    tv->setTextDirection(View::TEXT_DIRECTION_FIRST_STRONG_LTR);
    EXPECT_EQ(View::TEXT_DIRECTION_FIRST_STRONG_LTR, tv->getRawTextDirection());

    tv->setTextDirection(View::TEXT_DIRECTION_FIRST_STRONG_RTL);
    EXPECT_EQ(View::TEXT_DIRECTION_FIRST_STRONG_RTL, tv->getRawTextDirection());

    delete tv;
}

// CTS testResetTextDirection (TextViewTest.java:6516). The CTS reads
// R.id.textview_rtl inside R.id.layout_textviewtest; rebuilt in code.
TEST_F(TextViewCts3, ResetTextDirection) {
    LinearLayout* ll = new LinearLayout(&App::getInstance());
    TextView* tv = createTextView();
    ll->addView(tv, ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT);
    GUIEnvironment::content()->removeView(mTextView);
    GUIEnvironment::content()->addView(ll, 0);
    pumpUntilIdle();

    ll->setTextDirection(View::TEXT_DIRECTION_RTL);
    tv->setTextDirection(View::TEXT_DIRECTION_INHERIT);
    pumpUntilIdle();
    EXPECT_EQ(View::TEXT_DIRECTION_RTL, tv->getTextDirection());

    // No reset when we remove the view
    ll->removeView(tv);
    pumpUntilIdle();
    EXPECT_EQ(View::TEXT_DIRECTION_RTL, tv->getTextDirection());

    // Reset is done when we add the view. The CTS runs under @UiThreadTest:
    // the assertion reads the post-reset state BEFORE any traversal — pumping
    // here would run measure -> resolveRtlPropertiesIfNeeded() and re-resolve
    // INHERIT from the still-RTL parent, which is not what the CTS observes.
    ll->addView(tv, ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT);
    EXPECT_EQ(View::TEXT_DIRECTION_FIRST_STRONG, tv->getTextDirection());

    GUIEnvironment::content()->removeView(ll);
    delete ll;  // deletes tv with it
}

// CTS testTextDirectionFirstStrongLtr (TextViewTest.java:6535).
TEST_F(TextViewCts3, TextDirectionFirstStrongLtr) {
    {
        // The first directional character is LTR, the paragraph direction is LTR.
        LinearLayout* ll = new LinearLayout(&App::getInstance());

        CtsMockTextView* tv = createMockTextView();
        tv->setText(new String("this is a test"));
        ll->addView(tv, ViewGroup::LayoutParams::WRAP_CONTENT,
                    ViewGroup::LayoutParams::WRAP_CONTENT);

        tv->setTextDirection(View::TEXT_DIRECTION_FIRST_STRONG_LTR);
        EXPECT_EQ(View::TEXT_DIRECTION_FIRST_STRONG_LTR, tv->getTextDirection());

        tv->onPreDrawPublic();  // For freezing layout.
        Layout* layout = tv->getLayout();
        ASSERT_NE(nullptr, layout);
        EXPECT_EQ(Layout::DIR_LEFT_TO_RIGHT, layout->getParagraphDirection(0));

        delete ll;
    }
    {
        // The first directional character is RTL, the paragraph direction is RTL.
        LinearLayout* ll = new LinearLayout(&App::getInstance());

        CtsMockTextView* tv = createMockTextView();
        tv->setText(new String(std::u16string(u"םמ")));  // Hebrew
        ll->addView(tv, ViewGroup::LayoutParams::WRAP_CONTENT,
                    ViewGroup::LayoutParams::WRAP_CONTENT);

        tv->setTextDirection(View::TEXT_DIRECTION_FIRST_STRONG_LTR);
        EXPECT_EQ(View::TEXT_DIRECTION_FIRST_STRONG_LTR, tv->getTextDirection());

        tv->onPreDrawPublic();  // For freezing layout.
        Layout* layout = tv->getLayout();
        ASSERT_NE(nullptr, layout);
        EXPECT_EQ(Layout::DIR_RIGHT_TO_LEFT, layout->getParagraphDirection(0));

        delete ll;
    }
    {
        // The first directional character is not a strong directional character, the paragraph
        // direction is LTR.
        LinearLayout* ll = new LinearLayout(&App::getInstance());

        CtsMockTextView* tv = createMockTextView();
        tv->setText(new String(std::u16string(u"�")));  // REPLACEMENT CHARACTER. Neutral direction.
        ll->addView(tv, ViewGroup::LayoutParams::WRAP_CONTENT,
                    ViewGroup::LayoutParams::WRAP_CONTENT);

        tv->setTextDirection(View::TEXT_DIRECTION_FIRST_STRONG_LTR);
        EXPECT_EQ(View::TEXT_DIRECTION_FIRST_STRONG_LTR, tv->getTextDirection());

        tv->onPreDrawPublic();  // For freezing layout.
        Layout* layout = tv->getLayout();
        ASSERT_NE(nullptr, layout);
        EXPECT_EQ(Layout::DIR_LEFT_TO_RIGHT, layout->getParagraphDirection(0));

        delete ll;
    }
}

// CTS testTextDirectionFirstStrongRtl (TextViewTest.java:6586).
TEST_F(TextViewCts3, TextDirectionFirstStrongRtl) {
    {
        // The first directional character is LTR, the paragraph direction is LTR.
        LinearLayout* ll = new LinearLayout(&App::getInstance());

        CtsMockTextView* tv = createMockTextView();
        tv->setText(new String("this is a test"));
        ll->addView(tv, ViewGroup::LayoutParams::WRAP_CONTENT,
                    ViewGroup::LayoutParams::WRAP_CONTENT);

        tv->setTextDirection(View::TEXT_DIRECTION_FIRST_STRONG_RTL);
        EXPECT_EQ(View::TEXT_DIRECTION_FIRST_STRONG_RTL, tv->getTextDirection());

        tv->onPreDrawPublic();  // For freezing layout.
        Layout* layout = tv->getLayout();
        ASSERT_NE(nullptr, layout);
        EXPECT_EQ(Layout::DIR_LEFT_TO_RIGHT, layout->getParagraphDirection(0));

        delete ll;
    }
    {
        // The first directional character is RTL, the paragraph direction is RTL.
        LinearLayout* ll = new LinearLayout(&App::getInstance());

        CtsMockTextView* tv = createMockTextView();
        tv->setText(new String(std::u16string(u"םמ")));  // Hebrew
        ll->addView(tv, ViewGroup::LayoutParams::WRAP_CONTENT,
                    ViewGroup::LayoutParams::WRAP_CONTENT);

        tv->setTextDirection(View::TEXT_DIRECTION_FIRST_STRONG_RTL);
        EXPECT_EQ(View::TEXT_DIRECTION_FIRST_STRONG_RTL, tv->getTextDirection());

        tv->onPreDrawPublic();  // For freezing layout.
        Layout* layout = tv->getLayout();
        ASSERT_NE(nullptr, layout);
        EXPECT_EQ(Layout::DIR_RIGHT_TO_LEFT, layout->getParagraphDirection(0));

        delete ll;
    }
    {
        // The first directional character is not a strong directional character, the paragraph
        // direction is RTL.
        LinearLayout* ll = new LinearLayout(&App::getInstance());

        CtsMockTextView* tv = createMockTextView();
        tv->setText(new String(std::u16string(u"�")));  // REPLACEMENT CHARACTER. Neutral direction.
        ll->addView(tv, ViewGroup::LayoutParams::WRAP_CONTENT,
                    ViewGroup::LayoutParams::WRAP_CONTENT);

        tv->setTextDirection(View::TEXT_DIRECTION_FIRST_STRONG_RTL);
        EXPECT_EQ(View::TEXT_DIRECTION_FIRST_STRONG_RTL, tv->getTextDirection());

        tv->onPreDrawPublic();  // For freezing layout.
        Layout* layout = tv->getLayout();
        ASSERT_NE(nullptr, layout);
        EXPECT_EQ(Layout::DIR_RIGHT_TO_LEFT, layout->getParagraphDirection(0));

        delete ll;
    }
}

// CTS testTextLocales (TextViewTest.java:6637).
TEST_F(TextViewCts3, TextLocales) {
    TextView* tv = createTextView();
    EXPECT_EQ(Locale::getDefault(), tv->getTextLocale());
    EXPECT_EQ(LocaleList::getDefault(), tv->getTextLocales());

    tv->setTextLocale(Locale("zh", "CN"));  // CTS: Locale.CHINESE
    EXPECT_EQ(Locale("zh", "CN"), tv->getTextLocale());
    EXPECT_EQ(LocaleList(Locale("zh", "CN"), nullptr), tv->getTextLocales());  // CTS: new LocaleList(CHINESE)

    tv->setTextLocales(LocaleList::forLanguageTags("en,ja"));
    EXPECT_EQ(Locale::forLanguageTag("en"), tv->getTextLocale());
    EXPECT_EQ(LocaleList::forLanguageTags("en,ja"), tv->getTextLocales());

    try {
        tv->setTextLocale(Locale());
        FAIL() << "Setting the text locale to null should throw";
    } catch (const std::exception&) {
        // CTS checks the exact class IllegalArgumentException.
    }

    try {
        tv->setTextLocales(LocaleList());
        FAIL() << "Setting the text locales to an empty list should throw";
    } catch (const std::exception&) {
    }

    delete tv;
}

// CTS testTextAlignmentDefault (TextViewTest.java:6743).
TEST_F(TextViewCts3, TextAlignmentDefault) {
    TextView* tv = createTextView();
    EXPECT_EQ(View::TEXT_ALIGNMENT_GRAVITY, tv->getRawTextAlignment());
    // resolved default text alignment is GRAVITY
    EXPECT_EQ(View::TEXT_ALIGNMENT_GRAVITY, tv->getTextAlignment());
    delete tv;
}

// CTS testSetGetTextAlignment (TextViewTest.java:6752).
TEST_F(TextViewCts3, SetGetTextAlignment) {
    TextView* tv = createTextView();

    tv->setTextAlignment(View::TEXT_ALIGNMENT_GRAVITY);
    EXPECT_EQ(View::TEXT_ALIGNMENT_GRAVITY, tv->getRawTextAlignment());

    tv->setTextAlignment(View::TEXT_ALIGNMENT_CENTER);
    EXPECT_EQ(View::TEXT_ALIGNMENT_CENTER, tv->getRawTextAlignment());

    tv->setTextAlignment(View::TEXT_ALIGNMENT_TEXT_START);
    EXPECT_EQ(View::TEXT_ALIGNMENT_TEXT_START, tv->getRawTextAlignment());

    tv->setTextAlignment(View::TEXT_ALIGNMENT_TEXT_END);
    EXPECT_EQ(View::TEXT_ALIGNMENT_TEXT_END, tv->getRawTextAlignment());

    tv->setTextAlignment(View::TEXT_ALIGNMENT_VIEW_START);
    EXPECT_EQ(View::TEXT_ALIGNMENT_VIEW_START, tv->getRawTextAlignment());

    tv->setTextAlignment(View::TEXT_ALIGNMENT_VIEW_END);
    EXPECT_EQ(View::TEXT_ALIGNMENT_VIEW_END, tv->getRawTextAlignment());

    delete tv;
}

// CTS testResetTextAlignment (TextViewTest.java:6855). Same code-rebuilt
// R.id.layout_textviewtest / R.id.textview_rtl fixture as ResetTextDirection.
TEST_F(TextViewCts3, ResetTextAlignment) {
    LinearLayout* ll = new LinearLayout(&App::getInstance());
    TextView* tv = createTextView();
    ll->addView(tv, ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT);
    GUIEnvironment::content()->removeView(mTextView);
    GUIEnvironment::content()->addView(ll, 0);
    pumpUntilIdle();

    ll->setTextAlignment(View::TEXT_ALIGNMENT_CENTER);
    tv->setTextAlignment(View::TEXT_ALIGNMENT_INHERIT);
    pumpUntilIdle();
    EXPECT_EQ(View::TEXT_ALIGNMENT_CENTER, tv->getTextAlignment());

    // No reset when we remove the view
    ll->removeView(tv);
    pumpUntilIdle();
    EXPECT_EQ(View::TEXT_ALIGNMENT_CENTER, tv->getTextAlignment());

    // Reset is done when we add the view
    // Default text alignment is GRAVITY. No pump before the assert either
    // (@UiThreadTest parity — see ResetTextDirection above).
    ll->addView(tv, ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT);
    EXPECT_EQ(View::TEXT_ALIGNMENT_GRAVITY, tv->getTextAlignment());

    GUIEnvironment::content()->removeView(ll);
    delete ll;  // deletes tv with it
}

// CTS testSetGetBreakStrategy (TextViewTest.java:7030). The plain-TextView
// default arm is an expected red (port default SIMPLE vs the CTS theme
// default HIGH_QUALITY).
TEST_F(TextViewCts3, SetGetBreakStrategy) {
    TextView* tv = createTextView();

    EXPECT_EQ(Layout::BREAK_STRATEGY_HIGH_QUALITY, tv->getBreakStrategy());

    tv->setBreakStrategy(Layout::BREAK_STRATEGY_SIMPLE);
    EXPECT_EQ(Layout::BREAK_STRATEGY_SIMPLE, tv->getBreakStrategy());

    tv->setBreakStrategy(Layout::BREAK_STRATEGY_HIGH_QUALITY);
    EXPECT_EQ(Layout::BREAK_STRATEGY_HIGH_QUALITY, tv->getBreakStrategy());

    tv->setBreakStrategy(Layout::BREAK_STRATEGY_BALANCED);
    EXPECT_EQ(Layout::BREAK_STRATEGY_BALANCED, tv->getBreakStrategy());

    EditText* et = new EditText(&App::getInstance());

    // The default value is from the theme, here the default is BREAK_STRATEGY_SIMPLE for
    // EditText.
    EXPECT_EQ(Layout::BREAK_STRATEGY_SIMPLE, et->getBreakStrategy());

    et->setBreakStrategy(Layout::BREAK_STRATEGY_SIMPLE);
    EXPECT_EQ(Layout::BREAK_STRATEGY_SIMPLE, et->getBreakStrategy());

    et->setBreakStrategy(Layout::BREAK_STRATEGY_HIGH_QUALITY);
    EXPECT_EQ(Layout::BREAK_STRATEGY_HIGH_QUALITY, et->getBreakStrategy());

    et->setBreakStrategy(Layout::BREAK_STRATEGY_BALANCED);
    EXPECT_EQ(Layout::BREAK_STRATEGY_BALANCED, et->getBreakStrategy());

    delete tv;
    delete et;
}

// CTS testSetGetHyphenationFrequency (TextViewTest.java:7062). The isWatch()
// guard always takes the non-watch arm on this headless target.
TEST_F(TextViewCts3, SetGetHyphenationFrequency) {
    TextView* tv = createTextView();

    EXPECT_EQ(Layout::HYPHENATION_FREQUENCY_NONE, tv->getHyphenationFrequency());

    tv->setHyphenationFrequency(Layout::HYPHENATION_FREQUENCY_NORMAL);
    EXPECT_EQ(Layout::HYPHENATION_FREQUENCY_NORMAL, tv->getHyphenationFrequency());

    tv->setHyphenationFrequency(Layout::HYPHENATION_FREQUENCY_FULL);
    EXPECT_EQ(Layout::HYPHENATION_FREQUENCY_FULL, tv->getHyphenationFrequency());

    tv->setHyphenationFrequency(Layout::HYPHENATION_FREQUENCY_NONE);
    EXPECT_EQ(Layout::HYPHENATION_FREQUENCY_NONE, tv->getHyphenationFrequency());

    delete tv;
}

// CTS testSetGetJustify (TextViewTest.java:7084).
TEST_F(TextViewCts3, SetGetJustify) {
    TextView* tv = createTextView();

    EXPECT_EQ(Layout::JUSTIFICATION_MODE_NONE, tv->getJustificationMode());
    tv->setJustificationMode(Layout::JUSTIFICATION_MODE_INTER_WORD);
    EXPECT_EQ(Layout::JUSTIFICATION_MODE_INTER_WORD, tv->getJustificationMode());
    tv->setJustificationMode(Layout::JUSTIFICATION_MODE_NONE);
    EXPECT_EQ(Layout::JUSTIFICATION_MODE_NONE, tv->getJustificationMode());

    delete tv;
}

// CTS testUseBoundsForWidth_ByXml_false (TextViewTest.java:7112).
TEST_F(TextViewCts3, UseBoundsForWidthByXmlFalse) {
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::textview_flags, nullptr, false));
    ASSERT_NE(nullptr, root.get());
    TextView* tv = dynamic_cast<TextView*>(root->findViewById(
            gui_test::R::id::use_bounds_for_width_false));
    ASSERT_NE(nullptr, tv);
    EXPECT_FALSE(tv->getUseBoundsForWidth());
}

// CTS testUseBoundsForWidth_ByXml_true (TextViewTest.java:7118).
TEST_F(TextViewCts3, UseBoundsForWidthByXmlTrue) {
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::textview_flags, nullptr, false));
    ASSERT_NE(nullptr, root.get());
    TextView* tv = dynamic_cast<TextView*>(root->findViewById(
            gui_test::R::id::use_bounds_for_width_true));
    ASSERT_NE(nullptr, tv);
    EXPECT_TRUE(tv->getUseBoundsForWidth());
}

// CTS testShiftDrawingOffsetForStartOverhang_ByXml_false (TextViewTest.java:7124).
TEST_F(TextViewCts3, ShiftDrawingOffsetForStartOverhangByXmlFalse) {
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::textview_flags, nullptr, false));
    ASSERT_NE(nullptr, root.get());
    TextView* tv = dynamic_cast<TextView*>(root->findViewById(
            gui_test::R::id::shift_draw_offset_false));
    ASSERT_NE(nullptr, tv);
    EXPECT_FALSE(tv->getShiftDrawingOffsetForStartOverhang());
}

// CTS testShiftDrawingOffsetForStartOverhang_ByXml_true (TextViewTest.java:7130).
TEST_F(TextViewCts3, ShiftDrawingOffsetForStartOverhangByXmlTrue) {
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::textview_flags, nullptr, false));
    ASSERT_NE(nullptr, root.get());
    TextView* tv = dynamic_cast<TextView*>(root->findViewById(
            gui_test::R::id::shift_draw_offset_true));
    ASSERT_NE(nullptr, tv);
    EXPECT_TRUE(tv->getShiftDrawingOffsetForStartOverhang());
}

// CTS testUseLocalePreferredLineHeightForMinimumDefaultTextView
// (TextViewTest.java:7136): the no-attr default, code-built.
TEST_F(TextViewCts3, UseLocalePreferredLineHeightForMinimumDefaultTextView) {
    TextView* textView = createTextView();
    EXPECT_FALSE(textView->isLocalePreferredLineHeightForMinimumUsed());
    delete textView;
}

// CTS testUseLocalePreferredLineHeightForMinimumTrueTextView (TextViewTest.java:7143).
TEST_F(TextViewCts3, UseLocalePreferredLineHeightForMinimumTrueTextView) {
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::textview_flags, nullptr, false));
    ASSERT_NE(nullptr, root.get());
    TextView* tv = dynamic_cast<TextView*>(root->findViewById(
            gui_test::R::id::useLocalePreferredLineHeightForMinimumTrueTextView));
    ASSERT_NE(nullptr, tv);
    EXPECT_TRUE(tv->isLocalePreferredLineHeightForMinimumUsed());
}

// CTS testUseLocalePreferredLineHeightForMinimumFalseTextView (TextViewTest.java:7150).
TEST_F(TextViewCts3, UseLocalePreferredLineHeightForMinimumFalseTextView) {
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::textview_flags, nullptr, false));
    ASSERT_NE(nullptr, root.get());
    TextView* tv = dynamic_cast<TextView*>(root->findViewById(
            gui_test::R::id::useLocalePreferredLineHeightForMinimumFalseTextView));
    ASSERT_NE(nullptr, tv);
    EXPECT_FALSE(tv->isLocalePreferredLineHeightForMinimumUsed());
}

// CTS testUseLocalePreferredLineHeightForMinimumDefaultEditText
// (TextViewTest.java:7157): the no-attr default, code-built.
TEST_F(TextViewCts3, UseLocalePreferredLineHeightForMinimumDefaultEditText) {
    TextView* textView = new EditText(&App::getInstance());
    EXPECT_TRUE(textView->isLocalePreferredLineHeightForMinimumUsed());
    delete textView;
}

// CTS testUseLocalePreferredLineHeightForMinimumTrueEditText (TextViewTest.java:7164).
TEST_F(TextViewCts3, UseLocalePreferredLineHeightForMinimumTrueEditText) {
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::textview_flags, nullptr, false));
    ASSERT_NE(nullptr, root.get());
    TextView* tv = dynamic_cast<TextView*>(root->findViewById(
            gui_test::R::id::useLocalePreferredLineHeightForMinimumTrueEditText));
    ASSERT_NE(nullptr, tv);
    EXPECT_TRUE(tv->isLocalePreferredLineHeightForMinimumUsed());
}

// CTS testUseLocalePreferredLineHeightForMinimumFalseEditText (TextViewTest.java:7171).
TEST_F(TextViewCts3, UseLocalePreferredLineHeightForMinimumFalseEditText) {
    std::unique_ptr<View> root(LayoutInflater::from(&App::getInstance())->inflate(
            gui_test::R::layout::textview_flags, nullptr, false));
    ASSERT_NE(nullptr, root.get());
    TextView* tv = dynamic_cast<TextView*>(root->findViewById(
            gui_test::R::id::useLocalePreferredLineHeightForMinimumFalseEditText));
    ASSERT_NE(nullptr, tv);
    EXPECT_FALSE(tv->isLocalePreferredLineHeightForMinimumUsed());
}

// CTS testSetAndGetCustomSelectionActionModeCallback (TextViewTest.java:7178).
TEST_F(TextViewCts3, SetAndGetCustomSelectionActionModeCallback) {
    /* android-36 TextViewTest.java:7178: default null, set/get identity
     * (EventSet copy equality), and the full veto-then-live lifecycle: a
     * create-veto blocks the mode (no destroy fires), re-enabling lets the
     * a11y selection start it, and the copy item stops it. The driver is the
     * ACTION_SET_SELECTION arm (textview.cc) — the same one the part1
     * key-ladder trio rides. */
    EditText* editText = new EditText(&App::getInstance());
    GUIEnvironment::content()->addView(editText, 0);
    editText->setText(new String(u"abcde"), TextView::BufferType::EDITABLE);
    editText->setTextIsSelectable(true);
    editText->requestFocus();
    editText->setSelected(true);
    pumpFor(100);

    // Check default value (Java null = no handlers).
    const ActionMode::Callback defaultCallback =
            editText->getCustomSelectionActionModeCallback();
    EXPECT_FALSE(defaultCallback.onCreateActionMode);

    int createCalls = 0;
    int destroyCalls = 0;
    bool allowCreate = false;
    ActionMode::Callback callback;
    callback.onCreateActionMode = [&](ActionMode&, Menu&) {
        createCalls++;
        return allowCreate;
    };
    callback.onDestroyActionMode = [&](ActionMode&) { destroyCalls++; };
    editText->setCustomSelectionActionModeCallback(callback);
    EXPECT_TRUE(callback == editText->getCustomSelectionActionModeCallback());

    // Select through the a11y action: the custom create runs once and VETOES
    // (the default false arm) - the mode never lives, destroy never fires.
    Bundle args;
    args.putInt(AccessibilityNodeInfo::ACTION_ARGUMENT_SELECTION_START_INT, 0);
    args.putInt(AccessibilityNodeInfo::ACTION_ARGUMENT_SELECTION_END_INT, 5);
    editText->performAccessibilityAction(AccessibilityNodeInfo::ACTION_SET_SELECTION,
            &args);
    pumpFor(100);
    EXPECT_EQ(1, createCalls);
    EXPECT_EQ(0, destroyCalls);

    // Re-enable and re-select: the mode starts...
    allowCreate = true;
    editText->performAccessibilityAction(AccessibilityNodeInfo::ACTION_SET_SELECTION,
            &args);
    pumpFor(100);
    EXPECT_EQ(2, createCalls);
    // ...and the copy item stops it - the custom destroy fires exactly once.
    editText->onTextContextMenuItem(internal::R::id::copy);
    pumpFor(100);
    EXPECT_EQ(1, destroyCalls);

    GUIEnvironment::content()->removeView(editText);
    delete editText;
}

// CTS testSetAndGetCustomInsertionActionMode (TextViewTest.java:7291).
TEST_F(TextViewCts3, SetAndGetCustomInsertionActionMode) {
    /* android-36 TextViewTest.java:7291: the default is null, and after the set
     * the getter returns an equal callback. The port's EventSet identity rides
     * the copy, so the returned aggregate compares equal to the installed one.
     * (The Java TODO - "tests the set callback is actually used" - is open
     * upstream too, so only the set/get pair runs.) */
    TextView* tv = new TextView(&App::getInstance());
    tv->setText("abcd");

    const ActionMode::Callback defaultCallback = tv->getCustomInsertionActionModeCallback();
    EXPECT_FALSE(defaultCallback.onCreateActionMode);   // Java null: no handler

    ActionMode::Callback callback;
    callback.onCreateActionMode = [](ActionMode&, Menu&) { return false; };
    tv->setCustomInsertionActionModeCallback(callback);
    EXPECT_TRUE(tv->getCustomInsertionActionModeCallback() == callback);
}

// CTS testRespectsViewFocusability (TextViewTest.java:7429). The CTS reads
// the XML-inflated R.id.textview_singleLine; rebuilt as a code TextView
// (the arm only needs a default, non-focusable TextView).
TEST_F(TextViewCts3, RespectsViewFocusability) {
    TextView* v = new TextView(&App::getInstance());
    EXPECT_FALSE(v->isFocusable());
    // TextView used to set focusable to true or false verbatim which would break the following.
    v->setClickable(true);
    EXPECT_TRUE(v->isFocusable());
    delete v;
}

// CTS testTextShadows (TextViewTest.java:7438). The XML-inflated
// R.id.textview_with_shadow (shadowDx=1, shadowDy=2, shadowRadius=3,
// shadowColor=green) is rebuilt in code.
TEST_F(TextViewCts3, TextShadows) {
    TextView* textViewWithConfiguredShadow = createTextView();
    textViewWithConfiguredShadow->setShadowLayer(3.0f, 1.0f, 2.0f, 0xFF00FF00 /* Color.GREEN */);
    EXPECT_NEAR(1.0f, textViewWithConfiguredShadow->getShadowDx(), 0.0f);
    EXPECT_NEAR(2.0f, textViewWithConfiguredShadow->getShadowDy(), 0.0f);
    EXPECT_NEAR(3.0f, textViewWithConfiguredShadow->getShadowRadius(), 0.0f);
    EXPECT_EQ(0xFF00FF00, textViewWithConfiguredShadow->getShadowColor());
    delete textViewWithConfiguredShadow;

    TextView* textView = createTextView();
    EXPECT_NEAR(0.0f, textView->getShadowDx(), 0.0f);
    EXPECT_NEAR(0.0f, textView->getShadowDy(), 0.0f);
    EXPECT_NEAR(0.0f, textView->getShadowRadius(), 0.0f);

    textView->setShadowLayer(5.0f, 3.0f, 4.0f, 0xFFFF0000 /* Color.RED */);
    pumpUntilIdle();
    EXPECT_NEAR(3.0f, textView->getShadowDx(), 0.0f);
    EXPECT_NEAR(4.0f, textView->getShadowDy(), 0.0f);
    EXPECT_NEAR(5.0f, textView->getShadowRadius(), 0.0f);
    EXPECT_EQ(0xFFFF0000, textView->getShadowColor());
    delete textView;
}

// CTS testTextIsSelectableFocusAndOnClick (TextViewTest.java:7628). Mockito
// onClick listener becomes a counting OnClickListener; the taps go through
// the injected-motion-event route.
TEST_F(TextViewCts3, TextIsSelectableFocusAndOnClick) {
    int onClickCalls = 0;
    const int safeDoubleTapTimeout = ViewConfiguration::getDoubleTapTimeout() + 1;

    // Retire the shared fixture (the CTS replaces the activity content view).
    GUIEnvironment::content()->removeView(mTextView);
    delete mTextView;

    // set up a placeholder focusable so that initial focus doesn't go to our test textview
    LinearLayout* top = new LinearLayout(&App::getInstance());
    top->setOrientation(LinearLayout::VERTICAL);
    TextView* placeholder = createTextView();
    placeholder->setFocusableInTouchMode(true);
    top->addView(placeholder, ViewGroup::LayoutParams::WRAP_CONTENT,
                 ViewGroup::LayoutParams::WRAP_CONTENT);
    mTextView = createTextView();
    mTextView->setText(new String("...text 11:11. some more text is in here..."));
    mTextView->setFocusable(true);
    mTextView->setOnClickListener([&onClickCalls](View&) { onClickCalls++; });
    top->addView(mTextView, ViewGroup::LayoutParams::WRAP_CONTENT,
                 ViewGroup::LayoutParams::WRAP_CONTENT);
    top->setFitsSystemWindows(true);
    GUIEnvironment::content()->addView(top, 0);
    pumpUntilIdle();

    EXPECT_TRUE(mTextView->isFocusable());
    EXPECT_FALSE(mTextView->isTextSelectable());
    EXPECT_FALSE(mTextView->isFocusableInTouchMode());
    EXPECT_FALSE(mTextView->isFocused());
    EXPECT_FALSE(mTextView->isInTouchMode());

    // First tap on the view triggers onClick() but does not focus the TextView.
    emulateTapOnViewCenterThroughWindow(mTextView);
    pumpFor(safeDoubleTapTimeout);
    EXPECT_TRUE(mTextView->isInTouchMode());
    EXPECT_FALSE(mTextView->isFocused());
    EXPECT_EQ(1, onClickCalls);
    // So does the second tap.
    emulateTapOnViewCenterThroughWindow(mTextView);
    pumpFor(safeDoubleTapTimeout);
    EXPECT_TRUE(mTextView->isInTouchMode());
    EXPECT_FALSE(mTextView->isFocused());
    EXPECT_EQ(2, onClickCalls);  // CTS: verify(times(1)) after reset — net two calls

    mTextView->setTextIsSelectable(true);
    pumpUntilIdle();
    EXPECT_TRUE(mTextView->isFocusable());
    EXPECT_TRUE(mTextView->isTextSelectable());
    EXPECT_TRUE(mTextView->isFocusableInTouchMode());
    EXPECT_FALSE(mTextView->isFocused());

    // First tap on the view focuses the TextView but does not trigger onClick().
    onClickCalls = 0;
    emulateTapOnViewCenterThroughWindow(mTextView);
    pumpFor(safeDoubleTapTimeout);
    EXPECT_TRUE(mTextView->isInTouchMode());
    EXPECT_TRUE(mTextView->isFocused());
    EXPECT_EQ(0, onClickCalls);
    // The second tap triggers onClick() and keeps the focus.
    emulateTapOnViewCenterThroughWindow(mTextView);
    pumpFor(safeDoubleTapTimeout);
    EXPECT_TRUE(mTextView->isInTouchMode());
    EXPECT_TRUE(mTextView->isFocused());
    EXPECT_EQ(1, onClickCalls);

    GUIEnvironment::content()->removeView(top);
    delete top;
    mTextView = nullptr;
}

// CTS testSendAccessibilityContentChangeTypeErrorAndInvalid (TextViewTest.java:7795).
// Opened: setError already emits CONTENT_CHANGE_TYPE_ERROR |
// CONTENT_CHANGE_TYPE_CONTENT_INVALID (textview.cc setError); the
// UiAutomation executeAndWaitForEvent harness is the same one
// setEnabledReceiveEvent proved.
TEST_F(TextViewCts3, SendAccessibilityContentChangeTypeErrorAndInvalid) {
    UiAutomation& ui = UiAutomation::getInstance();
    ui.connect();
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    TextView* tv = new EditText(&App::getInstance());
    host->addView(tv);
    pumpUntilIdle(200);

    AccessibilityEvent* event = ui.executeAndWaitForEvent(
            [tv]() { tv->setError("error", nullptr); },
            [](AccessibilityEvent& e) {
                const int expected = AccessibilityEvent::CONTENT_CHANGE_TYPE_ERROR
                        | AccessibilityEvent::CONTENT_CHANGE_TYPE_CONTENT_INVALID;
                return (e.getContentChangeTypes() & expected) == expected;
            },
            2000);
    EXPECT_NE(nullptr, event) << "no ERROR|CONTENT_INVALID event observed";

    host->removeView(tv);
    delete tv;
    WindowManager::getInstance().removeWindow(host);
    pumpUntilIdle(100);
    delete host;
    ui.disconnect();
}

// ---------------------------------------------------------------------------
// testS* tail + testT*/testU*/testV*/testW*/testX* + the two file-tail
// non-test-prefixed @Test methods.
// ---------------------------------------------------------------------------

// CTS testSmartSelection (TextViewTest.java:8933).
TEST_F(TextViewCts3, SmartSelection) {
    GTEST_SKIP() << "TextClassifier not ported (android-36 TextView.java:15457 "
                    "`public void setTextClassifier(@Nullable TextClassifier)`; "
                    "android.view.textclassifier is absent)";
}

// CTS testSmartSelection_dragSelection (TextViewTest.java:8954).
TEST_F(TextViewCts3, SmartSelectionDragSelection) {
    GTEST_SKIP() << "TextClassifier not ported (android-36 TextView.java:15457)";
}

// CTS testSmartSelection_resetSelection (TextViewTest.java:8982).
TEST_F(TextViewCts3, SmartSelectionResetSelection) {
    GTEST_SKIP() << "TextClassifier not ported (android-36 TextView.java:15457)";
}

// CTS testTextLayoutParam (TextViewTest.java:9165-9192). Opened: the
// params pair round-trips the break/hyphenation/line-break state.
TEST_F(TextViewCts3, TextLayoutParam) {
    TextView* tv = createTextView();
    PrecomputedText::Params param = tv->getTextMetricsParams();

    EXPECT_EQ(tv->getBreakStrategy(), param.getBreakStrategy());
    EXPECT_EQ(tv->getHyphenationFrequency(), param.getHyphenationFrequency());

    tv->setBreakStrategy(tv->getBreakStrategy() == Layout::BREAK_STRATEGY_SIMPLE
            ? Layout::BREAK_STRATEGY_BALANCED : Layout::BREAK_STRATEGY_SIMPLE);
    // The changed strategy no longer matches the snapshot.
    EXPECT_NE(param.getBreakStrategy(), tv->getTextMetricsParams().getBreakStrategy());

    tv->setTextMetricsParams(param);
    EXPECT_EQ(param.getBreakStrategy(), tv->getTextMetricsParams().getBreakStrategy());

    tv->setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_STRICT);
    tv->setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE);
    PrecomputedText::Params resultParams = tv->getTextMetricsParams();
    EXPECT_EQ((int)LineBreakConfig::LINE_BREAK_STYLE_STRICT,
            resultParams.getLineBreakConfig().getLineBreakStyle());
    EXPECT_EQ((int)LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE,
            resultParams.getLineBreakConfig().getLineBreakWordStyle());
}

// CTS testSetGetLineBreakConfig (TextViewTest.java:9245).
TEST_F(TextViewCts3, SetGetLineBreakConfig) {
    TextView* tv = createTextView();
    tv->setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_NONE);
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_STYLE_NONE, tv->getLineBreakStyle());

    tv->setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_LOOSE);
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_STYLE_LOOSE, tv->getLineBreakStyle());

    tv->setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_NORMAL);
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_STYLE_NORMAL, tv->getLineBreakStyle());

    tv->setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_STRICT);
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_STYLE_STRICT, tv->getLineBreakStyle());

    tv->setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE);
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE, tv->getLineBreakWordStyle());

    tv->setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE);
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE, tv->getLineBreakWordStyle());

    delete tv;
}

// CTS testUpdateLineBreakConfigBuilder (TextViewTest.java:9267).
TEST_F(TextViewCts3, UpdateLineBreakConfigBuilder) {
    LineBreakConfig::Builder builder;
    builder.setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_STRICT)
            .setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE);
    LineBreakConfig resultConfig = builder.build();

    EXPECT_EQ(LineBreakConfig::LINE_BREAK_STYLE_STRICT, resultConfig.getLineBreakStyle());
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE,
              resultConfig.getLineBreakWordStyle());
}

// CTS measureConsistency (TextViewTest.java:9584) — non-test-prefixed @Test
// at the file tail.
TEST_F(TextViewCts3, MeasureConsistency) {
    const std::string text = "12\n34";
    TextView* textView = createTextView();
    textView->setTextSize(TypedValue::COMPLEX_UNIT_PX, 100);
    textView->setText(new String(text));

    String textSeq(text);
    const int width = (int) std::ceil(Layout::getDesiredWidth(&textSeq, textView->getPaint()));
    TextPaint paint = textView->getPaint();
    StaticLayout::Builder* layoutBuilder = StaticLayout::Builder::obtain(
            &textSeq, 0, (int) textSeq.length(), &paint, width);
    StaticLayout* staticLayout = layoutBuilder->build();
    const int height = staticLayout->getHeight();
    delete staticLayout;

    // Reserve enough width for the text.
    const int wMeasureSpec = View::MeasureSpec::makeMeasureSpec(
            width * 2, View::MeasureSpec::AT_MOST);
    const int hMeasureSpec = View::MeasureSpec::makeMeasureSpec(
            height * 2, View::MeasureSpec::AT_MOST);

    textView->measure(wMeasureSpec, hMeasureSpec);
    const int measuredWidth = textView->getMeasuredWidth();

    textView->measure(wMeasureSpec, hMeasureSpec);
    EXPECT_EQ(measuredWidth, textView->getMeasuredWidth());

    delete textView;
}

// CTS setGetShiftDrawingOffsetForStartOverhang (TextViewTest.java:9605) —
// non-test-prefixed @Test at the file tail. The API landed with the
// StaticLayout.Builder seam (58b898a11 opened the ByXml siblings above).
TEST_F(TextViewCts3, SetGetShiftDrawingOffsetForStartOverhang) {
    std::unique_ptr<TextView> textView(new TextView(&App::getInstance()));
    textView->setShiftDrawingOffsetForStartOverhang(true);
    EXPECT_TRUE(textView->getShiftDrawingOffsetForStartOverhang());
    textView->setShiftDrawingOffsetForStartOverhang(false);
    EXPECT_FALSE(textView->getShiftDrawingOffsetForStartOverhang());
}

}  // namespace
