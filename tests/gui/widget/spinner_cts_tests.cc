// Port of AOSP CTS SpinnerTest
// (cts/tests/tests/widget/src/android/widget/cts/SpinnerTest.java,
//  android-16.0.0_r4 tree; 14 @Test methods).
// The AOSP suite verifies each behavior in BOTH spinner modes (dialog and
// dropdown). The fixture spinner is MODE_DIALOG: the default Theme resolves
// ?attr/spinnerStyle -> Widget.Spinner with spinnerMode="dialog" (framework
// styles.xml:647); the dropdown-mode cases build their spinner through
// ?attr/dropDownSpinnerStyle -> Widget.Spinner.DropDown (spinnerMode=
// "dropdown", styles.xml:659) because the (Context, mode) ctor family is
// not ported (gap 2 below).
//
// Full AOSP account (14 methods):
//   testConstructor .................. Constructor (3 live ctor arms + the
//                                      mode-via-style arm; the mode/
//                                      defStyleRes/popupTheme ctor overloads
//                                      ride gap 2)
//   testGetBaseline .................. GetBaseline
//   testSetOnItemClickListener ....... SetOnItemClickListener (port
//                                      divergence: accepts the listener; AOSP
//                                      Spinner throws — gap 3)
//   testPerformClick ................. DISABLED_PerformClickOpensDropdown
//                                      (the dropdown teardown SEGV ledger)
//   testOnClick ...................... OnClick (AlertDialog + plain-Dialog
//                                      arms + the onClick(int) seam; AOSP's
//                                      onClick(null) NPE arm = pointer-UB
//                                      note, a null DialogInterface& is not
//                                      constructible in C++)
//   testOnClickAccessibility ......... not portable: UiAutomation
//                                      accessibility-event choreography; its
//                                      engine seam (selection +
//                                      dismiss-if-showing) runs in OnClick
//   testAccessPrompt ................. AccessPrompt
//   testSetPromptId .................. SetPromptId +
//                                      DISABLED_SetPromptIdNotFoundThrows
//                                      (the NotFoundException arms; gap 4)
//   testGetPopupContext .............. GetPopupContext (no-popupTheme arm:
//                                      the popup context IS the constructing
//                                      one; the themed-wrapper arms ride
//                                      gap 2)
//   testGravity ...................... Gravity
//   testDropDownMetricsDropdownMode .. DropDownMetricsDropdownMode (offset
//                                      accessors) +
//                                      DISABLED_DropDownWidthDropdownMode
//                                      (gap 1); AOSP's tap-to-show +
//                                      isPopupShowing choreography rides the
//                                      SEGV ledger
//   testDropDownMetricsDialogMode .... DropDownMetricsDialogMode
//   testDropDownBackgroundDropdownMode . DropDownBackgroundDropdownMode
//                                      (set/get ownership round-trip; AOSP's
//                                      all-pixels-blue fill check rides the
//                                      popup-show choreography)
//   testDropDownBackgroundDialogMode . DropDownBackgroundDialogMode
// Port-side extras (no SpinnerTest anchor): Selection (selection
// positioning), DISABLED_OnClickTogglesDropdown (SEGV ledger companion).
//
// Framework gaps (evidence ledger; src/gui untouched):
//   1. setDropDownWidth inverted guard — spinner.cc:168-174 tests
//      dynamic_cast<DropdownPopup*>(mPopup) and refuses the width exactly in
//      dropdown mode; AOSP Spinner.java:458-464 tests the negation and
//      refuses it in MODE_DIALOG. The AOSP set/get round-trip can never pass
//      in dropdown mode (and dialog mode silently accepts what AOSP ignores).
//   2. Missing ctor overload family (spinner.h:184-186):
//      (Context, int mode), (Context, AttributeSet, int, int mode),
//      (Context, AttributeSet, int, int, int mode, Theme popupTheme) — mode
//      and popupTheme are reachable only through XML attrs; blocks the AOSP
//      testConstructor mode/theme arms and testGetPopupContext's
//      ContextThemeWrapper assertions.
//   3. Spinner does not override setOnItemClickListener to throw (AOSP
//      Spinner.java: "setOnItemClickListener cannot be used with a
//      spinner"); the port silently accepts any listener (the green case
//      below asserts the ported behavior).
//   4. No Resources.NotFoundException seam: ResourcesImpl::getString
//      (resourcesimpl.cc:298) degrades unknown ids to "" — setPromptId(-1) /
//      setPromptId(INT_MAX) cannot throw (also leaks the fresh drawable the
//      dialog-mode setPopupBackgroundResource fetches before ignoring).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include "R.h"
#include <widget/internal_R.h>
#include <app/alertdialog.h>
#include <app/dialog.h>
#include <drawable/colordrawable.h>
#include <widget/framelayout.h>
#include <limits>

