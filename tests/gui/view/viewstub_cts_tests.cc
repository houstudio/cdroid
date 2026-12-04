// Port of AOSP CTS ViewStubTest
// (cts/tests/tests/view/src/android/view/cts/ViewStubTest.java).
//
// Setup translation: the AOSP activity inflates R.layout.viewstub_layout —
// a LinearLayout whose only child is <ViewStub id=viewstub inflatedId=
// inflated_id layout=@layout/textview_layout>. That layout is not in the gui
// test pak, so the fixture is rebuilt in code: a code-built LinearLayout
// parent + ViewStub child with android:layout standing in as
// R.layout.imageview_cts (also a LinearLayout root — the "view instanceof
// LinearLayout" and LayoutParams-transfer assertions keep their meaning).
// The Mockito OnInflateListener is a local recording struct.
//
// ViewStub::setInflatedId(int) is ported (android-36 ViewStub.java:149); the
// fixture stub applies it to mirror the android:inflatedId attribute of the
// CTS viewstub_layout.xml (the fixture translation of that XML attribute), so
// the inflatedId-precedence assertions and the testAccessInflatedId
// round-trip run.
//
// Translation notes:
//  - new ViewStub(mActivity, 10): AOSP's ViewStub(Context, int
//    defStyleAttr) chains to (context, null, defStyleAttr); written as
//    ViewStub(ctx, nullptr, 10). The attrs ctor forms run with a null
//    AttributeSet — the real XML-sourced attrs need R.layout.viewstub_layout.
//  - viewStub.draw(null): AOSP passes a null Canvas because draw() is empty;
//    the port's draw(Canvas&) gets a real throwaway canvas.
//  - IllegalStateException expectations: the port throws const char*
//    literals (viewstub.cc), so EXPECT_ANY_THROW carries the contract.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <view/viewstub.h>
#include <view/viewgroup.h>
#include <widget/linearlayout.h>
#include <core/canvas.h>
#include "R.h"

using namespace cdroid;

namespace {

// Mockito ViewStub.OnInflateListener equivalent.
struct RecordingInflateListener {
    int calls = 0;
    ViewStub* lastStub = nullptr;
    View* lastInflated = nullptr;

    ViewStub::OnInflateListener listener() {
        return [this](ViewStub& stub, View& inflated) {
            calls++;
            lastStub = &stub;
            lastInflated = &inflated;
        };
    }
};

class ViewStubCts : public testing::Test {
protected:
    Context* mContext = nullptr;

    // Stand-in for the CTS R.id.inflated_id (the id value itself is opaque).
    // An enum member (not static constexpr int): R.h ids are enumerators too,
    // and enum constants cannot be odr-used, so the EXPECT_EQ reference
    // bindings stay link-safe.
    enum : int { INFLATED_ID = gui_test::R::id::start };

    // The activity fixture, owned by the fixture so GTEST_SKIP mid-test
    // (skips return immediately) still cleans up in TearDown.
    LinearLayout* mParent = nullptr;
    ViewStub* mStub = nullptr;
    bool mInflated = false;

    void SetUp() override {
        mContext = &App::getInstance();
    }

    void TearDown() override {
        // After inflate() the stub replaced itself: the parent owns the
        // inflated view and the detached stub is ours to delete; otherwise
        // the parent still owns the stub.
        if (mParent != nullptr) {
            if (mInflated && mStub != nullptr) {
                delete mStub;
                mStub = nullptr;
            }
            delete mParent;  // deletes the remaining child tree
            mParent = nullptr;
        }
        pumpFor(50);
    }

    // The activity fixture: stub attached as the only child of a
    // LinearLayout, with a valid layout resource and the inflatedId of
    // viewstub_layout.xml's android:inflatedId attribute (via the setter -
    // the fixture has no XML parser).
    void activityStub() {
        mParent = new LinearLayout(mContext);
        mStub = new ViewStub(mContext);
        mStub->setLayoutResource(gui_test::R::layout::imageview_cts);
        mStub->setInflatedId(INFLATED_ID);
        mParent->addView(mStub);
    }

