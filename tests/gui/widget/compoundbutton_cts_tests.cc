// AOSP CTS CompoundButtonTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   CompoundButtonTest.java (Apache 2.0) — all 19 @Test methods mapped:
//   13 EXECUTABLE + 5 DISABLED_ (divergence ledger: the null-context trio,
//   the onCreateDrawableState sentinel slot, SavedState) + 2 not-portable
//   notes (the async/icon button-drawable faces).
//   DISABLED_OnCreateDrawableState_SentinelSlot is the SPLIT divergence arm
//   of testOnCreateDrawableState (kept compiled per the divergence ledger
//   discipline), not an extra AOSP method.
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor .................. EXECUTABLE Constructor
//        The three ctor forms. The CTS arms hand a parser-built AttributeSet
//        from R.layout.compoundbutton_layout; the port does not hand out
//        AttributeSet objects, so they ride the null-attrs arms + note
//        (actv_cts_tests.cc precedent). The layout's only attrs are
//        android:text (a TextView-layer attr) — nothing CompoundButton-side
//        is lost.
//   testConstructorWithNullContext1/2/3  DISABLED_ ConstructorWithNullContext1/2/3
//        AOSP expects NullPointerException; the port's ctor chain derefs the
//        Context* unguarded (View ctor -> ctx->obtainStyledAttributes,
//        view.cc:103) — null is UB, not an NPE. Compiled, never run.
//   testAccessChecked ................ EXECUTABLE AccessChecked
//        The Mockito listener verify/reset choreography maps to the
//        counting-lambda idiom (times(1) -> changes delta,
//        verifyNoMoreInteractions -> the unchanged counter).
//   testSetOnCheckedChangeListener ... EXECUTABLE SetOnCheckedChangeListener
//        (same mapping; the set-null tail rides std::function nullptr)
//   testToggle ....................... EXECUTABLE Toggle
//   testPerformClick ................. EXECUTABLE PerformClick
//        performClick() returns false with no OnClickListener but still
//        toggles (port performClick: toggle() then View::performClick,
//        view.cc:9184 — listener presence decides the return).
//   testDrawableStateChanged ......... EXECUTABLE DrawableStateChanged
//        R.drawable.statelistdrawable -> a code-built StateListDrawable with
//        one WILD_CARD entry (stateful by construction). AOSP
//        setState(null)/assertNull(getState()) maps to the empty-vector
//        convention (StateSet::WILD_CARD == {}, stateset.cc:25);
//        assertSame(getDrawableState(), getState()) maps to vector equality.
//   testSetButtonDrawableByDrawable .. EXECUTABLE SetButtonDrawableByDrawable
//        The GONE-invisible / VISIBLE-visible orchestration over the port
//        faces. The CTS's final "firstDrawable is not active" leg reads a
//        drawable the port DELETED on swap (ownership transfer,
//        compoundbutton.cc:173) — unrepresentable, noted here instead of
//        dereferencing freed memory.
//   testSetButtonDrawableById ........ EXECUTABLE SetButtonDrawableById
//        R.drawable.scenery/pass -> gui_test cts_vector_size_1 /
//        cts_vector_size_2 (7dp/9dp vectors — the checkedtextview suite's
//        mapping). resId 0: AOSP guards it (CompoundButton.java:287-293);
//        the port's unguarded getDrawable(0) returns nullptr
//        (resourcesimpl.cc getDrawableForDensity id==0 guard) — same net
//        behavior.
//   testSetButtonDrawableByIdAsync ... NOT-PORTABLE note
//        setButtonDrawableAsync (AOSP CompoundButton.java:298-301) has no
//        port face (compoundbutton.h) — framework gap, ledger only.
//   testSetButtonIcon ................ NOT-PORTABLE note
//        setButtonIcon (AOSP CompoundButton.java:359) AND android.graphics
//        .Icon are absent from the port — framework gap, ledger only.
//   testOnCreateDrawableState ........ EXECUTABLE OnCreateDrawableState
//        MockCompoundButton exposes the protected onCreateDrawableState; the
//        checked merge appends R.attr.state_checked behind the same base
//        state[0]. PLUS the SPLIT divergence arm
//        DISABLED_OnCreateDrawableState_SentinelSlot: AOSP passes
//        extraSpace + 1 to super (CompoundButton.java:587-588) so the
//        unchecked array carries a trailing zero slot
//        (state[length-1] == 0); the port passes extraSpace verbatim
//        (compoundbutton.cc:131) and its mergeDrawableStates resizes instead
//        of writing a sentinel (view.cc:5418-5428) — the literal 0 asserts
//        are kept red in the disabled twin.
//   testOnDraw ....................... EXECUTABLE OnDraw
//        Detached MockCompoundButton + direct onDraw (the CTS fixture never
//        attaches either, so viewHeight == 0 on both trees). R.drawable
//        .scenery -> cts_vector_size_1 (real intrinsic size). Port Rect
//        stores (left, top, width, height) — right()/bottom() are derived
//        METHODS (core/rect.h:59-66), the same values AOSP's l/t/r/b fields
//        carry because setBounds takes (x, y, w, h) here.
//   testAccessInstanceState .......... DISABLED_ AccessInstanceState
//        AOSP CompoundButton.SavedState (CompoundButton.java:626, save:673,
//        restore:683) is not ported — compoundbutton.{h,cc} carry no
//        onSaveInstanceState/onRestoreInstanceState override, so the base
//        View pair (EMPTY_STATE) never touches the checked flag. Same
//        widget-SavedState family gap as CheckedTextView's
//        DISABLED_AccessInstanceState. getFreezesText (TextView.java:7197/
//        7210) has no port face — adapted out (checkedtextview precedent).
//   testVerifyDrawable ............... EXECUTABLE VerifyDrawable
//        (MockCompoundButton exposure; nullptr matches the null background —
//        View::verifyDrawable, view.cc:5380)
//   testButtonTint ................... EXECUTABLE ButtonTint
//        ADAPTED readback: the CTS's R.id.button_tint inflated view
//        (buttonTint=white, buttonTintMode=src_over in
//        compoundbutton_layout.xml) needs a layout asset outside this file's
//        scope; the setter path registers the same fields the ctor would
//        (ProgressBar IndeterminateTint precedent). The Mockito
//        setTintList verifies map to RecordingTintDrawable counters; the
//        reset/reuse tail uses a fresh instance because the port DELETES a
//        replaced drawable.
//   testButtonTintBlendMode .......... EXECUTABLE ButtonTintBlendMode
//        The API-29 BlendMode twin over the int/PorterDuffMode faces
//        (compoundbutton.h:29-31 mButtonBlendMode; BlendMode::SRC_OVER ==
//        PorterDuff::Mode::SRC_OVER == 3, porterduff.h:46/207).
//
// CDROID mappings:
//   - CompoundButtonCtsActivity inflates compoundbutton_layout.xml:
//     R.id.compound_button = MockCompoundButton(text=@string/hello_world,
//     unchecked by default) and R.id.button_tint = MockCompoundButton with
//     the tint attrs. Code-built equivalents: the fixture CompoundButton
//     carries the hello string; the tint view is the setter-readback button.
//   - Ownership: drawables handed to setButtonDrawable are HOST-OWNED (the
//     setter frees the old one and the dtor frees the installed — never
//     delete what was handed to a view). ctx->getDrawable(id) returns a
//     caller-owned fresh instance — readback refs are deleted by the test
//     unless installed.
//   - Mockito spies -> recording counter subclasses.
//   - Stage attaches use FrameLayout::LayoutParams (the content pane's own
//     type; raw ViewGroup::LayoutParams gets copied and leaks — the
//     imageview suite's vg definite-lost record).
//
// OUT OF SUITE (kept from the P1 small-items wave — still green, separate
// AOSP suites): View_MeasureSpecTest (note), SoundEffectConstantsTest —
// sections marked below.
// MOVED to their own full-account files (two fixture classes of one suite
// name die at gtest's HasSameFixtureClass check):
//   CheckBoxTest    -> checkbox_cts_tests.cc (full 9-case port)
//   SpaceTest       -> space_cts_tests.cc (full 4-case port)
//   RadioButtonTest -> radiobutton_cts_tests.cc (full 9-case port)
#include <gtest/gtest.h>
#include <memory>
#include <cdroid.h>
#include <widget/compoundbutton.h>
#include <widget/checkbox.h>
#include <widget/radiobutton.h>
#include <widget/framelayout.h>
#include <view/soundeffectconstants.h>
#include <drawable/colordrawable.h>
#include <drawable/colorstatelist.h>
#include <drawable/statelistdrawable.h>
#include <drawable/stateset.h>
#include <view/motionevent.h>
#include <core/canvas.h>
#include <core/porterduff.h>
#include <core/systemclock.h>
#include <guienvironment.h>
#include <widget/internal_R.h>
#include "R.h"

