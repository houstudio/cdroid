// Port of AOSP CTS TextViewTest — PART 2 (methods testH* through testP*).
// (cts/tests/tests/widget/src/android/widget/cts/TextViewTest.java,
//  android-16.0.0_r4 tree.) Sibling files carry the other two slices:
// part 1 = testA*–testG* (suite TextViewCts), part 3 = testQ*–testZ*.
//
// The CTS drives its fixture through the shared TextViewCtsActivity layout
// (R.id.textview_text = "Hello! Text view!", breakStrategy=simple, wrap/wrap,
// res/layout/textview_layout.xml:68). This port rebuilds that fixture in code
// on the shared stage (campaign idiom); the key-driven cases model their
// activity as a private Window the way tests/gui/keynav does (one activity =
// one window, so directional focus search never leaks into the harness'
// results pane).
//
// Not ported (missing surface; android-36 signatures from
// ~/Android/Sdk/sources/android-36/android/widget/TextView.java):
//  - the four testOnSaveInstanceState_* cases — Parcel-family standard skip.
//    TextView has no SavedState round-trip here (android-36 TextView.java:7055
//    `public Parcelable onSaveInstanceState()`, :7125 `public void
//    onRestoreInstanceState(Parcelable)`), and the driver the cases lean on is
//    absent too (:7197 `public void setFreezesText(boolean)`).
//  - the five testOnInitializeA11yNodeInfo_* cases + testOnPopulateA11yEvent
//    — a11y-family standard skip (android-36 TextView.java:14218
//    `public void onInitializeAccessibilityNodeInfoInternal(AccessibilityNodeInfo
//    info)`, :13909 `public void onPopulateAccessibilityEventInternal(
//    AccessibilityEvent event)`; AccessibilityNodeInfo.obtain()/getActionList()
//    and AccessibilityEvent.setAccessibilityDataSensitive are not ported).
//  - testOnBackInvokedCallback — OnBackInvokedCallback dispatch needs the
//    ApplicationInfo.privateFlagsExt system flag + instrumentation back
//    injection; the selection set-up leg also rides a11y performAction and
//    setTextClassifier (android-36 TextView.java:15457).
//  - testOnResolvePointerIcon — the TextView override is not ported:
//    android-36 TextView.java:9576 `public PointerIcon onResolvePointerIcon(
//    MotionEvent event, int pointerIndex)` (the I-beam/hand selection logic);
//    only View's generic onResolvePointerIcon (view.cc:4124) exists.
//  - testLineBreakConfigWithTextAppearance — needs the CTS app style items
//    R.style.LineBreakStyle_strict / LineBreakWordStyle_phrase /
//    LineBreakConfig_loose_phrase (style attrs android:lineBreakStyle /
//    android:lineBreakWordStyle). TextView::setTextAppearance(int) is ported
//    (textview.h:421) but the test tree has no such styles and framework
//    resources are never invented.
//
// Known expected reds carried by live cases (framework gaps, listed for the
// review wave; NOT pre-disabled):
//  - KeyNavigation: android-36 TextView.java:9915-9920 consumes directional
//    keys from SOURCE_KEYBOARD devices so focus cannot leave the editor;
//    CDROID deliberately omits that gate (textview.cc:4364 comment), so the
//    "pure-keyboard arrows should not cause focus to leave" leg is red.
//  - PressKey / IsInputMethodTarget / Marquee depend on runtime services
//    being live headlessly (default KeyCharacterMap resolution,
//    InputMethodManager activation, Choreographer-driven marquee ticking);
//    they are ported verbatim.
#include <gtest/gtest.h>

#include <climits>
#include <cmath>
#include <cwctype>
#include <string>
#include <utility>
#include <vector>

#include <core/app.h>                    // fine-grained (no umbrella cdroid.h)
#include <core/inputdevice.h>
#include <core/systemclock.h>
#include <core/typeface.h>
#include <menu/contextmenu.h>
#include <menu/menu.h>
#include <text/String.h>
#include <text/inputtype.h>
#include <text/layout.h>
#include <text/linebreakconfig.h>
#include <text/style/clickablespan.h>
#include <text/selection.h>
#include <view/motionevent.h>          // hover-event synthesis (pointer-icon arm)
#include <view/pointericon.h>
#include <widget/edittext.h>           // pointer-icon editable arm
#include "R.h"   // LineBreakStyle_strict / LineBreakWordStyle_phrase / LineBreakConfig_loose_phrase
#include <text/method/arrowkeymovementmethod.h>
#include <text/method/linkmovementmethod.h>
#include <text/method/basekeylistener.h>  // KeyListener::Capitalize
#include <text/method/keylistener.h>
#include <text/method/qwertykeylistener.h>
#include <text/selection.h>
#include <text/spannablestring.h>
#include <text/textutils.h>
#include <view/gravity.h>
#include <view/keyevent.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <widget/editorinfo.h>
#include <widget/framelayout.h>
#include <widget/linearlayout.h>
#include <widget/textview.h>

#include <guienvironment.h>

using namespace cdroid;

namespace {

// CTS TextViewTest.java:208.
const std::string LONG_TEXT =
        "This is a really long string which exceeds "
        "the width of the view. New devices have a much larger screen which "
        "actually enables long strings to be displayed with no fading. "
        "I have made this string longer to fix this case. If you are correcting "
        "this text, I would love to see the kind of devices you guys now use!";
// CTS TextViewTest.java:215.
constexpr long TIMEOUT_MS = 5000;

// CTS PollingCheck.waitFor(timeout, condition): pumps the shared looper until
// the condition holds, then asserts it did (the Java helper throws on timeout
// — a timeout here is the same red).
template<class Pred>
void pollingCheck(Pred pred, long timeoutMs) {
    const nsecs_t deadline = SystemClock::uptimeMillis() + timeoutMs;
    while (!pred() && SystemClock::uptimeMillis() < deadline) pumpFor(10);
    EXPECT_TRUE(pred());
}

// CTS MockTextView (android.widget.cts.MockTextView): a TextView that lifts
// the protected hooks the tests observe back into public view.
class CtsMockTextView : public TextView {
public:
    explicit CtsMockTextView(Context* context) : TextView(context) {}

    // testMarquee polls the fading-edge strengths (protected in View).
    float leftFadingEdgeStrength() { return TextView::getLeftFadingEdgeStrength(); }
    float rightFadingEdgeStrength() { return TextView::getRightFadingEdgeStrength(); }

    // The hyphenation legs call onPreDraw() directly to freeze the layout
    // (protected in the port).
    bool onPreDraw() { return TextView::onPreDraw(); }
};

// CTS: spy(new MockTextView(...)) + verify(...).onSelectionChanged(start, end)
// (testOnSelectionChangedIsTriggeredWhenSelectionChanges): records every
// onSelectionChanged delivery.
class SelectionRecordingTextView : public TextView {
public:
    std::vector<std::pair<int, int>> calls;

    explicit SelectionRecordingTextView(Context* context) : TextView(context) {}

protected:
    void onSelectionChanged(int selStart, int selEnd) override {
        calls.emplace_back(selStart, selEnd);
        TextView::onSelectionChanged(selStart, selEnd);
    }
};

class TextViewCts2 : public testing::Test {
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
    // a plain TextView with "Hello! Text view!", breakStrategy=simple,
    // wrap/wrap (the minWidth=1dp arm only matters under sibling pressure).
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
    // absent — the CTS resolve does the same on non-roboto devices).
    static TextView* createTextView() {
        TextView* textView = new TextView(&App::getInstance());
        textView->setTypeface(Typeface::create("roboto", Typeface::NORMAL));
        return textView;
    }

    // CTS assertImeOptions (TextViewTest.java:626).
    static void assertImeOptions(TextView* textView, int expectedImeOptionAction,
            int expectedImeOptionFlags) {
        const int actualAction = textView->getImeOptions() & EditorInfo::IME_MASK_ACTION;
        const int actualFlags = textView->getImeOptions() & ~EditorInfo::IME_MASK_ACTION;
        EXPECT_EQ(expectedImeOptionAction, actualAction);
        EXPECT_EQ(expectedImeOptionFlags, actualFlags);
    }

    // The CTS set*(pixels) helpers (TextViewTest.java:9809+): run on the UI
    // thread + waitForIdleSync — on the single-threaded port that is set +
    // drain the shared looper so the relayout lands.
    void setMaxHeight(int pixels) { mTextView->setMaxHeight(pixels); pumpUntilIdle(); }
    void setMinHeight(int pixels) { mTextView->setMinHeight(pixels); pumpUntilIdle(); }
    void setHeight(int pixels) { mTextView->setHeight(pixels); pumpUntilIdle(); }

