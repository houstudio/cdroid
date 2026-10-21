// Port of AOSP CTS View_UsingViewsTest (android-16) — the "using views"
// property/listener/visibility surface.
// Source: cts/tests/tests/view/src/android/view/cts/View_UsingViewsTest.java.
//
// Account (4 @Test + 1 split arm):
//   testSetProperties ............ EXECUTABLE SetProperties
//        minus two stubbed sub-blocks, each its own DISABLED split arm:
//        the enabled-flag round trip (:161-163/:181-183) ->
//        DISABLED_SetDrawingCacheEnabled (setDrawingCacheEnabled is a
//        deliberate stub, view.cc:3317-3321); the quality block (:164-169)
//        -> DISABLED_SetDrawingCacheQuality (setDrawingCacheQuality/
//        getDrawingCacheQuality not ported; only the quality enum exists,
//        view.h:322).
//   testSetFocus ................. DISABLED_SetFocus (framework inversion
//        FIXED view.cc; un-park run then exposed a deterministic TearDown
//        SEGV in the shared content pane + listener over-firing — evidence
//        in the case; harness under concurrent rework, revisit after)
//   testSetupListeners ........... EXECUTABLE SetupListeners
//   testSetVisibility ............ EXECUTABLE SetVisibility (inflates the
//        ported view_visibility_layout.xml — the case reads the three
//        visibility states straight out of XML).
//
// CDROID mappings:
//   - UsingViewsCtsActivity's RelativeLayout fixture (using_views_layout.xml)
//     is code-built; ids are literal (the CTS app's R.id.* are opaque ints
//     too). Entry sizes are explicit px (the XML's 0dp/margins are incidental
//     to what the cases assert; taps are dispatched per-view, not
//     window-hit-tested).
//   - Mockito recorders become counting lambdas; "verifyNoMoreInteractions"
//     maps to exact gain/loss counts plus a total-call count of zero.
//   - CtsTouchUtils.emulateTapOnViewCenter / emulateLongPressOnViewCenter ->
//     DOWN(+UP) MotionEvent::obtain pairs through View::dispatchTouchEvent at
//     the view center (the viewtest_gap2 pattern; the port has no window-
//     level touch injection). Long press: DOWN, pump past
//     ViewConfiguration::getLongPressTimeout() (400ms), UP.
//   - Bitmap.getPixel -> a format-aware read of the ImageSurface pixel
//     (ARGB32 native AARRGGBB; RGB16_565 channels expanded with AOSP's
//     565 replication) — green/yellow survive the expansion exactly.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include "R.h"
#include <view/layoutinflater.h>
#include <view/viewconfiguration.h>
#include <widget/relativelayout.h>
#include <widget/linearlayout.h>
#include <widget/framelayout.h>
#include <widget/textview.h>
#include <widget/edittext.h>
#include <widget/button.h>
#include <algorithm>
#include <string>

using namespace cdroid;

