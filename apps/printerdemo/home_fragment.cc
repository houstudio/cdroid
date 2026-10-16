/*********************************************************************************
 * HomeFragment — control-panel dashboard: status, ink (K/C/M/Y), paper, job
 * counters, and the function grid. Renders the activity-scoped PrinterViewModel
 * (bindPrinter — the layouts hold no hardcoded telemetry); cards navigate via
 * the NavHostFragment's NavController.
 *********************************************************************************/
#include <cdroid.h>
#include <fragment/fragment.h>
#include <fragment/fragmentfactory.h>
#include <navigation/navcontroller.h>
#include <transition/transitionmanager.h>
#include <transition/fade.h>
#include <transition/slide.h>
#include <animation/valueanimator.h>
#include <drawable/gradientdrawable.h>
#include <widget/adapter.h>
#include <widget/spinner.h>
#include <widget/textview.h>
#include <widget/toast.h>
#include <widget/R.h>
#include "printer_common.h"
#include "printerportal.h"
#include "R.h"

#include <atomic>
#include <memory>

static void setWeight(cdroid::View* v, float w){
    if(!v) return;
    auto* lp = (cdroid::LinearLayout::LayoutParams*)v->getLayoutParams();
    if(lp){ lp->weight = w; v->requestLayout(); }
}