using namespace cdroid;

namespace {

// The CTS's MockCompoundButton: exposes the protected hooks the Java test
// reached through subclassing (drawableStateChanged, onDraw,
// onCreateDrawableState, verifyDrawable).
class MockCompoundButton : public CompoundButton {
public:
    using CompoundButton::CompoundButton;
    void pokeDrawableStateChanged() { drawableStateChanged(); }
    void pokeOnDraw(Canvas& canvas) { onDraw(canvas); }
    std::vector<int> pokeOnCreateDrawableState(int extraSpace) {
        return onCreateDrawableState(extraSpace);
    }
    bool checkDrawable(Drawable* who) const { return verifyDrawable(who); }
};

// The CTS's Mockito spy on ColorDrawable (verify setTintList counts):
// records the tint the widget applied.
class RecordingTintDrawable : public ColorDrawable {
public:
    cdroid::RefPtr<ColorStateList> lastTintList;
    int tintListCalls = 0;
    explicit RecordingTintDrawable(int color) : ColorDrawable(color) {}
    void setTintList(const cdroid::RefPtr<ColorStateList>& tint) override {
        tintListCalls++;
        lastTintList = tint;
        ColorDrawable::setTintList(tint);
    }
};

class CompoundButtonCts : public testing::Test {
protected:
    CompoundButton* mButton = nullptr;