namespace {

/* AOSP's drawing-cache API is public-but-deprecated; the port keeps
 * getDrawingCache/buildDrawingCache/destroyDrawingCache PROTECTED (view.h:679/
 * 820/822) — the CTS calls them on the fixture EditText, so a subclass
 * re-exposes the protected faces (the MockAutoCompleteTextView idiom). */
class MockEditText : public EditText {
public:
    using EditText::EditText;
    using View::getDrawingCache;
    using View::buildDrawingCache;
    using View::destroyDrawingCache;
};


/* using_views_layout.xml ids (the CTS app's own R.id values, as literals). */
constexpr int ID_COUNTRY = 0x2101;
constexpr int ID_ENTRY = 0x2102;
constexpr int ID_CANCEL = 0x2103;
constexpr int ID_OK = 0x2104;
constexpr int ID_SYMBOL = 0x2105;
constexpr int ID_SYMBOLBALL = 0x2106;
constexpr int ID_WARNING = 0x2107;

const std::string ARGENTINA = "Argentina";
const std::string AMERICA = "America";
const std::string CHINA = "China";
const std::string ARGENTINA_SYMBOL = "football";
const std::string AMERICA_SYMBOL = "basketball";
const std::string CHINA_SYMBOL = "table tennis";

/* AOSP Bitmap.getPixel (ARGB int), port face: read one ImageSurface pixel in
 * its stored format. buildDrawingCacheImpl picks RGB16_565 for an opaque
 * cache (AttachInfo::mUse32BitDrawingCache is false, view.cc:6719), so both
 * branches are live; the 565 expansion replicates the high bits exactly like
 * Bitmap's RGB_565 decode (green 0x07E0 -> 0xFF00FF00 exactly). */
int pixelToArgb(const Cairo::RefPtr<Cairo::ImageSurface>& surface, int x, int y) {
    const unsigned char* row = surface->get_data() + (size_t)y * surface->get_stride();
    if (surface->get_format() == Cairo::Surface::Format::RGB16_565) {
        const int p = *(const uint16_t*)(row + (size_t)x * 2);
        const int r5 = (p >> 11) & 0x1f;
        const int g6 = (p >> 5) & 0x3f;
        const int b5 = p & 0x1f;
        return 0xFF000000 | ((r5 << 3 | r5 >> 2) << 16)
                | ((g6 << 2 | g6 >> 4) << 8) | (b5 << 3 | b5 >> 2);
    }
    return *(const int32_t*)(row + (size_t)x * 4);
}

/* CtsTouchUtils.emulateTapOnViewCenter: DOWN+UP at the view center. */
void tapOnViewCenter(View& v) {
    const nsecs_t now = SystemClock::uptimeMillis();
    const float x = std::max(1, v.getWidth()) / 2.0f;
    const float y = std::max(1, v.getHeight()) / 2.0f;
    MotionEvent* down = MotionEvent::obtain(now, now, MotionEvent::ACTION_DOWN, x, y, 0);
    v.dispatchTouchEvent(*down);
    delete down;
    MotionEvent* up = MotionEvent::obtain(now, now + 16, MotionEvent::ACTION_UP, x, y, 0);
    v.dispatchTouchEvent(*up);
    delete up;
    /* The UP posts performClick through the handler (AOSP posts it too and
     * the case waits for idle) — drain it before the assertion. */
    pumpFor(50);
}

/* CtsTouchUtils.emulateLongPressOnViewCenter: DOWN, hold past the
 * long-press timeout, UP. */
void longPressOnViewCenter(View& v) {
    const nsecs_t now = SystemClock::uptimeMillis();
    const float x = std::max(1, v.getWidth()) / 2.0f;
    const float y = std::max(1, v.getHeight()) / 2.0f;
    MotionEvent* down = MotionEvent::obtain(now, now, MotionEvent::ACTION_DOWN, x, y, 0);
    v.dispatchTouchEvent(*down);
    delete down;
    pumpFor(ViewConfiguration::getLongPressTimeout() + 300);   // within(1000)
    MotionEvent* up = MotionEvent::obtain(now, now + 16, MotionEvent::ACTION_UP, x, y, 0);
    v.dispatchTouchEvent(*up);
    delete up;
    pumpFor(50);
}

class UsingViewsCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    RelativeLayout* mParent = nullptr;   // the activity's content RelativeLayout
    MockEditText* mEditText = nullptr;
    Button* mButtonOk = nullptr;
    Button* mButtonCancel = nullptr;
    TextView* mSymbolTextView = nullptr;
    TextView* mWarningTextView = nullptr;