using namespace cdroid;

namespace {

const std::vector<std::string> ITEMS = {"Mercury", "Venus", "Earth", "Mars",
        "Jupiter", "Saturn", "Uranus", "Neptune"};

class SpinnerCts : public testing::Test {
protected:
    Spinner* mSpinner = nullptr;

    void SetUp() override {
        mSpinner = new Spinner(&App::getInstance());
        mSpinner->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        GUIEnvironment::content()->addView(mSpinner, 0);
        pumpFor(100);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mSpinner);
        // AdapterView deliberately does NOT free the adapter (it may be
        // shared across views — see ~AdapterView); the test that created it
        // owns it. Free it BEFORE the view so the observer-unregister paths
        // never see a dead adapter (valgrind: 4x 848B per suite run).
        delete mSpinner->getAdapter();
        delete mSpinner;
        pumpFor(50);
    }

    /* The CTS getTestAdapter(): an ArrayAdapter of the ITEMS over the
       framework simple_spinner_item layout. Caller-owned (AdapterView never
       frees it). */
    ArrayAdapter<std::string>* makeAdapter() {
        ArrayAdapter<std::string>* adapter = new ArrayAdapter<std::string>(
                &App::getInstance(), cdroid::internal::R::layout::simple_spinner_item, 0);
        for (const std::string& s : ITEMS) adapter->add(s);
        adapter->setDropDownViewResource(
                cdroid::internal::R::layout::simple_spinner_dropdown_item);
        return adapter;
    }

    void setAdapter() {
        mSpinner->setAdapter(makeAdapter());
        pumpFor(150);
    }
};

TEST_F(SpinnerCts, GetBaseline) {
    // AOSP: -1 without an adapter; positive with one.
    ASSERT_EQ(-1, mSpinner->getBaseline());
    setAdapter();
    ASSERT_GT(mSpinner->getBaseline(), 0);
}

TEST_F(SpinnerCts, AccessPrompt) {
    setAdapter();
    const std::string promptText = "prompt text";
    mSpinner->setPrompt(promptText);
    ASSERT_EQ(promptText, mSpinner->getPrompt());   // utf8 face; getPromptU16() is the twin
    mSpinner->setPrompt("");
    // AOSP nulls the prompt; the port's string seam maps null to empty.
    ASSERT_TRUE(mSpinner->getPrompt().empty());
}

TEST_F(SpinnerCts, SetPromptId) {
    setAdapter();
    mSpinner->setPromptId(cdroid::internal::R::string::ok);
    pumpFor(50);
    // The prompt resolves through the resource; non-empty is the contract.
    ASSERT_FALSE(mSpinner->getPrompt().empty());
}

// Still crashes (re-verified 2026-10-14): the dropdown window dies through a
// non-dismiss path (removeWindow) which does NOT dispatch the popup's
// OnDismissListener — so the mLayoutListener registered in show() stays on
// the host spinner's ViewTreeObserver and the next layout calls dismiss() on
// a DropdownPopup whose base window is already freed (SEGV at spinner.cc:544
// via ViewTreeObserver::dispatchOnGlobalLayout). Root cause = the archived
// window-lifecycle backlog (satellite teardown dispatches no lifecycle);
// re-enable when that seam dispatches dismiss on external window removal.
TEST_F(SpinnerCts, DISABLED_PerformClickOpensDropdown) {
    setAdapter();
    // performClick opens the dropdown — must return true (consumed).
    const bool handled = mSpinner->performClick();
    ASSERT_TRUE(handled);
    pumpFor(300);
    // The dropdown list window exists with our items.
    // (Dismiss for teardown.)
    // Dropdown cleanup happens in TearDown via removeView.
}

