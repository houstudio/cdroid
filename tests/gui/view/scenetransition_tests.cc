/*********************************************************************************
 * Shared-element scene transition (route B) pins: App::startActivity(Intent,
 * ActivityOptions.makeSceneTransitionAnimation) drives the enter flight in the
 * started window (snapshot ghost in its overlay, target hidden until landing,
 * window-level enter suppressed), and Window::close() drives the return flight
 * in the caller's overlay (host retired from the compositor at once, teardown
 * at landing). A name that resolves to nothing falls back to the untouched
 * window-level enter (the AOSP app-transition fallback).
 *********************************************************************************/
#include <guienvironment.h>
#include <content/intent.h>
#include <core/activityfactory.h>
#include <widget/activityoptions.h>
#include <widget/textview.h>
#include <widget/framelayout.h>
#include <animation/alphaanimation.h>
#include <transition/fade.h>
#include <transition/scene.h>
#include <transition/transitionmanager.h>
#include <algorithm>

using namespace cdroid;

namespace {
// Tree search by transitionName. FragmentManager::findViewByTransitionName is the
// same walk, but androidx keeps it package-private (the C++ port keeps it private)
// — test-local copy.
View* findByTransitionName(View* root, const std::string& name){
    if(!root) return nullptr;
    if(root->getTransitionName() == name) return root;
    if(ViewGroup* vg = dynamic_cast<ViewGroup*>(root)){
        for(int i = 0; i < vg->getChildCount(); i++){
            if(View* found = findByTransitionName(vg->getChildAt(i), name)) return found;
        }
    }
    return nullptr;
}

// The started window: a hero target carrying transitionName "hero". Its ctor
// installs a programmatic window enter — the scene transition must suppress it.
class SceneTargetWindow : public Window{
public:
    SceneTargetWindow() : Window(0, 0, -1, -1){
        setEnterTransition(ActivityTransition::slide(Gravity::RIGHT));
        FrameLayout* root = new FrameLayout(&App::getInstance());
        TextView* hero = new TextView(&App::getInstance());
        hero->setText("HERO");
        hero->setTransitionName("hero");
        hero->setBackgroundColor(0xFFEF6C00);
        root->addView(hero, new ViewGroup::LayoutParams(320, 120));
        addView(root, new ViewGroup::LayoutParams(-1, -1));
    }
};
REGISTER_ACTIVITY(SceneTargetWindow);

/* Topmost APPLICATION-layer window, not the list's back(): mWindows sorts by
   window_type<<16, so in the pane harness (visual mode) a TYPE_STATUS_BAR
   results pane sits at the back and the old idiom returned the PANE, closing
   it on the next transition (and breaking every "newest window" assertion).
   AOSP compares activity windows; skip the system-layer satellites (pane,
   IME, toasts). In -ci there is no pane, and skipping an up-IME is the same
   fix for the pre-existing fragility. */
Window* newestWindow(){
    std::vector<Window*> windows;
    WindowManager::getInstance().getWindows(windows);
    for (auto it = windows.rbegin(); it != windows.rend(); ++it)
        if ((*it)->getAttributes().type < Window::TYPE_SYSTEM_WINDOW)
            return *it;
    return nullptr;
}
} // namespace