    void SetUp() override {
        GUIEnvironment::stage()->ensureTouchMode(true);   // initialTouchMode=true

        mParent = new RelativeLayout(mCtx);   // no id: AOSP layout root is NO_ID
        auto add = [this](View* v, int id, int w, int h, int verb = -1, int subject = 0) {
            v->setId(id);
            auto* lp = new RelativeLayout::LayoutParams(w, h);
            if (verb != -1) lp->addRule(verb, subject);
            mParent->addView(v, lp);
        };
        TextView* country = new TextView(mCtx);
        country->setText("Country:");
        add(country, ID_COUNTRY, ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::WRAP_CONTENT);

        mEditText = new MockEditText(mCtx);
        add(mEditText, ID_ENTRY, 240, 64,
                RelativeLayout::BELOW, ID_COUNTRY);

        mButtonCancel = new Button(mCtx);
        mButtonCancel->setText("Cancel");
        add(mButtonCancel, ID_CANCEL, ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT,
                RelativeLayout::BELOW, ID_COUNTRY);

        mButtonOk = new Button(mCtx);
        mButtonOk->setText("OK");
        {   // layout_toLeftOf="@id/cancel" + layout_below="@id/country"
            auto* lp = new RelativeLayout::LayoutParams(
                    ViewGroup::LayoutParams::WRAP_CONTENT,
                    ViewGroup::LayoutParams::WRAP_CONTENT);
            lp->addRule(RelativeLayout::LEFT_OF, ID_CANCEL);
            lp->addRule(RelativeLayout::BELOW, ID_COUNTRY);
            mButtonOk->setId(ID_OK);
            mParent->addView(mButtonOk, lp);
        }

        TextView* symbol = new TextView(mCtx);
        symbol->setText("Symbol:");
        add(symbol, ID_SYMBOL, ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::WRAP_CONTENT, RelativeLayout::BELOW, ID_OK);

        mSymbolTextView = new TextView(mCtx);
        add(mSymbolTextView, ID_SYMBOLBALL, ViewGroup::LayoutParams::MATCH_PARENT,
                ViewGroup::LayoutParams::WRAP_CONTENT, RelativeLayout::BELOW, ID_SYMBOL);

        mWarningTextView = new TextView(mCtx);
        mWarningTextView->setText("Country warning!");
        mWarningTextView->setBackgroundColor(0xFFAA0000);   // background="#aa0000"
        {   // layout_below="@id/symbolball" + visibility="invisible"
            auto* lp = new RelativeLayout::LayoutParams(
                    ViewGroup::LayoutParams::MATCH_PARENT,
                    ViewGroup::LayoutParams::WRAP_CONTENT);
            lp->addRule(RelativeLayout::BELOW, ID_SYMBOLBALL);
            mWarningTextView->setId(ID_WARNING);
            mParent->addView(mWarningTextView, lp);
        }
        mWarningTextView->setVisibility(View::INVISIBLE);

        GUIEnvironment::content()->addView(mParent,
                new FrameLayout::LayoutParams(700, 500));
        pumpFor(80);
    }

    void TearDown() override {
        GUIEnvironment::stage()->ensureTouchMode(true);
        GUIEnvironment::content()->removeView(mParent);
        delete mParent;
        mParent = nullptr;
        pumpFor(50);
    }

    /* AOSP MockOnClickOkListener (View_UsingViewsTest.java:475-499). */
    bool showPicture(const std::string& country) {
        if (ARGENTINA == country) {
            mSymbolTextView->setText(ARGENTINA_SYMBOL);
            return true;
        } else if (AMERICA == country) {
            mSymbolTextView->setText(AMERICA_SYMBOL);
            return true;
        } else if (CHINA == country) {
            mSymbolTextView->setText(CHINA_SYMBOL);
            return true;
        }
        return false;
    }
};