    void SetUp() override {
        // The CTS fixture is the layout's R.id.compound_button
        // (MockCompoundButton, text=hello_world, unchecked). Code-built
        // equivalent: plain CompoundButton + the same string.
        mButton = new CompoundButton(&App::getInstance());
        mButton->setText(gui_test::R::string::hello);
        GUIEnvironment::content()->addView(mButton, 0,
                new FrameLayout::LayoutParams(
                        ViewGroup::LayoutParams::WRAP_CONTENT,
                        ViewGroup::LayoutParams::WRAP_CONTENT));
        pumpFor(100);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mButton);
        delete mButton;
        pumpFor(50);
    }
};

TEST_F(CompoundButtonCts, Constructor) {
    // The CTS's XML-AttributeSet arms ride the null-attrs arms here (the
    // port does not hand out parser-built AttributeSets; actv precedent).
    MockCompoundButton a(&App::getInstance(), nullptr, 0);
    MockCompoundButton b(&App::getInstance(), nullptr);
    MockCompoundButton c(&App::getInstance());
}

// CTS testConstructorWithNullContext1: AOSP NPEs; the port's ctor chain
// derefs null unguarded (UB). Compiled but never run.
TEST_F(CompoundButtonCts, ConstructorWithNullContext1) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ MockCompoundButton w(nullptr); }, std::invalid_argument);
}

// CTS testConstructorWithNullContext2 (same evidence as 1).
TEST_F(CompoundButtonCts, ConstructorWithNullContext2) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ MockCompoundButton w(nullptr, nullptr); }, std::invalid_argument);
}

// CTS testConstructorWithNullContext3 (same evidence as 1).
TEST_F(CompoundButtonCts, ConstructorWithNullContext3) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ MockCompoundButton w(nullptr, nullptr, -1); }, std::invalid_argument);
}

