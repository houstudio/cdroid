/*********************************************************************************
 * navdemo: a full-XML showcase of Fragment + Navigation (touch-friendly: buttons).
 * - main.xml: Toolbar + FrameLayout(nav_host_container)
 * - nav_graph.xml: <navigation> with <fragment> destinations (route + android:name)
 * - HomeFragment/DetailFragment inflate their own XML layouts, each with a Button
 * - Button onClick gets NavController via parent NavHostFragment, then navigate/pop
 * - Toolbar wired via NavigationUI.setupWithNavController
 *********************************************************************************/
#include <cdroid.h>
#include <widget/toolbar.h>
#include <widget/textview.h>
#include <widget/button.h>
#include <navigation/navhostfragment.h>
#include <navigation/navcontroller.h>
#include <navigation/navinflater.h>
#include <navigation/navgraph.h>
#include <navigation/navdestination.h>
#include <navigation/navdestinationbuilder.h>
#include <navigation/navdirections.h>
#include <navigation/navigatorstate.h>
#include <navigation/navigator.h>
#include <navigation/navdeeplink.h>
#include <navigation/navdeeplinkrequest.h>
#include <navigation/navoptions.h>
#include <navigation/navigationui.h>
#include <fragment/fragment.h>
#include <fragment/fragmentactivity.h>
#include <fragment/fragmentfactory.h>
#include <fragment/fragmentmanager.h>
#include <fragment/fragmenttransaction.h>
#include <fragment/dialogfragment.h>
#include <app/alertdialog.h>
#include <transition/slide.h>
#include <widget/cdwindow.h>
#include <widget/activityoptions.h>
#include <core/activityfactory.h>
#include "R.h"
// The project's idgen namespace is the target name `navdemo_transition` (see R.h); this file
// historically uses the short `navdemo::` alias. Bridge them.
namespace navdemo = navdemo_transition;

// Helper: get the NavController from the enclosing NavHostFragment.
// Global: the MAIN window's NavController (set by NavDemoWindow, used by SecondWindow's
// Fragment C for cross-window navigation back to the first Activity's home/detail).
static cdroid::NavController* gMainNavController = nullptr;