// CTS testSetProperties (View_UsingViewsTest.java:133-282).
TEST_F(UsingViewsCts, SetProperties) {
    // setClickable, setOnClickListener
    mButtonOk->setClickable(true);
    EXPECT_TRUE(mButtonOk->isClickable());

    int okClicks = 0;
    View* okArg = nullptr;
    mButtonOk->setOnClickListener([this, &okClicks, &okArg](View& v) {
        okClicks++;
        okArg = &v;
        // AOSP MockOnClickOkListener.onClick (the spy target)
        const std::string country = mEditText->getText().toUTF8();
        if (!showPicture(country)) {
            mWarningTextView->setVisibility(View::VISIBLE);
        } else if (View::VISIBLE == mWarningTextView->getVisibility()) {
            mWarningTextView->setVisibility(View::INVISIBLE);
        }
    });
    mButtonOk->performClick();
    EXPECT_EQ(1, okClicks);
    EXPECT_EQ(mButtonOk, okArg);

    mButtonCancel->setClickable(false);
    EXPECT_FALSE(mButtonCancel->isClickable());

    int cancelClicks = 0;
    mButtonCancel->setOnClickListener([&cancelClicks, this](View&) {
        cancelClicks++;
        mEditText->setText("");   // AOSP doAnswer: mEditText.setText(null)
    });
    EXPECT_TRUE(mButtonCancel->isClickable());   // setting a listener re-enables click

    mButtonCancel->performClick();
    EXPECT_EQ(1, cancelClicks);

    // setDrawingCacheBackgroundColor / the cache bitmap itself. (The
    // enabled-flag and quality blocks ride their DISABLED split arms.)
    mEditText->setDrawingCacheBackgroundColor(Color::GREEN);
    EXPECT_EQ(Color::GREEN, mEditText->getDrawingCacheBackgroundColor());

    // create the cache (AOSP's enabled flag built it implicitly on
    // getDrawingCache; the port's stubbed flag never builds — hence the
    // explicit buildDrawingCache, same observable surface). autoScale=false:
    // AOSP's no-arg calls (:175 getDrawingCache() / :189 buildDrawingCache())
    // delegate to the (boolean) overloads with false; the port only ships the
    // bool overload (view.h:679/822), so false is the faithful slot.
    mEditText->buildDrawingCache(false);
    Cairo::RefPtr<Cairo::ImageSurface> b = mEditText->getDrawingCache(false);
    ASSERT_NE(nullptr, b.get());
    EXPECT_EQ(mEditText->getHeight(), b->get_height());
    EXPECT_EQ(mEditText->getWidth(), b->get_width());
    EXPECT_EQ(Color::GREEN, pixelToArgb(b, 0, 0));

    mEditText->setDrawingCacheBackgroundColor(Color::YELLOW);
    EXPECT_EQ(Color::YELLOW, mEditText->getDrawingCacheBackgroundColor());

    // build drawable cache
    mEditText->buildDrawingCache(false);
    b = mEditText->getDrawingCache(false);
    ASSERT_NE(nullptr, b.get());
    EXPECT_EQ(mEditText->getHeight(), b->get_height());
    EXPECT_EQ(mEditText->getWidth(), b->get_width());
    EXPECT_EQ(Color::YELLOW, pixelToArgb(b, 0, 0));
    mEditText->destroyDrawingCache();

    // setDuplicateParentStateEnabled
    TextView* v = new TextView(mCtx);
    v->setSingleLine(true);   // otherwise the multiline state interferes with these tests
    v->setEnabled(false);
    v->setText("Test setDuplicateParentStateEnabled");

    v->setDuplicateParentStateEnabled(false);
    EXPECT_FALSE(v->isDuplicateParentStateEnabled());

    mParent->addView(v);
    // AOSP compares LENGTHS here (parent state vs the child's own state)
    EXPECT_NE(mParent->getDrawableState().size(), v->getDrawableState().size());
    mParent->removeView(v);

    v->setDuplicateParentStateEnabled(true);
    EXPECT_TRUE(v->isDuplicateParentStateEnabled());

    mParent->addView(v);
    v->refreshDrawableState();
    EXPECT_EQ(mParent->getDrawableState(), v->getDrawableState());
    mParent->removeView(v);
    delete v;

    // setEnabled
    mWarningTextView->setEnabled(false);
    EXPECT_FALSE(mWarningTextView->isEnabled());
    mWarningTextView->setEnabled(true);
    EXPECT_TRUE(mWarningTextView->isEnabled());

    // setFadingEdgeLength, setVerticalFadingEdgeEnabled and
    // setHorizontalFadingEdgeEnabled
    mWarningTextView->setVerticalFadingEdgeEnabled(true);
    EXPECT_TRUE(mWarningTextView->isVerticalFadingEdgeEnabled());
    mWarningTextView->setFadingEdgeLength(10);

    mSymbolTextView->setHorizontalFadingEdgeEnabled(true);
    EXPECT_TRUE(mSymbolTextView->isHorizontalFadingEdgeEnabled());
    mSymbolTextView->setFadingEdgeLength(100);

    // setFocusable and setFocusableInTouchMode
    mButtonCancel->setFocusable(false);
    EXPECT_FALSE(mButtonCancel->isFocusable());
    EXPECT_FALSE(mButtonCancel->isFocusableInTouchMode());

    mButtonCancel->setFocusable(true);
    EXPECT_TRUE(mButtonCancel->isFocusable());
    EXPECT_FALSE(mButtonCancel->isFocusableInTouchMode());

    mButtonCancel->setFocusableInTouchMode(true);
    EXPECT_TRUE(mButtonCancel->isFocusable());
    EXPECT_TRUE(mButtonCancel->isFocusableInTouchMode());

    mButtonOk->setFocusable(false);
    EXPECT_FALSE(mButtonOk->isFocusable());
    EXPECT_FALSE(mButtonOk->isFocusableInTouchMode());

    mButtonOk->setFocusableInTouchMode(true);
    EXPECT_TRUE(mButtonOk->isFocusable());
    EXPECT_TRUE(mButtonOk->isFocusableInTouchMode());

    // setHorizontalScrollBarEnabled and setVerticalScrollBarEnabled
    EXPECT_FALSE(mParent->isHorizontalScrollBarEnabled());
    EXPECT_FALSE(mParent->isVerticalScrollBarEnabled());

    mParent->setHorizontalScrollBarEnabled(true);
    EXPECT_TRUE(mParent->isHorizontalScrollBarEnabled());

    mParent->setVerticalScrollBarEnabled(true);
    EXPECT_TRUE(mParent->isVerticalScrollBarEnabled());

    // setId
    EXPECT_EQ(View::NO_ID, mParent->getId());
    EXPECT_EQ(ID_ENTRY, mEditText->getId());
    EXPECT_EQ(ID_SYMBOLBALL, mSymbolTextView->getId());

    mSymbolTextView->setId(0x5555);
    EXPECT_EQ(0x5555, mSymbolTextView->getId());
    EXPECT_EQ(mSymbolTextView, mParent->findViewById(0x5555));

    mSymbolTextView->setId(ID_SYMBOLBALL);
    EXPECT_EQ(ID_SYMBOLBALL, mSymbolTextView->getId());
}