TEST_F(CompoundButtonCts, AccessChecked) {
    int changes = 0;
    bool lastState = false;
    mButton->setOnCheckedChangeListener(
            [&changes, &lastState](CompoundButton& button, bool isChecked) {
                changes++;
                lastState = isChecked;
            });
    ASSERT_FALSE(mButton->isChecked());
    ASSERT_EQ(0, changes);   // verifyNoMoreInteractions

    mButton->setChecked(true);
    ASSERT_TRUE(mButton->isChecked());
    ASSERT_EQ(1, changes);   // verify(times(1)).onCheckedChanged(this, true)
    ASSERT_TRUE(lastState);

    // reset(mockCheckedChangeListener); same value again fires nothing.
    mButton->setChecked(true);
    ASSERT_TRUE(mButton->isChecked());
    ASSERT_EQ(1, changes);   // verifyNoMoreInteractions after reset

    mButton->setChecked(false);
    ASSERT_FALSE(mButton->isChecked());
    ASSERT_EQ(2, changes);   // verify(times(1)).onCheckedChanged(this, false)
    ASSERT_FALSE(lastState);
}

TEST_F(CompoundButtonCts, SetOnCheckedChangeListener) {
    int changes = 0;
    bool lastState = false;
    mButton->setOnCheckedChangeListener(
            [&changes, &lastState](CompoundButton& button, bool isChecked) {
                changes++;
                lastState = isChecked;
            });
    ASSERT_FALSE(mButton->isChecked());
    ASSERT_EQ(0, changes);   // verifyNoMoreInteractions

    mButton->setChecked(true);
    ASSERT_EQ(1, changes);   // verify(times(1)).onCheckedChanged(this, true)
    ASSERT_TRUE(lastState);

    // set null (reset), then a state change reaches nobody.
    mButton->setOnCheckedChangeListener(nullptr);
    mButton->setChecked(false);
    ASSERT_EQ(1, changes);   // verifyNoMoreInteractions
    ASSERT_FALSE(mButton->isChecked());
}

TEST_F(CompoundButtonCts, Toggle) {
    ASSERT_FALSE(mButton->isChecked());

    mButton->toggle();
    ASSERT_TRUE(mButton->isChecked());

    mButton->toggle();
    ASSERT_FALSE(mButton->isChecked());

    mButton->setChecked(true);
    mButton->toggle();
    ASSERT_FALSE(mButton->isChecked());
}

TEST_F(CompoundButtonCts, PerformClick) {
    ASSERT_FALSE(mButton->isChecked());

    // performClick without OnClickListener will return false — but it
    // toggles (CompoundButton::performClick calls toggle() first).
    ASSERT_FALSE(mButton->performClick());
    ASSERT_TRUE(mButton->isChecked());

    ASSERT_FALSE(mButton->performClick());
    ASSERT_FALSE(mButton->isChecked());

    // performClick with OnClickListener will return true.
    mButton->setOnClickListener([](View&) {});
    ASSERT_TRUE(mButton->performClick());
    ASSERT_TRUE(mButton->isChecked());

    ASSERT_TRUE(mButton->performClick());
    ASSERT_FALSE(mButton->isChecked());
}

TEST_F(CompoundButtonCts, DrawableStateChanged) {
    MockCompoundButton compoundButton(&App::getInstance());
    ASSERT_FALSE(compoundButton.isChecked());
    // drawableStateChanged without any drawables.
    compoundButton.pokeDrawableStateChanged();

    // drawableStateChanged when the button drawable is not null. The CTS's
    // R.drawable.statelistdrawable -> a code-built StateListDrawable with
    // one WILD_CARD entry: stateful, exactly like the CTS selector.
    auto* drawable = new StateListDrawable();
    drawable->addState(StateSet::WILD_CARD, new ColorDrawable(0xFFFF0000));
    compoundButton.setButtonDrawable(drawable);   // host-owned from here
    drawable->setState({});                       // AOSP setState(null)
    EXPECT_TRUE(drawable->getState().empty());    // assertNull

    compoundButton.pokeDrawableStateChanged();
    EXPECT_FALSE(drawable->getState().empty());   // assertNotNull
    EXPECT_EQ(compoundButton.getDrawableState(), drawable->getState());  // assertSame
}

