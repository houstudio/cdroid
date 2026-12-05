#include <string>
#include <vector>
#include <unordered_map>
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include <chrono>
#include <thread>
#include <gtest/gtest.h>
#include <guienvironment.h>
#include <porting/cdlog.h>
#include <core/windowmanager.h>
#include <core/callbackbase.h>     // Runnable
#include <transition/transitionmanager.h>
#include <transition/transition.h>
#include <widget/cdwindow.h>
#include <widget/textview.h>
#include <widget/linearlayout.h>
#include <widget/framelayout.h>
#include <widget/scrollview.h>
#include <widget/listview.h>
#include <widget/adapterview.h>
#include <widget/adapter.h>
#include <drawable/colordrawable.h>
#include <text/spannablestringbuilder.h>
#include <text/spannablestring.h>       // Spanned flags
#include <text/style/characterstyles.h> // ForegroundColorSpan
#include <text/textutils.h>

using namespace cdroid;

namespace cdroid{ class Window; }

GUIEnvironment* GUIEnvironment::mInst=nullptr;
Window*         GUIEnvironment::mStage=nullptr;
Window*         GUIEnvironment::mPane=nullptr;
LinearLayout*   GUIEnvironment::mPanel=nullptr;
ViewGroup*      GUIEnvironment::mContent=nullptr;

/* The results pane (left) + its data. The pane follows the currently running
   case: the upper suite list auto-selects (and scrolls to) the running case's
   suite; the lower detail shows only that suite's cases — colored per result
   (+ green / x red / ~ gray running). Global pass/fail totals are shown in
   the header. */
