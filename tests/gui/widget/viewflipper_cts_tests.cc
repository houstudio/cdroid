// AOSP CTS ViewFlipperTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   ViewFlipperTest.java (Apache 2.0) — all 4 @Test methods:
//   3 EXECUTABLE + 1 DISABLED_ (the null-Context pointer-UB ledger).
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor ............... EXECUTABLE Constructor
//        The (Context) and (Context, null attrs) arms are code-built. The
//        third arm constructs from the viewflipper_layout.xml parser's
//        AttributeSet — the port hands out no parser-built AttributeSet
//        (the actv_cts ledger note), so the null-attrs arm carries it. The
//        3-arg (defStyleAttr) form exercised alongside is a PORT-ONLY face:
//        AOSP android-16/36 ViewFlipper has no such ctor (android-36
//        ViewFlipper.java declares exactly two).
//   testConstructorNullContext .... DISABLED_ ConstructorNullContext
//        AOSP expects NullPointerException from new ViewFlipper(null, null);
//        the port ctor chain (ViewFlipper -> ViewAnimator -> FrameLayout ->
//        View(ctx) -> obtainStyledAttributes) derefs the null Context*
//        unguarded — pointer UB, not a throwable (the shared null-context
//        ledger entry; the gridview/compoundbutton DISABLED pattern).
//   testSetFlipInterval ........... EXECUTABLE SetFlipInterval
//        AOSP asserts only no-throw for 0 and -1: setFlipInterval carries
//        @IntRange(from = 0) as documentation with no runtime validation
//        (AOSP stores the value verbatim; the port matches, viewflipper.cc
//        :73-75). Readback rides getFlipInterval (AOSP android-36
//        ViewFlipper.java getFlipInterval; ported viewflipper.cc:77).
//   testViewFlipper ............... EXECUTABLE ViewFlipper
//        ViewFlipperCtsActivity's tree (viewflipper_layout.xml) mirrored
//        code-built: a two-TextView flipper with flipInterval = 1000 carried
//        from R.integer.view_flipper_interval (integers.xml:17) through
//        android:flipInterval (viewflipper_layout.xml:29). The three
//        runOnUiThread legs map to inline asserts; SystemClock.sleep(
//        flipInterval + 200) maps to pumpUntil(flip predicate,
//        flipInterval + 200) — event-driven waits with the CTS sleep as the
//        bound. startFlipping requires mVisible: the attach traversal
//        dispatches onWindowVisibilityChanged (view.cc:2139 inside
//        dispatchAttachedToWindow), so the tree is pumped 80ms after addView
//        BEFORE the first leg — the CTS activity is already attached and
//        visible when runOnUiThread runs.
//
// CDROID mappings:
//   - ViewFlipperCtsActivity + setContentView(viewflipper_layout) -> the
//     code-built flipper on the shared stage's content pane. Explicit
//     FrameLayout::LayoutParams geometry everywhere (the content pane can
//     measure 0-wide in panel-less runs, where a MATCH_PARENT child lays
//     out 0x0; raw ViewGroup::LayoutParams also gets copied and leaks on
//     stage attaches — the imageview suite's vg record).
//   - assertSame(view) -> ASSERT_EQ pointer identity.
//   - The XML android:visibility="gone" on BOTH TextViews is the inflation
//     start state; ViewAnimator::addView (viewanimator.cc:123-133) makes
//     the first child VISIBLE and later ones GONE — identical to AOSP
//     ViewAnimator.addView, so the code-built tree starts in the same state
//     the CTS legs observe.
//   - Children handed to addView are parent-owned (freed by the flipper's
//     dtor; never delete them here).
//   - The AdoptShellPermissionsRule (START_ACTIVITIES_FROM_SDK_SANDBOX) has
//     no CDROID counterpart — harness detail, not a framework face.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/viewflipper.h>
#include <widget/textview.h>
#include <widget/framelayout.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

// The CTS activity's R.integer.view_flipper_interval (integers.xml:17),
// applied to the flipper through android:flipInterval
// (viewflipper_layout.xml:29).
constexpr int FLIP_INTERVAL_MS = 1000;

class ViewFlipperCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(100); }

    // ViewFlipperCtsActivity's tree (viewflipper_layout.xml): one ViewFlipper
    // holding two TextViews (the layout's @string/hello_world /
    // @string/hello_android texts; content is irrelevant to the case).
    ViewFlipper* makeActivityFlipper(TextView** outIv1, TextView** outIv2) {
        auto* flipper = new ViewFlipper(&App::getInstance());
        flipper->setFlipInterval(FLIP_INTERVAL_MS);   // android:flipInterval
        auto* iv1 = new TextView(&App::getInstance());
        iv1->setText("Hello, World!");
        auto* iv2 = new TextView(&App::getInstance());
        iv2->setText("Hello, Android!");
        flipper->addView(iv1, 0, new FrameLayout::LayoutParams(200, 80));
        flipper->addView(iv2, 1, new FrameLayout::LayoutParams(200, 80));
        GUIEnvironment::content()->addView(flipper, 0,
                new FrameLayout::LayoutParams(240, 120));
        // Attach BEFORE the first leg: flipping needs mVisible, set by
        // onWindowVisibilityChanged during the attach traversal
        // (view.cc:2139) — the CTS activity is attached and visible when
        // runOnUiThread runs. (ViewAnimator::addView has already made iv1
        // VISIBLE and iv2 GONE, as AOSP inflation does.)
        pumpFor(80);
        *outIv1 = iv1;
        *outIv2 = iv2;
        return flipper;
    }

    void detach(ViewFlipper* flipper) {
        GUIEnvironment::content()->removeView(flipper);
        pumpFor(50);
        delete flipper;   // frees the two TextViews (parent-owned)
    }
};

// CTS testConstructor: the three ctor forms (no state asserted — the AOSP
// case is a no-throw check).
TEST_F(ViewFlipperCts, Constructor) {
    ViewFlipper a(&App::getInstance());
    ViewFlipper b(&App::getInstance(), nullptr);
    // The XML-parser AttributeSet arm rides the null-attrs arm above (the
    // port hands out no parser-built AttributeSet). This 3-arg form is a
    // port-only face (AOSP android-16/36 declares exactly two ctors);
    // exercised for coverage of the attr-resolution seam.
    ViewFlipper c(&App::getInstance(), nullptr, 0);
}

// CTS testConstructorNullContext: AOSP expects NullPointerException; the
// port's ctor chain derefs the null Context* unguarded — pointer UB, not a
// throwable (the shared null-context ledger entry).
TEST_F(ViewFlipperCts, ConstructorNullContext) {
    EXPECT_THROW({ ViewFlipper bad(nullptr, nullptr); }, std::invalid_argument);
}

// CTS testSetFlipInterval: 0 and -1 must not throw (no runtime validation
// of the @IntRange annotation); readback through getFlipInterval.
TEST_F(ViewFlipperCts, SetFlipInterval) {
    ViewFlipper flipper(&App::getInstance());
    flipper.setFlipInterval(0);
    EXPECT_EQ(0, flipper.getFlipInterval());
    flipper.setFlipInterval(-1);
    EXPECT_EQ(-1, flipper.getFlipInterval());
}

// CTS testViewFlipper: the flip choreography over the activity's flipper —
// isFlipping/current-view/visibility per leg, two timed flips, stopFlipping.
TEST_F(ViewFlipperCts, ViewFlipper) {
    TextView* iv1 = nullptr;
    TextView* iv2 = nullptr;
    ViewFlipper* flipper = makeActivityFlipper(&iv1, &iv2);

    // First runOnUiThread leg.
    ASSERT_FALSE(flipper->isFlipping());
    ASSERT_EQ(iv1, flipper->getCurrentView());

    flipper->startFlipping();
    ASSERT_TRUE(flipper->isFlipping());
    ASSERT_EQ(iv1, flipper->getCurrentView());
    EXPECT_EQ(View::VISIBLE, iv1->getVisibility());
    EXPECT_EQ(View::GONE, iv2->getVisibility());

    // SystemClock.sleep(flipInterval + 200): pump until the flip landed,
    // with the CTS sleep as the bound.
    pumpUntil([&] { return flipper->getCurrentView() == iv2; },
              FLIP_INTERVAL_MS + 200);
    // Second runOnUiThread leg.
    ASSERT_EQ(iv2, flipper->getCurrentView());
    EXPECT_EQ(View::GONE, iv1->getVisibility());
    EXPECT_EQ(View::VISIBLE, iv2->getVisibility());

    pumpUntil([&] { return flipper->getCurrentView() == iv1; },
              FLIP_INTERVAL_MS + 200);
    // Third runOnUiThread leg.
    ASSERT_EQ(iv1, flipper->getCurrentView());
    EXPECT_EQ(View::VISIBLE, iv1->getVisibility());
    EXPECT_EQ(View::GONE, iv2->getVisibility());

    flipper->stopFlipping();
    ASSERT_FALSE(flipper->isFlipping());

    detach(flipper);
}

}  // namespace