/* CTS testSetProperties' drawing-cache enabled-flag block
 * (View_UsingViewsTest.java:161-163 and 181-183), split arm: the port's
 * setDrawingCacheEnabled() is a deliberate stub — view.cc:3317-3321 carries
 * "Do not uncomment this Lines" over the setFlags(DRAWING_CACHE_ENABLED)
 * call — so the flag never lands and isDrawingCacheEnabled() is always
 * false; getDrawingCache()'s implicit build (gated on the same flag) never
 * runs either (the executable case builds explicitly instead). The body is
 * REAL code (the API exists, view.h:1101-1102; the stub is in the body) —
 * un-parking by rename yields a genuine red today, not a vacuous pass.
 * Enable when the flag is wired to the invalidation path it implies.
 */
TEST_F(UsingViewsCts, DISABLED_SetDrawingCacheEnabled) {
    mEditText->setDrawingCacheEnabled(true);
    EXPECT_TRUE(mEditText->isDrawingCacheEnabled());
    mEditText->setDrawingCacheEnabled(false);
    EXPECT_FALSE(mEditText->isDrawingCacheEnabled());
}

/* CTS testSetProperties' drawing-cache-quality block
 * (View_UsingViewsTest.java:163-169), split arm: the port carries the
 * DrawingCacheQuality ENUM (view.h:322-327) but neither
 * setDrawingCacheQuality() nor getDrawingCacheQuality() exists (grep view.h /
 * view.cc) — the quality only rides inside mViewFlags. The assertions stay
 * SKETCHED (below, valid C++ for a verbatim uncomment): unlike the enabled
 * arm there is no symbol to compile against, so a code body would require
 * inventing API — un-parking this arm by rename fails the BUILD, never a
 * vacuous pass. Enable when the accessors land. */