namespace{
constexpr int COL_PASS = 0xFF66BB6A; // green
constexpr int COL_FAIL = 0xFFEF5350; // red
constexpr int COL_RUN  = 0xFFB0BEC5; // gray (case still running)

enum Status{ ST_RUN=0, ST_PASS=1, ST_FAIL=2 };
struct CaseRec { std::string suite, name; int status; };
struct SuiteRec{ int total=0, passed=0, failed=0; std::vector<CaseRec> cases; };

struct State{
    std::unordered_map<std::string,SuiteRec> suites;
    std::vector<std::string> order;          // suite names, first-seen order
    std::string selected;                    // suite currently shown (auto-follows the running case)
    int gp=0, gf=0;
} g;

class SuiteAdapter; // forward (defined below; used by gAdapter)

ListView*    gSuiteList =nullptr;
ScrollView*  gScroller  =nullptr;
TextView*    gDetail    =nullptr;
TextView*    gHeaderSum =nullptr;
SuiteAdapter*gAdapter   =nullptr;
bool         gBuilt     =false;
bool         gReady     =false;

const std::vector<CaseRec>& selectedCases(){
    static const std::vector<CaseRec> empty;
    auto it=g.suites.find(g.selected);
    return it!=g.suites.end()? it->second.cases : empty;
}

/* Rebuild the lower detail from the currently-selected suite. Each line is a
   colored span: + green (pass), x red (fail), ~ gray (running). One new span per
   line — the SpannableStringBuilder owns each passed-in span (addSpan takes the
   raw pointer for non-NoCopySpan spans), so never reuse a span pointer. */
void rebuildDetail(){
    if(!gDetail) return;
    SpannableStringBuilder* b=new SpannableStringBuilder();
    const auto& src=selectedCases();
    const size_t cap=50; // viewport-worth; keeps the per-case rebuild cheap
    for(size_t i = src.size()>cap? src.size()-cap : 0; i<src.size(); i++){
        const CaseRec&c=src[i];
        int col = c.status==ST_PASS?COL_PASS : c.status==ST_FAIL?COL_FAIL : COL_RUN;
        std::string mark = c.status==ST_PASS?"+ " : c.status==ST_FAIL?"x ":"~ ";
        std::string line=mark+c.name+"\n";
        b->append(TextUtils::utf8_utf16(line), new ForegroundColorSpan(col),
                  Spanned::SPAN_EXCLUSIVE_EXCLUSIVE);
    }
    gDetail->setText(b); // TextView owns b; frees prior b + its owned spans
    if(gScroller){
        Runnable r; r=[](){ if(gScroller) gScroller->fullScroll(View::FOCUS_DOWN); };
        gScroller->post(r);
    }
}

/* Upper list: one row per TestSuite. The selected row (the running case's suite)
   is highlighted. */
class SuiteAdapter:public BaseAdapter{
public:
    int getCount()const override{ return (int)g.order.size(); }
    void*getItem(int position)const override{ return nullptr; }
    long getItemId(int position)const override{ return position; }
    View*getView(int position,View*convertView,ViewGroup*/*parent*/)override{
        TextView*tv=dynamic_cast<TextView*>(convertView);
        if(!tv){
            tv=new TextView(&App::getInstance());
            tv->setLayoutParams(new AbsListView::LayoutParams(-1,52));
            tv->setTextSize(15);
            tv->setPadding(28,10,16,10);
            tv->setFocusable(false);
            tv->setGravity(Gravity::START|Gravity::CENTER_VERTICAL);
        }
        std::string label; int done=0,total=0; bool sel=false;
        if((size_t)position<g.order.size()){
            const std::string&sn=g.order[position];
            const SuiteRec&sr=g.suites[sn];
            label=sn; done=sr.passed+sr.failed; total=sr.total;
            sel=(g.selected==sn);
        }
        char tail[32]; snprintf(tail,sizeof tail,"  %d/%d",done,total);
        tv->setText((sel?"> ":"  ")+label+tail);
        tv->setTextColor(sel?0xFFFFFFFF:0xFFB0BEC5);
        tv->setBackgroundColor(sel?0xFF2E3C44:0x00000000);
        return tv;
    }
};

void refreshSummary(){
    if(gAdapter) gAdapter->notifyDataSetChanged();
    if(gHeaderSum){
        char buf[96];
        snprintf(buf,sizeof buf,"P:%d  F:%d  T:%d",g.gp,g.gf,g.gp+g.gf);
        gHeaderSum->setText(buf);
    }
}

/* Manual click still works for inspection, but OnTestStart auto-follows the
   running case and overrides it. */
void selectAt(int position){
    if((size_t)position<g.order.size()){
        g.selected=g.order[position];
        if(gSuiteList) gSuiteList->setSelection(position);
        refreshSummary();
        rebuildDetail();
    }
}

int indexOfSuite(const std::string&sn){
    for(size_t i=0;i<g.order.size();i++) if(g.order[i]==sn) return (int)i;
    return -1;
}

/* ---- per-case hang watchdog -----------------------------------------------
   A case that deadlocks (looper spin, registry re-entry, ...) would otherwise
   block RUN_ALL_TESTS forever and cost the whole batch's results + any vg
   artifacts measured at a timeout kill. One watchdog thread for the whole run:
   each OnTestStart arms a deadline, OnTestEnd disarms; on expiry we name the
   case (its [ RUN ] line is already on stdout) and abort() so runners fail
   loudly with an immediate diagnosis. Budget: GUI_TEST_TIMEOUT_MS env
   (default 60s — the slowest suite averages <1s/case; 0 disables). */
std::atomic<int64_t> gHangDeadlineUptimeMs{0};  // 0 = disarmed (between cases)
std::atomic<int64_t> gTestBudgetMs{60000};
std::atomic<bool>    gWatchdogStop{false};
std::thread          gWatchdogThread;

void watchdogLoop(){
    while(!gWatchdogStop.load(std::memory_order_relaxed)){
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        const int64_t deadline = gHangDeadlineUptimeMs.load(std::memory_order_relaxed);
        if(deadline == 0) continue;
        if((int64_t)cdroid::SystemClock::uptimeMillis() > deadline){
            const testing::TestInfo* info = testing::UnitTest::GetInstance()->current_test_info();
            fprintf(stderr, "\n*** gui_test WATCHDOG: per-case budget %lld ms exceeded%s%s ***\n",
                    (long long)gTestBudgetMs.load(),
                    info ? " — hung case: " : "",
                    info ? info->test_suite_name() : "");
            if(info) fprintf(stderr, "***   %s.%s ***\n", info->test_suite_name(), info->name());
            fflush(stderr);
            abort();
        }
    }
}

void buildDrawer(){
    if(gBuilt) return; gBuilt=true;
    LinearLayout*panel=GUIEnvironment::panel();
    panel->setBackgroundColor(0xEE0E1419);

    // header bar: title + global totals + close button
    LinearLayout*head=new LinearLayout(&App::getInstance());
    head->setOrientation(LinearLayout::HORIZONTAL);
    head->setBackgroundColor(0xFF1B262C);
    TextView*title=new TextView(&App::getInstance()); title->setText("Test Results");
    title->setTextSize(18);
    title->setTextColor(0xFFECEFF1);
    title->setPadding(24,0,0,0);
    title->setGravity(Gravity::START|Gravity::CENTER_VERTICAL);
    head->addView(title,new LinearLayout::LayoutParams(-2,56));
    gHeaderSum=new TextView(&App::getInstance());
    gHeaderSum->setTextSize(15);
    gHeaderSum->setTextColor(0xFFB0BEC5);
    gHeaderSum->setPadding(12,0,0,0);
    gHeaderSum->setGravity(Gravity::START|Gravity::CENTER_VERTICAL);
    head->addView(gHeaderSum,new LinearLayout::LayoutParams(-2,56));
    View*spacer=new View(&App::getInstance());
    head->addView(spacer,new LinearLayout::LayoutParams(0,0,1.0f));
    panel->addView(head,new LinearLayout::LayoutParams(-1,56));

    // upper: suite list (selectable) — auto-follows the running case.
    // Scrollbars off for the same reason as gScroller below: setSelection
    // re-arms the fade-delay message on every case.
    gSuiteList=new ListView(&App::getInstance());
    gSuiteList->setVerticalScrollBarEnabled(false);
    gSuiteList->setHorizontalScrollBarEnabled(false);
    gSuiteList->setBackgroundColor(0xFF141B22);
    gAdapter=new SuiteAdapter();
    gSuiteList->setAdapter(gAdapter);
    gSuiteList->setOnItemClickListener([](AdapterView&,View&,int pos,long){
        selectAt(pos);
    });
    gSuiteList->setSelector(new ColorDrawable(0x22FFFFFF));
    panel->addView(gSuiteList,new LinearLayout::LayoutParams(-1,0,1.0f));

    // lower: per-case detail for the current suite (scrollable, span-colored).
    // Scrollbars off: the pane auto-follows via fullScroll, so they are pure
    // noise — and awakenScrollBars keeps a ~1.6s fade-delay message armed in
    // the queue after every rebuild, which makes pumpUntilIdle() grind its
    // full timeout in every test that waits on it.
    gScroller=new ScrollView(&App::getInstance());
    gScroller->setVerticalScrollBarEnabled(false);
    gScroller->setHorizontalScrollBarEnabled(false);
    gScroller->setBackgroundColor(0xFF0C1116);
    gDetail=new TextView(&App::getInstance());
    gDetail->setTextSize(13);
    gDetail->setTextColor(0xFFECEFF1);
    gDetail->setPadding(24,14,16,14);
    gScroller->addView(gDetail);
    panel->addView(gScroller,new LinearLayout::LayoutParams(-1,0,2.0f));
}

/* One-shot setup that must run after GUIEnvironment::SetUp built the tree. gtest
   fires OnTestProgramStart before Environment::SetUp, so guard on the panel being
   ready; the first OnTestStart (which always runs after SetUp) finishes the job. */
void ensureReady(const testing::UnitTest*unit){
    if(gReady) return;
    if(!GUIEnvironment::panel()) return;
    buildDrawer();
    /* CDROID's AttachInfo defaults mInTouchMode=true (Android defaults false).
       With no input in this harness the ListView stays in touch mode, which
       makes setSelectionFromTop() skip setting the selected position and so it
       never scrolls. Force BOTH windows out of touch mode so the suite list
       auto-scrolls to the running case (the list lives in the pane window). */
    if(Window*s=GUIEnvironment::stage()) s->ensureTouchMode(false);
    if(Window*p=GUIEnvironment::paneWindow()) p->ensureTouchMode(false);
    if(unit){
        for(int i=0;i<unit->total_test_suite_count();i++){
            const testing::TestSuite*ts=unit->GetTestSuite(i);
            if(!ts) continue;
            const std::string name=ts->name();
            if(g.suites.find(name)==g.suites.end()) g.order.push_back(name);
            g.suites[name].total=ts->test_to_run_count();
        }
    }
    refreshSummary();
    rebuildDetail();
    pumpFor(40);
    gReady=true;
}
}//namespace