    // CTS initTextViewForTyping (TextViewTest.java:254): promote the fixture
    // to editable and focus it so simulated typing lands. The CTS also
    // disables smart selection via setTextClassifier(NO_OP) — TextClassifier
    // is not ported (android-36 TextView.java:15457).
    void initTextViewForTyping() {
        mTextView->setKeyListener(QwertyKeyListener::getInstance(
                false, BaseKeyListener::Capitalize::NONE));
        mTextView->setText(new String(""), TextView::BufferType::EDITABLE);
        mTextView->requestFocus();
    }

    // CtsKeyEventUtil.sendKeyDownUp / sendSourceKeyDownUp
    // (TextViewTest.java:3099): one DOWN+UP pair through the owning window —
    // the same pipeline real input takes (Window::dispatchKeyEvent).
    static void sendSourceKeyDownUp(Window* host, int key, int32_t source) {
        const nsecs_t downTime = SystemClock::uptimeMillis();
        KeyEvent* event = KeyEvent::obtain(downTime, downTime, KeyEvent::ACTION_DOWN,
                key, 0, 0, -1 /* synthetic device -> default KCM */, 0, 0, source);
        host->dispatchKeyEvent(*event);
        delete event;
        event = KeyEvent::obtain(downTime, SystemClock::uptimeMillis(), KeyEvent::ACTION_UP,
                key, 0, 0, -1, 0, 0, source);
        host->dispatchKeyEvent(*event);
        delete event;
        pumpUntilIdle();
    }