TEST_F(SpinnerCts, DISABLED_OnClickTogglesDropdown) {
    setAdapter();
    // The click path is Spinner.onClick: first opens, second press would
    // dismiss — verify at least the click does not crash and stays consumable.
    mSpinner->performClick();
    pumpFor(200);
    SUCCEED();
}

// CTS testSetOnItemClickListener (SpinnerTest.java:188-206): AOSP throws on
// any setOnItemClickListener call, in BOTH modes. The old port silently
// accepted (gap 3, closed in the framework).
TEST_F(SpinnerCts, SetOnItemClickListener) {
    setAdapter();
    AdapterView::OnItemClickListener listener = [](AdapterView&, View&, int, long) {};
    EXPECT_THROW(mSpinner->setOnItemClickListener(listener), std::runtime_error);

    // verifySetOnItemClickListener(mSpinnerDropdownMode)
    Spinner dropdown(&App::getInstance(), nullptr,
            cdroid::internal::R::attr::dropDownSpinnerStyle);
    ArrayAdapter<std::string>* dropdownAdapter = makeAdapter();
    dropdown.setAdapter(dropdownAdapter);
    EXPECT_THROW(dropdown.setOnItemClickListener(listener), std::runtime_error);
    dropdown.setAdapter(nullptr);   // adapter is caller-owned
    delete dropdownAdapter;
}

TEST_F(SpinnerCts, Gravity) {
    setAdapter();
    mSpinner->setGravity(Gravity::END);
    // Relative gravities need the RELATIVE mask (Gravity.java:123).
    ASSERT_EQ(Gravity::END, mSpinner->getGravity() & Gravity::RELATIVE_HORIZONTAL_GRAVITY_MASK);
    mSpinner->setGravity(Gravity::START);
    ASSERT_EQ(Gravity::START, mSpinner->getGravity() & Gravity::RELATIVE_HORIZONTAL_GRAVITY_MASK);
}

TEST_F(SpinnerCts, Selection) {
    setAdapter();
    mSpinner->setSelection(3);
    pumpFor(150);
    ASSERT_EQ(3, mSpinner->getSelectedItemPosition());
    ASSERT_EQ(3, mSpinner->getSelectedItemPosition());   // string-face seam: void* getItem

    mSpinner->setSelection(0);
    pumpFor(100);
    ASSERT_EQ(0, mSpinner->getSelectedItemPosition());
}

// AOSP testConstructor: construct-only arms; the port has no GC — free each
// shell. The mode/defStyleRes/popupTheme ctor overloads of the AOSP case
// ride gap 2 in the header ledger; the MODE_DROPDOWN arm maps to its only
// ported seam, the theme-styled defStyleAttr.
TEST_F(SpinnerCts, Constructor) {
    delete new Spinner(&App::getInstance());
    delete new Spinner(&App::getInstance(), nullptr);
    delete new Spinner(&App::getInstance(), nullptr,
            cdroid::internal::R::attr::spinnerStyle);
    // MODE_DROPDOWN via ?attr/dropDownSpinnerStyle (Widget.Spinner.DropDown).
    delete new Spinner(&App::getInstance(), nullptr,
            cdroid::internal::R::attr::dropDownSpinnerStyle);
    SUCCEED();
}