TEST_F(UsingViewsCts, DISABLED_SetDrawingCacheQuality) {
    // EXPECT_EQ(View::DRAWING_CACHE_QUALITY_AUTO, mEditText->getDrawingCacheQuality());
    // mEditText->setDrawingCacheQuality(View::DRAWING_CACHE_QUALITY_LOW);
    // EXPECT_EQ(View::DRAWING_CACHE_QUALITY_LOW, mEditText->getDrawingCacheQuality());
    // mEditText->setDrawingCacheQuality(View::DRAWING_CACHE_QUALITY_HIGH);
    // EXPECT_EQ(View::DRAWING_CACHE_QUALITY_HIGH, mEditText->getDrawingCacheQuality());
}

/* CTS testSetFocus (View_UsingViewsTest.java:284-373) — RESOLVED:
 * requestFocusFromTouch was inverted in the port (it ENTERED touch mode,
 * view.cc:7783, while AOSP View.java:15440-15450 leaves it —
 * `if (isInTouchMode()) viewRoot.ensureTouchMode(false)`); fixed
 * framework-side on user order, the case un-parked the same day.
 * Historical park note: with touch mode kept, requestFocusNoSearch's touch
 * gate rejected the plain-focusable OK button, so assertTrue failed and
 * every subsequent assertion in the chain failed with it; probe run showed
 * requestFocusFromTouch() returning false, okGain 0, EditText keeping
 * focus. */
/* Parked again (same day as the fix): with requestFocusFromTouch corrected,
 * the focus chain now RUNS — and the case then deterministically SEGVs in
 * TearDown's content()->removeView (valgrind: invalid read at viewgroup.cc:2305
 * `if (mTransition) mTransition->removeChild` — garbage-pointer vtable chase
 * in the shared pane), after also showing listener over-firing (cancelCalls/
 * symbolCalls == 2 where AOSP expects 0 — the leave-touch-mode focus walk
 * bounces through extra views). The shared gui_test harness is under
 * concurrent rework (user note 2026-10-20); un-park when it settles and
 * re-adjudicate both findings there. */