// ---------------------------------------------------------------------------
// Batch-B API exercise (runs on every Home visit, so --auto-test sweeps drive it
// repeatedly and the vg legs soak its allocation paths). Everything stays on a
// LOCAL controller — no interference with the app's own back stack.
// ---------------------------------------------------------------------------
namespace {

class ApiTestNavigator : public cdroid::Navigator{
public:
    static constexpr const char* kNavigatorName = "nav4api_test";
    ApiTestNavigator(){ mName = kNavigatorName; }
    cdroid::NavDestination* createDestination() override{
        cdroid::NavDestination* d = new cdroid::NavDestination(this);
        d->setId(++mNextId);
        return d;
    }
    // Transition-mode navigate: push via pushWithTransition so the controller caps the
    // top entry at STARTED until markTransitionComplete (androidx default navigate
    // redirects through the WithTransition variants; CDROID navigators opt in).
    void navigate(std::vector<cdroid::NavBackStackEntry*>& entries, cdroid::NavOptions*, cdroid::Navigator::Extras*) override{
        for(cdroid::NavBackStackEntry* e : entries){
            if(getState()){
                if(mUseTransitions) getState()->pushWithTransition(e);
                else getState()->push(e);
            }
        }
    }
    bool mUseTransitions = false;
private:
    int mNextId = 100;
};

void nav4apiCheck(bool ok, const char* what){
    LOGI("NAV4API %s: %s", what, ok ? "PASS" : "FAIL");
    if(!ok) LOGW("NAV4API FAILED: %s", what);
}

void exerciseBatchBApis(cdroid::Context* context){
    using namespace cdroid;
    NavController nc(context);
    nc.getNavigatorProvider()->addNavigator(new ApiTestNavigator());
    Navigator* testNav = nc.getNavigatorProvider()->getNavigator<ApiTestNavigator>();
    nav4apiCheck(testNav != nullptr, "getNavigator<T>() class-keyed lookup");

    // DSL graph construction.
    NavGraphBuilder gb(nc.getNavigatorProvider(), "home", "rootgraph");
    NavDestinationBuilder* home = new NavDestinationBuilder(testNav, "home");
    home->setLabel("Home");
    gb.destination(home);
    NavDestinationBuilder* detail = new NavDestinationBuilder(testNav, "detail/{id}");
    detail->addArgument(navArgument("id", [](NavArgumentBuilder& a){ a.setType(NavTypeKind::INT); }));
    detail->addDeepLink("example://app/detail/{id}");
    gb.destination(detail);
    NavGraph* graph = gb.build();
    nav4apiCheck(graph != nullptr && graph->findNode("home", false) != nullptr, "DSL: graph built");
    nav4apiCheck(graph->getStartDestinationRoute() == "home", "DSL: start destination route");
    NavDestination* detailNode = graph->findNode("detail/{id}", false);
    nav4apiCheck(detailNode != nullptr, "DSL: pattern-route child");
    nav4apiCheck(detailNode->hasDeepLink("example://app/detail/42"), "hasDeepLink(uri) match");
    nav4apiCheck(!detailNode->hasDeepLink("example://app/other"), "hasDeepLink(uri) mismatch");
    NavDeepLinkRequest* uriReq = NavDeepLinkRequest::Builder().setUri("example://app/detail/42").build();
    nav4apiCheck(detailNode->hasDeepLink(uriReq), "hasDeepLink(uri-only request)");
    NavDeepLinkRequest* actionReq = NavDeepLinkRequest::Builder().setAction("view").build();
    nav4apiCheck(!detailNode->hasDeepLink(actionReq), "hasDeepLink(action request) false");
    delete uriReq; delete actionReq;

    nc.setGraph(graph);
    NavBackStackEntry* homeEntry = nc.getCurrentBackStackEntry();
    nav4apiCheck(homeEntry != nullptr && homeEntry->getDestination()->hasRoute("home"),
                 "setGraph auto-navigates the DSL start");
    nav4apiCheck(nc.getBackStackEntry("home") == homeEntry, "getBackStackEntry(route)");
    nav4apiCheck(nc.getBackStackEntry(homeEntry->getDestination()->getId()) == homeEntry,
                 "getBackStackEntry(id)");
    bool threw = false;
    try{ nc.getBackStackEntry("missing"); }catch(const std::invalid_argument&){ threw = true; }
    nav4apiCheck(threw, "getBackStackEntry(missing) throws");

    nc.navigate("detail/42");
    nav4apiCheck(nc.getCurrentBackStackEntry()->getDestination()->hasRoute("detail/{id}"),
                 "navigate(arg-filled route)");
    nav4apiCheck(nc.getPreviousBackStackEntry() == homeEntry, "previousBackStackEntry");

    NavDeepLinkRequest* req = NavDeepLinkRequest::Builder().setUri("example://app/detail/7").build();
    nav4apiCheck(nc.handleDeepLink(req), "handleDeepLink navigates");
    nav4apiCheck(nc.checkDeepLinkHandled() && !nc.checkDeepLinkHandled(),
                 "checkDeepLinkHandled reports once");
    delete req;
    nav4apiCheck(nc.getCurrentBackStackEntry()->getArguments() != nullptr
                 && nc.getCurrentBackStackEntry()->getArguments()->getInt("id", -1) == 7,
                 "handleDeepLink fills placeholder args");

    nc.navigate("home");
    NavDestination* homeNode = homeEntry->getDestination();
    homeNode->putAction(0x1001, homeNode->getId());
    ActionOnlyNavDirections directions(0x1001);
    nc.navigate(&directions);
    nav4apiCheck(nc.getCurrentBackStackEntry()->getDestination()->getId() == homeNode->getId(),
                 "navigate(NavDirections) resolves the action");

    NavOptions* popOpts = NavOptions::Builder().setPopUpTo("home", false, true).build();
    nc.navigate("detail/5", nullptr, popOpts);
    delete popOpts;
    nav4apiCheck(nc.popBackStack("home", false, true), "popBackStack(route, saveState=true)");
    nav4apiCheck(nc.clearBackStack("detail/{id}"), "clearBackStack restores + clears");
    nav4apiCheck(!nc.clearBackStack("detail/{id}"), "clearBackStack again: nothing saved");

    NavOptions* oa = NavOptions::Builder().setLaunchSingleTop(true)
            .setPopUpTo("home", true, false).setEnterAnim(7).build();
    NavOptions* ob = NavOptions::Builder().setLaunchSingleTop(true)
            .setPopUpTo("home", true, false).setEnterAnim(7).build();
    nav4apiCheck(oa->equals(*ob) && oa->hashCode() == ob->hashCode(), "NavOptions equals/hashCode");
    const std::string s = oa->toString();
    nav4apiCheck(s.find("launchSingleTop") != std::string::npos
                 && s.find("popUpTo(home inclusive)") != std::string::npos
                 && s.find("enterAnim=0x7") != std::string::npos, "NavOptions toString");
    delete oa; delete ob;
    // --- NavigatorState transitions-in-progress machinery ---
    static_cast<ApiTestNavigator*>(testNav)->mUseTransitions = true;
    nc.navigate("detail/42");
    cdroid::NavBackStackEntry* topEntry = nc.getCurrentBackStackEntry();
    nav4apiCheck(topEntry->getLifecycle().getCurrentState() == cdroid::lifecycle::Lifecycle::State::STARTED,
                 "pushWithTransition caps the top entry at STARTED");
    testNav->getState()->markTransitionComplete(topEntry);
    nav4apiCheck(topEntry->getLifecycle().getCurrentState() == cdroid::lifecycle::Lifecycle::State::RESUMED,
                 "markTransitionComplete settles the entry to RESUMED");
    testNav->getState()->markTransitionComplete(nc.getPreviousBackStackEntry());
    nav4apiCheck(testNav->getState()->getTransitionsInProgress().empty(),
                 "transitionsInProgress drains after both entries settle");
    static_cast<ApiTestNavigator*>(testNav)->mUseTransitions = false;

    // --- action / mimeType deep links ---
    NavDestination* mimeNode = graph->findNode("home", false);
    mimeNode->addDeepLink(new NavDeepLink("", "cdroid.action.OPEN_DETAIL", ""));
    NavDeepLinkRequest* actionOnly = NavDeepLinkRequest::Builder()
            .setAction("cdroid.action.OPEN_DETAIL").build();
    nav4apiCheck(mimeNode->hasDeepLink(actionOnly), "hasDeepLink(action-only request) matches");
    std::pair<cdroid::NavDestination*, cdroid::Bundle*>* actionMatch = graph->matchDeepLink(actionOnly);
    nav4apiCheck(actionMatch != nullptr, "graph matchDeepLink(action request)");
    if(actionMatch){ delete actionMatch->second; delete actionMatch; }
    delete actionOnly;
    mimeNode->addDeepLink(new NavDeepLink("", "", "image/*"));
    NavDeepLinkRequest* mimeReq = NavDeepLinkRequest::Builder().setMimeType("image/png").build();
    std::pair<NavDestination*, Bundle*>* mimeMatch = graph->matchDeepLink(mimeReq);
    nav4apiCheck(mimeMatch != nullptr, "matchDeepLink(mimeType request) via wildcard");
    if(mimeMatch){ delete mimeMatch->second; delete mimeMatch; }
    delete mimeReq;
    NavDeepLink pngLink("", "", "image/png");
    NavDeepLink starLink("", "", "image/*");
    nav4apiCheck(pngLink.getMimeTypeMatchRating("image/png") == 3
                 && starLink.getMimeTypeMatchRating("image/png") == 2
                 && pngLink.getMimeTypeMatchRating("image/jpeg") == 2
                 && starLink.getMimeTypeMatchRating("text/plain") == 0, // pattern gate is regex-wildcard: 0, not -1
                 "getMimeTypeMatchRating type+2/subtype+1");
    bool threwEmptyLink = false;
    try{ NavDeepLink empty("", "", ""); }
    catch(const std::invalid_argument&){ threwEmptyLink = true; }
    nav4apiCheck(threwEmptyLink, "NavDeepLink requires uri/action/mimeType");
    bool threwBadMime = false;
    try{ NavDeepLink badMime("", "", "notamime"); }
    catch(const std::invalid_argument&){ threwBadMime = true; }
    nav4apiCheck(threwBadMime, "NavDeepLink mimeType format validated");

    // ~NavController frees graph/entries/navigator — any leak here shows in the vg legs.
}

}//anonymous

