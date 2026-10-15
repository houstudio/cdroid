// Port of AOSP CTS View_IdsTest
// (cts/tests/tests/view/src/android/view/cts/View_IdsTest.java).
//
// The case reads UsingViewsCtsActivity's content (R.id.entry / ok / cancel /
// symbolball / warning + R.string.id_ok/id_cancel) and asserts findViewById
// identity after setId. Neither the activity layout nor the strings exist in
// the gui test pak. The underlying contract (setId + findViewById returning
// the same instance) is already covered code-built by view_cts_tests.cc
// (findViewById / accessId cases), so this stays a recorded skip rather than
// a duplicate.
#include <gtest/gtest.h>
#include <cdroid.h>

using namespace cdroid;

namespace {

class ViewIdsCts : public testing::Test {};

TEST_F(ViewIdsCts, testIds) {
    GTEST_SKIP() << "Requires UsingViewsCtsActivity layout (R.id.entry/ok/"
                    "cancel/symbolball/warning) + R.string.id_ok/id_cancel, "
                    "not present in the gui test pak; overlapping code-built "
                    "coverage: view_cts_tests.cc findViewById/accessId";
}

}  // namespace
