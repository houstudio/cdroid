// Port of AOSP CTS AdapterView_AdapterContextMenuInfoTest
// (cts/tests/tests/widget/src/android/widget/cts/
//  AdapterView_AdapterContextMenuInfoTest.java, android-16.0.0_r4 tree).
//
// One case: the POJO constructor stores targetView/position/id. The class is
// also Parcelable upstream, but the CTS case never exercises the parcel faces
// (campaign idiom: parcel round-trips skip — the port Parcel is a write-only
// stub anyway, no binder channel).
#include <gtest/gtest.h>
#include <core/app.h>   // fine-grained (no umbrella cdroid.h)
#include <widget/adapterview.h>
#include <view/view.h>

using namespace cdroid;

namespace {

TEST(AdapterViewAdapterContextMenuInfoCts, Constructor) {
    View testView(&App::getInstance());
    const int position = 1;
    const long id = 0xffL;

    AdapterView::AdapterContextMenuInfo menuInfo(&testView, position, id);

    ASSERT_EQ(position, menuInfo.position);
    ASSERT_EQ(id, menuInfo.id);
    ASSERT_EQ(&testView, menuInfo.targetView);
}

}  // namespace