class HomeFragment : public cdroid::Fragment{
public:
    void onCreate(cdroid::Bundle* savedInstanceState) override{
        cdroid::Fragment::onCreate(savedInstanceState);
        // android.transition Slide (this variant) vs navdemo's legacy enterAnim/exitAnim slide.
        // Home slides from/to START (left): enter on pop, exit on forward navigate.
        setEnterTransition(new cdroid::Slide(cdroid::Gravity::START));
        setExitTransition(new cdroid::Slide(cdroid::Gravity::START));
    }
    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
                               cdroid::Bundle*) override{
        cdroid::View* v = inflater->inflate(navdemo_transition::R::layout::fragment_home, container, false);
        LOGD("HomeFragment.onCreateView inflate=%p", v);
        return v;
    }
    void onViewCreated(cdroid::View* view, cdroid::Bundle*) override{
        cdroid::Fragment::onViewCreated(view, nullptr);
        cdroid::Button* btn = (cdroid::Button*)view->findViewById(navdemo::R::id::btn_go_detail);
        if(btn) btn->setOnClickListener([this](cdroid::View&){
            cdroid::NavController* nc = cdroid::NavHostFragment::findNavController(this);
            // Go to detail via the XML <action> (int id) declared on the home destination.
            if(nc) nc->navigate(navdemo::R::id::action_home_to_detail);
        });
        cdroid::Button* btnRestore = (cdroid::Button*)view->findViewById(navdemo::R::id::btn_restore_detail);
        if(btnRestore) btnRestore->setOnClickListener([this](cdroid::View&){
            cdroid::NavController* nc = cdroid::NavHostFragment::findNavController(this);
            if(nc){
                // navigate(detail, restoreState=true): restore the saved detail (counter intact) —
                // exercises the full save→restore round-trip (Level A + Level B).
                cdroid::NavOptions* opts = cdroid::NavOptions::Builder().setRestoreState(true).build();
                nc->navigate("detail", nullptr, opts);
                delete opts;
            }
        });
        cdroid::Button* btnDetailB = (cdroid::Button*)view->findViewById(navdemo::R::id::btn_go_detail_b);
        if(btnDetailB) btnDetailB->setOnClickListener([this](cdroid::View&){
            cdroid::NavController* nc = cdroid::NavHostFragment::findNavController(this);
            if(nc){
                // Pass args to detail: the nested right pane should start at sub_b instead of sub_a.
                // navigate() borrows args (androidx semantics: the caller owns the Bundle —
                // every NavBackStackEntry deep-copies it), so delete it after the call.
                cdroid::Bundle* args = new cdroid::Bundle();
                args->putString("initialSub", "sub_b");
                nc->navigate("detail", args);
                delete args;
            }
        });
        cdroid::Button* btnDialog = (cdroid::Button*)view->findViewById(navdemo::R::id::btn_show_dialog);
        if(btnDialog) btnDialog->setOnClickListener([this](cdroid::View&){
            cdroid::NavController* nc = cdroid::NavHostFragment::findNavController(this);
            // navigate("about_dialog") → DialogFragmentNavigator → DialogFragment.show().
            if(nc) nc->navigate("about_dialog");
        });
        cdroid::Button* btnActivity = (cdroid::Button*)view->findViewById(navdemo::R::id::btn_go_activity);
        if(btnActivity) btnActivity->setOnClickListener([this](cdroid::View&){
            cdroid::NavController* nc = cdroid::NavHostFragment::findNavController(this);
            // navigate(second_activity) -> ActivityNavigator -> Intent(ComponentName "SecondWindow")
            // -> Context.startActivity -> ActivityFactory.instantiate("SecondWindow") -> new SecondWindow.
            if(nc) nc->navigate(navdemo::R::id::second_activity);
        });
        cdroid::Button* btnShared = (cdroid::Button*)view->findViewById(navdemo::R::id::btn_go_activity_shared);
        if(btnShared) btnShared->setOnClickListener([this, view](cdroid::View&){
            // B route: ActivityOptions.makeSceneTransitionAnimation — the orange hero flies into
            // SecondWindow (its Fragment A header carries the same transitionName) and flies back
            // on close. Direct App::startActivity(intent, options) — the options seam; the nav
            // path above stays route A (window slide).
            cdroid::View* hero = view->findViewById(navdemo::R::id::tv_hero);
            if(hero == nullptr) return;
            cdroid::Intent intent;
            intent.setClassName("navdemo_transition", "SecondWindow");
            cdroid::ActivityOptions* opts = cdroid::ActivityOptions::makeSceneTransitionAnimation(
                getActivity(), hero, "hero");
            cdroid::App::getInstance().startActivity(intent, opts);
        });
        // Drive the batch-B API surface on every visit (sweeps + vg legs cover it).
        exerciseBatchBApis(getContext());
    }
};
REGISTER_FRAGMENT(HomeFragment);