class GuiTestListener:public testing::EmptyTestEventListener{
public:
    void OnTestProgramStart(const testing::UnitTest&unit)override{
        ensureReady(&unit);
    }
    void OnTestProgramEnd(const testing::UnitTest&)override{
        gWatchdogStop.store(true, std::memory_order_relaxed);
        if(gWatchdogThread.joinable()) gWatchdogThread.join();
    }
    void OnTestStart(const testing::TestInfo&)override{
        ensureReady(testing::UnitTest::GetInstance());
        if(gTestBudgetMs.load() > 0){
            gHangDeadlineUptimeMs.store(
                (int64_t)cdroid::SystemClock::uptimeMillis() + gTestBudgetMs.load(),
                std::memory_order_relaxed);
        }
        const testing::TestInfo&info = *testing::UnitTest::GetInstance()->current_test_info();
        const std::string suite=info.test_suite_name();
        const std::string name =info.name();
        if(g.suites.find(suite)==g.suites.end()) g.order.push_back(suite);
        CaseRec rec{suite,name,ST_RUN};
        g.suites[suite].cases.push_back(rec);
        // auto-follow: select the running case's suite and pin it to the top of
        // the list so the current item is always visible.
        g.selected=suite;
        int idx=indexOfSuite(suite);
        if(gSuiteList && idx>=0) gSuiteList->setSelection(idx);
        /* Light touch only: the detail rebuild and the suite-list rebind run
           at OnTestEnd with the settled result — at OnTestStart they would
           just repaint a "~ running" line and cost a full rebind each, twice
           per case across 1500+ cases. */
    }
    void OnTestEnd(const testing::TestInfo&info)override{
        gHangDeadlineUptimeMs.store(0, std::memory_order_relaxed); // disarm first
        const std::string suite=info.test_suite_name();
        const bool failed=info.result()->Failed();
        const int  st=failed?ST_FAIL:ST_PASS;

        if(failed){
            /* Failure isolation: a case may die mid-flight (exception, hung
               transition) leaving the global transition registries armed over
               half-dead trees — the next case inherits that state (one bad
               dispatch once hung the case right after). Cancel every running
               transition (its end listener scrubs dead views and releases the
               displaced registry — the drain-time GC moment), drop pending
               roots, then drain the looper. All via the public statics. */
            auto& running = TransitionManager::getRunningTransitions();
            for(size_t i = 0; i < running.size(); i++){
                std::vector<Transition*> snapshot = running.valueAt(i); // cancel mutates the map
                for(Transition* t : snapshot) t->cancel();
            }
            TransitionManager::getPendingTransitions().clear();
            pumpUntilIdle(300);
        }
        auto sit=g.suites.find(suite);
        if(sit!=g.suites.end()){
            for(auto it=sit->second.cases.rbegin(); it!=sit->second.cases.rend(); ++it){
                if(it->name==info.name() && it->status==ST_RUN){ it->status=st; break; }
            }
            if(failed) sit->second.failed++; else sit->second.passed++;
        }
        if(failed) g.gf++; else g.gp++;

        refreshSummary();
        if(g.selected==suite) rebuildDetail();

        // reset the test screen for the next case (the results pane is a sibling → untouched).
        // removeAllViews DETACHES WITHOUT DELETING (viewgroup.cc:2291) — like
        // the case-8 family's bare removeWindow below, the detached views
        // (and their SLA clones / listeners / LayoutParams) were orphaned
        // whole: every case stranded its content subtree in vg. The test
        // harness owns the stage content; free it on detach.
        ViewGroup*content=GUIEnvironment::content();
        if(content){
            const int n=content->getChildCount();
            for(int i=0;i<n;i++){
                View*child=content->getChildAt(i);
                content->removeViewInLayout(child); // detach without delete
                delete child;                       // the harness owns it
            }
        }
        // drop stray windows (dialogs / edge windows) the case may have
        // created — Window::close() is the whole story: removeWindow +
        // onDestroy + posted delete, transition-aware (finishClose). The old
        // bare removeWindow never freed them: every case leaked its window
        // object plus the WindowManager addWindow token record (case-8 family).
        /* Identity gate via the paneWindow() accessor (r2-critic GAP 3): in
           -ci paneWindow() is nullptr, so the predicate collapses to today's
           `w != stage` sweep EXACTLY — toasts, accent popups and stray IME
           windows keep being closed there. A window-type gate would exempt
           them in every mode and change -ci behavior (R1 violation). The
           accessor form stays current if the pane is ever rebuilt, and the
           pane itself is the only other exemption in bare mode. */
        std::vector<Window*>wins;
        WindowManager&wm=WindowManager::getInstance();
        Window*stage=GUIEnvironment::stage();
        Window*pane=GUIEnvironment::paneWindow();
        if(wm.getWindows(wins)>0){
            for(auto* w: wins)
                if(w!=stage && w!=pane) w->close();
        }
        pumpFor(5);
        /* Fresh-Activity parity (plan A): recycle the stage itself in pure
           mode - the shared observer, stage queue and focus/touch-mode state
           die with the old window; the next case starts on a virgin stage.
           The structural end of the cross-suite pollution family.
           Results-pane mode keeps the long-lived stage (recycleStage early-
           returns on mBuildResultsUI), so its stale focus/touch-mode state
           gets the light reset instead. */
        if(GUIEnvironment::isResultsUIMode())
            GUIEnvironment::resetCaseLight();   // long-lived stage: light reset
        else
            GUIEnvironment::recycleStage();      // fresh window per case (plan A)
    }
};

