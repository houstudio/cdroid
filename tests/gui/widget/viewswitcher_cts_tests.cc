// AOSP CTS ViewSwitcherTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   ViewSwitcherTest.java (Apache 2.0) — all 4 @Test methods EXECUTABLE.
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor ... EXECUTABLE Constructor
//        The plain + null-AttributeSet arms, plus the port's public 3-arg
//        defStyleAttr face (AOSP's hidden third ctor; null attrs +
//        defStyle 0 exercise the same attr-resolution seam). The CTS's
//        third arm (parser-built AttributeSet from
//        R.layout.viewswitcher_layout) rides an XmlPullParser ->
//        Xml.asAttributeSet pair the port does not hand out
//        (LayoutInflater builds views internally) — carried as the
//        null-attrs arm + this note (actv suite precedent).
//   testSetFactory .... EXECUTABLE SetFactory
//        AOSP's ViewFactory interface (makeView()) maps to the port's
//        std::function<View*()> (viewswitcher.h:26); MockViewFactory maps
//        to a fixture-field counter lambda and hasMakeViewCalled() to the
//        count. AOSP setFactory runs obtainView() exactly twice
//        (ViewSwitcher.java setFactory body; port viewswitcher.cc:55-59).
//   testReset ......... EXECUTABLE Reset
//        Unattached, code-built ListViews; reset() hides both children
//        (viewswitcher.cc:61-67 = AOSP reset, null-safe per slot).
//   testGetNextView ... EXECUTABLE GetNextView
//        The mWhichChild complement walk (viewswitcher.cc:40-43 = AOSP
//        getNextView) over explicit 20x25 LayoutParams. The third addView
//        throws IllegalStateException on AOSP; the port maps it to
//        std::runtime_error (viewswitcher.cc:33-38, the port-wide Java
//        exception convention). The throw fires before the child is
//        attached, so lv3 never gains a parent and stays TEST-OWNED
//        (AOSP leans on GC) — deleted below, parent-guarded.
//
// CDROID mappings:
//   - No stage attaches: the CTS is a pure unattached @SmallTest — every
//     case runs on code-built, never-attached views (no setContentView,
//     no focus, no keys).
//   - Ownership: children handed to addView are HOST-OWNED (the switcher
//     dtor deletes them — heap-allocate, never stack-allocate a child);
//     LayoutParams handed to addView become the child's (addViewInner ->
//     setLayoutParams, viewgroup.cc:2019-2023). Factory-produced views
//     pass through obtainView -> addView: host-owned too.
//   - ViewAnimator::addView's post-add visibility adjustment (first child
//     VISIBLE, later children GONE; port viewanimator.cc:123-136 = AOSP
//     android-36 ViewAnimator.java:193-204) is live under the override —
//     the CTS's VISIBLE asserts run BEFORE addView, and reset() forces
//     both GONE regardless, so both orderings stay observable here.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/viewswitcher.h>
#include <widget/viewanimator.h>
#include <widget/listview.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

class ViewSwitcherCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }

    // AOSP MockViewFactory.mMakeViewCalled: setFactory invokes the factory
    // synchronously (twice), but the recorder lives as a fixture field per
    // the listener discipline (the stored std::function captures this).
    int makeViewCalls = 0;

    View* makeMockView() {
        makeViewCalls++;
        return new ListView(&App::getInstance());
    }
};

TEST_F(ViewSwitcherCts, Constructor) {
    // The CTS's first arm: plain + null-AttributeSet ctor forms.
    ViewSwitcher a(&App::getInstance());
    ViewSwitcher b(&App::getInstance(), nullptr);

    // Port face (AOSP's hidden 3-arg ctor): attr resolution with no attrs.
    ViewSwitcher c(&App::getInstance(), nullptr, 0);
}

TEST_F(ViewSwitcherCts, SetFactory) {
    ViewSwitcher viewSwitcher(&App::getInstance());

    viewSwitcher.setFactory([this]() -> View* { return makeMockView(); });
    // assertTrue(factory.hasMakeViewCalled())
    ASSERT_GE(makeViewCalls, 1);
    // AOSP setFactory runs obtainView() exactly twice (one view per slot;
    // both children are host-owned through obtainView -> addView).
    ASSERT_EQ(2, makeViewCalls);
    ASSERT_EQ(2, viewSwitcher.getChildCount());
}

TEST_F(ViewSwitcherCts, Reset) {
    ViewSwitcher viewSwitcher(&App::getInstance());

    // Heap children: handed to addView, host-owned from there.
    ListView* lv1 = new ListView(&App::getInstance());
    ListView* lv2 = new ListView(&App::getInstance());
    ASSERT_EQ(View::VISIBLE, lv1->getVisibility());
    ASSERT_EQ(View::VISIBLE, lv2->getVisibility());
    // The CTS's addView(lv1, 0) / addView(lv2, 1): the port's 3-arg
    // override NAME-HIDES the base 2-arg convenience (Java overloads never
    // hide) — route through the base reference, which restores the exact
    // AOSP semantics (child params or generateDefaultLayoutParams) and
    // still virtually dispatches into ViewSwitcher's 2-child guard.
    static_cast<ViewGroup&>(viewSwitcher).addView(lv1, 0);
    static_cast<ViewGroup&>(viewSwitcher).addView(lv2, 1);

    viewSwitcher.reset();
    ASSERT_EQ(View::GONE, lv1->getVisibility());
    ASSERT_EQ(View::GONE, lv2->getVisibility());
}

TEST_F(ViewSwitcherCts, GetNextView) {
    ViewSwitcher viewSwitcher(&App::getInstance());

    ListView* lv1 = new ListView(&App::getInstance());
    ListView* lv2 = new ListView(&App::getInstance());
    viewSwitcher.addView(lv1, 0, new FrameLayout::LayoutParams(20, 25));
    ASSERT_EQ(lv1, viewSwitcher.getChildAt(0));
    // One child only: the complement slot (index 1) is empty.
    ASSERT_EQ(nullptr, viewSwitcher.getNextView());

    viewSwitcher.addView(lv2, 1, new FrameLayout::LayoutParams(20, 25));
    ASSERT_EQ(lv2, viewSwitcher.getChildAt(1));
    ASSERT_EQ(lv2, viewSwitcher.getNextView());

    viewSwitcher.setDisplayedChild(1);
    ASSERT_EQ(lv1, viewSwitcher.getNextView());

    // fail("Should throw IllegalStateException here."): the third add is
    // rejected while the switcher holds two children. The port throws
    // std::runtime_error BEFORE the child is attached — lv3 never gains a
    // parent, so it is still test-owned (delete it; AOSP leans on GC).
    // Parent-guarded so the no-throw failure path cannot double-free.
    ListView* lv3 = new ListView(&App::getInstance());
    EXPECT_THROW(viewSwitcher.addView(lv3, 2, nullptr), std::runtime_error);
    if (lv3->getParent() == nullptr) delete lv3;
}

}  // namespace
