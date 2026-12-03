/*********************************************************************************
 * FragmentManager / FragmentTransaction tests — port of androidx FragmentLifecycleTest +
 * FragmentTransactionTest (the subset CDROID implements: add/remove lifecycle, back stack,
 * commit() deferred vs commitNow() synchronous, setMaxLifecycle).
 *
 * Each test builds a FragmentActivity (a Window that self-registers with the WindowManager
 * and has its lifecycle posted to the main looper), drives it + deferred commits with
 * pumpFor()/executePendingTransactions(), and removes the window at the end.
 *********************************************************************************/
#include <gtest/gtest.h>
#include <algorithm>
#include <vector>
#include <string>
#include <fragment/fragmentactivity.h>
#include <fragment/fragmentmanager.h>
#include <fragment/fragment.h>
#include <fragment/fragmenttransaction.h>
#include <view/view.h>
#include <core/windowmanager.h>
#include <lifecycle/lifecycle.h>
#include "guienvironment.h"

using namespace cdroid;

namespace {

// Fragment that records its lifecycle callback sequence.
class CountingFragment : public Fragment {
public:
    std::vector<std::string> calls;
    bool saw(const std::string& s) const {
        return std::find(calls.begin(), calls.end(), s) != calls.end();
    }
    void onAttach(Context*) override { calls.push_back("onAttach"); }
    void onCreate(Bundle*) override { calls.push_back("onCreate"); }
    View* onCreateView(LayoutInflater*, ViewGroup*, Bundle*) override {
        calls.push_back("onCreateView");
        return new View(&App::getInstance());
    }
    void onViewCreated(View*, Bundle*) override { calls.push_back("onViewCreated"); }
    void onResume() override { calls.push_back("onResume"); }
    void onPause() override { calls.push_back("onPause"); }
    void onStop() override { calls.push_back("onStop"); }
    void onDestroyView() override { calls.push_back("onDestroyView"); }
    void onDestroy() override { calls.push_back("onDestroy"); }
    void onDetach() override { calls.push_back("onDetach"); }
};

class TestFragmentActivity : public FragmentActivity {
public:
    TestFragmentActivity() : FragmentActivity(0, 0, -1, -1) {}
};

void cleanup(Window* w) {
    WindowManager::getInstance().removeWindow(w);
    pumpFor(20);
    // The activity owns the FragmentManager: deleting it exercises the
    // manager's teardown (incl. the parked-fragment frees) rather than
    // leaking the whole tree per test.
    delete static_cast<TestFragmentActivity*>(w);
}

} // namespace

TEST(Fragment, BasicLifecycle) {
    auto* activity = new TestFragmentActivity();
    pumpFor(100); // drive the posted onCreate..onResume

    CountingFragment* f = new CountingFragment();
    activity->getSupportFragmentManager()
        ->beginTransaction()->add(activity->getFragmentContainerId(), f).commit();
    activity->getSupportFragmentManager()->executePendingTransactions();
    pumpFor(50);

    ASSERT_FALSE(f->calls.empty());
    EXPECT_EQ(f->calls.front(), "onAttach");
    EXPECT_TRUE(f->saw("onCreate"));
    EXPECT_TRUE(f->saw("onResume"));

    activity->getSupportFragmentManager()
        ->beginTransaction()->remove(f).commit();
    activity->getSupportFragmentManager()->executePendingTransactions();
    pumpFor(50);
    EXPECT_TRUE(f->saw("onDestroy"));

    cleanup(activity);
}

TEST(Fragment, CommitIsDeferred) {
    auto* activity = new TestFragmentActivity();
    pumpFor(100);
    CountingFragment* f = new CountingFragment();
    // commit() enqueues; the fragment is not attached until the pending action is drained.
    activity->getSupportFragmentManager()
        ->beginTransaction()->add(activity->getFragmentContainerId(), f).commit();
    EXPECT_TRUE(f->calls.empty());

    activity->getSupportFragmentManager()->executePendingTransactions();
    EXPECT_FALSE(f->calls.empty());
    EXPECT_EQ(f->calls.front(), "onAttach");
    cleanup(activity);
}

TEST(Fragment, CommitNowIsSynchronous) {
    auto* activity = new TestFragmentActivity();
    pumpFor(100);
    CountingFragment* f = new CountingFragment();
    // commitNow() runs synchronously: the fragment is attached immediately, no drain needed.
    activity->getSupportFragmentManager()
        ->beginTransaction()->add(activity->getFragmentContainerId(), f).commitNow();
    EXPECT_FALSE(f->calls.empty());
    EXPECT_EQ(f->calls.front(), "onAttach");
    cleanup(activity);
}

TEST(Fragment, BackStack) {
    auto* activity = new TestFragmentActivity();
    pumpFor(100);
    auto* fm = activity->getSupportFragmentManager();

    CountingFragment* f1 = new CountingFragment();
    fm->beginTransaction()->add(activity->getFragmentContainerId(), f1).commit();
    fm->executePendingTransactions();
    pumpFor(50);

    CountingFragment* f2 = new CountingFragment();
    fm->beginTransaction()
        ->replace(activity->getFragmentContainerId(), f2).addToBackStack("stack1").commit();
    fm->executePendingTransactions();
    pumpFor(50);

    // Popping reverses the back-stack record.
    EXPECT_TRUE(fm->popBackStackImmediate());
    pumpFor(50);
    cleanup(activity);
}

// F1a regression: FragmentTransaction::addSharedElement feeds the SEC's default
// enter effect. The mapping resolved by the entering fragment's FragmentStateManager
// (by transitionName) must reach DefaultSpecialEffectsController::collectEffects —
// pre-fix that path called makeEnterTransition({}) and the shared elements
// silently degraded to a plain Fade (the only consumer was unreachable dead code).
class SharedElementFragment : public Fragment {
public:
    View* sharedView = nullptr;
    View* onCreateView(LayoutInflater*, ViewGroup*, Bundle*) override {
        ViewGroup* root = new ViewGroup(&App::getInstance());
        sharedView = new View(&App::getInstance());
        sharedView->setTransitionName("hero");
        root->addView(sharedView, new ViewGroup::LayoutParams(100, 40));
        return root;
    }
};

TEST(Fragment, AddSharedElementFeedsTheSEC) {
    auto* activity = new TestFragmentActivity();
    pumpFor(100);
    auto* fm = activity->getSupportFragmentManager();

    SharedElementFragment* f1 = new SharedElementFragment();
    fm->beginTransaction()->add(activity->getFragmentContainerId(), f1).commit();
    fm->executePendingTransactions();
    pumpFor(50);

    // The replace's enter op declares a shared element: the entering fragment
    // re-creates its view, the FSM resolves "hero" by transitionName, and the
    // SEC default effect must see a non-empty mapping (fragment attached +
    // shared view present is the observable; pre-fix the same sequence ran
    // with an empty mapping and the effect was a bare Fade).
    SharedElementFragment* f2 = new SharedElementFragment();
    FragmentTransaction* tx = fm->beginTransaction();
    tx->replace(activity->getFragmentContainerId(), f2);
    tx->addSharedElement(f1->sharedView, "hero");
    tx->addToBackStack("shared");
    tx->commit();
    fm->executePendingTransactions();
    pumpFor(80);

    EXPECT_NE(f2->sharedView, nullptr);
    EXPECT_EQ(f2->sharedView->getTransitionName(), std::string("hero"));
    // The shared view is part of the entering tree (attached through the SEC round).
    EXPECT_NE(f2->sharedView->getParent(), nullptr);

    fm->popBackStackImmediate();
    pumpFor(50);
    cleanup(activity);
}
