// Port of AOSP CTS ActionModeCallback2Test
// (cts/tests/tests/view/src/android/view/cts/ActionModeCallback2Test.java).
//
// The 36 default body is defined (ActionMode::Callback2::onGetContentRect,
// view.cc:4919: view != null -> outRect.set(0, 0, width, height), else
// zeros) and the member is public since the access-specifier fix landed
// (actionmode.h - AOSP ActionMode.java:364 declares it public). Translation
// notes (the recipe this file documented before the fix):
//  - MockActionModeCallback2: the port's ActionMode::Callback exposes
//    std::function slots instead of abstract methods, so the CTS subclass's
//    four overrides become constructor assignments returning the same
//    Mockito-mock defaults (false / no-op).
//  - The null mode argument: the port's signature takes ActionMode& (a
//    reference cannot be null), so a minimal concrete ActionMode subclass
//    (MockActionMode) stands in - the 36 default body ignores mode entirely.
//  - Rect: the port stores (left, top, width, height); right()/bottom() are
//    accessors, so assertEquals on bottom/right maps to bottom()/right().
#include <gtest/gtest.h>
#include <string>

#include <cdroid.h>
#include <view/actionmode.h>
#include <view/view.h>
#include <menu/menu.h>
#include <menu/menuitem.h>

using namespace cdroid;

namespace {

constexpr int VIEW_WIDTH = 123;
constexpr int VIEW_HEIGHT = 456;

// CTS MockActionModeCallback2: Callback2 with the four callback overrides
// (the port's Callback slots are std::function members).
class MockActionModeCallback2 : public ActionMode::Callback2 {
public:
    MockActionModeCallback2() {
        onCreateActionMode = [](ActionMode&, Menu&) { return false; };
        onPrepareActionMode = [](ActionMode&, Menu&) { return false; };
        onActionItemClicked = [](ActionMode&, MenuItem&) { return false; };
        onDestroyActionMode = [](ActionMode&) {};
    }
};

// Stand-in for AOSP's null ActionMode argument: onGetContentRect takes
// ActionMode& (never null), and the default body never reads it.
class MockActionMode : public ActionMode {
public:
    void setTitle(const std::string&) override {}
    void setSubtitle(const std::string&) override {}
    void setCustomView(View*) override {}
    void invalidate() override {}
    void finish() override {}
    Menu* getMenu() override { return nullptr; }
    std::string getTitle() override { return std::string(); }
    std::string getSubtitle() override { return std::string(); }
    View* getCustomView() override { return nullptr; }
    MenuInflater* getMenuInflater() override { return nullptr; }
};

class ActionModeCallback2Cts : public testing::Test {};

TEST_F(ActionModeCallback2Cts, testCallbackOnGetContentRectDefaultWithView) {
    View view(&App::getInstance());
    view.setLeft(0);
    view.setRight(VIEW_WIDTH);
    view.setTop(0);
    view.setBottom(VIEW_HEIGHT);

    Rect outRect;
    MockActionModeCallback2 callback;
    MockActionMode mode;
    // AOSP passes a null mode; the reference parameter takes the mock above.
    callback.onGetContentRect(mode, &view, outRect);

    // AOSP asserts (left, top, right, bottom); the port's Rect stores
    // (left, top, width, height) - right()/bottom() carry the same values.
    EXPECT_EQ(0, outRect.top);
    EXPECT_EQ(0, outRect.left);
    EXPECT_EQ(VIEW_HEIGHT, outRect.bottom());
    EXPECT_EQ(VIEW_WIDTH, outRect.right());
}

TEST_F(ActionModeCallback2Cts, testCallbackOnGetContentRectDefaultWithoutView) {
    Rect outRect;
    MockActionModeCallback2 callback;
    MockActionMode mode;
    callback.onGetContentRect(mode, nullptr, outRect);

    EXPECT_EQ(0, outRect.top);
    EXPECT_EQ(0, outRect.left);
    EXPECT_EQ(0, outRect.bottom());
    EXPECT_EQ(0, outRect.right());
}

}  // namespace