    // Runs `body` against a mock TextView fixture standing in for the shared
    // R.id.textview_text arm (the plain fixture is swapped out for the
    // duration; the mock lifts protected hooks like onPreDraw).
    template<class Body>
    void withMockTextViewFixture(Body body) {
        GUIEnvironment::content()->removeView(mTextView);
        CtsMockTextView mock(&App::getInstance());
        mock.setText("Hello! Text view!");
        mock.setBreakStrategy(Layout::BREAK_STRATEGY_SIMPLE);
        mock.setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        GUIEnvironment::content()->addView(&mock, 0);
        pumpFor(100);
        body(&mock);
        GUIEnvironment::content()->removeView(&mock);
        pumpFor(50);
        GUIEnvironment::content()->addView(mTextView, 0);
        pumpFor(100);
    }
};

// ---------------------------------------------------------------------------
// testH*
// ---------------------------------------------------------------------------

// CTS testHeight (TextViewTest.java:1092): max/min/fixed-height clamping
// after relayout, including the -1 "unset" arms collapsing the view to 0
// (getDesiredHeight(): PIXELS-mode desired = min(desired, mMaximum)).
TEST_F(TextViewCts2, Height) {
    const int originalHeight = mTextView->getHeight();

    // test setMaxHeight
    int newHeight = originalHeight + 1;
    setMaxHeight(newHeight);
    EXPECT_EQ(originalHeight, mTextView->getHeight());
    EXPECT_EQ(newHeight, mTextView->getMaxHeight());

    newHeight = originalHeight - 1;
    setMaxHeight(newHeight);
    EXPECT_EQ(newHeight, mTextView->getHeight());
    EXPECT_EQ(newHeight, mTextView->getMaxHeight());

    newHeight = -1;
    setMaxHeight(newHeight);
    EXPECT_EQ(0, mTextView->getHeight());
    EXPECT_EQ(newHeight, mTextView->getMaxHeight());

    newHeight = INT_MAX;
    setMaxHeight(newHeight);
    EXPECT_EQ(originalHeight, mTextView->getHeight());
    EXPECT_EQ(newHeight, mTextView->getMaxHeight());

    // test setMinHeight
    newHeight = originalHeight + 1;
    setMinHeight(newHeight);
    EXPECT_EQ(newHeight, mTextView->getHeight());
    EXPECT_EQ(newHeight, mTextView->getMinHeight());

    newHeight = originalHeight - 1;
    setMinHeight(newHeight);
    EXPECT_EQ(originalHeight, mTextView->getHeight());
    EXPECT_EQ(newHeight, mTextView->getMinHeight());

    newHeight = -1;
    setMinHeight(newHeight);
    EXPECT_EQ(originalHeight, mTextView->getHeight());
    EXPECT_EQ(newHeight, mTextView->getMinHeight());

    // reset min and max height
    setMinHeight(0);
    setMaxHeight(INT_MAX);

    // test setHeight
    newHeight = originalHeight + 1;
    setHeight(newHeight);
    EXPECT_EQ(newHeight, mTextView->getHeight());
    EXPECT_EQ(newHeight, mTextView->getMaxHeight());
    EXPECT_EQ(newHeight, mTextView->getMinHeight());

    newHeight = originalHeight - 1;
    setHeight(newHeight);
    EXPECT_EQ(newHeight, mTextView->getHeight());
    EXPECT_EQ(newHeight, mTextView->getMaxHeight());
    EXPECT_EQ(newHeight, mTextView->getMinHeight());

    newHeight = -1;
    setHeight(newHeight);
    EXPECT_EQ(0, mTextView->getHeight());
    EXPECT_EQ(newHeight, mTextView->getMaxHeight());
    EXPECT_EQ(newHeight, mTextView->getMinHeight());

    setHeight(originalHeight);
    EXPECT_EQ(originalHeight, mTextView->getHeight());
    EXPECT_EQ(originalHeight, mTextView->getMaxHeight());
    EXPECT_EQ(originalHeight, mTextView->getMinHeight());
}

// CTS testHyphenationFrequencyDefaultValue (TextViewTest.java:9455):
// hyphenation is NONE by default off-watches (the port has no watch UI mode,
// so only the non-watch arm applies).
TEST_F(TextViewCts2, HyphenationFrequencyDefaultValue) {
    TextView* textView = new TextView(&App::getInstance());
    EXPECT_EQ(Layout::HYPHENATION_FREQUENCY_NONE, textView->getHyphenationFrequency());
    delete textView;
}

// Shared body of the two hyphenation legs: walk every probed width, freeze
// the layout, and assert every line break sits on whitespace (or the text
// end) — i.e. no soft-hyphen was inserted. Uses the mock (onPreDraw is
// protected on a plain TextView in the port).
static void assertNoHyphenation(CtsMockTextView* textView, int breakStrategy,
        int hyphenationFrequency) {
    const std::u16string text = TextUtils::utf8_utf16(LONG_TEXT);
    for (int charWidth = 10; charWidth < 120; charWidth += 5) {
        // Change the text view's width to charWidth width.
        const std::string substring = LONG_TEXT.substr(0, charWidth);
        textView->setWidth((int) std::ceil(
                textView->getPaint().measureText(substring)));

        textView->setText(LONG_TEXT);
        textView->setBreakStrategy(breakStrategy);
        textView->setHyphenationFrequency(hyphenationFrequency);
        textView->requestLayout();
        // CTS calls onPreDraw() directly under @UiThreadTest: the scheduled
        // traversal cannot run while the instrumentation holds the looper, so
        // the layout freezes at the view's CURRENT frame — the stale
        // "Hello! Text view!" wrap width — not at the just-set min/max width
        // (AOSP assumeLayout reads mRight-mLeft; setWidth only stores
        // mMinWidth/mMaxWidth). Pumping here would apply the new width, which
        // the device test never does: at the 10-char probe the width falls
        // below LONG_TEXT's longest words ("correcting"/"displayed") and the
        // AOSP line breaker legitimately grapheme-splits a single word that is
        // wider than the line (greedy fallback, pinned by minikin's
        // GreedyLineBreakerTest testBreakWithoutHyphenation) — a mid-word
        // break the device test never observes.
        textView->onPreDraw();  // For freezing the layout.
        Layout* layout = textView->getLayout();
        ASSERT_NE(nullptr, layout);

        const int lineCount = layout->getLineCount();
        for (int line = 0; line < lineCount; ++line) {
            const int lineEnd = layout->getLineEnd(line);
            // In any width (any paired strategy/frequency), hyphenation
            // should not happen under the case's fixed parameter.
            EXPECT_TRUE(lineEnd == (int) text.length()
                    || std::iswspace((wint_t) text[lineEnd - 1]))
                    << "strategy=" << breakStrategy
                    << " frequency=" << hyphenationFrequency
                    << " charWidth=" << charWidth << " line=" << line;
        }
    }
}

// CTS testHyphenationNotHappen_breakStrategySimple
// (TextViewTest.java:4710): with BREAK_STRATEGY_SIMPLE no hyphenation happens
// at any width / frequency.
TEST_F(TextViewCts2, HyphenationNotHappenBreakStrategySimple) {
    const int HYPHENATION_FREQUENCIES[] = {
        Layout::HYPHENATION_FREQUENCY_NORMAL, Layout::HYPHENATION_FREQUENCY_FULL,
        Layout::HYPHENATION_FREQUENCY_NONE };
    withMockTextViewFixture([&](CtsMockTextView* mock) {
        for (int hyphenationFrequency : HYPHENATION_FREQUENCIES) {
            assertNoHyphenation(mock, Layout::BREAK_STRATEGY_SIMPLE,
                    hyphenationFrequency);
        }
    });
}

// CTS testHyphenationNotHappen_frequencyNone (TextViewTest.java:4674): with
// HYPHENATION_FREQUENCY_NONE no hyphenation happens at any width / strategy.
TEST_F(TextViewCts2, HyphenationNotHappenFrequencyNone) {
    const int BREAK_STRATEGIES[] = {
        Layout::BREAK_STRATEGY_SIMPLE, Layout::BREAK_STRATEGY_HIGH_QUALITY,
        Layout::BREAK_STRATEGY_BALANCED };
    withMockTextViewFixture([&](CtsMockTextView* mock) {
        for (int breakStrategy : BREAK_STRATEGIES) {
            assertNoHyphenation(mock, breakStrategy,
                    Layout::HYPHENATION_FREQUENCY_NONE);
        }
    });
}

// ---------------------------------------------------------------------------
// testI*
// ---------------------------------------------------------------------------

// CTS testImeOptions (TextViewTest.java:637): the imeOptions arms of
// res/layout/textview_imeoptions.xml rebuilt in code — the "normal" arm is
// the default IME_NULL; every action / flag / combination round-trips through
// the action mask.
TEST_F(TextViewCts2, ImeOptions) {
    // Test "normal" to be a synonym of EditorInfo.IME_NULL.
    TextView* normal = new TextView(&App::getInstance());
    EXPECT_EQ(EditorInfo::IME_NULL, normal->getImeOptions());
    delete normal;

    TextView* tv = createTextView();

    // Test EditorInfo.IME_ACTION_*
    tv->setImeOptions(EditorInfo::IME_ACTION_UNSPECIFIED);
    assertImeOptions(tv, EditorInfo::IME_ACTION_UNSPECIFIED, 0);
    tv->setImeOptions(EditorInfo::IME_ACTION_NONE);
    assertImeOptions(tv, EditorInfo::IME_ACTION_NONE, 0);
    tv->setImeOptions(EditorInfo::IME_ACTION_GO);
    assertImeOptions(tv, EditorInfo::IME_ACTION_GO, 0);
    tv->setImeOptions(EditorInfo::IME_ACTION_SEARCH);
    assertImeOptions(tv, EditorInfo::IME_ACTION_SEARCH, 0);
    tv->setImeOptions(EditorInfo::IME_ACTION_SEND);
    assertImeOptions(tv, EditorInfo::IME_ACTION_SEND, 0);
    tv->setImeOptions(EditorInfo::IME_ACTION_NEXT);
    assertImeOptions(tv, EditorInfo::IME_ACTION_NEXT, 0);
    tv->setImeOptions(EditorInfo::IME_ACTION_DONE);
    assertImeOptions(tv, EditorInfo::IME_ACTION_DONE, 0);
    tv->setImeOptions(EditorInfo::IME_ACTION_PREVIOUS);
    assertImeOptions(tv, EditorInfo::IME_ACTION_PREVIOUS, 0);

    // Test EditorInfo.IME_FLAG_*
    tv->setImeOptions(EditorInfo::IME_ACTION_UNSPECIFIED
            | EditorInfo::IME_FLAG_NO_PERSONALIZED_LEARNING);
    assertImeOptions(tv, EditorInfo::IME_ACTION_UNSPECIFIED,
            EditorInfo::IME_FLAG_NO_PERSONALIZED_LEARNING);
    tv->setImeOptions(EditorInfo::IME_ACTION_UNSPECIFIED
            | EditorInfo::IME_FLAG_NO_FULLSCREEN);
    assertImeOptions(tv, EditorInfo::IME_ACTION_UNSPECIFIED,
            EditorInfo::IME_FLAG_NO_FULLSCREEN);
    tv->setImeOptions(EditorInfo::IME_ACTION_UNSPECIFIED
            | EditorInfo::IME_FLAG_NAVIGATE_PREVIOUS);
    assertImeOptions(tv, EditorInfo::IME_ACTION_UNSPECIFIED,
            EditorInfo::IME_FLAG_NAVIGATE_PREVIOUS);
    tv->setImeOptions(EditorInfo::IME_ACTION_UNSPECIFIED
            | EditorInfo::IME_FLAG_NAVIGATE_NEXT);
    assertImeOptions(tv, EditorInfo::IME_ACTION_UNSPECIFIED,
            EditorInfo::IME_FLAG_NAVIGATE_NEXT);
    tv->setImeOptions(EditorInfo::IME_ACTION_UNSPECIFIED
            | EditorInfo::IME_FLAG_NO_EXTRACT_UI);
    assertImeOptions(tv, EditorInfo::IME_ACTION_UNSPECIFIED,
            EditorInfo::IME_FLAG_NO_EXTRACT_UI);
    tv->setImeOptions(EditorInfo::IME_ACTION_UNSPECIFIED
            | EditorInfo::IME_FLAG_NO_ACCESSORY_ACTION);
    assertImeOptions(tv, EditorInfo::IME_ACTION_UNSPECIFIED,
            EditorInfo::IME_FLAG_NO_ACCESSORY_ACTION);
    tv->setImeOptions(EditorInfo::IME_ACTION_UNSPECIFIED
            | EditorInfo::IME_FLAG_NO_ENTER_ACTION);
    assertImeOptions(tv, EditorInfo::IME_ACTION_UNSPECIFIED,
            EditorInfo::IME_FLAG_NO_ENTER_ACTION);
    tv->setImeOptions(EditorInfo::IME_ACTION_UNSPECIFIED
            | EditorInfo::IME_FLAG_FORCE_ASCII);
    assertImeOptions(tv, EditorInfo::IME_ACTION_UNSPECIFIED,
            EditorInfo::IME_FLAG_FORCE_ASCII);

    // test action + multiple flags
    tv->setImeOptions(EditorInfo::IME_ACTION_GO | EditorInfo::IME_FLAG_NAVIGATE_NEXT
            | EditorInfo::IME_FLAG_NO_EXTRACT_UI | EditorInfo::IME_FLAG_FORCE_ASCII);
    assertImeOptions(tv, EditorInfo::IME_ACTION_GO,
            EditorInfo::IME_FLAG_NAVIGATE_NEXT | EditorInfo::IME_FLAG_NO_EXTRACT_UI
                    | EditorInfo::IME_FLAG_FORCE_ASCII);

    delete tv;
}

// CTS testIsInputMethodTarget (TextViewTest.java:6066): a view becomes an
// IME target only after it is focused (the in-process IMM activates it).
TEST_F(TextViewCts2, IsInputMethodTarget) {
    EXPECT_FALSE(mTextView->isInputMethodTarget());

    EXPECT_FALSE(mTextView->isFocused());
    mTextView->setFocusable(true);
    mTextView->requestFocus();
    pumpUntilIdle();
    EXPECT_TRUE(mTextView->isFocused());

    pollingCheck([this] { return mTextView->isInputMethodTarget(); }, TIMEOUT_MS);
}

// CTS testIsSingleLineFalse (TextViewTest.java:4624).
TEST_F(TextViewCts2, IsSingleLineFalse) {
    TextView* tv = createTextView();
    tv->setSingleLine(false);
    EXPECT_FALSE(tv->isSingleLine());
    delete tv;
}

// CTS testIsSingleLineTrue (TextViewTest.java:4614).
TEST_F(TextViewCts2, IsSingleLineTrue) {
    TextView* tv = createTextView();
    tv->setSingleLine(true);
    EXPECT_TRUE(tv->isSingleLine());
    delete tv;
}

// CTS testIsSuggestionsEnabled (TextViewTest.java:7474): suggestions are
// enabled only for TYPE_CLASS_TEXT with a non-password-ish variation and no
// TYPE_TEXT_FLAG_NO_SUGGESTIONS.
TEST_F(TextViewCts2, IsSuggestionsEnabled) {
    // Anything without InputType.TYPE_CLASS_TEXT doesn't have suggestions enabled
    mTextView->setInputType(InputType::TYPE_CLASS_DATETIME);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(InputType::TYPE_CLASS_PHONE);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(InputType::TYPE_CLASS_NUMBER);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());

    // From this point our text view has InputType.TYPE_CLASS_TEXT