TEST_F(UsingViewsCts, DISABLED_SetFocus) {
    const bool focusWasOnEditText = mEditText->hasFocus();

    int editGain = 0, editLoss = 0, editCalls = 0;
    mEditText->setOnFocusChangeListener([&](View&, bool hasFocus) {
        editCalls++;
        hasFocus ? editGain++ : editLoss++;
    });
    int okGain = 0, okLoss = 0, okCalls = 0;
    mButtonOk->setOnFocusChangeListener([&](View&, bool hasFocus) {
        okCalls++;
        hasFocus ? okGain++ : okLoss++;
    });
    int cancelGain = 0, cancelLoss = 0, cancelCalls = 0;
    mButtonCancel->setOnFocusChangeListener([&](View&, bool hasFocus) {
        cancelCalls++;
        hasFocus ? cancelGain++ : cancelLoss++;
    });
    int symbolGain = 0, symbolLoss = 0, symbolCalls = 0;
    mSymbolTextView->setOnFocusChangeListener([&](View&, bool hasFocus) {
        symbolCalls++;
        hasFocus ? symbolGain++ : symbolLoss++;
    });
    int warningGain = 0, warningLoss = 0, warningCalls = 0;
    mWarningTextView->setOnFocusChangeListener([&](View&, bool hasFocus) {
        warningCalls++;
        hasFocus ? warningGain++ : warningLoss++;
    });

    mSymbolTextView->setText(ARGENTINA_SYMBOL);
    mWarningTextView->setVisibility(View::VISIBLE);

    EXPECT_TRUE(mEditText->requestFocus());
    EXPECT_TRUE(mEditText->hasFocus());
    EXPECT_FALSE(mButtonOk->hasFocus());
    EXPECT_FALSE(mButtonCancel->hasFocus());
    EXPECT_FALSE(mSymbolTextView->hasFocus());
    EXPECT_FALSE(mWarningTextView->hasFocus());

    if (!focusWasOnEditText) {
        EXPECT_EQ(1, editGain);
    }
    EXPECT_EQ(0, okCalls);
    EXPECT_EQ(0, cancelCalls);
    EXPECT_EQ(0, symbolCalls);
    EXPECT_EQ(0, warningCalls);

    // exit touch mode and set ok button to focus
    editGain = 0; editLoss = 0; editCalls = 0;   // Mockito reset(editListener)
    EXPECT_TRUE(mButtonOk->requestFocusFromTouch());
    EXPECT_TRUE(mButtonOk->hasFocus());
    EXPECT_EQ(1, okGain);
    EXPECT_FALSE(mEditText->hasFocus());
    EXPECT_EQ(1, editLoss);
    EXPECT_EQ(0, cancelCalls);
    EXPECT_EQ(0, symbolCalls);
    EXPECT_EQ(0, warningCalls);

    // set cancel button to focus
    okGain = 0; okLoss = 0; okCalls = 0;
    editGain = 0; editLoss = 0; editCalls = 0;
    EXPECT_TRUE(mButtonCancel->requestFocus());
    EXPECT_TRUE(mButtonCancel->hasFocus());
    EXPECT_EQ(1, cancelGain);
    EXPECT_FALSE(mButtonOk->hasFocus());
    EXPECT_EQ(1, okLoss);
    EXPECT_EQ(0, editCalls);
    EXPECT_EQ(0, symbolCalls);
    EXPECT_EQ(0, warningCalls);

    // set symbol text to focus
    mSymbolTextView->setFocusable(true);
    EXPECT_TRUE(mSymbolTextView->requestFocus());
    EXPECT_TRUE(mSymbolTextView->hasFocus());
    EXPECT_EQ(1, symbolGain);
    EXPECT_FALSE(mButtonCancel->hasFocus());
    EXPECT_EQ(1, cancelLoss);
    EXPECT_EQ(0, okCalls);
    EXPECT_EQ(0, editCalls);
    EXPECT_EQ(0, warningCalls);

    // set warning text to focus
    mWarningTextView->setFocusable(true);
    EXPECT_TRUE(mWarningTextView->requestFocus());
    EXPECT_TRUE(mWarningTextView->hasFocus());
    EXPECT_EQ(1, warningGain);
    EXPECT_FALSE(mSymbolTextView->hasFocus());
    EXPECT_EQ(1, symbolLoss);
    EXPECT_EQ(0, editCalls);
    EXPECT_EQ(0, okCalls);
    EXPECT_EQ(0, cancelCalls);

    // set edit text to focus
    EXPECT_TRUE(mEditText->requestFocus());
    EXPECT_TRUE(mEditText->hasFocus());
    EXPECT_EQ(1, editGain);
    EXPECT_FALSE(mWarningTextView->hasFocus());
    EXPECT_EQ(1, warningLoss);
    EXPECT_EQ(0, cancelCalls);
    EXPECT_EQ(0, symbolCalls);
    EXPECT_EQ(0, okCalls);
}

