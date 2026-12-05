// Port of AOSP CTS ActionModeTest
// (cts/tests/tests/view/src/android/view/cts/ActionModeTest.java).
//
// Port ledger (9 cases): all ported; 2 expected reds —
//  - EXPECTED RED testSetAndGetTitleOptionalHint (default check) and
//    EXPECTED RED testSetAndGetTag (default check): android-36 ActionMode
//    initializes mTag = null / mTitleOptionalHint = false in its constructor
//    (ActionMode.java); the port's ActionMode (actionmode.h:18-19) declares
//    both members with no NSDMI and no constructor — every ActionMode starts
//    with indeterminate values, so the default-value assertions read garbage.
//
// Translation notes:
//  - MockActionMode: the CTS's concrete empty subclass (11 overrides). The
//    port's ActionMode drops setTitle(int)/setSubtitle(int) (actionmode.h
//    comments them out); the remaining nine are overridden one-for-one. The
//    spy(...) + verify(never()) pair in testInvalidateContentRectDoesNotInvalidateFull
//    becomes a counted invalidate() override.
//  - testInvalidateContentRectOnFloatingCallsCallback: the CTS mocks
//    ActionMode.Callback2; the port folds Callback2 into ActionMode::Callback's
//    std::function slots (onGetContentRect among them, actionmode.h:101), so
//    the mock is a Callback with recording lambdas. The view must be attached:
//    startActionMode bubbles to the Window (cdwindowmenus.cc
//    startActionModeInternal), which owns the mode and posts its delete on
//    finish() — the test never deletes it. show() itself calls
//    invalidateContentRect() (floatingactionmode.cc), so the callback fires at
//    least once from startActionMode alone.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <string>

#include <view/actionmode.h>
#include <view/view.h>
#include <view/viewgroup.h>
#include <menu/menu.h>
#include <menu/menuinflater.h>

using namespace cdroid;

namespace {

// CTS MockActionMode: empty concrete ActionMode (setTitle(resId)/setSubtitle(resId)
// have no counterpart in the port's ActionMode).
class MockActionMode : public ActionMode {
public:
    int invalidateCount = 0;   // the spy(...) seam

    void setTitle(const std::string&) override {}
    void setSubtitle(const std::string&) override {}
    void setCustomView(View*) override {}
    void invalidate() override { invalidateCount++; }
    void finish() override {}
    Menu* getMenu() override { return nullptr; }
    std::string getTitle() override { return std::string(); }
    std::string getSubtitle() override { return std::string(); }
    View* getCustomView() override { return nullptr; }
    MenuInflater* getMenuInflater() override { return nullptr; }
};

class ActionModeCts : public testing::Test {};

TEST_F(ActionModeCts, testSetType) {
    MockActionMode mockActionMode;
    EXPECT_EQ(ActionMode::TYPE_PRIMARY, mockActionMode.getType());

    mockActionMode.setType(ActionMode::TYPE_FLOATING);
    EXPECT_EQ(ActionMode::TYPE_FLOATING, mockActionMode.getType());

    mockActionMode.setType(ActionMode::TYPE_PRIMARY);
    EXPECT_EQ(ActionMode::TYPE_PRIMARY, mockActionMode.getType());
}

TEST_F(ActionModeCts, testInvalidateContentRectDoesNotInvalidateFull) {
    MockActionMode mockActionMode;

    mockActionMode.invalidateContentRect();

    // verify(mockActionMode, never()).invalidate()
    EXPECT_EQ(0, mockActionMode.invalidateCount);
}

TEST_F(ActionModeCts, testInvalidateContentRectOnFloatingCallsCallback) {
    // mActivity.contentView: a plain attached view stands in (the AOSP
    // activity's content view). Attachment is required — startActionMode
    // bubbles to the Window, which builds the FloatingActionMode's toolbar
    // from the window root.
    auto* view = new View(&App::getInstance());
    view->setLayoutParams(new ViewGroup::LayoutParams(200, 100));
    GUIEnvironment::content()->addView(view, 0);
    pumpFor(200);

    int contentRectCalls = 0;
    ActionMode::Callback mockCallback;   // AOSP mock(ActionMode.Callback2)
    mockCallback.onCreateActionMode = [](ActionMode&, Menu&) { return true; };
    mockCallback.onPrepareActionMode = [](ActionMode&, Menu&) { return true; };
    mockCallback.onGetContentRect =
            [&contentRectCalls](ActionMode&, View&, Rect&) { contentRectCalls++; };

    ActionMode* mode = view->startActionMode(mockCallback, ActionMode::TYPE_FLOATING);
    ASSERT_NE(nullptr, mode);
    mode->invalidateContentRect();
    // verify(..., atLeastOnce()).onGetContentRect(...): show() during
    // startActionMode already fires it once.
    EXPECT_GE(contentRectCalls, 1);

    // The Window owns the mode: finish() posts its deletion.
    mode->finish();
    pumpFor(100);
    GUIEnvironment::content()->removeView(view);
    delete view;
}

TEST_F(ActionModeCts, testSetAndGetTitleOptionalHint) {
    MockActionMode actionMode;

    // Check default value.
    // EXPECTED RED: mTitleOptionalHint is never initialized (actionmode.h:19);
    // android-36 ActionMode's constructor sets it to false.
    EXPECT_FALSE(actionMode.getTitleOptionalHint());
    // Test set and get.
    actionMode.setTitleOptionalHint(true);
    EXPECT_TRUE(actionMode.getTitleOptionalHint());
    actionMode.setTitleOptionalHint(false);
    EXPECT_FALSE(actionMode.getTitleOptionalHint());
}

TEST_F(ActionModeCts, testSetAndGetTag) {
    MockActionMode actionMode;
    int tagStorage = 0;
    void* tag = &tagStorage;

    // Check default value.
    // EXPECTED RED: mTag is never initialized (actionmode.h:18); android-36
    // ActionMode's constructor sets it to null.
    EXPECT_EQ(nullptr, actionMode.getTag());

    actionMode.setTag(tag);
    EXPECT_EQ(tag, actionMode.getTag());
}

TEST_F(ActionModeCts, testIsTitleOptional) {
    MockActionMode actionMode;

    // Check default value.
    EXPECT_FALSE(actionMode.isTitleOptional());
}

TEST_F(ActionModeCts, testIsUiFocusable) {
    MockActionMode actionMode;

    // Check default value.
    EXPECT_TRUE(actionMode.isUiFocusable());
}

TEST_F(ActionModeCts, testHide) {
    MockActionMode actionMode;

    actionMode.hide(0);
    actionMode.hide(ActionMode::DEFAULT_HIDE_DURATION);
}

TEST_F(ActionModeCts, testOnWindowFocusChanged) {
    MockActionMode actionMode;

    actionMode.onWindowFocusChanged(true);
    actionMode.onWindowFocusChanged(false);
}

}  // namespace