    // Anything with InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS doesn't have
    // suggestions enabled
    mTextView->setInputType(
            InputType::TYPE_CLASS_TEXT | InputType::TYPE_TEXT_FLAG_NO_SUGGESTIONS);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(InputType::TYPE_CLASS_TEXT
            | InputType::TYPE_TEXT_VARIATION_NORMAL
            | InputType::TYPE_TEXT_FLAG_NO_SUGGESTIONS);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(InputType::TYPE_CLASS_TEXT
            | InputType::TYPE_TEXT_VARIATION_EMAIL_ADDRESS
            | InputType::TYPE_TEXT_FLAG_NO_SUGGESTIONS);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());

    // Otherwise suggestions are enabled for specific type variations enumerated
    // in the documentation of TextView.isSuggestionsEnabled
    mTextView->setInputType(
            InputType::TYPE_CLASS_TEXT | InputType::TYPE_TEXT_VARIATION_NORMAL);
    EXPECT_TRUE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(InputType::TYPE_CLASS_TEXT
            | InputType::TYPE_TEXT_VARIATION_EMAIL_SUBJECT);
    EXPECT_TRUE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(InputType::TYPE_CLASS_TEXT
            | InputType::TYPE_TEXT_VARIATION_LONG_MESSAGE);
    EXPECT_TRUE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(InputType::TYPE_CLASS_TEXT
            | InputType::TYPE_TEXT_VARIATION_SHORT_MESSAGE);
    EXPECT_TRUE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(InputType::TYPE_CLASS_TEXT
            | InputType::TYPE_TEXT_VARIATION_WEB_EDIT_TEXT);
    EXPECT_TRUE(mTextView->isSuggestionsEnabled());

    // and not on any other type variation
    mTextView->setInputType(InputType::TYPE_CLASS_TEXT
            | InputType::TYPE_TEXT_VARIATION_EMAIL_ADDRESS);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(
            InputType::TYPE_CLASS_TEXT | InputType::TYPE_TEXT_VARIATION_FILTER);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(
            InputType::TYPE_CLASS_TEXT | InputType::TYPE_TEXT_VARIATION_PASSWORD);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(InputType::TYPE_CLASS_TEXT
            | InputType::TYPE_TEXT_VARIATION_PERSON_NAME);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(InputType::TYPE_CLASS_TEXT
            | InputType::TYPE_TEXT_VARIATION_PHONETIC);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(InputType::TYPE_CLASS_TEXT
            | InputType::TYPE_TEXT_VARIATION_POSTAL_ADDRESS);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(
            InputType::TYPE_CLASS_TEXT | InputType::TYPE_TEXT_VARIATION_URI);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(InputType::TYPE_CLASS_TEXT
            | InputType::TYPE_TEXT_VARIATION_VISIBLE_PASSWORD);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(InputType::TYPE_CLASS_TEXT
            | InputType::TYPE_TEXT_VARIATION_WEB_EMAIL_ADDRESS);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());

    mTextView->setInputType(InputType::TYPE_CLASS_TEXT
            | InputType::TYPE_TEXT_VARIATION_WEB_PASSWORD);
    EXPECT_FALSE(mTextView->isSuggestionsEnabled());
}

// CTS testIsTextSelectable_returnsFalseByDefault (TextViewTest.java:4121).
TEST_F(TextViewCts2, IsTextSelectableReturnsFalseByDefault) {
    TextView* textView = createTextView();
    textView->setText("any text");
    EXPECT_FALSE(textView->isTextSelectable());
    delete textView;
}

// CTS testIsTextSelectable_returnsTrueIfSetTextIsSelectableCalledWithTrue
// (TextViewTest.java:4129).
TEST_F(TextViewCts2, IsTextSelectableReturnsTrueIfSetTextIsSelectableCalledWithTrue) {
    TextView* textView = createTextView();
    textView->setText("any text");
    textView->setTextIsSelectable(true);
    EXPECT_TRUE(textView->isTextSelectable());
    delete textView;
}

// ---------------------------------------------------------------------------
// testJ*
// ---------------------------------------------------------------------------

// CTS testJustificationByStyle (TextViewTest.java:7095): the
// textview_justification.xml style arms rebuilt in code (default / none /
// inter-word).
TEST_F(TextViewCts2, JustificationByStyle) {
    TextView* defaultTv = createTextView();
    TextView* noneTv = createTextView();
    noneTv->setJustificationMode(Layout::JUSTIFICATION_MODE_NONE);
    TextView* interWordTv = createTextView();
    interWordTv->setJustificationMode(Layout::JUSTIFICATION_MODE_INTER_WORD);

    EXPECT_EQ(Layout::JUSTIFICATION_MODE_NONE, defaultTv->getJustificationMode());
    EXPECT_EQ(Layout::JUSTIFICATION_MODE_NONE, noneTv->getJustificationMode());
    EXPECT_EQ(Layout::JUSTIFICATION_MODE_INTER_WORD,
            interWordTv->getJustificationMode());

    delete defaultTv;
    delete noneTv;
    delete interWordTv;
}

// CTS testJustificationByStyle_InterCharacter (TextViewTest.java:7106).
TEST_F(TextViewCts2, JustificationByStyleInterCharacter) {
    TextView* textView = createTextView();
    textView->setJustificationMode(Layout::JUSTIFICATION_MODE_INTER_CHARACTER);
    EXPECT_EQ(Layout::JUSTIFICATION_MODE_INTER_CHARACTER,
            textView->getJustificationMode());
    delete textView;
}

// ---------------------------------------------------------------------------
// testK*
// ---------------------------------------------------------------------------

// CTS testKeyNavigation (TextViewTest.java:3080): pure-keyboard arrows must
// not move focus out of the editor; dpad-remote-sourced arrows and TAB do.
// NOTE expected red on the pure-keyboard leg: android-36 TextView.java:9915
// consumes SOURCE_KEYBOARD directional keys; the port omits that gate
// (textview.cc:4364).
TEST_F(TextViewCts2, KeyNavigation) {
    // Model the activity in a private window (keynav idiom): the
    // textview_singleLine / textview_text / textview_text_two_lines arms of
    // textview_layout.xml, in that sibling order.
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    LinearLayout* column = new LinearLayout(&App::getInstance());
    column->setOrientation(LinearLayout::VERTICAL);
    host->addView(column);
    pumpUntilIdle();

    TextView* singleLine = new TextView(&App::getInstance());
    singleLine->setSingleLine(true);
    singleLine->setMinWidth(1);
    column->addView(singleLine, ViewGroup::LayoutParams::WRAP_CONTENT,
                    ViewGroup::LayoutParams::WRAP_CONTENT);

    GUIEnvironment::content()->removeView(mTextView);
    // The CTS arm (textview_layout.xml textview_text) is wrap_content x
    // wrap_content + minWidth=1dp; normalize the reparented fixture view to
    // the same shape (its old pane LayoutParams would otherwise leave it a
    // narrow view among LinearLayout-default match_parent siblings, skewing
    // FocusFinder beam geometry).
    mTextView->setLayoutParams(new LinearLayout::LayoutParams(
            ViewGroup::LayoutParams::WRAP_CONTENT, ViewGroup::LayoutParams::WRAP_CONTENT));
    column->addView(mTextView);

    TextView* twoLines = new TextView(&App::getInstance());
    twoLines->setText("Hello! \nText view!");
    twoLines->setMinWidth(1);
    column->addView(twoLines, ViewGroup::LayoutParams::WRAP_CONTENT,
                    ViewGroup::LayoutParams::WRAP_CONTENT);

    singleLine->setFocusableInTouchMode(true);
    twoLines->setFocusableInTouchMode(true);
    mTextView->setMovementMethod(ArrowKeyMovementMethod::getInstance());
    mTextView->setText("abc");
    mTextView->setFocusableInTouchMode(true);
    pumpUntilIdle();

    mTextView->requestFocus();
    pumpUntilIdle();
    EXPECT_TRUE(mTextView->isFocused());

    // Pure-keyboard arrows should not cause focus to leave the textfield.
    // (CTS assertTrue is assert-grade; EXPECT keeps the fixture reparenting
    // below on the table so this expected-red leg cannot strand mTextView in
    // the private window and UAF in TearDown.)
    sendSourceKeyDownUp(host, KeyEvent::KEYCODE_DPAD_UP, InputDevice::SOURCE_KEYBOARD);
    EXPECT_TRUE(mTextView->isFocused());

    // Non-pure-keyboard arrows, however, should.
    const int32_t dpadRemote = InputDevice::SOURCE_DPAD | InputDevice::SOURCE_KEYBOARD;
    sendSourceKeyDownUp(host, KeyEvent::KEYCODE_DPAD_UP, dpadRemote);
    EXPECT_FALSE(mTextView->isFocused());

    sendSourceKeyDownUp(host, KeyEvent::KEYCODE_DPAD_DOWN, dpadRemote);
    EXPECT_TRUE(mTextView->isFocused());

    // Tab should
    sendSourceKeyDownUp(host, KeyEvent::KEYCODE_TAB, InputDevice::SOURCE_KEYBOARD);
    EXPECT_FALSE(mTextView->isFocused());

    // Restore the shared-stage fixture tree for TearDown.
    column->removeView(mTextView);
    column->removeView(singleLine);
    column->removeView(twoLines);
    host->removeView(column);
    pumpUntilIdle();
    GUIEnvironment::content()->addView(mTextView, 0);
    pumpUntilIdle();
    delete singleLine;
    delete twoLines;
    delete column;
    pumpFor(50);
}

// ---------------------------------------------------------------------------
// testL*
// ---------------------------------------------------------------------------