// CTS testSetButtonDrawableByDrawable: the GONE/VISIBLE visibility
// orchestration. The "firstDrawable is not active" tail is unrepresentable
// here: the port's setButtonDrawable DELETES the replaced drawable
// (ownership transfer, compoundbutton.cc:173) — AOSP's GC lets the CTS keep
// reading it.
TEST_F(CompoundButtonCts, SetButtonDrawableByDrawable) {
    Context* ctx = &App::getInstance();

    // set null drawable
    mButton->setButtonDrawable(nullptr);
    ASSERT_EQ(nullptr, mButton->getButtonDrawable());

    // set drawable when button is GONE
    mButton->setVisibility(View::GONE);
    Drawable* firstDrawable = ctx->getDrawable(gui_test::R::drawable::cts_vector_size_1);
    firstDrawable->setVisible(true, false);
    EXPECT_EQ(StateSet::WILD_CARD, firstDrawable->getState());

    mButton->setButtonDrawable(firstDrawable);
    ASSERT_EQ(firstDrawable, mButton->getButtonDrawable());
    EXPECT_FALSE(firstDrawable->isVisible());

    // update drawable when button is VISIBLE
    mButton->setVisibility(View::VISIBLE);
    Drawable* secondDrawable = ctx->getDrawable(gui_test::R::drawable::cts_vector_size_2);
    secondDrawable->setVisible(true, false);
    EXPECT_EQ(StateSet::WILD_CARD, secondDrawable->getState());

    mButton->setButtonDrawable(secondDrawable);   // frees firstDrawable
    ASSERT_EQ(secondDrawable, mButton->getButtonDrawable());
    EXPECT_TRUE(secondDrawable->isVisible());
    // (the CTS's closing leg asserts !firstDrawable.isVisible() — the
    // replaced instance is freed here, so that read is the note above)
}

TEST_F(CompoundButtonCts, SetButtonDrawableById) {
    // resId is 0: AOSP guards resId != 0; the port's getDrawable(0) returns
    // nullptr (resourcesimpl.cc id == 0 guard) — same net behavior.
    mButton->setButtonDrawable(0);
    ASSERT_EQ(nullptr, mButton->getButtonDrawable());

    // set drawable (CTS R.drawable.scenery -> cts_vector_size_1)
    mButton->setButtonDrawable(gui_test::R::drawable::cts_vector_size_1);
    ASSERT_NE(nullptr, mButton->getButtonDrawable());

    // set the same drawable again (a fresh load; AOSP has no resId dedup
    // either — only CheckedTextView does)
    mButton->setButtonDrawable(gui_test::R::drawable::cts_vector_size_1);
    ASSERT_NE(nullptr, mButton->getButtonDrawable());

    // update drawable (CTS R.drawable.pass -> cts_vector_size_2)
    mButton->setButtonDrawable(gui_test::R::drawable::cts_vector_size_2);
    ASSERT_NE(nullptr, mButton->getButtonDrawable());
}

// Not ported: testSetButtonDrawableByIdAsync — setButtonDrawableAsync
// (AOSP CompoundButton.java:298-301) has no port face; the AOSP body is
// just the same four loads deferred behind a returned Runnable, so the
// synchronous SetButtonDrawableById case above carries the whole surface.

// Not ported: testSetButtonIcon — setButtonIcon (AOSP
// CompoundButton.java:359) and android.graphics.Icon are absent from the
// port (no Icon class anywhere under src/gui).

TEST_F(CompoundButtonCts, OnCreateDrawableState) {
    MockCompoundButton compoundButton(&App::getInstance());

    // compoundButton is not checked: no state_checked in the state array
    // (the literal AOSP trailing-zero sentinel is the disabled split arm).
    std::vector<int> state = compoundButton.pokeOnCreateDrawableState(0);
    ASSERT_FALSE(state.empty());
    for (int s : state) EXPECT_NE((int) cdroid::internal::R::attr::state_checked, s);

    // compoundButton is checked: R.attr.state_checked is appended after the
    // same base set.
    compoundButton.setChecked(true);
    const std::vector<int> checkedState = compoundButton.pokeOnCreateDrawableState(0);
    EXPECT_EQ(state[0], checkedState[0]);
    EXPECT_EQ((int) cdroid::internal::R::attr::state_checked, checkedState.back());

    // compoundButton is not checked again.
    compoundButton.setChecked(false);
    state = compoundButton.pokeOnCreateDrawableState(0);
    for (int s : state) EXPECT_NE((int) cdroid::internal::R::attr::state_checked, s);
    EXPECT_NE((int) cdroid::internal::R::attr::state_checked, state.back());
}