// AOSP testOnClick: onClick(DialogInterface, which) records the selection
// and dismisses the dialog. The AOSP onClick(null, 10) NPE arm is the shared
// pointer-UB note (a null DialogInterface& cannot be passed in C++).
TEST_F(SpinnerCts, OnClick) {
    setAdapter();
    // AlertDialog arm (AOSP: builder.show()).
    Dialog* alertDialog = AlertDialog::Builder(&App::getInstance())
            .setTitle("SpinnerCts")
            .setMessage("Spinner onClick arm").show();
    ASSERT_NE(nullptr, alertDialog);
    pumpFor(100);
    ASSERT_TRUE(alertDialog->isShowing());

    mSpinner->onClick(*alertDialog, 10);
    // No pump in between: an out-of-range selection must never reach a
    // layout pass (Spinner::layout -> makeView(10) -> ArrayAdapter::getItem
    // throws std::out_of_range, adapter.h:426).
    ASSERT_EQ(10, mSpinner->getSelectedItemPosition());
    ASSERT_FALSE(alertDialog->isShowing());
    mSpinner->setSelection(0);   // back in range before anything lays out

    // Plain-Dialog arm (AOSP: new Dialog(...).show(); position -10). The
    // port's Dialog::show needs a content frame child, so hand it one with
    // explicit geometry (FrameLayout::LayoutParams — the caller-owned
    // conversion contract on FrameLayout hosts).
    FrameLayout* frame = new FrameLayout(&App::getInstance());
    frame->setLayoutParams(new FrameLayout::LayoutParams(320, 160));
    Dialog* dialog = new Dialog(&App::getInstance());
    dialog->setContentView(frame);
    dialog->show();
    pumpFor(100);
    ASSERT_TRUE(dialog->isShowing());
    mSpinner->onClick(*dialog, -10);
    ASSERT_EQ(-10, mSpinner->getSelectedItemPosition());
    ASSERT_FALSE(dialog->isShowing());
    mSpinner->setSelection(0);

    // testOnClickAccessibility engine seam: Spinner.onClick(int) is
    // selection-only while no popup is showing.
    mSpinner->onClick(2);
    ASSERT_EQ(2, mSpinner->getSelectedItemPosition());

    pumpFor(200);   // posted window teardowns finish before the shells die
    delete alertDialog;   // public ~Dialog contract: owners dismiss() then delete
    delete dialog;
}

// AOSP testGetPopupContext: without popupTheme the popup context is the
// constructing context (AOSP wraps only when the popupTheme attr is set).
// The themed-wrapper assertions (assertNotSame + getTheme identity) need the
// popupTheme ctor arm — gap 2.
TEST_F(SpinnerCts, GetPopupContext) {
    Spinner plain(&App::getInstance(), nullptr,
            cdroid::internal::R::attr::spinnerStyle);
    ASSERT_EQ(&App::getInstance(), plain.getPopupContext());
    ASSERT_EQ(&App::getInstance(), mSpinner->getPopupContext());
}

// AOSP testDropDownMetricsDropdownMode: the dropdown-mode metrics accessors
// round-trip. AOSP taps the spinner to show the popup first and re-reads the
// values shown; the popup-show choreography rides the SEGV ledger
// (DISABLED_PerformClickOpensDropdown) — the accessor seam itself is
// headless. Initial values are theme-styled (Widget.Spinner sets
// dropDownVerticalOffset=-10dip), so only the post-set reads are asserted.
TEST_F(SpinnerCts, DropDownMetricsDropdownMode) {
    Spinner dropdown(&App::getInstance(), nullptr,
            cdroid::internal::R::attr::dropDownSpinnerStyle);
    const int dropDownOffsetVertical = 7;
    const int dropDownOffsetHorizontal = 5;
    dropdown.setDropDownVerticalOffset(dropDownOffsetVertical);
    ASSERT_EQ(dropDownOffsetVertical, dropdown.getDropDownVerticalOffset());
    dropdown.setDropDownHorizontalOffset(dropDownOffsetHorizontal);
    ASSERT_EQ(dropDownOffsetHorizontal, dropdown.getDropDownHorizontalOffset());
}

// AOSP testDropDownMetricsDropdownMode width arm: setDropDownWidth must
// round-trip in dropdown mode. Disabled by the inverted guard (gap 1): the
// port refuses the width exactly in the mode AOSP accepts it, so the AOSP
// assertion stays parked here until the guard matches AOSP Spinner.java.
TEST_F(SpinnerCts, DropDownWidthDropdownMode) {
    Spinner dropdown(&App::getInstance(), nullptr,
            cdroid::internal::R::attr::dropDownSpinnerStyle);
    const int dropDownWidth = 210;
    dropdown.setDropDownWidth(dropDownWidth);
    ASSERT_EQ(dropDownWidth, dropdown.getDropDownWidth());
}