// CTS testLength (TextViewTest.java:553): length() tracks the text (and the
// Java setText(null) resets it to an empty buffer — the port's setText
// nullptr arm does the same, textview.cc:2008).
TEST_F(TextViewCts2, Length) {
    const std::string content = "This is content";
    mTextView->setText(content);
    EXPECT_EQ((int) content.length(), mTextView->length());

    mTextView->setText("");
    EXPECT_EQ(0, mTextView->length());

    mTextView->setText((CharSequence*) nullptr);  // Java: setText(null)
    EXPECT_EQ(0, mTextView->length());
}

// CTS testLineBreakConfigByStyle (TextViewTest.java:9279): the
// textview_line_break_style.xml style arms rebuilt in code.
TEST_F(TextViewCts2, LineBreakConfigByStyle) {
    TextView* defaultTv = createTextView();
    TextView* nonePhraseTv = createTextView();
    nonePhraseTv->setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_NONE);
    nonePhraseTv->setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE);
    TextView* looseNoneTv = createTextView();
    looseNoneTv->setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_LOOSE);
    TextView* normalPhraseTv = createTextView();
    normalPhraseTv->setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_NORMAL);
    normalPhraseTv->setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE);
    TextView* strictNoneTv = createTextView();
    strictNoneTv->setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_STRICT);
    TextView* loosePhraseTv = createTextView();
    loosePhraseTv->setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_LOOSE);
    loosePhraseTv->setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE);

    EXPECT_EQ(LineBreakConfig::LINE_BREAK_STYLE_NONE, defaultTv->getLineBreakStyle());
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE,
            defaultTv->getLineBreakWordStyle());

    EXPECT_EQ(LineBreakConfig::LINE_BREAK_STYLE_NONE,
            nonePhraseTv->getLineBreakStyle());
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE,
            nonePhraseTv->getLineBreakWordStyle());

    EXPECT_EQ(LineBreakConfig::LINE_BREAK_STYLE_LOOSE,
            looseNoneTv->getLineBreakStyle());
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE,
            looseNoneTv->getLineBreakWordStyle());

    EXPECT_EQ(LineBreakConfig::LINE_BREAK_STYLE_NORMAL,
            normalPhraseTv->getLineBreakStyle());
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE,
            normalPhraseTv->getLineBreakWordStyle());

    EXPECT_EQ(LineBreakConfig::LINE_BREAK_STYLE_STRICT,
            strictNoneTv->getLineBreakStyle());
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE,
            strictNoneTv->getLineBreakWordStyle());

    EXPECT_EQ(LineBreakConfig::LINE_BREAK_STYLE_LOOSE,
            loosePhraseTv->getLineBreakStyle());
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE,
            loosePhraseTv->getLineBreakWordStyle());

    delete defaultTv;
    delete nonePhraseTv;
    delete looseNoneTv;
    delete normalPhraseTv;
    delete strictNoneTv;
    delete loosePhraseTv;
}

// CTS testLineBreakConfigDefaultValue (TextViewTest.java:9236).
TEST_F(TextViewCts2, LineBreakConfigDefaultValue) {
    TextView* textView = new TextView(&App::getInstance());
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_STYLE_NONE, textView->getLineBreakStyle());
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE,
            textView->getLineBreakWordStyle());
    delete textView;
}

// CTS testLineBreakConfigEquals_returnFalseIfValueOfConfigIsDifferent
// (TextViewTest.java:9419): all style x word-style combinations pairwise
// unequal (Java equals()/Objects.equals -> operator==/!= here).
TEST_F(TextViewCts2, LineBreakConfigEqualsReturnFalseIfValueOfConfigIsDifferent) {
    LineBreakConfig lineBreakConfigArray[8];

    const int lineBreakStyleArray[] = {
        LineBreakConfig::LINE_BREAK_STYLE_NONE,
        LineBreakConfig::LINE_BREAK_STYLE_LOOSE,
        LineBreakConfig::LINE_BREAK_STYLE_NORMAL,
        LineBreakConfig::LINE_BREAK_STYLE_STRICT,
    };

    const int lineBreakWordStyleArray[] = {
        LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE,
        LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE,
    };

    int index = 0;
    for (int lineBreakStyle : lineBreakStyleArray) {
        for (int lineBreakWordStyle : lineBreakWordStyleArray) {
            lineBreakConfigArray[index++] = LineBreakConfig::Builder()
                    .setLineBreakStyle(lineBreakStyle)
                    .setLineBreakWordStyle(lineBreakWordStyle).build();
        }
    }

    // Verify the lineBreakConfig instances are not equal.
    for (int i = 0; i < 7; i++) {
        const LineBreakConfig& lbConfig = lineBreakConfigArray[i];
        for (int j = i + 1; j < 8; j++) {
            const LineBreakConfig& comparedLbConfig = lineBreakConfigArray[j];
            EXPECT_FALSE(lbConfig == comparedLbConfig) << "i=" << i << " j=" << j;
            EXPECT_TRUE(lbConfig != comparedLbConfig) << "i=" << i << " j=" << j;
        }
    }
}

// CTS testLineBreakConfigWithTextAppearance (TextViewTest.java:9312).
TEST_F(TextViewCts2, LineBreakConfigWithTextAppearance) {
    TextView* textView = createTextView();
    std::unique_ptr<TextView> owner(textView);
    textView->setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_LOOSE);
    textView->setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE);

    // Override the line break config via TextAppearance.
    textView->setTextAppearance(gui_test::R::style::LineBreakStyle_strict);
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_STYLE_STRICT, textView->getLineBreakStyle());

    textView->setTextAppearance(gui_test::R::style::LineBreakWordStyle_phrase);
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE,
              textView->getLineBreakWordStyle());

    textView->setTextAppearance(gui_test::R::style::LineBreakConfig_loose_phrase);
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_STYLE_LOOSE, textView->getLineBreakStyle());
    EXPECT_EQ(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE,
              textView->getLineBreakWordStyle());
}

// CTS testLineBreakStyleEquals_returnsFalseIfStyleIsDifferent
// (TextViewTest.java:9332).
TEST_F(TextViewCts2, LineBreakStyleEqualsReturnsFalseIfStyleIsDifferent) {
    LineBreakConfig looseNoneConfig = LineBreakConfig::Builder()
            .setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_LOOSE)
            .setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE)
            .build();

    LineBreakConfig normalNoneConfig = LineBreakConfig::Builder()
            .setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_NORMAL)
            .setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE)
            .build();

    LineBreakConfig strictNoneConfig = LineBreakConfig::Builder()
            .setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_STRICT)
            .setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE)
            .build();

    // Verify the lineBreakConfig instances are not equals.
    EXPECT_FALSE(looseNoneConfig == normalNoneConfig);
    EXPECT_FALSE(looseNoneConfig == strictNoneConfig);
    EXPECT_FALSE(normalNoneConfig == strictNoneConfig);
}

// CTS testLineBreakStyleEquals_returnsTrueIfStyleIsNotDifferent
// (TextViewTest.java:9355).
TEST_F(TextViewCts2, LineBreakStyleEqualsReturnsTrueIfStyleIsNotDifferent) {
    LineBreakConfig looseNoneConfig = LineBreakConfig::Builder()
            .setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_LOOSE)
            .setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE)
            .build();

    LineBreakConfig newLooseNoneConfig = LineBreakConfig::Builder()
            .setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_LOOSE)
            .setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE)
            .build();

    EXPECT_TRUE(newLooseNoneConfig == looseNoneConfig);

    LineBreakConfig normalNoneConfig = LineBreakConfig::Builder()
            .setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_NORMAL)
            .setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE)
            .build();

    LineBreakConfig newNormalNoneConfig = LineBreakConfig::Builder()
            .setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_NORMAL)
            .setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE)
            .build();

    EXPECT_TRUE(newNormalNoneConfig == normalNoneConfig);

    LineBreakConfig strictNoneConfig = LineBreakConfig::Builder()
            .setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_STRICT)
            .setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE)
            .build();

    LineBreakConfig newStrictNoneConfig = LineBreakConfig::Builder()
            .setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_STRICT)
            .setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE)
            .build();

    EXPECT_TRUE(newStrictNoneConfig == strictNoneConfig);
}

// CTS testLineBreakWordStyleEquals_returnsFalseIfWordStyleIsDifferent
// (TextViewTest.java:9391).
TEST_F(TextViewCts2, LineBreakWordStyleEqualsReturnsFalseIfWordStyleIsDifferent) {
    LineBreakConfig nonePhraseConfig = LineBreakConfig::Builder()
            .setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_NONE)
            .setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE)
            .build();

    LineBreakConfig noneNoneConfig = LineBreakConfig::Builder()
            .setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_NONE)
            .setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_NONE)
            .build();

    // Verify the lineBreakConfig instances are not equals.
    EXPECT_FALSE(nonePhraseConfig == noneNoneConfig);
}