TEST(SCENE, SharedElementEnterAndReturn){
    App& app = App::getInstance();
    Window* caller = GUIEnvironment::stage();

    // The caller's shared element: laid out before the capture. Fills the pane's
    // width so the enter/return flights read on screen.
    TextView* hero = new TextView(&app);
    hero->setText("HERO");
    hero->setTransitionName("hero");
    hero->setBackgroundColor(0xFFEF6C00);
    GUIEnvironment::content()->addView(hero, new FrameLayout::LayoutParams(
            FrameLayout::LayoutParams::MATCH_PARENT, 96));
    pumpFor(100);
    ASSERT_GT(hero->getWidth(), 0);

    // startActivity with a scene transition: the coordinator captures the hero
    // (bounds + pixels) and the enter flight prepares on the first traversal.
    ActivityOptions* opts = ActivityOptions::makeSceneTransitionAnimation(caller, hero, "hero");
    Intent intent;
    intent.setClassName("gui_test", "SceneTargetWindow");
    app.startActivity(intent, opts);
    pumpFor(80);

    Window* target = newestWindow();
    ASSERT_NE(target, nullptr);
    ASSERT_NE(target, caller);
    View* targetHero = findByTransitionName(target, "hero");
    ASSERT_NE(targetHero, nullptr);
    // Target hidden until landing, ghost flying in the window's own overlay, and the
    // window-level enter (installed by the ctor above) suppressed — a scene transition
    // replaces the app transition.
    EXPECT_EQ(targetHero->getVisibility(), View::INVISIBLE);
    EXPECT_FALSE(target->getOverlay()->isEmpty());
    EXPECT_EQ(target->getEnterTransition(), nullptr);

    pumpFor(400); // flight (300ms) lands
    EXPECT_EQ(targetHero->getVisibility(), View::VISIBLE);
    EXPECT_TRUE(target->getOverlay()->isEmpty());

    // Return flight: close() retires the host from the compositor at once and flies
    // the ghost in the CALLER's overlay; the caller's own hero is hidden until landing.
    target->close();
    pumpFor(30);
    std::vector<Window*> windows;
    WindowManager::getInstance().getWindows(windows);
    EXPECT_EQ(std::find(windows.begin(), windows.end(), target), windows.end());
    EXPECT_FALSE(caller->getOverlay()->isEmpty());
    EXPECT_EQ(hero->getVisibility(), View::INVISIBLE);

    pumpFor(600); // land + the posted teardown
    EXPECT_TRUE(caller->getOverlay()->isEmpty());
    EXPECT_EQ(hero->getVisibility(), View::VISIBLE);
    WindowManager::getInstance().getWindows(windows);
    EXPECT_EQ(std::find(windows.begin(), windows.end(), target), windows.end());

    GUIEnvironment::content()->removeView(hero);
    delete hero;
}

TEST(SCENE, NoPairFallsBackToWindowEnter){
    App& app = App::getInstance();

    TextView* hero = new TextView(&app);
    hero->setTransitionName("hero");
    GUIEnvironment::content()->addView(hero, new ViewGroup::LayoutParams(200, 64));
    pumpFor(100);

    // "nomatch" resolves to no view in SceneTargetWindow: prepareEnter returns false,
    // the coordinator is dropped and the window-level enter stays fully intact.
    ActivityOptions* opts = ActivityOptions::makeSceneTransitionAnimation(
        GUIEnvironment::stage(), hero, "nomatch");
    Intent intent;
    intent.setClassName("gui_test", "SceneTargetWindow");
    app.startActivity(intent, opts);
    pumpFor(120);

    Window* target = newestWindow();
    ASSERT_NE(target, nullptr);
    EXPECT_NE(target->getEnterTransition(), nullptr); // NOT suppressed
    EXPECT_TRUE(target->getOverlay()->isEmpty());

    target->close();
    pumpFor(600); // window-level exit animation + teardown
    std::vector<Window*> windows;
    WindowManager::getInstance().getWindows(windows);
    EXPECT_EQ(std::find(windows.begin(), windows.end(), target), windows.end());

    GUIEnvironment::content()->removeView(hero);
    delete hero;
}

/*********************************************************************************
 * Scene::enter reclaims the displaced tree (the old children) at two sites: the
 * unpinned branch deletes it inline (scene.cc), the pinned branch parks it on the
 * transition registry and frees it when the root's transitions drain
 * (transitionmanager.cc releaseDisplacedSceneViews). Both must give every displaced
 * child a full dispatchDetachedFromWindow BEFORE the delete — attach listeners,
 * onDetachedFromWindowInternal (posted-callback cancel), IMM notice. endViewTransition
 * cannot carry it there: its AOSP-parity null-gate on mTransitioningViews no-ops in the
 * scene path (startViewTransition is only ever called from a running LayoutTransition
 * DISAPPEARING listener), so the unpaired deletes dispatch directly (fragment.cc
 * pattern). Pins the WAVE2 delta-review regression: the nullable gate briefly turned
 * both deletes dispatch-less and only ~View's bare onDetachedFromWindow ran.
 *********************************************************************************/