class DetailFragment : public cdroid::Fragment{
    cdroid::NavHostFragment* mNestedHost = nullptr;
    int mCounter = 0; // saved via onSaveInstanceState to demo instance-state save/restore
public:
    void onCreate(cdroid::Bundle* savedInstanceState) override{
        cdroid::Fragment::onCreate(savedInstanceState);
        // Detail slides from/to END (right): enter on forward, exit on pop — mirrors legacy
        // slide_in_right / slide_out_right.
        setEnterTransition(new cdroid::Slide(cdroid::Gravity::END));
        setExitTransition(new cdroid::Slide(cdroid::Gravity::END));
        if(savedInstanceState) mCounter = savedInstanceState->getValue<int>("counter", 0);
    }
    void onSaveInstanceState(cdroid::Bundle* outState) override{
        cdroid::Fragment::onSaveInstanceState(outState);
        if(outState) outState->putInt("counter", mCounter);
    }
    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
                               cdroid::Bundle*) override{
        return inflater->inflate(navdemo_transition::R::layout::fragment_detail, container, false);
    }
    void onViewCreated(cdroid::View* view, cdroid::Bundle*) override{
        cdroid::Fragment::onViewCreated(view, nullptr);
        // Counter (demo instance-state save/restore): display, increment, save & return home.
        cdroid::TextView* tvCounter = (cdroid::TextView*)view->findViewById(navdemo::R::id::tv_counter);
        auto showCounter = [tvCounter,this](){
            if(tvCounter) tvCounter->setText("Taps: " + std::to_string(mCounter));
        };
        showCounter();
        cdroid::Button* btnInc = (cdroid::Button*)view->findViewById(navdemo::R::id::btn_increment);
        if(btnInc) btnInc->setOnClickListener([this,showCounter](cdroid::View&){ mCounter++; showCounter(); });
        cdroid::Button* btnSave = (cdroid::Button*)view->findViewById(navdemo::R::id::btn_save_return);
        if(btnSave) btnSave->setOnClickListener([this](cdroid::View&){
            cdroid::NavController* nc = cdroid::NavHostFragment::findNavController(this);
            // popBackStack(home, inclusive=false, saveState=true): pop detail, SAVING its state, back to home.
            if(nc) nc->popBackStack("home", false, true);
        });
        // "Home" navigates via the XML <action> on detail: popUpTo=home (inclusive) clears the
        // outer back stack, leaving a single home entry — exercises <action> + popUpTo.
        cdroid::Button* btnHome = (cdroid::Button*)view->findViewById(navdemo::R::id::btn_go_home);
        if(btnHome) btnHome->setOnClickListener([this](cdroid::View&){
            cdroid::NavController* nc = cdroid::NavHostFragment::findNavController(this);
            if(nc) nc->navigate(navdemo::R::id::action_detail_to_home);
        });
        // Nested NavHostFragment drives the right pane (its own graph + back stack).
        mNestedHost = new cdroid::NavHostFragment(navdemo::R::navigation::detail_nav_graph);
        getChildFragmentManager()->beginTransaction()
            ->replace(navdemo::R::id::detail_nav_container, mNestedHost)
            .commit();
        // The nested host's NavController is created in its onCreate; drain the deferred commit so
        // onCreate has run before reading getNavController() below (otherwise it runs next frame).
        getChildFragmentManager()->executePendingTransactions();
        cdroid::NavController* nnc = mNestedHost->getNavController();
        auto bindNav = [view, nnc](int id, const char* route){
            cdroid::Button* b = (cdroid::Button*)view->findViewById(id);
            if(b) b->setOnClickListener([nnc, route](cdroid::View&){
                if(nnc){
                    // launchSingleTop + slide anim so the sub-page switch is visible.
                    cdroid::NavOptions::Builder b;
                    b.setLaunchSingleTop(true);
                    // legacy enterAnim/exitAnim omitted — SubA/B/C use setEnterTransition(Fade);
                    // collectEffects prefers a Fragment Transition over legacy anim.
                    cdroid::NavOptions* opts = b.build();
                    nnc->navigate(route, nullptr, opts);
                    delete opts;
                }
            });
        };
        bindNav(navdemo::R::id::btn_sub_a, "sub_a");
        bindNav(navdemo::R::id::btn_sub_b, "sub_b");
        bindNav(navdemo::R::id::btn_sub_c, "sub_c");
        cdroid::Button* btnPop = (cdroid::Button*)view->findViewById(navdemo::R::id::btn_sub_pop);
        if(btnPop) btnPop->setOnClickListener([nnc](cdroid::View&){ if(nnc) nnc->popBackStack(); });
        // If the caller passed an initialSub argument (e.g. from the "Go Detail (right starts B)"
        // button), navigate the nested host there instead of the default start destination sub_a.
        cdroid::Bundle* args = getArguments();
        if(args && args->containsKey("initialSub")){
            std::string initialSub = args->getString("initialSub");
            if(nnc && !initialSub.empty()) nnc->navigate(initialSub);
        }
    }
};
REGISTER_FRAGMENT(DetailFragment);