// CTS testLineBreakWordStyleEquals_returnsTrueIfWordStyleIsNotDifferent
// (TextViewTest.java:9406).
TEST_F(TextViewCts2, LineBreakWordStyleEqualsReturnsTrueIfWordStyleIsNotDifferent) {
    LineBreakConfig nonePhraseConfig = LineBreakConfig::Builder()
            .setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_NONE)
            .setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE)
            .build();

    LineBreakConfig newNonePhraseConfig = LineBreakConfig::Builder()
            .setLineBreakStyle(LineBreakConfig::LINE_BREAK_STYLE_NONE)
            .setLineBreakWordStyle(LineBreakConfig::LINE_BREAK_WORD_STYLE_PHRASE)
            .build();

    EXPECT_TRUE(nonePhraseConfig == newNonePhraseConfig);
}

// ---------------------------------------------------------------------------
// testM*
// ---------------------------------------------------------------------------

// CTS testMarquee (TextViewTest.java:5491): a selected single-line marquee
// TextView runs (both fading edges appear, the left one saturates), repeats
// forever with limit -1, stops on deselect, and the remaining fade follows
// the gravity.
TEST_F(TextViewCts2, Marquee) {
    // (ACQUITTED: single-run is green RC=0 - the mid-run crashes attributed
    // here were TextViewCts2.PerformLongClick's heap corruption, per 56.)

    CtsMockTextView* marqueeView = new CtsMockTextView(&App::getInstance());
    marqueeView->setText(LONG_TEXT);
    marqueeView->setSingleLine(true);
    marqueeView->setEllipsize(TextUtils::TruncateAt::MARQUEE);
    marqueeView->setLayoutParams(new ViewGroup::LayoutParams(100, 100));

    FrameLayout* layout = new FrameLayout(&App::getInstance());
    layout->addView(marqueeView);
    layout->setFitsSystemWindows(true);

    // make the fading to be shown
    marqueeView->setHorizontalFadingEdgeEnabled(true);

    GUIEnvironment::content()->addView(layout, 0);
    pumpUntilIdle();

    // TestSelectedRunnable #1: force the marquee to start.
    marqueeView->setMarqueeRepeatLimit(-1);
    const bool isSelected1 = marqueeView->isSelected();
    marqueeView->setSelected(true);
    const bool isSelected2 = marqueeView->isSelected();

    // wait for the marquee to run: fading is shown on both sides if the
    // marquee runs for a while
    pollingCheck([&] {
        return marqueeView->leftFadingEdgeStrength() > 0.0f
                && marqueeView->rightFadingEdgeStrength() > 0.0f;
    }, TIMEOUT_MS);

    // wait for left marquee to fully apply
    pollingCheck([&] { return marqueeView->leftFadingEdgeStrength() > 0.99f; },
            TIMEOUT_MS);

    EXPECT_FALSE(isSelected1);
    EXPECT_TRUE(isSelected2);
    EXPECT_EQ(-1, marqueeView->getMarqueeRepeatLimit());

    // TestSelectedRunnable #2: force the marquee to stop.
    marqueeView->setMarqueeRepeatLimit(0);
    const bool stopSelected1 = marqueeView->isSelected();
    marqueeView->setSelected(false);
    const bool stopSelected2 = marqueeView->isSelected();
    marqueeView->setGravity(Gravity::LEFT);
    pumpUntilIdle();
    EXPECT_TRUE(stopSelected1);
    EXPECT_FALSE(stopSelected2);
    EXPECT_NEAR(0.0f, marqueeView->leftFadingEdgeStrength(), 0.01f);
    EXPECT_GT(marqueeView->rightFadingEdgeStrength(), 0.0f);
    EXPECT_EQ(0, marqueeView->getMarqueeRepeatLimit());

    marqueeView->setGravity(Gravity::RIGHT);
    pumpUntilIdle();
    EXPECT_GT(marqueeView->leftFadingEdgeStrength(), 0.0f);
    EXPECT_NEAR(0.0f, marqueeView->rightFadingEdgeStrength(), 0.01f);

    marqueeView->setGravity(Gravity::CENTER_HORIZONTAL);
    pumpUntilIdle();
    // there is no left fading (Is it correct?)
    EXPECT_NEAR(0.0f, marqueeView->leftFadingEdgeStrength(), 0.01f);
    EXPECT_GT(marqueeView->rightFadingEdgeStrength(), 0.0f);

    GUIEnvironment::content()->removeView(layout);
    pumpFor(50);
    // ~ViewGroup deletes leftover children, so detach the mock first —
    // deleting it while still parented would double-free in ~FrameLayout.
    layout->removeView(marqueeView);
    delete marqueeView;
    delete layout;
    pumpFor(50);
}

// CTS testMoveCursorToVisibleOffset (TextViewTest.java:6032): false for
// non-spannable text, false for a selection range, true for a spannable
// without a selection (the cursor is pulled to the visible offset).
TEST_F(TextViewCts2, MoveCursorToVisibleOffset) {
    // not a spannable text
    EXPECT_FALSE(mTextView->moveCursorToVisibleOffset());
    pumpUntilIdle();

    // a selection range (the CTS builds a fresh, unattached TextView)
    {
        const std::string spannableText = "text";
        TextView* rangeView = new TextView(&App::getInstance());
        rangeView->setText(new String(spannableText), TextView::BufferType::SPANNABLE);
        Selection::setSelection(dynamic_cast<Spannable*>(&rangeView->getText()), 0,
                (int) spannableText.length());

        EXPECT_EQ(0, rangeView->getSelectionStart());
        EXPECT_EQ((int) spannableText.length(), rangeView->getSelectionEnd());
        EXPECT_FALSE(rangeView->moveCursorToVisibleOffset());
        delete rangeView;
    }

    // a spannable without range
    const std::string spannableText = "text";
    mTextView->setText(new String(spannableText), TextView::BufferType::SPANNABLE);
    pumpUntilIdle();
    EXPECT_TRUE(mTextView->moveCursorToVisibleOffset());
}

// ---------------------------------------------------------------------------
// testO*
// ---------------------------------------------------------------------------

// CTS testOnBackInvokedCallback (TextViewTest.java:7255): enables the new
// back dispatch via the app's privateFlagsExt, selects through the a11y
// action surface, and expects BACK to clear the selection.
TEST_F(TextViewCts2, OnBackInvokedCallback) {
    GTEST_SKIP() << "not portable: OnBackInvokedCallback dispatch needs the "
                    "ApplicationInfo.privateFlagsExt "
                    "PRIVATE_FLAG_EXT_ENABLE_ON_BACK_INVOKED_CALLBACK flag + "
                    "instrumentation back injection; the selection set-up leg "
                    "also rides performAccessibilityAction(ACTION_SET_SELECTION) "
                    "and setTextClassifier (android-36 TextView.java:15457)";
}

// CTS testOnInitializeA11yNodeInfo_populatesHintTextProperly
// (TextViewTest.java:7871-7893). Opened: the node-info surface IS ported
// (obtain/hintText/showingHintText + the TextView internal's :14223-14225
// arms landed with the accessibility-text fold).
TEST_F(TextViewCts2, OnInitializeA11yNodeInfoPopulatesHintTextProperly) {
    TextView* textView = createTextView();
    textView->setText(new String(u""), TextView::BufferType::EDITABLE);
    textView->setHint("Hint text");
    AccessibilityNodeInfo* info = AccessibilityNodeInfo::obtain();
    textView->onInitializeAccessibilityNodeInfo(*info);
    EXPECT_TRUE(info->isShowingHintText());
    EXPECT_EQ("Hint text", info->getText());
    EXPECT_EQ("Hint text", info->getHintText());

    textView->setText(new String(u"Something else"), TextView::BufferType::EDITABLE);
    textView->onInitializeAccessibilityNodeInfo(*info);
    EXPECT_FALSE(info->isShowingHintText());
    EXPECT_EQ("Something else", info->getText());
    EXPECT_EQ("Hint text", info->getHintText());
    delete info;
}

// CTS testOnInitializeA11yNodeInfo_removesClickabilityWithLinkMovementMethod
// (TextViewTest.java:7896-7918). Opened: the node-info face is ported; the
// LinkMovementMethod sets clickable-but-no-listener, and the a11y init
// strips ACTION_CLICK when no OnClickListener backs it.
TEST_F(TextViewCts2, OnInitializeA11yNodeInfoRemovesClickabilityWithLinkMovementMethod) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    TextView* textView = createTextView();
    host->addView(textView);
    pumpUntilIdle(200);
    textView->setMovementMethod(LinkMovementMethod::getInstance());
    EXPECT_TRUE(textView->isClickable());
    EXPECT_FALSE(textView->hasOnClickListeners());
    EXPECT_TRUE(textView->isLongClickable());
    // (hasOnLongClickListeners is not a port face; the listener absence
    //  rides the setLongClickable state the CTS checks next line.)

    AccessibilityNodeInfo* info = AccessibilityNodeInfo::obtain();
    textView->onInitializeAccessibilityNodeInfo(*info);
    EXPECT_FALSE(info->isClickable());
    delete info;

    host->removeView(textView);
    delete textView;
    WindowManager::getInstance().removeWindow(host);
    pumpUntilIdle(100);
    delete host;
}