/* Suites whose cases show UI on screen for human inspection (demo-style:
   build a screen, pumpFor, look at it). They are excluded from the default
   pure-logic regression run — run them alone with -visual, or mix everything
   back in with -all. When adding a new visual test, add its suite name here.
   Suite names must stay unique vs the pure suites (they are used verbatim in
   the gtest filter). */
const char*const VISUAL_SUITES[]={
    "LAYOUT","EDITTEXT","EDGEEFFECT","VIEWPAGER","WIDGET","APP","DIALOG","CDCONTEXT",
    "FOCUS","ANIMATORINFLATOR","DRAWABLE_CDT","SCENE",
    "BaseKeyListenerTest","MultiTapKeyListenerTest",
    /* Retired members (ANIMATOR hand-written cases -> AnimatorCts family,
       IMAGE = hand-written image_unittests -> ImageViewCts) were dropped after
       the banner had warned "unknown suite" on every run — the replacements
       live in the pure (default) set. */
};

/* A-class cases: they live inside a visual suite yet never paint anything
   (animator cache/keyframe sampling, app logic, key-listener input, never-shown
   dialogs, empty-view stubs). They belong to the pure regression gate, so the
   visual set is enumerated per case and this table removes the exceptions.
   Suite wildcards cannot express "S.* minus S.case" — gtest filters have no
   subtraction — hence the enumeration. Keep the names verbatim: a typo here
   silently lets the case stay visual. */
