// Port of AOSP CTS ButtonTest
// (cts/tests/tests/widget/src/android/widget/cts/ButtonTest.java,
//  android-16.0.0_r4 tree).
//
// Not ported:
//  - the three null-context ctor NPE cases — the port's Button ctors
//    dereference the Context* in obtainStyledAttributes with no guard; a
//    null call would segfault, not throw (android-36 Button.java:57-70 has
//    the @NonNull Context contract).
// Adapted:
//  - the CTS obtains its AttributeSet from R.layout.togglebutton_layout via
//    Resources.getXml(); that layout is not in the test pak, and the case
//    only needs a live parser-backed AttributeSet (never its content), so an
//    existing gui_test layout supplies the parser (tablerow_cts /
//    layoutinflater_cts precedent).
#include <gtest/gtest.h>
#include <core/app.h>   // fine-grained (no umbrella cdroid.h)
#include <widget/button.h>
#include <core/xmlpullparser.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

TEST(ButtonCts, Constructor) {
    auto parser = App::getInstance().getResources().getLayout(
            gui_test::R::layout::abslistview_layout);
    ASSERT_NE(nullptr, parser.get());
    // Xml.asAttributeSet(parser): the port's XmlPullParser IS an AttributeSet
    // (xmlpullparser.h:29), so the parser pointer plays both roles.
    AttributeSet* attrs = parser.get();

    Button a(&App::getInstance(), attrs, 0);
    Button b(&App::getInstance(), attrs);
    Button c(&App::getInstance());
}

TEST(ButtonCts, ConstructorWithNullContext1) {
    // android-36 Button(Context) is @NonNull; the port ctor dereferences the
    // pointer unguarded — NullPointerException is unrepresentable (UB).
    GTEST_SKIP() << "Button(nullptr): null Context* is UB in the port, not an "
                    "NPE (android-36 Button.java:57)";
}

TEST(ButtonCts, ConstructorWithNullContext2) {
    GTEST_SKIP() << "Button(nullptr, nullptr): null Context* is UB in the "
                    "port, not an NPE (android-36 Button.java:62)";
}

TEST(ButtonCts, ConstructorWithNullContext3) {
    GTEST_SKIP() << "Button(nullptr, nullptr, -1): null Context* is UB in the "
                    "port, not an NPE (android-36 Button.java:67)";
}

}  // namespace