// ---- Nested sub-page fragments (right pane of the Detail master-detail) ----
class SubAFragment : public cdroid::Fragment{
public:
    void onCreate(cdroid::Bundle* savedInstanceState) override{
        cdroid::Fragment::onCreate(savedInstanceState);
        setEnterTransition(new cdroid::Slide(cdroid::Gravity::END));
        setExitTransition(new cdroid::Slide(cdroid::Gravity::END));
    }
    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container, cdroid::Bundle*) override{
        return inflater->inflate(navdemo_transition::R::layout::fragment_sub, container, false);
    }
    void onViewCreated(cdroid::View* view, cdroid::Bundle*) override{
        cdroid::Fragment::onViewCreated(view, nullptr);
        cdroid::TextView* tv = (cdroid::TextView*)view->findViewById(navdemo::R::id::tv_sub_label);
        if(tv){ tv->setText("Sub A"); tv->setBackgroundColor(0xFFFF5252); }
    }
};
REGISTER_FRAGMENT(SubAFragment);

class SubBFragment : public cdroid::Fragment{
public:
    void onCreate(cdroid::Bundle* savedInstanceState) override{
        cdroid::Fragment::onCreate(savedInstanceState);
        setEnterTransition(new cdroid::Slide(cdroid::Gravity::END));
        setExitTransition(new cdroid::Slide(cdroid::Gravity::END));
    }
    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container, cdroid::Bundle*) override{
        return inflater->inflate(navdemo_transition::R::layout::fragment_sub, container, false);
    }
    void onViewCreated(cdroid::View* view, cdroid::Bundle*) override{
        cdroid::Fragment::onViewCreated(view, nullptr);
        cdroid::TextView* tv = (cdroid::TextView*)view->findViewById(navdemo::R::id::tv_sub_label);
        if(tv){ tv->setText("Sub B"); tv->setBackgroundColor(0xFF4CAF50); }
    }
};
REGISTER_FRAGMENT(SubBFragment);