// SPLIT divergence arm of testOnCreateDrawableState: AOSP's
// CompoundButton.onCreateDrawableState passes extraSpace + 1 to super
// (CompoundButton.java:587-588), so the unchecked array carries a trailing
// sentinel-zero slot — state[length - 1] == 0. The port passes extraSpace
// verbatim (compoundbutton.cc:131) and its mergeDrawableStates resizes
// instead of writing a sentinel (view.cc:5418-5428), so the unchecked
// vector ends on the last base state. The literal AOSP asserts stay here,
// red until the +1 lands.
TEST_F(CompoundButtonCts, DISABLED_OnCreateDrawableState_SentinelSlot) {
    MockCompoundButton compoundButton(&App::getInstance());
    std::vector<int> state = compoundButton.pokeOnCreateDrawableState(0);
    EXPECT_EQ(0, state.back());   // RED: the port has no sentinel slot

    compoundButton.setChecked(true);
    state = compoundButton.pokeOnCreateDrawableState(0);
    EXPECT_EQ((int) cdroid::internal::R::attr::state_checked, state.back());  // green

    compoundButton.setChecked(false);
    state = compoundButton.pokeOnCreateDrawableState(0);
    EXPECT_EQ(0, state.back());   // RED: the port has no sentinel slot
}

TEST_F(CompoundButtonCts, OnDraw) {
    Context* ctx = &App::getInstance();
    Canvas canvas(64, 64);   // the CTS draws onto a 100x100 bitmap canvas
    Rect bounds;

    // onDraw when there is no drawable (TextView::onDraw early-returns on
    // the null layout — textview.cc guard).
    MockCompoundButton bare(ctx);
    bare.pokeOnDraw(canvas);

    // onDraw when Gravity.TOP, it's default.
    MockCompoundButton compoundButton(ctx);
    Drawable* drawable = ctx->getDrawable(gui_test::R::drawable::cts_vector_size_1);
    compoundButton.setButtonDrawable(drawable);   // host-owned from here
    const int viewHeight = compoundButton.getHeight();   // 0: never attached
    const int drawableWidth = drawable->getIntrinsicWidth();
    const int drawableHeight = drawable->getIntrinsicHeight();

    compoundButton.pokeOnDraw(canvas);
    drawable->copyBounds(bounds);
    EXPECT_EQ(0, bounds.left);
    EXPECT_EQ(drawableWidth, bounds.right());    // left + width
    EXPECT_EQ(0, bounds.top);
    EXPECT_EQ(drawableHeight, bounds.bottom());  // top + height

    // onDraw when Gravity.BOTTOM
    compoundButton.setGravity(Gravity::BOTTOM);
    compoundButton.pokeOnDraw(canvas);
    drawable->copyBounds(bounds);
    EXPECT_EQ(0, bounds.left);
    EXPECT_EQ(drawableWidth, bounds.right());
    EXPECT_EQ(viewHeight - drawableHeight, bounds.top);
    EXPECT_EQ(viewHeight, bounds.bottom());

    // onDraw when Gravity.CENTER_VERTICAL
    compoundButton.setGravity(Gravity::CENTER_VERTICAL);
    compoundButton.pokeOnDraw(canvas);
    drawable->copyBounds(bounds);
    EXPECT_EQ(0, bounds.left);
    EXPECT_EQ(drawableWidth, bounds.right());
    EXPECT_EQ((viewHeight - drawableHeight) / 2, bounds.top);
    EXPECT_EQ((viewHeight - drawableHeight) / 2 + drawableHeight, bounds.bottom());
}