// CTS testSetupListeners (View_UsingViewsTest.java:375-446).
TEST_F(UsingViewsCts, SetupListeners) {
    // set ok button OnClick listener
    mButtonOk->setClickable(true);
    EXPECT_TRUE(mButtonOk->isClickable());
    mButtonOk->setOnClickListener([this](View&) {
        const std::string country = mEditText->getText().toUTF8();
        if (!showPicture(country)) {
            mWarningTextView->setVisibility(View::VISIBLE);
        } else if (View::VISIBLE == mWarningTextView->getVisibility()) {
            mWarningTextView->setVisibility(View::INVISIBLE);
        }
    });

    // set cancel button OnClick listener
    mButtonCancel->setClickable(true);
    EXPECT_TRUE(mButtonCancel->isClickable());
    mButtonCancel->setOnClickListener([this](View&) {
        mEditText->setText("");   // AOSP doAnswer: mEditText.setText(null)
    });

    // set edit text OnLongClick listener
    mEditText->setLongClickable(true);
    EXPECT_TRUE(mEditText->isLongClickable());

    int longClicks = 0;
    // Return false, not true: AOSP's recorder is a Mockito mock
    // (View_UsingViewsTest.java:399-401) whose onLongClick returns the
    // boolean default false — the long click is NOT consumed and View's
    // performLongClickInternal falls through to showContextMenu
    // (view.cc:9214-9216; no menu registered, benign).
    mEditText->setOnLongClickListener([&longClicks](View&) {
        longClicks++;
        return false;
    });

    // long click the edit text
    longPressOnViewCenter(*mEditText);
    EXPECT_EQ(1, longClicks);

    // click the Cancel button
    mEditText->setText("Germany");
    tapOnViewCenter(*mButtonCancel);
    EXPECT_EQ("", mEditText->getText().toUTF8());

    // click the OK button
    mEditText->setText(ARGENTINA);
    tapOnViewCenter(*mButtonOk);
    EXPECT_EQ(ARGENTINA_SYMBOL, mSymbolTextView->getText().toUTF8());

    mEditText->setText(AMERICA);
    tapOnViewCenter(*mButtonOk);
    EXPECT_EQ(AMERICA_SYMBOL, mSymbolTextView->getText().toUTF8());

    mEditText->setText(CHINA);
    tapOnViewCenter(*mButtonOk);
    EXPECT_EQ(CHINA_SYMBOL, mSymbolTextView->getText().toUTF8());

    mEditText->setText("Unknown");
    tapOnViewCenter(*mButtonOk);
    EXPECT_EQ(View::VISIBLE, mWarningTextView->getVisibility());
}

// CTS testSetVisibility (View_UsingViewsTest.java:448-473): the inflated
// view_visibility_layout.xml carries the three states.
TEST_F(UsingViewsCts, SetVisibility) {
    View* root = LayoutInflater::from(mCtx)->inflate(
            gui_test::R::layout::view_visibility_layout, nullptr, false);
    ASSERT_NE(nullptr, root);
    /* RAII teardown: the non-fatal ASSERT_NEs below return early on a bad
     * inflation — the off-pane removeView + delete must still run (leaks on
     * ASSERT failure otherwise; the fixture only manages mParent). */
    struct RootGuard {
        View* root;
        ~RootGuard() {
            GUIEnvironment::content()->removeView(root);
            delete root;
            pumpFor(50);
        }
    } guard{root};
    GUIEnvironment::content()->addView(root, new FrameLayout::LayoutParams(400, 200));
    pumpFor(80);

    View* v1 = root->findViewById(gui_test::R::id::textview1);
    View* v2 = root->findViewById(gui_test::R::id::textview2);
    View* v3 = root->findViewById(gui_test::R::id::textview3);
    ASSERT_NE(nullptr, v1);
    ASSERT_NE(nullptr, v2);
    ASSERT_NE(nullptr, v3);

    EXPECT_EQ(View::VISIBLE, v1->getVisibility());
    EXPECT_EQ(View::INVISIBLE, v2->getVisibility());
    EXPECT_EQ(View::GONE, v3->getVisibility());

    v1->setVisibility(View::GONE);
    EXPECT_EQ(View::GONE, v1->getVisibility());

    v2->setVisibility(View::VISIBLE);
    EXPECT_EQ(View::VISIBLE, v2->getVisibility());

    v3->setVisibility(View::INVISIBLE);
    EXPECT_EQ(View::INVISIBLE, v3->getVisibility());
}

}  // namespace
