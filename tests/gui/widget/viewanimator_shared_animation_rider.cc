// RC Wave 1 rider (CDROID capability test, not an AOSP CTS port): the shared
// Animation seam the refcount migration unlocks. AOSP hands the SAME
// Animation instance to any number of holders (GC keeps it alive); the raw
// transfer-semantics port made that a double-free at the second owner's
// destructor. With Animation on LightRefBase and the ViewAnimator templates
// held as sp<Animation>, two animators sharing one in-animation must both
// flip, both destruct, and free the instance exactly once.
//
// A/B note (the rider must be run through both states to prove it gates):
//   raw-pointer form (pre-migration, `git stash`): the second ~ViewAnimator
//   double-frees the shared instance — aborts under glibc's heap check and
//   shows as definite "Invalid free / double free" under valgrind;
//   sp form (post-migration): green, and vg definite stays at baseline.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <widget/viewanimator.h>
#include <widget/textview.h>
#include <widget/framelayout.h>
#include <animation/alphaanimation.h>
#include <animation/translateanimation.h>
#include <animation/extendanimation.h>
#include <view/windowinsets.h>

using namespace cdroid;

namespace {

class ViewAnimatorSharedAnimationRider : public testing::Test {
protected:
    void TearDown() override { pumpFor(100); }
};

ViewAnimator* makeSharedAnimatorHost(int children) {
    auto* va = new ViewAnimator(&App::getInstance());
    va->setLayoutParams(new ViewGroup::LayoutParams(200, 100));
    for (int i = 0; i < children; i++) {
        auto* tv = new TextView(&App::getInstance());
        tv->setText("child " + std::to_string(i));
        tv->setLayoutParams(new FrameLayout::LayoutParams(100, 40));
        va->addView(tv, i, new FrameLayout::LayoutParams(100, 40));
    }
    GUIEnvironment::content()->addView(va, 0);
    pumpFor(100);
    return va;
}

void detachHost(ViewAnimator* va) {
    GUIEnvironment::content()->removeView(va);
    pumpFor(50);
    delete va;
}

// Two containers, one in-animation instance: the exact idiom the raw
// transfer contract called a double-free and AOSP's GC allows natively.
// Each animator still flips normally while sharing, and the shared
// instance survives both owners' lifetimes exactly once.
TEST_F(ViewAnimatorSharedAnimationRider, TwoAnimatorsShareOneInAnimation) {
    ViewAnimator* first = makeSharedAnimatorHost(2);
    ViewAnimator* second = makeSharedAnimatorHost(2);
    Animation* shared = new AlphaAnimation(0.f, 1.f);

    first->setInAnimation(shared);
    second->setInAnimation(shared);   // raw form: second owner, same pointer

    // Both containers answer getInAnimation with the same instance — the
    // borrowing getter keeps raw-pointer identity across the sp seam.
    ASSERT_EQ(shared, first->getInAnimation());
    ASSERT_EQ(shared, second->getInAnimation());

    first->showNext();                // in-clone attached to its child 1
    second->showNext();               // in-clone attached to its child 1
    ASSERT_EQ(1, first->getDisplayedChild());
    ASSERT_EQ(1, second->getDisplayedChild());

    // A second flip on each still works — the shared template is alive
    // after the first flip's clones were run and cleared.
    first->showNext();
    second->showNext();
    ASSERT_EQ(0, first->getDisplayedChild());
    ASSERT_EQ(0, second->getDisplayedChild());

    // Ownership handoff: replacing one holder's animation releases only
    // that holder's reference; the other keeps the shared instance alive
    // (raw form: this line freed it and the second dtor double-freed).
    second->setInAnimation(nullptr);
    ASSERT_EQ(shared, first->getInAnimation());
    ASSERT_EQ(nullptr, second->getInAnimation());

    detachHost(first);                // frees the shared instance once
    detachHost(second);               // sp: last release, single free
}

// A shared instance handed to one ViewAnimator and one View
// (View::startAnimation) — the "misuse" that downgrades from UAF to AOSP's
// native shared state under sp. Both holders must keep it alive and the
// instance must die exactly once.
TEST_F(ViewAnimatorSharedAnimationRider, AnimatorAndShareOneAnimation) {
    ViewAnimator* host = makeSharedAnimatorHost(2);
    auto* view = new TextView(&App::getInstance());
    view->setLayoutParams(new FrameLayout::LayoutParams(100, 40));
    GUIEnvironment::content()->addView(view, 0);
    pumpFor(50);

    Animation* shared = new AlphaAnimation(0.f, 1.f);
    host->setInAnimation(shared);     // container ref
    view->startAnimation(shared);    // View ref (raw form: double-free at dtor)

    ASSERT_EQ(shared, host->getInAnimation());
    ASSERT_EQ(shared, view->getAnimation());

    host->showNext();                // runs an in-clone; template untouched
    ASSERT_EQ(1, host->getDisplayedChild());

    view->clearAnimation();          // View releases its reference
    ASSERT_EQ(shared, host->getInAnimation());  // container still holds it

    GUIEnvironment::content()->removeView(view);
    delete view;                     // sp: only the container's ref remains
    detachHost(host);                // last release, single free
}

// Clone slice guard (RC Wave-1 rider): AOSP's Animation.clone() is a Java
// full-object shallow copy with NO subclass overrides, so ExtendAnimation
// and the TranslateX/Y single-axis variants ride along intact. The C++
// base clone copy-constructs Animation only — before per-class overrides
// those three types were silently sliced to the base on any clone path.
TEST_F(ViewAnimatorSharedAnimationRider, CloneKeepsDerivedType) {
    // applyTransformation is protected on the base; the public
    // getTransformation drive below needs a fully initialized animation,
    // so the type check (the slice symptom) is the assertion here.
    auto* anim = new TranslateXAnimation(0.f, 100.f);
    Animation* cloned = anim->clone();
    ASSERT_NE(nullptr, cloned);
    // Covariant return through the base pointer must keep the full type.
    ASSERT_TRUE(dynamic_cast<TranslateXAnimation*>(cloned) != nullptr);
    delete cloned;
    delete anim;

    auto* animY = new TranslateYAnimation(0.f, 100.f);
    Animation* clonedY = animY->clone();
    ASSERT_TRUE(dynamic_cast<TranslateYAnimation*>(clonedY) != nullptr);
    delete clonedY;
    delete animY;

    // Extend: sliced to base, clone loses the Insets state entirely
    // (ExtendAnimation fields vanish); the override keeps the full object.
    auto* ext = new ExtendAnimation(Insets::of(10, 20, 30, 40), Insets::NONE);
    Animation* extClone = ext->clone();
    ASSERT_TRUE(dynamic_cast<ExtendAnimation*>(extClone) != nullptr);
    delete extClone;
    delete ext;
}

}  // namespace
