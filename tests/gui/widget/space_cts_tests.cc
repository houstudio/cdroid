// AOSP CTS SpaceTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   SpaceTest.java (Apache 2.0) — 4 @Test methods, all EXECUTABLE.
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor ........ EXECUTABLE Constructor
//        Three of the four AOSP ctor arms: (ctx), (ctx, null),
//        (ctx, null, 0). The 4th AOSP arm — (ctx, null, 0,
//        android.R.style.Widget) — rides Space(Context, AttributeSet,
//        int defStyleAttr, int defStyleRes), the AOSP MASTER ctor
//        (android-36 Space.java:32-37; the 1/2/3-arg forms all funnel
//        into it, :42-59). The port's Space stops at the 3-arg form
//        (space.h:30-32) and funnels 1-arg -> 2-arg -> 3-arg -> View's
//        3-arg ctor (space.cc:23-29) — no 4-arg face exists to call, so
//        the arm does not compile against the port. FRAMEWORK GAP (see
//        below); not a DISABLED case (a disabled case still has to
//        compile) and not a null-Context arm (AOSP passes the activity).
//   testInvisibleDefault ... EXECUTABLE InvisibleDefault
//        The port forces INVISIBLE in its 3-arg master (space.cc:30-32)
//        where AOSP does it in the 4-arg master (Space.java:34-36) —
//        equivalent behavior for every ctor form the port exposes.
//   testDrawNothing ........ EXECUTABLE DrawNothing
//        Bitmap.createBitmap(200,200,ARGB_8888) + new Canvas(bitmap) ->
//        Canvas(200, 200) (an ARGB32 GFX-backed target, core/canvas.cc
//        :37-43); `Bitmap expected = bitmap.copy(...)` -> a pre-draw
//        byte snapshot of the canvas target; WidgetTestUtils.assertEquals
//        (expected, bitmap) -> memcmp over the full stride*height buffer.
//        Space::draw is the EMPTY override (space.cc:35-36 == AOSP
//        Space.java:66-68), so nothing — not even a background — may
//        touch the canvas.
//   testMeasureSpecs ....... EXECUTABLE MeasureSpecs
//        Verbatim over View::MeasureSpec; Space::onMeasure ->
//        getDefaultSize2 (space.cc:38-60 == AOSP Space.java:75-99:
//        UNSPECIFIED -> suggested minimum, AT_MOST -> min(suggested,
//        specSize), EXACTLY -> specSize).
//
// FRAMEWORK GAPS (reported, not fixed — never edit src/gui here):
//   1. Space has no 4-arg (defStyleRes) ctor: src/gui/widget/space.h:30-32
//      declares Space(Context*), Space(Context*, const AttributeSet*),
//      Space(Context*, const AttributeSet*, int) only; space.cc:23-29
//      delegates the funnel into View's 3-arg ctor. AOSP android-36
//      android/widget/Space.java:32-37 makes the 4-arg form the master
//      ctor (View itself carries the 4-arg face, view.h:980). Blocks the
//      4th testConstructor arm.
//
// CDROID mappings:
//   - The CTS @Before builds Space(mActivity) and NEVER attaches it: all
//     four cases drive the unattached view (direct measure/layout/draw),
//     so the fixture keeps the ACTV/ProgressBar stage machinery out — no
//     addView, no geometry, no focus pumping would be exercised. TearDown
//     deletes mSpace and pumps once to drain anything requestLayout may
//     have posted.
//   - Out-of-suite history: the P1 wave carried an embedded SpaceCts
//     block (Constructor / InvisibleDefault / MeasureSpecs) inside
//     compoundbutton_cts_tests.cc. Keeping it beside THIS file is NOT
//     tolerable: gtest requires every test of one suite to share one
//     fixture class (Test::HasSameFixtureClass, gtest.cc:2505-2507 — a
//     suite mixing two fixture classes reports failures), and two
//     anonymous-namespace SpaceCts classes in two TUs are distinct
//     types with distinct TypeIds. The embedded block is therefore
//     retired in the current tree (compoundbutton_cts_tests.cc now
//     points its header here); no duplicate remains.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/space.h>
#include <core/canvas.h>
#include <cairomm/surface.h>
#include <guienvironment.h>
#include <cstring>
#include <vector>

using namespace cdroid;

namespace {

class SpaceCts : public testing::Test {
protected:
    // The CTS activity context; App is the process-wide Context here.
    Context* mActivity = &App::getInstance();
    Space* mSpace = nullptr;

    void SetUp() override { mSpace = new Space(mActivity); }
    void TearDown() override {
        delete mSpace;
        mSpace = nullptr;
        pumpFor(50);
    }
};

TEST_F(SpaceCts, Constructor) {
    // AOSP arms 1-3. The 4th arm (ctx, null, 0, android.R.style.Widget)
    // is the ledger'd framework gap — the port exposes no 4-arg Space
    // ctor to call.
    Space a(mActivity);
    Space b(mActivity, nullptr);
    Space c(mActivity, nullptr, 0);
}

TEST_F(SpaceCts, InvisibleDefault) {
    ASSERT_EQ(View::INVISIBLE, mSpace->getVisibility());
}

TEST_F(SpaceCts, DrawNothing) {
    // Bitmap.createBitmap(200, 200, Bitmap.Config.ARGB_8888) +
    // new Canvas(bitmap): an ARGB32 canvas over its own GFX surface.
    Canvas canvas(200, 200);
    auto bitmap = std::dynamic_pointer_cast<Cairo::ImageSurface>(canvas.get_target());
    ASSERT_NE(nullptr, bitmap.get());
    ASSERT_EQ(200, bitmap->get_width());
    ASSERT_EQ(200, bitmap->get_height());

    // Bitmap expected = bitmap.copy(Bitmap.Config.ARGB_8888, false):
    // the pre-draw snapshot of every target byte.
    const size_t bytes = (size_t)bitmap->get_height() * bitmap->get_stride();
    std::vector<unsigned char> expected(bitmap->get_data(), bitmap->get_data() + bytes);

    // The CTS passes raw ints (100, 100): mode UNSPECIFIED (== 0), size 100.
    mSpace->measure(100, 100);
    // AOSP View.layout(l, t, r, b); the port's layout(l, t, w, h) — with
    // (0, 0, 100, 100) both readings frame the same 100x100 at (0, 0), so
    // the CTS numbers are used verbatim.
    mSpace->layout(0, 0, 100, 100);
    mSpace->draw(canvas);

    // WidgetTestUtils.assertEquals(expected, bitmap): the empty draw
    // override must have left every byte untouched.
    EXPECT_EQ(0, std::memcmp(expected.data(), bitmap->get_data(), bytes));
}

TEST_F(SpaceCts, MeasureSpecs) {
    mSpace->setMinimumWidth(100);
    mSpace->setMinimumHeight(100);

    mSpace->measure(View::MeasureSpec::UNSPECIFIED, View::MeasureSpec::UNSPECIFIED);
    ASSERT_EQ(100, mSpace->getMeasuredWidth());
    ASSERT_EQ(100, mSpace->getMeasuredHeight());

    mSpace->measure(200 | View::MeasureSpec::AT_MOST, 200 | View::MeasureSpec::AT_MOST);
    ASSERT_EQ(100, mSpace->getMeasuredWidth());
    ASSERT_EQ(100, mSpace->getMeasuredHeight());

    mSpace->measure(200 | View::MeasureSpec::EXACTLY, 200 | View::MeasureSpec::EXACTLY);
    ASSERT_EQ(200, mSpace->getMeasuredWidth());
    ASSERT_EQ(200, mSpace->getMeasuredHeight());
}

}  // namespace