    void markInflated() { mInflated = true; }
};

TEST_F(ViewStubCts, testConstructor) {
    // AOSP obtains attrs from R.layout.viewstub_layout's parser; the XML
    // resource is not in the test pak, so the attrs-based forms run with a
    // null AttributeSet (a valid input for the port's ctor chain).
    ViewStub stubNoAttrs(mContext);
    ViewStub stubDefStyle(mContext, nullptr, 10);
    ViewStub stubAttrs(mContext, (const AttributeSet*) nullptr);
    ViewStub stubAttrsDefStyle(mContext, nullptr, 30);
    (void) stubNoAttrs;
    (void) stubDefStyle;
    (void) stubAttrs;
    (void) stubAttrsDefStyle;
}

TEST_F(ViewStubCts, testDraw) {
    ViewStub viewStub(mContext);
    // if the function draw() does not throw any exception,
    // we think it is right, because it's an empty method.
    Canvas canvas(8, 8);
    viewStub.draw(canvas);
}

TEST_F(ViewStubCts, testSetVisibility) {
    activityStub();
    ViewStub* viewStub1 = mStub;
    RecordingInflateListener recorder;
    viewStub1->setOnInflateListener(recorder.listener());
    EXPECT_EQ(0, recorder.calls);
    ASSERT_NE(nullptr, viewStub1->getParent());

    // set GONE
    viewStub1->setVisibility(View::GONE);
    EXPECT_EQ(View::GONE, viewStub1->getVisibility());
    // does not call inflate
    EXPECT_EQ(0, recorder.calls);
    EXPECT_NE(nullptr, viewStub1->getParent());

    // set VISIBLE
    viewStub1->setVisibility(View::VISIBLE);
    EXPECT_EQ(View::VISIBLE, viewStub1->getVisibility());
    // assure the inflate is called
    EXPECT_EQ(1, recorder.calls);
    EXPECT_EQ(viewStub1, recorder.lastStub);
    ASSERT_NE(nullptr, recorder.lastInflated);
    markInflated();
    // We're expecting inflatedId attribute on ViewStub to take precedence over the
    // id attribute defined on the inflated view
    EXPECT_EQ(INFLATED_ID, recorder.lastInflated->getId());
    EXPECT_EQ(nullptr, viewStub1->getParent());

    // set INVISIBLE when parent is null
    ViewStub viewStub2(mContext);
    EXPECT_EQ(nullptr, viewStub2.getParent());
    // AOSP expects IllegalStateException; the port throws const char*
    // literals (viewstub.cc), so EXPECT_ANY_THROW carries the contract.
    EXPECT_ANY_THROW(viewStub2.setVisibility(View::INVISIBLE));
    EXPECT_EQ(View::INVISIBLE, viewStub2.getVisibility());
}

TEST_F(ViewStubCts, testAccessLayoutResource) {
    ViewStub viewStub(mContext);

    viewStub.setLayoutResource(gui_test::R::layout::imageview_cts);
    EXPECT_EQ(gui_test::R::layout::imageview_cts, viewStub.getLayoutResource());

    viewStub.setLayoutResource(0);
    EXPECT_EQ(0, viewStub.getLayoutResource());

    viewStub.setLayoutResource(-1);
    EXPECT_EQ(-1, viewStub.getLayoutResource());
}

TEST_F(ViewStubCts, testViewStubHasNoDimensions) {
    ViewStub viewStub(mContext);

    viewStub.forceLayout();
    viewStub.measure(200, 300);
    EXPECT_EQ(0, viewStub.getMeasuredWidth());
    EXPECT_EQ(0, viewStub.getMeasuredHeight());

    viewStub.measure(100, 200);
    EXPECT_EQ(0, viewStub.getMeasuredWidth());
    EXPECT_EQ(0, viewStub.getMeasuredHeight());
}

TEST_F(ViewStubCts, testSetOnInflateListener) {
    activityStub();
    ViewStub* viewStub = mStub;
    RecordingInflateListener recorder;

    viewStub->setOnInflateListener(recorder.listener());
    EXPECT_EQ(0, recorder.calls);
    View* inflated = viewStub->inflate();
    markInflated();
    EXPECT_EQ(1, recorder.calls);
    EXPECT_EQ(viewStub, recorder.lastStub);
    EXPECT_EQ(inflated, recorder.lastInflated);
}

TEST_F(ViewStubCts, testSetOnInflateListenerError) {
    activityStub();
    ViewStub* viewStub = mStub;

    viewStub->setOnInflateListener(nullptr);
    viewStub->inflate();
    markInflated();
}

TEST_F(ViewStubCts, testAccessInflatedId) {
    ViewStub viewStub(mContext);
    EXPECT_EQ(View::NO_ID, viewStub.getInflatedId())
            << "Default ViewStub inflated ID is View.NO_ID";

    viewStub.setInflatedId(INFLATED_ID);
    EXPECT_EQ(INFLATED_ID, viewStub.getInflatedId())
            << "Set ViewStub inflated ID to package resource ID";

    viewStub.setInflatedId(View::NO_ID);
    EXPECT_EQ(View::NO_ID, viewStub.getInflatedId())
            << "Set ViewStub inflated ID to View.NO_ID";
}

TEST_F(ViewStubCts, testInflate) {
    activityStub();
    ViewStub* viewStub = mStub;
    ViewGroup* vsParent = viewStub->getParent();
    RecordingInflateListener recorder;

    viewStub->setOnInflateListener(recorder.listener());
    EXPECT_EQ(0, recorder.calls);
    ASSERT_NE(nullptr, vsParent);

    // AOSP compares viewStub.getLayoutParams() with view.getLayoutParams()
    // after inflate() (the same object is shared). The port TRANSFERS the
    // LayoutParams and nulls the stub's pointer (viewstub.cc), so the stub's
    // params are captured before inflate() for the same comparison.
    ViewGroup::LayoutParams* stubParams = viewStub->getLayoutParams();
    ASSERT_NE(nullptr, stubParams);

    View* view = viewStub->inflate();
    markInflated();
    ASSERT_NE(nullptr, view);
    EXPECT_NE(nullptr, dynamic_cast<LinearLayout*>(view));
    ASSERT_NE(nullptr, view->getLayoutParams());
    EXPECT_EQ(stubParams->width, view->getLayoutParams()->width);
    EXPECT_EQ(stubParams->height, view->getLayoutParams()->height);
    EXPECT_EQ(nullptr, viewStub->getParent());
    EXPECT_EQ(vsParent, view->getParent());
    // The stub's inflatedId (viewstub_layout.xml's android:inflatedId)
    // takes precedence over the inflated view's own id.
    EXPECT_EQ(INFLATED_ID, view->getId());
    // verify(listener, times(1)).onInflate(viewStub, view): the recording
    // listener saw exactly that one call with these two peers.
    EXPECT_EQ(1, recorder.calls);
    EXPECT_EQ(viewStub, recorder.lastStub);
    EXPECT_EQ(view, recorder.lastInflated);
}

TEST_F(ViewStubCts, testInflateErrorInvalidLayoutResource) {
    activityStub();
    ViewStub* viewStub = mStub;

    // mLayoutResource is 0
    viewStub->setLayoutResource(0);
    EXPECT_ANY_THROW(viewStub->inflate());
}

TEST_F(ViewStubCts, testInflateErrorNullParent) {
    // parent is null
    ViewStub stub(mContext);
    EXPECT_EQ(nullptr, stub.getParent());
    EXPECT_ANY_THROW(stub.inflate());
}

}  // namespace