class SubCFragment : public cdroid::Fragment{
public:
    void onCreate(cdroid::Bundle* savedInstanceState) override{
        cdroid::Fragment::onCreate(savedInstanceState);
        setEnterTransition(new cdroid::Slide(cdroid::Gravity::END));
        setExitTransition(new cdroid::Slide(cdroid::Gravity::END));
    }
    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container, cdroid::Bundle*) override{
        return inflater->inflate(navdemo_transition::R::layout::fragment_sub, container, false);
    }
    void onViewCreated(cdroid::View* view, cdroid::Bundle*) override{
        cdroid::Fragment::onViewCreated(view, nullptr);
        cdroid::TextView* tv = (cdroid::TextView*)view->findViewById(navdemo::R::id::tv_sub_label);
        if(tv){ tv->setText("Sub C"); tv->setBackgroundColor(0xFF2196F3); }
    }
};
REGISTER_FRAGMENT(SubCFragment);

// ---- DialogFragmentNavigator demo: a <dialog> destination ----
class AboutDialogFragment : public cdroid::DialogFragment{
public:
    cdroid::Dialog* onCreateDialog(cdroid::Bundle* /*savedInstanceState*/) override{
        return cdroid::AlertDialog::Builder(getContext())
            .setTitle("About")
            .setMessage("DialogFragmentNavigator demo!\nThis dialog is a <dialog> destination.")
            .setPositiveButton("OK", [this](cdroid::Dialog&, int){ this->dismiss(); })
            .create();
    }
};
REGISTER_FRAGMENT(AboutDialogFragment);