const char*const PURE_CASES[]={
    /* ANIMATORINFLATOR: offscreen cache/keyframes assertions, never addView */
    "ANIMATORINFLATOR.statelistanimator_scale_runs","ANIMATORINFLATOR.animator_cache_double_load",
    "ANIMATORINFLATOR.sla_cache_double_load","ANIMATORINFLATOR.constantstate_newinstance_independent",
    "ANIMATORINFLATOR.slide_in_left","ANIMATORINFLATOR.interpolator_cache_id_keyed",
    "ANIMATORINFLATOR.keyframes_uniform_interpolation","ANIMATORINFLATOR.keyframes_nonuniform_fractions",
    "ANIMATORINFLATOR.keyframes_single_value_hasvalue","ANIMATORINFLATOR.keyframes_clone_independent",
    "ANIMATORINFLATOR.keyframes_xml","ANIMATORINFLATOR.pathkeyframes_sampling",
    "ANIMATORINFLATOR.pathxy_xml","ANIMATORINFLATOR.pathdata_animator_start",
    /* APP: pure argument/exec/velocity logic, no view built */
    "APP.EmptyArgs","APP.exec","APP.getStringVariadic","APP.add","APP.velocity",
    /* key listeners: Editable assertions, no UI */
    "BaseKeyListenerTest.Backspace","BaseKeyListenerTest.Backspace_withShift",
    "BaseKeyListenerTest.Backspace_withAlt","BaseKeyListenerTest.Backspace_withSendKeys",
    "BaseKeyListenerTest.Backspace_withCtrl","BaseKeyListenerTest.ForwardDelete_withCtrl",
    "BaseKeyListenerTest.PressKey","BaseKeyListenerTest.OnKeyOther",
    "MultiTapKeyListenerTest.Constructor","MultiTapKeyListenerTest.OnSpanChanged",
    "MultiTapKeyListenerTest.OnKeyDown_capitalizeNone","MultiTapKeyListenerTest.OnKeyDown_capitalizeCharacters",
    "MultiTapKeyListenerTest.OnKeyDown_capitalizeSentences","MultiTapKeyListenerTest.OnKeyDown_capitalizeWords",
    "MultiTapKeyListenerTest.GetInstance","MultiTapKeyListenerTest.OnSpanRemoved",
    "MultiTapKeyListenerTest.GetInputType",
    /* CDCONTEXT logic group: empty clips, package name / dirs / prefs */
    "CDCONTEXT.Clip2","CDCONTEXT.Clip3","CDCONTEXT.PackageNameIsStableManifestId",
    "CDCONTEXT.DataDirsFollowAospShape","CDCONTEXT.PrefsReadLegacyFlatStore",
    /* DIALOG never-shown / lifecycle family: the popup must never be visible */
    "DIALOG.PopupMenuNeverShownDelete","DIALOG.PopupMenuLegacyDeleteAfterDismiss",
    "DIALOG.WindowDoubleClose","DIALOG.DismissAfterExternalWindowClose",
    "DIALOG.ShowAfterExternalWindowClose",
    /* stragglers: text/keys/view stubs with nothing to look at */
    "EDITTEXT.setTextDoorsAreEditable","WIDGET.View","WIDGET.TextView",
    "SCENE.NoPairFallsBackToWindowEnter"
};