namespace {
// A scene root whose child carries a ticking animation: enter()'s removeAllViews parks
// such a child in mDisappearingChildren (deferred detach), so the detach dispatch must
// come from the reclamation site, not from the removal itself.
class DisplacedDetachHarness {
public:
    FrameLayout* root;
    TextView* child;
    int detached = 0;

    explicit DisplacedDetachHarness(App& app, const char* text) {
        root = new FrameLayout(&app);
        GUIEnvironment::content()->addView(root, new ViewGroup::LayoutParams(400, 300));
        child = new TextView(&app);
        child->setText(text);
        root->addView(child, new ViewGroup::LayoutParams(200, 64));
        pumpFor(100);
        // EXPECT (not ASSERT): a ctor can't early-return; the detached-count EXPECT
        // below gives the failure its diagnostic if attach never happened.
        EXPECT_TRUE(child->isAttachedToWindow());

        View::OnAttachStateChangeListener listener;
        listener.onViewDetachedFromWindow = [this](View&) { detached++; };
        child->addOnAttachStateChangeListener(listener);

        AlphaAnimation* anim = new AlphaAnimation(1.f, 0.f);
        anim->setDuration(5000);
        child->startAnimation(anim);
    }

    ~DisplacedDetachHarness() {
        // enter() moved the new scene content under root; root owns it from here.
        GUIEnvironment::content()->removeView(root);
        delete root;
    }
};
} // namespace

TEST(SCENE, DisplacedChildGetsDetachDispatchOnBareEnter){
    App& app = App::getInstance();
    DisplacedDetachHarness h(app, "DOOMED");

    // No pending/running transition on the root: enter() takes the unpinned branch and
    // deletes the displaced tree itself — the dispatch must reach attach listeners.
    FrameLayout* nextContent = new FrameLayout(&app);
    Scene* next = new Scene(h.root, nextContent);
    next->enter();

    EXPECT_EQ(h.detached, 1);
    EXPECT_EQ(h.root->getChildCount(), 1); // only the new scene content remains

    delete next;
}

TEST(SCENE, PinnedDisplacedChildGetsDetachDispatchAtDrain){
    App& app = App::getInstance();
    DisplacedDetachHarness h(app, "PINNED");

    // go(scene, fade) registers the root as pending BEFORE enter() (changeScene), so the
    // displaced tree is pinned and freed only when the fade drains. The drain's delete
    // must dispatch detach first.
    FrameLayout* nextContent = new FrameLayout(&app);
    Scene* next = new Scene(h.root, nextContent);
    Fade fade;
    TransitionManager::go(next, &fade);
    pumpFor(800); // preDraw starts the 300ms fade; running-list empty releases the tree

    EXPECT_EQ(h.detached, 1);

    delete next;
}

TEST(SCENE, NeverStartedTransitionReleasesDisplacedWithDispatch){
    App& app = App::getInstance();
    DisplacedDetachHarness h(app, "NEVERSTART");

    // The other release site: the pending transition is cleared before the clone ever
    // starts, so MultiListener::onPreDraw takes its never-started branch and releases
    // the displaced tree directly (transitionmanager.cc). The release's delete must
    // dispatch detach first, exactly like the drain path.
    FrameLayout* nextContent = new FrameLayout(&app);
    Scene* next = new Scene(h.root, nextContent);
    Fade fade;
    TransitionManager::go(next, &fade); // pending registered; displaced tree pinned
    auto& pending = TransitionManager::getPendingTransitions();
    pending.erase(std::remove(pending.begin(), pending.end(), h.root), pending.end());
    pumpFor(300); // preDraw finds no pending entry -> never-started release

    EXPECT_EQ(h.detached, 1);

    delete next;
}