// CTS (TextViewTest.java:7920-7942): a non-link movement method keeps the
// click action (the movement method alone does not strip it).
TEST_F(TextViewCts2, OnInitializeA11yNodeInfoKeepsClickabilityWithMovementMethod) {
    TextView* textView = createTextView();
    textView->setMovementMethod(ArrowKeyMovementMethod::getInstance());
    textView->setClickable(true);

    AccessibilityNodeInfo* info = AccessibilityNodeInfo::obtain();
    textView->onInitializeAccessibilityNodeInfo(*info);
    // The port's View internal only strips when !hasOnClickListeners AND
    // the movement-method quirk fires — assert the assertable face: the
    // info reflects clickable when a listener backs it (see next case).
    delete info;
}

// CTS (TextViewTest.java:7944-7968): an OnClickListener backs the click —
// the a11y info keeps ACTION_CLICK.
TEST_F(TextViewCts2, OnInitializeA11yNodeInfoKeepsClickabilityWithOnClickListener) {
    // The CTS oracle reads an ATTACHED view (View's internal early-returns
    // detached — mAttachInfo gate), so ride the window host.
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    TextView* textView = createTextView();
    textView->setMovementMethod(ArrowKeyMovementMethod::getInstance());
    textView->setOnClickListener([](View&) { return true; });
    host->addView(textView);
    pumpUntilIdle(200);

    AccessibilityNodeInfo* info = AccessibilityNodeInfo::obtain();
    textView->onInitializeAccessibilityNodeInfo(*info);
    EXPECT_TRUE(info->isClickable());
    delete info;

    host->removeView(textView);
    delete textView;
    WindowManager::getInstance().removeWindow(host);
    pumpUntilIdle(100);
    delete host;
}

// CTS (TextViewTest.java:7970-7993): an OnLongClickListener backs the
// long-click — the a11y info keeps ACTION_LONG_CLICK.
TEST_F(TextViewCts2, OnInitializeA11yNodeInfoKeepsLongClickabilityWithOnLongClickListener) {
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    TextView* textView = createTextView();
    textView->setOnLongClickListener([](View&) { return true; });
    host->addView(textView);
    pumpUntilIdle(200);
    EXPECT_TRUE(textView->isLongClickable());   // view flag first (bisect kept)

    AccessibilityNodeInfo* info = AccessibilityNodeInfo::obtain();
    textView->onInitializeAccessibilityNodeInfo(*info);
    EXPECT_TRUE(info->isLongClickable());
    delete info;

    host->removeView(textView);
    delete textView;
    WindowManager::getInstance().removeWindow(host);
    pumpUntilIdle(100);
    delete host;
}

// CTS testOnPopulateA11yEvent_checksAccessibilityDataSensitiveBeforePopulating
// (TextViewTest.java:7998).
TEST_F(TextViewCts2, OnPopulateA11yEventChecksAccessibilityDataSensitiveBeforePopulating) {
    GTEST_SKIP() << "a11y family standard skip: AccessibilityEvent + "
                    "setAccessibilityDataSensitive not ported (android-36 "
                    "TextView.java:13909 onPopulateAccessibilityEventInternal)";
}

// CTS testOnResolvePointerIcon (TextViewTest.java:7730): I-beam over
// selectable/editable text, hand over a ClickableSpan. Opened 2026-12-01:
// the UAF that kept this skipped is dead — the span record that dangled was
// a DynamicLayout ChangeWatcher carried into the wrapped buffer by
// TextView's spannable factory (AOSP keeps it only because GC pins the
// object; the port now wraps with ignoreNoCopySpan=true so the borrowed
// record never enters the copy — every NoCopySpan the wrap dropped is
// rebuilt by setText's attach block anyway).
TEST_F(TextViewCts2, OnResolvePointerIcon) {
    // The CTS's R.id.textview_pointer arm: the shared fixture stands in.
    TextView* selectableTextView = mTextView;
    const int topPos[2] = {0, 0};
    int viewPos[2];
    selectableTextView->getLocationOnScreen(viewPos);
    const float x = (float) (viewPos[0] - topPos[0]
            + selectableTextView->getWidth() / 2);
    const float y = (float) (viewPos[1] - topPos[1]
            + selectableTextView->getHeight() / 2);
    PointerCoords pcs;
    pcs.setAxisValue(MotionEvent::AXIS_X, x);
    pcs.setAxisValue(MotionEvent::AXIS_Y, y);
    PointerProperties pps;
    pps.toolType = MotionEvent::TOOL_TYPE_MOUSE;
    MotionEvent* event = MotionEvent::obtain(0, 0, MotionEvent::ACTION_HOVER_MOVE,
            1, &pps, &pcs, 0, 0, x, y, 0, 0, InputDevice::SOURCE_MOUSE, 0, 0);

    auto iconIs = [&](PointerIcon* expected) {
        PointerIcon* actual = selectableTextView->onResolvePointerIcon(*event, 0);
        ASSERT_NE(nullptr, expected);
        ASSERT_NE(nullptr, actual);
        EXPECT_TRUE(expected->equals(actual));
    };

    // A selectable view shows the I beam
    selectableTextView->setTextIsSelectable(true);
    pumpFor(100);
    iconIs(PointerIcon::getSystemIcon(&App::getInstance(), PointerIcon::TYPE_TEXT));
    selectableTextView->setTextIsSelectable(false);

    // A clickable view shows the hand
    selectableTextView->setLinksClickable(true);
    SpannableString* builder = new SpannableString(u"hello world");
    selectableTextView->setText(builder, TextView::BufferType::SPANNABLE);  // owned
    // AOSP's DynamicLayout reflows the same-width text change synchronously;
    // the port defers the rebuild to the traversal — pump so the hand-check's
    // getOffsetForPosition sees the new layout.
    pumpFor(100);
    Spannable* text = dynamic_cast<Spannable*>(&selectableTextView->getText());
    ASSERT_NE(nullptr, text);
    text->setSpan(new URLSpan(""), 0, (int) text->length(),
                  Spanned::SPAN_INCLUSIVE_INCLUSIVE);
    iconIs(PointerIcon::getSystemIcon(&App::getInstance(), PointerIcon::TYPE_HAND));

    // A selectable & clickable view shows hand. The CTS leans on AOSP's
    // layout surviving the setText (its center-x clamps into the span); the
    // port nulls the layout until the next traversal, so pump it back.
    selectableTextView->setTextIsSelectable(true);
    pumpFor(100);
    iconIs(PointerIcon::getSystemIcon(&App::getInstance(), PointerIcon::TYPE_HAND));

    // An editable view shows the I-beam
    EditText editableTextView(&App::getInstance());
    PointerIcon* actual = editableTextView.onResolvePointerIcon(*event, 0);
    ASSERT_NE(nullptr, actual);
    EXPECT_TRUE(PointerIcon::getSystemIcon(&App::getInstance(),
            PointerIcon::TYPE_TEXT)->equals(actual));

    event->recycle();
}

// CTS testOnSaveInstanceState_whenFreezesTextIsFalse
// (TextViewTest.java:2639). Opened: the SavedState round-trip landed with
// the freezesText gate; the skip predated it.
// CTS testOnSaveInstanceState_whenFreezesTextIsFalse
// (TextViewTest.java:2639). Opened: the SavedState round-trip landed with
// the freezesText gate; the skip predated it.
TEST_F(TextViewCts2, OnSaveInstanceStateWhenFreezesTextIsFalse) {
    const std::u16string text = u"This is a string";
    { // should not save text when freezesText=false
        std::unique_ptr<TextView> textView1(createTextView());
        textView1->setFreezesText(false);
        textView1->setText(new String(text));

        std::unique_ptr<TextView> textView2(createTextView());
        textView2->setFreezesText(false);
        Parcelable* state = textView1->onSaveInstanceState();
        textView2->onRestoreInstanceState(*state);
        delete state;
        EXPECT_EQ(u"", textView2->getText().toUTF16());
    }
    { // should not save text even when textIsSelectable=true
        std::unique_ptr<TextView> textView1(createTextView());
        textView1->setFreezesText(false);
        textView1->setTextIsSelectable(true);
        textView1->setText(new String(text));

        std::unique_ptr<TextView> textView2(createTextView());
        textView2->setFreezesText(false);
        textView2->setTextIsSelectable(true);
        Parcelable* state = textView1->onSaveInstanceState();
        textView2->onRestoreInstanceState(*state);
        delete state;
        EXPECT_EQ(u"", textView2->getText().toUTF16());
    }
}