class NavDemoWindow : public cdroid::FragmentActivity{
    cdroid::NavHostFragment* mNavHost;
    cdroid::Toolbar* mToolbar = nullptr;
    bool mInited = false;
public:
    NavDemoWindow() : FragmentActivity(0, 0, -1, -1){
        cdroid::ViewGroup* root = (cdroid::ViewGroup*)cdroid::LayoutInflater::from(getContext())
            ->inflate(navdemo_transition::R::layout::main, this, false);
        addView(root);
        mToolbar = (cdroid::Toolbar*)root->findViewById(navdemo::R::id::toolbar);
    }
    void onCreate(cdroid::Bundle* savedInstanceState) override{
        // Set up the NavHost in onCreate (after FragmentActivity::onCreate dispatched the host FM's
        // attach/create) — the proper lifecycle site for fragment/graph setup, and the right place
        // relative to the host FragmentManager's state for save/restore timing.
        FragmentActivity::onCreate(savedInstanceState);
        mNavHost = new cdroid::NavHostFragment(navdemo::R::navigation::nav_graph);
        getSupportFragmentManager()->beginTransaction()
            ->replace(navdemo::R::id::nav_host_container, mNavHost)
            .commit();
    }
    void onActive() override{
        cdroid::FragmentActivity::onActive();
        if(mInited) return;
        mInited = true;
        if(mToolbar){
            cdroid::NavController* nc = mNavHost->getNavController();
            if(nc) cdroid::NavigationUI::setupWithNavController(mToolbar, nc);
        }
        gMainNavController = mNavHost ? mNavHost->getNavController() : nullptr;
    }
};

// <activity> destination target: a separate FragmentActivity Window reached via ActivityNavigator,
// hosting its OWN NavHostFragment + 2 fragments — a started Activity with internal navigation, just
// like the host. Default ctor chains to FragmentActivity so `new SecondWindow()` self-registers.
class SecondAFragment : public cdroid::Fragment{
public:
    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
                               cdroid::Bundle*) override{
        return inflater->inflate(navdemo_transition::R::layout::fragment_second_a, container, false);
    }
    void onViewCreated(cdroid::View* view, cdroid::Bundle*) override{
        cdroid::Fragment::onViewCreated(view, nullptr);
        cdroid::Button* btn = (cdroid::Button*)view->findViewById(navdemo::R::id::btn_a_to_b);
        if(btn) btn->setOnClickListener([this](cdroid::View&){
            cdroid::NavController* nc = cdroid::NavHostFragment::findNavController(this);
            if(nc) nc->navigate(navdemo::R::id::action_second_a_to_b);
        });
        // Close from the fragment holding the hero target: the shared element flies back to
        // the calling window's hero (Window::close -> startReturn).
        cdroid::Button* btnClose = (cdroid::Button*)view->findViewById(navdemo::R::id::btn_a_close);
        if(btnClose) btnClose->setOnClickListener([this](cdroid::View&){
            if(auto* act = getActivity()) act->close();
        });
    }
};
REGISTER_FRAGMENT(SecondAFragment);