static bool isPureCase(const std::string&full){
    for(const char*c:PURE_CASES) if(full==c) return true;
    return false;
}

/* Enumerate every case of every VISUAL_SUITES member, minus PURE_CASES. The
   case-level granularity is what lets the A-class cases join the pure run
   while the rest of their suite stays visual. `excluded` receives the pattern
   count; `warn` prints the unknown-suite banner warning. */
std::string visualFilter(int*excluded=nullptr,bool warn=false){
    const testing::UnitTest*unit=testing::UnitTest::GetInstance();
    std::string f; int n=0;
    for(const char*s:VISUAL_SUITES){
        const testing::TestSuite*ts=nullptr;
        for(int i=0;i<unit->total_test_suite_count();i++){
            const testing::TestSuite*t=unit->GetTestSuite(i);
            if(t&&!strcmp(t->name(),s)){ ts=t; break; }
        }
        if(ts==nullptr){
            if(warn) printf("*** WARNING: VISUAL_SUITES lists unknown suite '%s' (typo?) ***\n",s);
            continue;
        }
        for(int j=0;j<ts->total_test_count();j++){
            const testing::TestInfo*ti=ts->GetTestInfo(j);
            const std::string full=std::string(s)+"."+ti->name();
            if(isPureCase(full)) continue;
            if(!f.empty()) f+=':';
            f+=full; n++;
        }
    }
    if(excluded) *excluded=n;
    return f;
}