// Pushes the ViewModel's state into the Home dashboard views (ink bars, paper,
// status, job counters). Called from HomeFragment.onViewCreated so the first frame
// already reflects the model; re-runs each time Home's view is recreated.
static void bindPrinter(cdroid::View* root, printerdemo::PrinterViewModel& vm){
    namespace R = printerdemo::R;
    /* Ink: one column per tank of the LIVE list. The demo defaults are the
     * K/C/M/Y quartet, but once real telemetry lands (IPP marker-names /
     * marker-levels: refreshTelemetry -> applyTelemetry) the list rebuilds
     * with the printer's actual tank set — a mono laser shows one bar, a
     * photo printer six. Columns are built in code against the live theme
     * (themedColor) and owned here: collect+delete on every rebuild. */
    if(cdroid::LinearLayout* inkRow = (cdroid::LinearLayout*)root->findViewById(printerdemo::R::id::ink_row)){
        std::vector<cdroid::View*> oldColumns;
        for(int i = 0; i < inkRow->getChildCount(); i++)
            oldColumns.push_back(inkRow->getChildAt(i));
        inkRow->removeAllViews();
        for(cdroid::View* column : oldColumns) delete column;
        cdroid::Context* ctx = root->getContext();
        if(ctx != nullptr){
            const float density = ctx->getDisplayMetrics().density;
            auto dp = [density](int v){ return (int)(v * density + 0.5f); };
            const uint32_t track = themedColor(*ctx, R::attr::progressTrack, 0xFFE0E0E0);
            const uint32_t textPrimary = themedColor(*ctx, cdroid::R::attr::textColorPrimary, 0xFF1D1D1F);
            const uint32_t textSecondary = themedColor(*ctx, cdroid::R::attr::textColorSecondary, 0xFF8A929C);
            /* Black-family fill is theme-resolved (?attr/inkBlackFill): the
             * light-theme near-black marker color is invisible on the dark
             * track (the ink_fill_k_dark theme item exists for exactly this). */
            const uint32_t inkBlack = themedColor(*ctx, R::attr::inkBlackFill, 0xFF1D1D1F);
            for(const printerdemo::InkCartridge& ink : vm.getInks()){
                // Column: vertical bar (track pill + spacer/fill weights) over
                // a label row (marker name + percent).
                auto* column = new cdroid::LinearLayout(ctx);
                column->setOrientation(cdroid::LinearLayout::VERTICAL);
                column->setGravity(cdroid::Gravity::CENTER_HORIZONTAL);
                auto* bar = new cdroid::LinearLayout(ctx);
                bar->setOrientation(cdroid::LinearLayout::VERTICAL);
                bar->setWeightSum(100);
                bar->setPadding(dp(3), dp(3), dp(3), dp(3));
                auto* trackShape = new cdroid::GradientDrawable();
                trackShape->setColor(track);
                trackShape->setCornerRadius(dp(4));
                bar->setBackground(trackShape);
                const int percent = ink.percent();
                auto* space = new cdroid::View(ctx);
                auto* fill = new cdroid::View(ctx);
                auto* fillShape = new cdroid::GradientDrawable();
                fillShape->setColor(ink.color == (int)0xFF2E3440 ? inkBlack : (uint32_t)ink.color);
                fillShape->setCornerRadius(dp(3));
                fill->setBackground(fillShape);
                bar->addView(space, new cdroid::LinearLayout::LayoutParams(
                        cdroid::ViewGroup::LayoutParams::MATCH_PARENT, 0, 100.0f - percent));
                bar->addView(fill, new cdroid::LinearLayout::LayoutParams(
                        cdroid::ViewGroup::LayoutParams::MATCH_PARENT, 0, (float)percent));
                column->addView(bar, new cdroid::LinearLayout::LayoutParams(dp(30), dp(80)));

                auto* labelRow = new cdroid::LinearLayout(ctx);
                labelRow->setOrientation(cdroid::LinearLayout::HORIZONTAL);
                auto* label = new cdroid::TextView(ctx);
                label->setText(ink.label);
                label->setTextSize(13);
                label->setTypeface(cdroid::Typeface::DEFAULT, cdroid::Typeface::BOLD);
                label->setTextColor(textPrimary);
                label->setSingleLine(true);   // long IPP marker names ellipsize
                label->setEllipsize(cdroid::TextUtils::TruncateAt::END);
                auto* pct = new cdroid::TextView(ctx);
                // One decimal only when nonzero: 850 -> "85%", 845 -> "84.5%".
                int whole = ink.level / 10, tenths = ink.level % 10;
                std::string s = std::to_string(whole);
                if(tenths) s += "." + std::to_string(tenths);
                pct->setText(s + "%");
                pct->setTextSize(11);
                pct->setTextColor(percent < ink.lowThreshold ? themedColor(*ctx, R::attr::inkLowWarning, 0xFFEF6C00) : textSecondary);
                auto* pctMargin = new cdroid::LinearLayout::LayoutParams(
                        cdroid::ViewGroup::LayoutParams::WRAP_CONTENT,
                        cdroid::ViewGroup::LayoutParams::WRAP_CONTENT);
                pctMargin->leftMargin = dp(4);
                labelRow->addView(label);
                labelRow->addView(pct, pctMargin);
                auto* labelParams = new cdroid::LinearLayout::LayoutParams(
                        cdroid::ViewGroup::LayoutParams::WRAP_CONTENT,
                        cdroid::ViewGroup::LayoutParams::WRAP_CONTENT);
                labelParams->topMargin = dp(6);
                column->addView(labelRow, labelParams);
                inkRow->addView(column, new cdroid::LinearLayout::LayoutParams(0,
                        cdroid::ViewGroup::LayoutParams::WRAP_CONTENT, 1.0f));
            }
        }
    }

    // Paper tray.
    const auto& paper = vm.getPaper();
    int ppct = paper.percent();
    setWeight(root->findViewById(printerdemo::R::id::paper_fill), (float)ppct);
    setWeight(root->findViewById(printerdemo::R::id::paper_space), (float)(100 - ppct));
    if(cdroid::TextView* t = (cdroid::TextView*)root->findViewById(printerdemo::R::id::paper_pct)) t->setText(std::to_string(ppct) + "%");
    if(cdroid::TextView* t = (cdroid::TextView*)root->findViewById(printerdemo::R::id::paper_sheets)) t->setText(root->getContext()->getString(printerdemo::R::string::paper_summary, {std::to_string(paper.remaining)}));
    if(cdroid::TextView* t = (cdroid::TextView*)root->findViewById(printerdemo::R::id::paper_name)) t->setText(vm.getPaperTrayName());

    // Status + network.
    if(cdroid::TextView* t = (cdroid::TextView*)root->findViewById(printerdemo::R::id::status_text)) t->setText(vm.getStatusText());
    if(cdroid::TextView* t = (cdroid::TextView*)root->findViewById(printerdemo::R::id::network_text)) t->setText(vm.getNetwork());

    // Job counters.
    auto setNum = [root](int id, int n){
        if(cdroid::TextView* t = (cdroid::TextView*)root->findViewById(id)) t->setText(std::to_string(n));
    };
    setNum(printerdemo::R::id::stat_prints, vm.getTotalPrints());
    setNum(printerdemo::R::id::stat_scans,  vm.getTotalScans());
    setNum(printerdemo::R::id::stat_copies, vm.getTotalCopies());
    setNum(printerdemo::R::id::stat_maint,  vm.getTotalMaintenance());
}