class SecondBFragment : public cdroid::Fragment{
public:
    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
                               cdroid::Bundle*) override{
        return inflater->inflate(navdemo_transition::R::layout::fragment_second_b, container, false);
    }
    void onViewCreated(cdroid::View* view, cdroid::Bundle*) override{
        cdroid::Fragment::onViewCreated(view, nullptr);
        cdroid::Button* btn = (cdroid::Button*)view->findViewById(navdemo::R::id::btn_b_to_c);
        if(btn) btn->setOnClickListener([this](cdroid::View&){
            cdroid::NavController* nc = cdroid::NavHostFragment::findNavController(this);
            if(nc) nc->navigate(navdemo::R::id::action_second_b_to_c);
        });
    }
};
REGISTER_FRAGMENT(SecondBFragment);

class SecondCFragment : public cdroid::Fragment{
public:
    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
                               cdroid::Bundle*) override{
        return inflater->inflate(navdemo_transition::R::layout::fragment_second_c, container, false);
    }
    void onViewCreated(cdroid::View* view, cdroid::Bundle*) override{
        cdroid::Fragment::onViewCreated(view, nullptr);
        cdroid::Button* btnHome = (cdroid::Button*)view->findViewById(navdemo::R::id::btn_go_home);
        if(btnHome) btnHome->setOnClickListener([this](cdroid::View&){
            // Cross-window: pop main window's stack back to home (clears detail/sub), then close
            // SecondWindow → return to NavDemoWindow at home.
            if(gMainNavController) gMainNavController->popBackStack(navdemo::R::id::home, false, false);
            if(auto* act = getActivity()) act->close();
        });
        cdroid::Button* btnDetail = (cdroid::Button*)view->findViewById(navdemo::R::id::btn_go_detail);
        if(btnDetail) btnDetail->setOnClickListener([this](cdroid::View&){
            // Cross-window: navigate the MAIN window to detail, then close SecondWindow.
            if(gMainNavController) gMainNavController->navigate("detail");
            if(auto* act = getActivity()) act->close();
        });
    }
};
REGISTER_FRAGMENT(SecondCFragment);

class SecondHomeFragment : public cdroid::Fragment{
public:
    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
                               cdroid::Bundle*) override{
        return inflater->inflate(navdemo_transition::R::layout::fragment_second_home, container, false);
    }
};
REGISTER_FRAGMENT(SecondHomeFragment);

class SecondDetailFragment : public cdroid::Fragment{
public:
    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
                               cdroid::Bundle*) override{
        return inflater->inflate(navdemo_transition::R::layout::fragment_second_detail, container, false);
    }
};
REGISTER_FRAGMENT(SecondDetailFragment);

class SecondWindow : public cdroid::FragmentActivity{
    cdroid::NavHostFragment* mNavHost = nullptr;
public:
    SecondWindow() : FragmentActivity(0, 0, -1, -1){
        cdroid::ViewGroup* root = (cdroid::ViewGroup*)cdroid::LayoutInflater::from(getContext())
            ->inflate(navdemo_transition::R::layout::second, this, false);
        addView(root);
    }
    void onCreate(cdroid::Bundle* savedInstanceState) override{
        cdroid::FragmentActivity::onCreate(savedInstanceState);
        // Window-level Activity transition: slide in from the right when this Activity is opened via
        // the <activity> destination, and slide back out to the right on close (cross-window return).
        // Window-level (setPos), not android.transition (content-level) — Window is the composition
        // root, so only moving the Window itself slides the surface.
        setEnterTransition(cdroid::ActivityTransition::slide(cdroid::Gravity::RIGHT));
        setReturnTransition(cdroid::ActivityTransition::slide(cdroid::Gravity::RIGHT));
        mNavHost = new cdroid::NavHostFragment(navdemo::R::navigation::second_nav_graph);
        getSupportFragmentManager()->beginTransaction()
            ->replace(navdemo::R::id::second_container, mNavHost)
            .commit();
    }
};
REGISTER_ACTIVITY(SecondWindow);

int main(int argc, const char* argv[]){
    setvbuf(stdout, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);
    cdroid::App app(argc, argv);
    new NavDemoWindow();
    return app.exec();
}