/* Run-mode selection, applied via the gtest filter:
     (default)  pure-logic regression — visual suites excluded
     -visual    only the on-screen suites
     -all       everything (pre-split behavior)
     -ci        lean runner: skip the on-screen results pane (no per-case UI
                rebind; for batch/shard/vg runs where nobody is watching)
   An explicit --gtest_filter on the command line always wins. */
int main(int argc,char*argv[])
{
    bool visual=false, all=false, ci=false;
    /* Strip our own mode flags first so neither LogParseModules, gtest, nor
       App ever sees them (unknown flags are not tolerated everywhere). */
    int kept=0;
    for(int i=0;i<argc;i++){
        if(!strcmp(argv[i],"-visual")){ visual=true; continue; }
        if(!strcmp(argv[i],"-all"))   { all=true;    continue; }
        if(!strcmp(argv[i],"-ci"))    { ci=true;     continue; }
        argv[kept++]=argv[i];
    }
    argc=kept;
    /* Must scan before InitGoogleTest — gtest removes its own args from argv. */
    bool explicitFilter=false;
    for(int i=0;i<argc;i++)
        if(!strncmp(argv[i],"--gtest_filter",14)){ explicitFilter=true; break; }

    if(const char* budget=getenv("GUI_TEST_TIMEOUT_MS")){
        gTestBudgetMs.store(atoll(budget));
    }

    LogParseModules(argc,(const char**)argv);
    testing::InitGoogleTest(&argc,argv);
    if(!explicitFilter){
        const std::string vf=visualFilter();
        if(visual)                    testing::GTEST_FLAG(filter)=vf;
        else if(!all&&!vf.empty())    testing::GTEST_FLAG(filter)="-"+vf;
    }

    /* Loud mode banner: a "full" run must never silently skip suites. Print
       the effective selection and — in the default pure mode — exactly which
       visual suites (and how many cases) are excluded, plus the switches. */
    {
        const testing::UnitTest* unit = testing::UnitTest::GetInstance();
        const int total   = unit->total_test_count();
        const char* mode  = visual ? "visual-only" : (all ? "all" : "pure (default)");
        /* No "running N of M" here: gtest applies the filter lazily (at
           RunAllTests), so the to-run count is not available yet. */
        printf("*** gui_test mode: %s%s — %d cases registered ***\n",
               mode, explicitFilter ? ", explicit --gtest_filter" : "", total);
        if(!visual && !all && !explicitFilter){
            int excluded = 0;
            visualFilter(&excluded,true);
            std::string names;
            for(const char* s:VISUAL_SUITES){
                if(!names.empty()) names += ", ";
                names += s;
            }
            printf("*** %d visual suites / %d cases excluded (case-level): %s\n",
                   (int)(sizeof(VISUAL_SUITES)/sizeof(VISUAL_SUITES[0])), excluded, names.c_str());
            printf("*** %d A-class cases ride the pure run (PURE_CASES) ***\n",
                   (int)(sizeof(PURE_CASES)/sizeof(PURE_CASES[0])));
            printf("*** use -all (everything) or -visual (excluded set only) ***\n");
        }
        fflush(stdout);
    }

    gWatchdogThread = std::thread(watchdogLoop);
    ::testing::AddGlobalTestEnvironment(new GUIEnvironment(argc,(const char**)argv, !ci));
    ::testing::UnitTest::GetInstance()->listeners().Append(new GuiTestListener);
    return RUN_ALL_TESTS();
}