// ---------------------------------------------------------------------------
class HomeFragment : public cdroid::Fragment{
    cdroid::ValueAnimator* mHeroAnim = nullptr;
    // Printer bar (default-printer Spinner + refresh): adapter is app-owned
    // (the AdapterView keeps a raw pointer), freed in onDestroy/dtor like the
    // scan page's DPI adapter; the portal ticket keeps the live list feed.
    cdroid::ArrayAdapter<std::string>* mPrinterAdapter = nullptr;
    cdroid::Spinner* mPrinterSpinner = nullptr;
    int64_t mListenerTicket = 0;
    bool mSyncingSpinner = false;   // programmatic setSelection echo guard
    std::shared_ptr<std::atomic<bool>> mAlive = std::make_shared<std::atomic<bool>>(false);
public:
    ~HomeFragment() override {
        /* Retire the portal feed first (purge/exit can skip onDestroyView),
         * then honor the adapter-outlives-views contract before freeing:
         * setAdapter(nullptr) detaches while the adapter is provably alive
         * (the popup's swap path unregisters its observers) and nulls the
         * view's data pointer (onMeasure/measureContentWidth and
         * layout/makeView are null-safe). Without it, the purge path's
         * interval between member death and the window sweep is exposed to
         * queued traversals (~WindowManager drains messages before
         * sweeping) and the popup teardown would unregister through a
         * freed adapter — a contract violation that now faults loudly. */
        detach();
        if (mPrinterSpinner != nullptr) mPrinterSpinner->setAdapter(nullptr);
        delete mPrinterAdapter;
        mPrinterAdapter = nullptr;
    }
    void onCreate(cdroid::Bundle* savedInstanceState) override{
        cdroid::Fragment::onCreate(savedInstanceState);
        setEnterTransition(new cdroid::Slide(cdroid::Gravity::START));
        setExitTransition(new cdroid::Slide(cdroid::Gravity::START));
    }
    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
                               cdroid::Bundle*) override{
        return inflater->inflate(printerdemo::R::layout::fragment_home, container, false);
    }
    void onViewCreated(cdroid::View* view, cdroid::Bundle*) override{
        cdroid::Fragment::onViewCreated(view, nullptr);
        auto go = [this, view](int cardId, int actionId){
            cdroid::View* card = view->findViewById(cardId);
            if(card) card->setOnClickListener([this, actionId](cdroid::View&){
                if(cdroid::NavController* nc = navControllerOf(this)) nc->navigate(actionId);
            });
        };
        go(printerdemo::R::id::card_copy,     printerdemo::R::id::action_home_to_copy);
        go(printerdemo::R::id::card_scan,     printerdemo::R::id::action_home_to_scan);
        go(printerdemo::R::id::card_maintain, printerdemo::R::id::action_home_to_maintain);
        go(printerdemo::R::id::card_settings, printerdemo::R::id::action_home_to_settings);
        // Local-file print lives behind the gated print stack; without it the
        // hero card drops out entirely (same self-hiding as the maintain row).
        // Local-file print + the printer picker live in the ink card's right
        // column (printer_bar); without the gated print stack the whole column
        // drops out (same self-hiding as the maintain row).
        if(cdroid::View* printBar = view->findViewById(printerdemo::R::id::printer_bar)){
            if(printerdemo::PrinterPortal::available()){
                go(printerdemo::R::id::card_print, printerdemo::R::id::action_home_to_print);
            }else{
                printBar->setVisibility(cdroid::View::GONE);
            }
        }

        // Default-printer Spinner inside the ink card's right column: pick =
        // set default; the dropdown's "正在搜索打印机…" placeholder doubles as
        // the discovery-state hint (no separate refresh affordance). The
        // portal's change feed repopulates the Spinner as mDNS lands.
        if(printerdemo::PrinterPortal::available()){
            mAlive->store(true);
            mPrinterSpinner = (cdroid::Spinner*)view->findViewById(
                    printerdemo::R::id::spinner_printer);
            if(mPrinterSpinner != nullptr){
                delete mPrinterAdapter;   // view re-created: the old adapter's tree is gone
                mPrinterAdapter = new cdroid::ArrayAdapter<std::string>(
                        getContext(), printerdemo::R::layout::spinner_item,
                        printerdemo::R::id::spinner_item_text);
                mPrinterAdapter->setDropDownViewResource(
                        printerdemo::R::layout::spinner_item_dropdown);
                // Fill BEFORE setAdapter (the scan page's order): handing over
                // an EMPTY adapter binds selection INVALID and the closed row
                // stays blank — the late-fill data-change path never re-renders
                // it here (blank pill, no text and no arrow, pixel-verified).
                fillPrinterAdapter();
                mPrinterSpinner->setAdapter(mPrinterAdapter);
                cdroid::AdapterView::OnItemSelectedListener pick;
                pick.onItemSelected = [this](cdroid::AdapterView&, cdroid::View&,
                        int position, long){
                    if(mSyncingSpinner || getContext() == nullptr) return;
                    // Row map below the live printers: [status row when the
                    // list is empty] then the built-in refresh action row.
                    const auto printers = printerdemo::PrinterPortal::getPrinters();
                    const int refreshPos = (int)printers.size()
                            + (printers.empty() ? 1 : 0);
                    if(position == refreshPos){
                        // Selecting the refresh option kicks a discovery pass
                        // and restores the closed row onto the default printer.
                        printerdemo::PrinterPortal::rescan();
                        cdroid::Toast::makeText(getContext(), getContext()->getString(printerdemo::R::string::home_searching),
                                cdroid::Toast::LENGTH_SHORT)->show();
                        mSyncingSpinner = true;
                        if(mPrinterSpinner != nullptr)
                            mPrinterSpinner->setSelection(defaultPrinterIndex());
                        mSyncingSpinner = false;
                        return;
                    }
                    // A real printer row; the status row past the end no-ops.
                    if(position < 0 || position >= (int)printers.size()) return;
                    // Echo guard: AdapterView delivers the programmatic
                    // setSelection ((re)bind, change-feed restore) at layout
                    // time — after any bracketing flag resets. Those echoes
                    // carry the CURRENT default, so staying quiet when the
                    // pick is already the default swallows them; a real user
                    // re-pick of the same printer needs no toast either.
                    const bool wasDefault = printerdemo::PrinterPortal::getDefaultPrinter()
                            == printers[position].localId;
                    if(!wasDefault && printerdemo::PrinterPortal::setDefaultPrinter(
                            printers[position].localId)){
                        cdroid::Toast::makeText(getContext(),
                                getContext()->getString(printerdemo::R::string::home_default, {printers[position].name}),
                                cdroid::Toast::LENGTH_SHORT)->show();
                    }
                };
                mPrinterSpinner->setOnItemSelectedListener(pick);
                mSyncingSpinner = true;
                mPrinterSpinner->setSelection(defaultPrinterIndex());
                mSyncingSpinner = false;
            }
            mListenerTicket = printerdemo::PrinterPortal::addPrintersChangedListener(
                    [this, alive = mAlive]{
                        if(!alive->load()) return;
                        mSyncingSpinner = true;   // keep the echo out of the pick handler
                        repopulatePrinterSpinner();
                        mSyncingSpinner = false;
                    });
        }

        // Function-card entrance via the transition framework (Fade) — the cards start invisible
        // in XML; beginDelayedTransition animates them fading in. No legacy view animations.
        cdroid::View* entrance[] = {
            view->findViewById(printerdemo::R::id::card_copy),
            view->findViewById(printerdemo::R::id::card_scan),
            view->findViewById(printerdemo::R::id::card_maintain),
            view->findViewById(printerdemo::R::id::card_settings),
            printerdemo::PrinterPortal::available()
                    ? view->findViewById(printerdemo::R::id::card_print) : nullptr
        };
        cdroid::Fade fade;
        cdroid::TransitionManager::beginDelayedTransition((cdroid::ViewGroup*)view, &fade);
        for(cdroid::View* c : entrance) if(c) c->setVisibility(cdroid::View::VISIBLE);

        // Hero "breathing" gradient: cycle the gradient start color through a palette via
        // ValueAnimator(ofArgb). GradientDrawable.setGradientColors drives its own repaint each
        // tick, so no manual invalidate is needed. ValueAnimator is the property-animation
        // framework (android.animation), not a legacy view animation.
        cdroid::View* hero = view->findViewById(printerdemo::R::id::hero);
        if(hero)/*{
            cdroid::GradientDrawable* grad = dynamic_cast<cdroid::GradientDrawable*>(hero->getBackground());
            if(grad){
                mHeroAnim = cdroid::ValueAnimator::ofArgb({(int)0xFF0F72E5, (int)0xFF1565C0, (int)0xFF6A1B9A, (int)0xFF00695C});
                mHeroAnim->setDuration(50000);
                mHeroAnim->setRepeatCount(cdroid::ValueAnimator::INFINITE);
                mHeroAnim->setRepeatMode(cdroid::ValueAnimator::REVERSE);
                mHeroAnim->addUpdateListener(cdroid::ValueAnimator::AnimatorUpdateListener([grad](cdroid::ValueAnimator& va){
                    int c = va.getAnimatedValue().get<int>();
                    grad->setColors({c, (int)0xFF00B8D4});
                }));
                mHeroAnim->start();
            }
        }*/

        // Render the shared device model (ink, paper, status, counters) — the layouts
        // hold no hardcoded telemetry; the ViewModel is the single source.
        if(auto* vm = sharedPrinterVM(this)) {
            bindPrinter(view, *vm);
            // Live telemetry: pull the real printer's state / marker levels /
            // default media (Get-Printer-Attributes) and re-render the bars.
            // The portal posts `done` back on the main thread; the gated build
            // reports false immediately (no printer stack linked in).
            if(printerdemo::PrinterPortal::available()){
                printerdemo::PrinterPortal::refreshTelemetry(*vm, [this, view, alive = mAlive](bool){
                    // The captured raw `view` never turns null on its own — the
                    // alive token (lowered in onDestroyView) is the real guard.
                    if(!alive->load() || getContext() == nullptr) return;
                    if(auto* live = sharedPrinterVM(this)) bindPrinter(view, *live);
                });
            }
        }
    }
    void onDestroyView() override{
        if(mHeroAnim){ mHeroAnim->cancel(); mHeroAnim = nullptr; }
        detach();   // retire the portal feed before the view goes
        /* The tree — and the Spinner with it — dies here, and the fragment
         * may OUTLIVE it (tab-switch retain skips onDestroy): retire the
         * dtor's detach handle now, or ~HomeFragment dereferences a freed
         * Spinner through a stale raw pointer (SEGSV, virtual call to 0x0). */
        mPrinterSpinner = nullptr;
        cdroid::Fragment::onDestroyView();
    }
    void onDestroy() override{
        /* Retire the handle HERE too, not just in onDestroyView: the theme-
         * recreate destroy path runs performDestroy (this method deletes the
         * adapter) and then reclaimFragment dtor-deletes the fragment while
         * the view tree is STILL ALIVE. CTS calling pattern (the adapter-
         * outlives-views contract): while the tree — and the Spinner with
         * it — is still alive, DETACH first via setAdapter(nullptr) so the
         * popup drops its wrap and observers while the data adapter is
         * provably alive, THEN free the data adapter. The old workaround
         * only nulled the handle, leaving the dying tree's Spinner wrapping
         * a freed adapter — ~Spinner's observer unregister then called into
         * freed memory (printerdemo --auto-test SEGV, 2026-10-16). After
         * onDestroyView the spinner is already gone; onViewCreated's
         * delete-old stays for the re-inflate path. */
        if(mPrinterSpinner != nullptr){
            mPrinterSpinner->setAdapter(nullptr);
            mPrinterSpinner = nullptr;
        }
        delete mPrinterAdapter;
        mPrinterAdapter = nullptr;
        cdroid::Fragment::onDestroy();
    }
