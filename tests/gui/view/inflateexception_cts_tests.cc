// Port of AOSP CTS InflateExceptionTest
// (cts/tests/tests/view/src/android/view/cts/InflateExceptionTest.java).
//
// The class is ported (src/gui/view/inflateexception.h, all four android-36
// constructors). Translation notes:
//  - Java throws/catches the exception reference; assertSame(ne, e) compares
//    references. The C++ port throws/catches by pointer so the identity
//    comparison keeps its meaning (throwing *ne would slice/copy into the
//    exception object and break identity).
//  - AOSP's finally { if (!isThrown) fail(...) } maps to ASSERT_TRUE after
//    each try/catch block.
//  - new Exception() cause maps to std::runtime_error; the port's
//    InflateException(Throwable) folds what() into the detail message.
#include <gtest/gtest.h>
#include <stdexcept>
#include <string>

#include <view/inflateexception.h>

using namespace cdroid;

namespace {

class InflateExceptionCts : public testing::Test {};

TEST_F(InflateExceptionCts, testInflateException) {
    InflateException* ne = nullptr;
    bool isThrown = false;

    try {
        ne = new InflateException();
        throw ne;  // Java: throw ne (reference identity -> pointer here)
    } catch (InflateException* e) {
        EXPECT_EQ(ne, e);  // assertSame(ne, e)
        isThrown = true;
    }
    ASSERT_TRUE(isThrown) << "should throw out InflateException";
    delete ne;

    const std::string detailMessage = "testInflateException";
    std::runtime_error throwable("cause");

    isThrown = false;
    ne = nullptr;

    try {
        ne = new InflateException(detailMessage, throwable);
        throw ne;
    } catch (InflateException* e) {
        EXPECT_EQ(ne, e);  // assertSame(ne, e)
        isThrown = true;
    }
    ASSERT_TRUE(isThrown) << "should throw out InflateException";
    delete ne;

    isThrown = false;
    ne = nullptr;

    try {
        ne = new InflateException(detailMessage);
        throw ne;
    } catch (InflateException* e) {
        EXPECT_EQ(ne, e);  // assertSame(ne, e)
        isThrown = true;
    }
    ASSERT_TRUE(isThrown) << "should throw out InflateException";
    delete ne;

    isThrown = false;
    ne = nullptr;

    try {
        ne = new InflateException(throwable);
        throw ne;
    } catch (InflateException* e) {
        EXPECT_EQ(ne, e);  // assertSame(ne, e)
        isThrown = true;
    }
    ASSERT_TRUE(isThrown) << "should throw out InflateException";
    delete ne;
}

}  // namespace
