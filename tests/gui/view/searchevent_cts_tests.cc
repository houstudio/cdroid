// Port of AOSP CTS SearchEventTest
// (cts/tests/tests/view/src/android/view/cts/SearchEventTest.java).
//
// The class is ported (src/gui/view/searchevent.{h,cc}: SearchEvent
// (InputDevice*) + getInputDevice(), android-36 SearchEvent.java:27/35).
// Translation notes:
//  - AOSP's testConstructor iterates InputManager.getInputDeviceIds() ->
//    getInputDevice(id); the port has no public device-enumeration API (the
//    registry lives privately inside InputEventSource, inputeventsource.h),
//    so the per-device legs run over the port's INJECTDEV pseudo devices -
//    real InputDevice instances constructed exactly the way the port's input
//    layer constructs its own (InputEventSource does new KeyDevice(fd) for
//    the same fds, inputeventsource.cc:159). The SearchEvent borrows the
//    pointer (AOSP holds a reference).
//  - testBasics stays skipped: the KEYCODE_SEARCH delivery path (the
//    onSearchRequested(SearchEvent) WindowCallback overload) is still not
//    ported - see the skip message.
#include <gtest/gtest.h>

#include <core/inputdevice.h>
#include <porting/cdinput.h>
#include <view/searchevent.h>

using namespace cdroid;

namespace {

class SearchEventCts : public testing::Test {};

TEST_F(SearchEventCts, testConstructor) {
    // AOSP: if (inputManager == null) return; - the port's device source is a
    // process singleton that always exists, so there is no null-service leg.

    // AOSP: for (int inputDeviceId : inputManager.getInputDeviceIds()) ->
    //     new SearchEvent(inputManager.getInputDevice(inputDeviceId));
    // The enumeration maps to the INJECTDEV devices (see the file header).
    KeyDevice keyDevice(INJECTDEV_KEY);
    TouchDevice touchDevice(INJECTDEV_TOUCH);
    MouseDevice mouseDevice(INJECTDEV_MOUSE);
    SearchEvent keySearchEvent(&keyDevice);
    SearchEvent touchSearchEvent(&touchDevice);
    SearchEvent mouseSearchEvent(&mouseDevice);
    // new SearchEvent(inputDevice) discards the result in AOSP too.
    (void) keySearchEvent;
    (void) touchSearchEvent;
    (void) mouseSearchEvent;
}

TEST_F(SearchEventCts, testBasics) {
    GTEST_SKIP() << "SearchEvent is ported, but the KEYCODE_SEARCH delivery "
                    "path is not: WindowCallback has only the no-arg "
                    "onSearchRequested() stand-in and no SearchEvent overload "
                    "(src/gui/widget/windowcallback.h:100-117), so no "
                    "SearchEvent is ever handed to a window and the CTS "
                    "getTestSearchEvent()/getInputDevice() contract (id -1, "
                    "AOSP's virtual keyboard) has nothing to observe";
}

}  // namespace