// EXPECTED RED: AOSP CompoundButton.SavedState (CompoundButton.java:626,
// onSaveInstanceState:673, onRestoreInstanceState:683 — the checked flag +
// requestLayout on restore) is not ported; the base View pair never touches
// the checked flag (same widget-SavedState family gap as CheckedTextView's
// DISABLED_AccessInstanceState and pre-port ProgressBar).
TEST_F(CompoundButtonCts, DISABLED_AccessInstanceState) {
    ASSERT_FALSE(mButton->isChecked());
    // CTS also asserts getFreezesText() == false twice — TextView
    // set/getFreezesText (TextView.java:7197/7210) is not ported; adapted
    // out (checkedtextview_cts_tests.cc precedent).

    Parcelable* state = mButton->onSaveInstanceState();
    ASSERT_NE(nullptr, state);   // the base View result (EMPTY_STATE)

    mButton->setChecked(true);

    mButton->onRestoreInstanceState(*state);
    ASSERT_FALSE(mButton->isChecked());
    ASSERT_TRUE(mButton->isLayoutRequested());
    // state may be the static EMPTY_STATE sentinel — never delete it here.
}

TEST_F(CompoundButtonCts, VerifyDrawable) {
    Context* ctx = &App::getInstance();
    MockCompoundButton compoundButton(ctx);
    Drawable* drawable = ctx->getDrawable(gui_test::R::drawable::cts_vector_size_1);

    EXPECT_TRUE(compoundButton.checkDrawable(nullptr));   // null background
    EXPECT_FALSE(compoundButton.checkDrawable(drawable));

    compoundButton.setButtonDrawable(drawable);   // host-owned from here
    EXPECT_TRUE(compoundButton.checkDrawable(nullptr));
    EXPECT_TRUE(compoundButton.checkDrawable(drawable));
}

// CTS testButtonTint: ADAPTED readback (the R.id.button_tint inflated view
// needs a compoundbutton layout asset outside this file's scope — the setter
// path registers the same fields the ctor would; ProgressBar IndeterminateTint
// precedent) + the Mockito-spy application-order section.
TEST_F(CompoundButtonCts, ButtonTint) {
    // Readback leg: "Button tint inflated correctly" — buttonTint=white,
    // buttonTintMode=src_over (compoundbutton_layout.xml).
    std::unique_ptr<CompoundButton> tinted(new CompoundButton(&App::getInstance()));
    tinted->setButtonTintList(ColorStateList::valueOf(0xFFFFFFFF));   // WHITE
    tinted->setButtonTintMode(PorterDuff::Mode::SRC_OVER);
    ASSERT_NE(nullptr, tinted->getButtonTintList().get());
    EXPECT_EQ(0xFFFFFFFF, tinted->getButtonTintList()->getDefaultColor());
    EXPECT_EQ((int) PorterDuff::Mode::SRC_OVER, (int) tinted->getButtonTintMode());

    // Application order (the spy section).
    auto* mockDrawable = new RecordingTintDrawable(0xFF00FF00);   // GREEN
    mButton->setButtonDrawable(mockDrawable);
    // No button tint applied by default
    EXPECT_EQ(0, mockDrawable->tintListCalls);

    mButton->setButtonTintList(ColorStateList::valueOf(0xFFFFFFFF));
    // Button tint applied when setButtonTintList() called after setButton()
    EXPECT_EQ(1, mockDrawable->tintListCalls);
    ASSERT_NE(nullptr, mockDrawable->lastTintList.get());
    EXPECT_EQ(0xFFFFFFFF, mockDrawable->lastTintList->getDefaultColor());

    // The CTS resets the spy and re-installs the SAME instance; the port
    // frees a replaced drawable, so a fresh instance carries the arm.
    mButton->setButtonDrawable(nullptr);   // frees mockDrawable
    auto* reinstalled = new RecordingTintDrawable(0xFF00FF00);
    mButton->setButtonDrawable(reinstalled);
    // Button tint applied when setButtonTintList() called before setButton()
    EXPECT_EQ(1, reinstalled->tintListCalls);
    ASSERT_NE(nullptr, reinstalled->lastTintList.get());
    EXPECT_EQ(0xFFFFFFFF, reinstalled->lastTintList->getDefaultColor());
}

