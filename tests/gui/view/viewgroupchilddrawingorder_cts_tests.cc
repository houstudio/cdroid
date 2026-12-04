// Port of AOSP CTS ViewGroupChildDrawingOrderTest.java (android.view.ViewGroup
// child drawing order), android-16 CTS tree (r4):
//   tests/tests/view/src/android/view/cts/ViewGroupChildDrawingOrderTest.java
// (the file's private LinearLayoutWithDrawingOrder helper is a local class).
//
// CDROID notes:
//  - ViewGroup::getChildDrawingOrder(int) (public wrapper) and the virtual
//    getChildDrawingOrder(int childCount, int i) are both ported; the default
//    virtual returns i, matching AOSP.
//  - setChildrenDrawingOrderEnabled is public in the port (protected in AOSP);
//    the subclass ctor calls it exactly as the CTS helper does.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/linearlayout.h>

using namespace cdroid;

namespace {

// The CTS private LinearLayoutWithDrawingOrder: drawing order enabled in the
// ctor, getChildDrawingOrder(int, int) overridden to the test's table.
class LinearLayoutWithDrawingOrder : public LinearLayout {
public:
    explicit LinearLayoutWithDrawingOrder(Context* context)
        : LinearLayout(context) {
        setChildrenDrawingOrderEnabled(true);
    }

    // The 2-arg override hides the base's 1-arg public accessor; re-expose
    // it so the CTS's getChildDrawingOrder(i) calls resolve.
    using LinearLayout::getChildDrawingOrder;

    int mChildDrawingOrder[3] = {0, 0, 0};

protected:
    int getChildDrawingOrder(int /*childCount*/, int i) override {
        return mChildDrawingOrder[i];
    }
};

} // namespace

class ViewGroupChildDrawingOrderCts : public testing::Test {
protected:
    void SetUp() override {
        mContext = &App::getInstance(); // InstrumentationRegistry.getTargetContext()
    }

    Context* mContext = nullptr;
};

TEST_F(ViewGroupChildDrawingOrderCts, testPublicGetChildDrawingOrderWithDefaultOrder) {
    LinearLayout layout(mContext);
    layout.addView(new View(mContext));
    layout.addView(new View(mContext));
    layout.addView(new View(mContext));

    EXPECT_EQ(0, layout.getChildDrawingOrder(0));
    EXPECT_EQ(1, layout.getChildDrawingOrder(1));
    EXPECT_EQ(2, layout.getChildDrawingOrder(2));
}

TEST_F(ViewGroupChildDrawingOrderCts, testPublicGetChildDrawingOrderWithCustomOrder) {
    LinearLayoutWithDrawingOrder layout(mContext);
    layout.addView(new View(mContext));
    layout.addView(new View(mContext));
    layout.addView(new View(mContext));
    layout.mChildDrawingOrder[0] = 2;
    layout.mChildDrawingOrder[1] = 0;
    layout.mChildDrawingOrder[2] = 1;

    EXPECT_EQ(2, layout.getChildDrawingOrder(0));
    EXPECT_EQ(0, layout.getChildDrawingOrder(1));
    EXPECT_EQ(1, layout.getChildDrawingOrder(2));
}