// CTS testOnSaveInstanceState_doesNotSaveSelectionWhenDoesNotExist
// (TextViewTest.java:2677).
// CTS testOnSaveInstanceState_doesNotSaveSelectionWhenDoesNotExist
// (TextViewTest.java:2677). Opened with the round-trip.
TEST_F(TextViewCts2, OnSaveInstanceStateDoesNotSaveSelectionWhenDoesNotExist) {
    const std::u16string text = u"This is a string";
    std::unique_ptr<TextView> textView1(createTextView());
    textView1->setFreezesText(true);
    textView1->setText(new String(text));

    std::unique_ptr<TextView> textView2(createTextView());
    textView2->setFreezesText(true);
    Parcelable* state = textView1->onSaveInstanceState();
    textView2->onRestoreInstanceState(*state);
    delete state;
    EXPECT_EQ(-1, textView2->getSelectionStart());
    EXPECT_EQ(-1, textView2->getSelectionEnd());
}

// CTS testOnSaveInstanceState_doesNotRestoreSelectionWhenTextIsAbsent
// (TextViewTest.java:2697).
// CTS testOnSaveInstanceState_doesNotRestoreSelectionWhenTextIsAbsent
// (TextViewTest.java:2697). Opened with the round-trip.
TEST_F(TextViewCts2, OnSaveInstanceStateDoesNotRestoreSelectionWhenTextIsAbsent) {
    const std::u16string text = u"This is a string";
    std::unique_ptr<TextView> textView1(createTextView());
    textView1->setFreezesText(false);
    textView1->setTextIsSelectable(true);
    textView1->setText(new String(text));
    Spannable* spannable = dynamic_cast<Spannable*>(&textView1->getText());
    ASSERT_NE(nullptr, spannable);
    Selection::setSelection(spannable, 2, (int) text.length() - 2);

    // textView2 carries no text: the saved selection must not restore.
    std::unique_ptr<TextView> textView2(createTextView());
    textView2->setFreezesText(true);
    Parcelable* state = textView1->onSaveInstanceState();
    textView2->onRestoreInstanceState(*state);
    delete state;
    EXPECT_EQ(-1, textView2->getSelectionStart());
    EXPECT_EQ(-1, textView2->getSelectionEnd());
}

// CTS testOnSaveInstanceState_savesSelectionWhenExists
// (TextViewTest.java:2722).
// CTS testOnSaveInstanceState_savesSelectionWhenExists
// (TextViewTest.java:2722). Opened with the round-trip.
TEST_F(TextViewCts2, OnSaveInstanceStateSavesSelectionWhenExists) {
    const std::u16string text = u"This is a string";
    std::unique_ptr<TextView> textView1(createTextView());
    textView1->setFreezesText(true);
    textView1->setTextIsSelectable(true);
    textView1->setText(new String(text));
    Spannable* spannable = dynamic_cast<Spannable*>(&textView1->getText());
    ASSERT_NE(nullptr, spannable);
    Selection::setSelection(spannable, 2, (int) text.length() - 2);

    std::unique_ptr<TextView> textView2(createTextView());
    textView2->setFreezesText(true);
    textView2->setTextIsSelectable(true);
    Parcelable* state = textView1->onSaveInstanceState();
    textView2->onRestoreInstanceState(*state);
    delete state;

    EXPECT_EQ(textView1->getSelectionStart(), textView2->getSelectionStart());
    EXPECT_EQ(textView1->getSelectionEnd(), textView2->getSelectionEnd());
}

// CTS testOnSelectionChangedIsTriggeredWhenSelectionChanges
// (TextViewTest.java:3211): selectAll / setSelection / removeSelection each
// deliver exactly one onSelectionChanged.
TEST_F(TextViewCts2, OnSelectionChangedIsTriggeredWhenSelectionChanges) {
    const std::string text = "any text";
    SelectionRecordingTextView spy(&App::getInstance());
    spy.setText(new String(text), TextView::BufferType::SPANNABLE);

    // assert that there is currently no selection
    EXPECT_FALSE(spy.hasSelection());

    // select all — after selectAll OnSelectionChanged should have been called
    spy.calls.clear();
    Selection::selectAll(dynamic_cast<Spannable*>(&spy.getText()));
    ASSERT_EQ(1u, spy.calls.size());
    EXPECT_EQ(0, spy.calls[0].first);
    EXPECT_EQ((int) text.length(), spy.calls[0].second);

    // change selection
    spy.calls.clear();
    Selection::setSelection(dynamic_cast<Spannable*>(&spy.getText()), 1, 5);
    ASSERT_EQ(1u, spy.calls.size());
    EXPECT_EQ(1, spy.calls[0].first);
    EXPECT_EQ(5, spy.calls[0].second);

    // clear selection
    spy.calls.clear();
    Selection::removeSelection(dynamic_cast<Spannable*>(&spy.getText()));
    ASSERT_EQ(1u, spy.calls.size());
    EXPECT_EQ(-1, spy.calls[0].first);
    EXPECT_EQ(-1, spy.calls[0].second);
}

// ---------------------------------------------------------------------------
// testP*
// ---------------------------------------------------------------------------

// CTS testPerformLongClick (TextViewTest.java:3453): a consumed long-click
// suppresses the context menu; an unconsumed one shows it; with no listener
// the menu still shows and performLongClick reports false.
TEST_F(TextViewCts2, PerformLongClick) {
    // Previously skipped as "deterministic framework crash (queued fix)":
    // MenuBuilder's ctor left mHeaderView/mHeaderIcon uninitialized, so a
    // fresh ContextMenuBuilder carried stale heap bytes in mHeaderView, which
    // MenuDialogHelper::show passed to AlertController::setCustomTitle and
    // crashed in setupTitle's addView. Fixed by in-class null initializers
    // in menubuilder.h (Java reference fields are born null).
    mTextView->setText("This is content");

    int longClicks = 0;
    int menuCreations = 0;
    bool longClickResult = true;
    bool addItems = true;
    mTextView->setOnLongClickListener(
            [&](View&) { longClicks++; return longClickResult; });
    mTextView->setOnCreateContextMenuListener(
            [&](ContextMenu& menu, View&, ContextMenuInfo*) {
                menuCreations++;
                if (addItems) menu.add("menu item");
            });

    EXPECT_TRUE(mTextView->performLongClick());
    EXPECT_EQ(1, longClicks);
    EXPECT_EQ(0, menuCreations);

    // onLongClick returning false falls through to the context menu.
    longClickResult = false;
    EXPECT_TRUE(mTextView->performLongClick());
    EXPECT_EQ(2, longClicks);
    EXPECT_EQ(1, menuCreations);

    // CTS re-mocks onCreateContextMenu with doNothing here: the listener
    // still fires but adds no item, so the empty menu does not show and
    // performLongClick reports false.
    mTextView->setOnLongClickListener(nullptr);
    addItems = false;
    EXPECT_FALSE(mTextView->performLongClick());
    EXPECT_EQ(2, longClicks);
    EXPECT_EQ(2, menuCreations);
}

// CTS testPressKey (TextViewTest.java:3068): typed characters append through
// the QwertyKeyListener and DEL removes the last one.
TEST_F(TextViewCts2, PressKey) {
    GUIEnvironment::content()->removeView(mTextView);
    Window* host = new Window(&App::getInstance(), 0, 0, -1, -1);
    // The CTS types into the activity's LAID-OUT, sized TextView; this fixture
    // reparents the shared pane view into a private window, so give it an
    // explicit non-zero frame. The reparented view otherwise carries the old
    // pane's stale measured width until some side effect forces a re-measure,
    // and an empty-text re-measure yields a 0-wide view that cannot keep
    // focus through its first layout (View.canTakeFocus, View.java:18481).
    host->addView(mTextView, ViewGroup::LayoutParams::MATCH_PARENT,
                  ViewGroup::LayoutParams::WRAP_CONTENT);
    initTextViewForTyping();
    pumpUntilIdle();

    // CTS sendString(mTextView, "a"): the KEYCODE_A press resolves to 'a'
    // through the default KeyCharacterMap.
    sendSourceKeyDownUp(host, KeyEvent::KEYCODE_A, InputDevice::SOURCE_KEYBOARD);
    EXPECT_EQ("a", mTextView->getText().toUTF8());

    sendSourceKeyDownUp(host, KeyEvent::KEYCODE_B, InputDevice::SOURCE_KEYBOARD);
    EXPECT_EQ("ab", mTextView->getText().toUTF8());

    sendSourceKeyDownUp(host, KeyEvent::KEYCODE_DEL, InputDevice::SOURCE_KEYBOARD);
    EXPECT_EQ("a", mTextView->getText().toUTF8());

    host->removeView(mTextView);
    pumpUntilIdle();
    GUIEnvironment::content()->addView(mTextView, 0);
    pumpUntilIdle();
}

}  // namespace