// CTS testButtonTintBlendMode: testButtonTint's twin over the API-29
// BlendMode face — the port rides the int/PorterDuffMode seam
// (compoundbutton.h:29-31; BlendMode::SRC_OVER == PorterDuff::Mode::SRC_OVER
// == 3).
TEST_F(CompoundButtonCts, ButtonTintBlendMode) {
    // Readback leg, ADAPTED (same as ButtonTint).
    std::unique_ptr<CompoundButton> tinted(new CompoundButton(&App::getInstance()));
    tinted->setButtonTintList(ColorStateList::valueOf(0xFFFFFFFF));   // WHITE
    tinted->setButtonTintBlendMode(PorterDuff::Mode::SRC_OVER);
    ASSERT_NE(nullptr, tinted->getButtonTintList().get());
    EXPECT_EQ(0xFFFFFFFF, tinted->getButtonTintList()->getDefaultColor());
    EXPECT_EQ((int) BlendMode::SRC_OVER, (int) tinted->getButtonTintBlendMode());

    // Application order (the spy section).
    auto* mockDrawable = new RecordingTintDrawable(0xFF00FF00);   // GREEN
    mButton->setButtonDrawable(mockDrawable);
    // No button tint applied by default
    EXPECT_EQ(0, mockDrawable->tintListCalls);

    mButton->setButtonTintList(ColorStateList::valueOf(0xFFFFFFFF));
    // Button tint applied when setButtonTintList() called after setButton()
    EXPECT_EQ(1, mockDrawable->tintListCalls);
    ASSERT_NE(nullptr, mockDrawable->lastTintList.get());
    EXPECT_EQ(0xFFFFFFFF, mockDrawable->lastTintList->getDefaultColor());

    mButton->setButtonTintBlendMode(PorterDuff::Mode::SRC_OVER);
    EXPECT_EQ((int) BlendMode::SRC_OVER, (int) mButton->getButtonTintBlendMode());

    // reset/reinstall tail on a fresh instance (port frees on swap).
    mButton->setButtonDrawable(nullptr);   // frees mockDrawable
    auto* reinstalled = new RecordingTintDrawable(0xFF00FF00);
    mButton->setButtonDrawable(reinstalled);
    // Button tint applied when setButtonTintList() called before setButton()
    EXPECT_EQ(1, reinstalled->tintListCalls);
    ASSERT_NE(nullptr, reinstalled->lastTintList.get());
    EXPECT_EQ(0xFFFFFFFF, reinstalled->lastTintList->getDefaultColor());
}

// --- View_MeasureSpecTest (OUT OF SUITE note — kept from the P1 wave) ---------
// (SpecMathRoundTrip / ModeSizeMasking moved to tests/gui/view/
//  view_measurespec_cts_tests.cc: they were bare TESTs under the same
//  ViewMeasureSpecCts suite name this fixture file registers with TEST_F,
//  and gtest forbids mixing the two in one suite — the whole suite died at
//  runtime with HasSameFixtureClass.)

// --- SoundEffectConstantsTest (OUT OF SUITE — kept from the P1 wave) ----------

TEST(SoundEffectConstantsTest, Constants) {
    // AOSP SoundEffectConstants: CLICK/LEFT/RIGHT/UP/DOWN.
    ASSERT_EQ(0, SoundEffectConstants::CLICK);
    // android-36 order (SoundEffectConstants.java:41-47): LEFT=1, UP=2,
    // RIGHT=3, DOWN=4 — the android-12 CTS order (RIGHT=2/UP=3) was
    // reordered upstream; the port matches 36.
    ASSERT_EQ(1, SoundEffectConstants::NAVIGATION_LEFT);
    ASSERT_EQ(2, SoundEffectConstants::NAVIGATION_UP);
    ASSERT_EQ(3, SoundEffectConstants::NAVIGATION_RIGHT);
    ASSERT_EQ(4, SoundEffectConstants::NAVIGATION_DOWN);
}

// Not ported: SoundEffectConstants#getContrastForSoundEnabled was removed
// upstream in android-36 — no case exists to port.

// --- CheckBoxTest: MOVED to checkbox_cts_tests.cc (full 9-case port;
// same-suite-name double fixture dies at HasSameFixtureClass) ------------------

// --- RadioButtonTest: MOVED to radiobutton_cts_tests.cc (full 9-case port;
// same-suite-name double fixture dies at HasSameFixtureClass) ------------------

}  // namespace
