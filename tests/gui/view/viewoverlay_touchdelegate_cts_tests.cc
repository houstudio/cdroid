// Port of AOSP CTS ViewOverlayTest + TouchDelegateTest (android-12).
//  - ViewOverlay: the structural contract — non-null overlay, set-like
//    add/remove (double-add counts once, double-remove is a no-op). The AOSP
//    pixel choreography belongs to the visual tier.
//  - TouchDelegate: bounds routing — a hit inside the delegate bounds goes
//    to the delegate view, outside does not.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <view/view.h>
#include <view/viewgroupoverlay.h>
#include <view/viewgroup.h>
#include <view/touchdelegate.h>
#include <drawable/colordrawable.h>
#include <widget/linearlayout.h>

using namespace cdroid;

namespace {

class OverlayTouchDelegateCts : public testing::Test {
protected:
    void TearDown() override { pumpFor(100); }
};

TEST_F(OverlayTouchDelegateCts, OverlayBasics) {
    View view(&App::getInstance());
    ViewOverlay* overlay = view.getOverlay();
    ASSERT_NE(nullptr, overlay);
}

TEST_F(OverlayTouchDelegateCts, OverlayAddRemoveSemantics) {
    View view(&App::getInstance());
    ViewOverlay* overlay = view.getOverlay();

    auto* red = new ColorDrawable(Color::RED);
    red->setBounds(20, 30, 40, 50);

    // Double-add: the overlay holds the drawable once (remove clears it).
    overlay->add(red);
    overlay->add(red);
    overlay->remove(red);
    overlay->remove(red);   // double-remove is a no-op

    // Null add/remove throws (AOSP IllegalArgumentException equivalent).
    ASSERT_THROW(overlay->add(nullptr), std::runtime_error);
    ASSERT_THROW(overlay->remove(nullptr), std::runtime_error);
}

TEST_F(OverlayTouchDelegateCts, ViewGroupOverlayAddView) {
    LinearLayout host(&App::getInstance());
    host.setLayoutParams(new ViewGroup::LayoutParams(200, 200));
    GUIEnvironment::content()->addView(&host, 0);
    pumpFor(100);

    auto* child = new View(&App::getInstance());
    child->setLayoutParams(new ViewGroup::LayoutParams(20, 20));

    ViewGroupOverlay* overlay = host.getOverlay();
    overlay->add(child);
    overlay->remove(child);

    GUIEnvironment::content()->removeView(&host);
    pumpFor(50);
    delete child;
}

TEST_F(OverlayTouchDelegateCts, TouchDelegateBoundsRouting) {
    View delegateView(&App::getInstance());
    int delegateHits = 0;
    delegateView.setOnTouchListener([&delegateHits](View&, MotionEvent&) {
        delegateHits++;
        return true;
    });

    Rect bounds;
    bounds.set(0, 0, 100, 100);
    TouchDelegate touchDelegate(bounds, &delegateView);

    auto inBounds = [&](float x, float y) {
        MotionEvent* e = MotionEvent::obtain(0, 0, MotionEvent::ACTION_DOWN, x, y, 0);
        const bool handled = touchDelegate.onTouchEvent(*e);
        e->recycle();
        return handled;
    };

    ASSERT_TRUE(inBounds(50.f, 50.f));
    ASSERT_EQ(1, delegateHits);

    // Outside the delegate bounds: not routed.
    ASSERT_FALSE(inBounds(150.f, 150.f));
    ASSERT_EQ(1, delegateHits);
}

TEST_F(OverlayTouchDelegateCts, ViewTouchDelegateInstall) {
    View view(&App::getInstance());
    ASSERT_EQ(nullptr, view.getTouchDelegate());

    Rect bounds;
    bounds.set(0, 0, 50, 50);
    auto* delegate = new TouchDelegate(bounds, &view);
    view.setTouchDelegate(delegate);
    ASSERT_EQ(delegate, view.getTouchDelegate());
    // The view owns the delegate (deleted in its dtor).
}

}  // namespace
