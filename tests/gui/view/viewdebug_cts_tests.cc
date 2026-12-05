// Port of AOSP CTS ViewDebugTest (android-16).
// Source: cts/tests/tests/view/src/android/view/cts/ViewDebugTest.java.
//
// Account: 3 @Test methods, ALL framework-gap DISABLED (visible, compilable
// placeholders):
//   testConstructor ....... DISABLED_Constructor
//   testRecyclerTracing ... DISABLED_RecyclerTracing
//   testHierarchyTracing .. DISABLED_HierarchyTracing
//
// Evidence: android.view.ViewDebug is not ported at all — there is no
// viewdebug.{h,cc} under src/gui/view/ and no TRACE_RECYCLER /
// TRACE_HIERARCHY flag anywhere in the tree (grep across src/gui returns
// nothing; the AOSP class is a debug/diagnostics facade around system
// properties, capturing view hierarchy dumps and recycler tracing, none of
// which the port's rendering pipeline has an equivalent for).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

class ViewDebugCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(50); }
};

// CTS testConstructor (ViewDebugTest.java:35-38).
TEST_F(ViewDebugCts, DISABLED_Constructor) {
    // ViewDebug debug;   // android.view.ViewDebug not ported (no class)
}

// CTS testRecyclerTracing (ViewDebugTest.java:40-44).
TEST_F(ViewDebugCts, DISABLED_RecyclerTracing) {
    // EXPECT_FALSE(ViewDebug::TRACE_RECYCLER);   // flag not ported
}

// CTS testHierarchyTracing (ViewDebugTest.java:46-50).
TEST_F(ViewDebugCts, DISABLED_HierarchyTracing) {
    // EXPECT_FALSE(ViewDebug::TRACE_HIERARCHY);   // flag not ported
}

}  // namespace