private:
    void detach(){
        mAlive->store(false);
        if(mListenerTicket != 0){
            printerdemo::PrinterPortal::removePrintersChangedListener(mListenerTicket);
            mListenerTicket = 0;
        }
    }
    /* Adapter contents: [live printers] + [status row when empty] + the
     * built-in "刷新打印机" action row (its position is printers.size() +
     * (empty ? 1 : 0), the pick handler's refreshPos). */
    void fillPrinterAdapter(){
        if(mPrinterAdapter == nullptr) return;
        const auto printers = printerdemo::PrinterPortal::getPrinters();
        mPrinterAdapter->clear();
        for(size_t i = 0; i < printers.size(); i++){
            mPrinterAdapter->add(printers[i].name);
        }
        if(printers.empty()) mPrinterAdapter->add(
                printerdemo::PrinterPortal::isSearchSettled()
                        ? getContext()->getString(printerdemo::R::string::home_none)
                        : getContext()->getString(printerdemo::R::string::printers_searching));
        mPrinterAdapter->add(getContext()->getString(printerdemo::R::string::home_refresh));
    }

    /* Adapter row of the current default printer (0 when none latched or the
     * list is empty — the status row). */
    int defaultPrinterIndex(){
        const auto printers = printerdemo::PrinterPortal::getPrinters();
        const std::string def = printerdemo::PrinterPortal::getDefaultPrinter();
        for(size_t i = 0; i < printers.size(); i++){
            if(printers[i].localId == def) return (int)i;
        }
        return 0;
    }

    /* Change-feed refill: attached adapter + selection restore. Callers
     * bracket with mSyncingSpinner (echo guard). */
    void repopulatePrinterSpinner(){
        if(mPrinterAdapter == nullptr) return;
        fillPrinterAdapter();
        if(mPrinterSpinner == nullptr) return;
        const int index = defaultPrinterIndex();
        mPrinterSpinner->setSelection(index);
        /* Same-position data changes don't reliably rebind AbsSpinner's
         * closed row (stale-recycler race — the settle flip passed pixel
         * checks on one boot and missed on the next). Patch the closed row
         * text directly; the dropdown list reads the adapter live anyway. */
        if(index >= 0 && index < mPrinterAdapter->getCount()){
            if(cdroid::View* row = mPrinterSpinner->getSelectedView()){
                if(cdroid::TextView* label = (cdroid::TextView*)row->findViewById(
                            printerdemo::R::id::spinner_item_text)){
                    label->setText(mPrinterAdapter->getItemAt(index));
                }
            }
        }
    }
};
REGISTER_FRAGMENT(HomeFragment);