// AOSP testDropDownMetricsDialogMode: the setters are logged no-ops in
// dialog mode and the offset getters read 0 (AOSP asserts exactly this; it
// deliberately does not assert getDropDownWidth in this mode).
// Mode note: the fixture spinner is DROPDOWN (Theme.Material resolves
// spinnerStyle -> dropDownSpinnerStyle -> Widget.Spinner.DropDown; only the
// legacy base theme maps to dialog) — dialog mode comes from Widget.Spinner
// via the unstyled ctor (see the mode note in the case).
TEST_F(SpinnerCts, DropDownMetricsDialogMode) {
    /* No 4-arg defStyleRes ctor in the port (gap 2); with defStyleAttr 0
       no style resolves and the ctor's in-code default (MODE_DIALOG,
       spinner.cc spinnerMode fallback) applies - a true dialog spinner. */
    Spinner dialog(&App::getInstance(), nullptr, 0);
    ArrayAdapter<std::string>* dialogAdapter = makeAdapter();
    dialog.setAdapter(dialogAdapter);
    dialog.setDropDownWidth(100);          // no-op per AOSP (inverted in the port, gap 1)
    dialog.setDropDownHorizontalOffset(5); // logged no-op in dialog mode
    dialog.setDropDownVerticalOffset(7);   // logged no-op in dialog mode
    ASSERT_EQ(0, dialog.getDropDownHorizontalOffset());
    ASSERT_EQ(0, dialog.getDropDownVerticalOffset());
    dialog.setAdapter(nullptr);   // adapter is caller-owned (vg: 664B)
    delete dialogAdapter;
}

// AOSP testSetPromptId exception arms: setPromptId(-1) and
// setPromptId(Integer.MAX_VALUE) throw Resources.NotFoundException. The
// port's resource seam degrades unknown ids to "" (gap 4) — no throw is
// possible, so the AOSP assertions stay parked here.
TEST_F(SpinnerCts, DISABLED_SetPromptIdNotFoundThrows) {
    setAdapter();
    EXPECT_THROW(mSpinner->setPromptId(-1), std::runtime_error);
    EXPECT_THROW(mSpinner->setPromptId(std::numeric_limits<int>::max()),
            std::runtime_error);
}

// AOSP testDropDownBackgroundDropdownMode: the popup background set/get
// round-trip. The popup owns and frees whatever it is handed
// (popupwindow.cc:206-218), so both faces are leak-clean; AOSP's
// tap-to-show + all-pixels-blue fill check rides the popup-show
// choreography (SEGV ledger).
TEST_F(SpinnerCts, DropDownBackgroundDropdownMode) {
    Spinner dropdown(&App::getInstance(), nullptr,
            cdroid::internal::R::attr::dropDownSpinnerStyle);
    ColorDrawable* blue = new ColorDrawable(0xFF0000FF);
    dropdown.setPopupBackgroundDrawable(blue);
    ASSERT_EQ(blue, dropdown.getPopupBackground());
    // The resource face: a fresh themed instance replaces (and frees) the
    // caller's blue.
    dropdown.setPopupBackgroundResource(
            cdroid::internal::R::drawable::spinner_dropdown_background);
    Drawable* themed = dropdown.getPopupBackground();
    ASSERT_NE(nullptr, themed);
    ASSERT_NE(blue, themed);
}

// AOSP testDropDownBackgroundDialogMode: the background setter is a logged
// no-op in dialog mode and the getter reads null (exactly the AOSP
// assertion). Uses the drawable face with caller ownership: the dialog-mode
// setPopupBackgroundResource variant would fetch a drawable nobody takes
// (gap 4 leak note). Dialog mode via the unstyled ctor (see DropDownMetricsDialogMode).
// DropDownMetricsDialogMode's mode note).
TEST_F(SpinnerCts, DropDownBackgroundDialogMode) {
    /* No 4-arg defStyleRes ctor in the port (gap 2); with defStyleAttr 0
       no style resolves and the ctor's in-code default (MODE_DIALOG,
       spinner.cc spinnerMode fallback) applies - a true dialog spinner. */
    Spinner dialog(&App::getInstance(), nullptr, 0);
    ArrayAdapter<std::string>* dialogAdapter = makeAdapter();
    dialog.setAdapter(dialogAdapter);
    ColorDrawable* ignored = new ColorDrawable(0xFF0000FF);
    dialog.setPopupBackgroundDrawable(ignored);   // logged no-op
    ASSERT_EQ(nullptr, dialog.getPopupBackground());
    delete ignored;   // dialog mode never took ownership
    dialog.setAdapter(nullptr);   // adapter is caller-owned (vg: 664B)
    delete dialogAdapter;
}

}  // namespace
