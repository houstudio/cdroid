/*********************************************************************************
 * PrintersFragment — the printer search page: live list of everything the
 * discovery session merged (mDNS finds + saved/manual placeholders), rescan,
 * tap-to-set-default, and manual add-by-IP (bips ManualDiscovery, persisted).
 * The portal's change listener drives the list on the main thread, so rows
 * appear as mDNS lands — no page re-entry needed.
 *
 * Threading/ownership follow the wifi page's recipe: liveness token shared
 * with captured listener closures, main-looper handler hop, rows newed here
 * freed here, caller-owns dialog.
 *********************************************************************************/
#include <core/handler.h>
#include <core/looper.h>
#include <cdroid.h>
#include <fragment/fragment.h>
#include <fragment/fragmentfactory.h>
#include <navigation/navcontroller.h>
#include <transition/slide.h>
#include <widget/linearlayout.h>
#include <widget/textview.h>
#include <widget/button.h>
#include <widget/edittext.h>
#include <widget/toast.h>
#include <app/alertdialog.h>
#include "printer_common.h"
#include "printerportal.h"
#include "R.h"

#include <atomic>
#include <memory>
#include <vector>

namespace {

/* Lazy main-looper handler (the wifi page's recipe: a file-scope static
 * would bind a nullptr looper before App bootstrap). */
cdroid::Handler& printersUiHandler() {
    static cdroid::Handler* const h = new cdroid::Handler(cdroid::Looper::getMainLooper());
    return *h;
}

std::string trimmed(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && isspace((unsigned char)s[b])) ++b;
    while (e > b && isspace((unsigned char)s[e - 1])) --e;
    return s.substr(b, e - b);
}

}  // namespace

class PrintersFragment : public cdroid::Fragment {
public:
    void onCreate(cdroid::Bundle* savedInstanceState) override {
        cdroid::Fragment::onCreate(savedInstanceState);
        setEnterTransition(new cdroid::Slide(cdroid::Gravity::START));
        setExitTransition(new cdroid::Slide(cdroid::Gravity::START));
    }

    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
                               cdroid::Bundle*) override {
        return inflater->inflate(printerdemo::R::layout::fragment_printers, container, false);
    }

    void onViewCreated(cdroid::View* view, cdroid::Bundle*) override {
        namespace R = printerdemo::R;
        cdroid::Fragment::onViewCreated(view, nullptr);
        mAlive->store(true);
        mStatus = (cdroid::TextView*)view->findViewById(printerdemo::R::id::printers_status);
        mList = (cdroid::LinearLayout*)view->findViewById(printerdemo::R::id::printers_list);
        if (cdroid::Button* rescan = (cdroid::Button*)view->findViewById(printerdemo::R::id::btn_rescan)) {
            rescan->setOnClickListener([this](cdroid::View&) { doRescan(); });
        }
        if (cdroid::View* add = view->findViewById(printerdemo::R::id::printer_add_row)) {
            add->setOnClickListener([this](cdroid::View&) { showAddDialog(); });
        }
        // Live list: the portal fires on the main thread; the handler hop
        // keeps the refresh out of the dispatch that produced it.
        mListenerTicket = printerdemo::PrinterPortal::addPrintersChangedListener(
                [this, alive = mAlive] {
                    if (!alive->load()) return;
                    printersUiHandler().post(
                            [this, alive]{ if (alive->load()) refreshList(); });
                });
        // Entering the page restarts discovery, like the system print
        // picker re-requesting a fresh pass on a possibly stale list.
        doRescan();
        refreshList();
    }

    void onDestroyView() override {
        detach();
        cdroid::Fragment::onDestroyView();
    }

    ~PrintersFragment() override {
        /* onDestroyView covers the normal path; a FragmentManager purge can
         * delete the fragment without it (wifi page precedent). */
        detach();
        if (mAddDialog != nullptr) mAddDialog->dismiss();
        delete mAddDialog;
    }

private:
    void detach() {
        mAlive->store(false);
        if (mListenerTicket != 0) {
            printerdemo::PrinterPortal::removePrintersChangedListener(mListenerTicket);
            mListenerTicket = 0;
        }
    }

    void doRescan() {
        if (mStatus) mStatus->setText(getContext()->getString(printerdemo::R::string::printers_searching));
        printerdemo::PrinterPortal::rescan();
    }

    void refreshList() {
        if (mList == nullptr) return;
        /* This page owns its rows: collect, detach, free (the port's
         * removeAllViews keeps child ownership). */
        std::vector<cdroid::View*> oldRows;
        for (int i = 0; i < mList->getChildCount(); i++) {
            oldRows.push_back(mList->getChildAt(i));
        }
        mList->removeAllViews();
        for (cdroid::View* row : oldRows) delete row;

        const auto printers = printerdemo::PrinterPortal::getPrinters();
        if (mStatus != nullptr) {
            mStatus->setText(printers.empty()
                    ? (printerdemo::PrinterPortal::isSearchSettled()
                            ? std::string(getContext()->getString(printerdemo::R::string::printers_none_found))
                            : std::string(getContext()->getString(printerdemo::R::string::printers_searching)))
                    : getContext()->getString(printerdemo::R::string::printers_found,
                            {std::to_string(printers.size())}));
        }
        cdroid::Context* ctx = getContext();
        const std::string defaultId = printerdemo::PrinterPortal::getDefaultPrinter();
        for (const auto& target : printers) {
            auto* row = new cdroid::TextView(ctx);
            std::string text = target.localId == defaultId ? "✓ " : "";
            text += target.name;
            if (!target.description.empty()) text += "\n" + target.description;
            row->setText(text);
            row->setTextSize(14);
            row->setPadding(20, 14, 20, 14);
            row->setClickable(true);
            row->setOnClickListener([this, target](cdroid::View&) {
                if (printerdemo::PrinterPortal::setDefaultPrinter(target.localId)) {
                    toast(getContext()->getString(printerdemo::R::string::printers_set_default, {target.name}));
                    refreshList();
                }
            });
            mList->addView(row, new cdroid::LinearLayout::LayoutParams(
                    cdroid::ViewGroup::LayoutParams::MATCH_PARENT,
                    cdroid::ViewGroup::LayoutParams::WRAP_CONTENT));
        }
        if (printers.empty()) {
            auto* empty = new cdroid::TextView(ctx);
            empty->setText(ctx->getString(printerdemo::R::string::printers_empty_hint));
            empty->setTextSize(13);
            empty->setPadding(20, 12, 20, 12);
            mList->addView(empty, new cdroid::LinearLayout::LayoutParams(
                    cdroid::ViewGroup::LayoutParams::MATCH_PARENT,
                    cdroid::ViewGroup::LayoutParams::WRAP_CONTENT));
        }
    }

    void showAddDialog() {
        cdroid::Context* ctx = getContext();
        if (ctx == nullptr) return;
        auto* input = new cdroid::EditText(ctx);
        input->setHint("ipp://192.168.1.50:631/ipp/print");
        /* Caller-owns dialog contract (wifi page): retire any predecessor
         * (dismiss first — only dismiss()->close() frees the window stack,
         * which owns the EditText), then hold the new one. */
        if (mAddDialog != nullptr) mAddDialog->dismiss();
        delete mAddDialog;
        mAddDialog = cdroid::AlertDialog::Builder(ctx)
            .setTitle(ctx->getString(printerdemo::R::string::printers_add_title))
            .setView(input)
            .setPositiveButton(ctx->getString(printerdemo::R::string::printers_add_btn), [this, ctx, alive = mAlive, input](cdroid::DialogInterface&, int){
                if (!alive->load()) return;
                std::string uri = trimmed(input->getText());
                // Bare host? Complete the usual PDF-direct IPP endpoint so
                // the manual list gets a well-formed entry.
                if (!uri.empty() && uri.find("://") == std::string::npos)
                    uri = "ipp://" + uri + ":631/ipp/print";
                if (printerdemo::PrinterPortal::addManualPrinter(uri)) {
                    toast(ctx->getString(printerdemo::R::string::printers_added, {uri}));
                } else {
                    toast(ctx->getString(printerdemo::R::string::printers_addr_invalid));
                }
            })
            .setNegativeButton(ctx->getString(printerdemo::R::string::common_cancel), [](cdroid::DialogInterface&, int){})
            .show();
    }

    void toast(const std::string& text) {
        if (cdroid::Context* ctx = getContext())
            cdroid::Toast::makeText(ctx, text, cdroid::Toast::LENGTH_SHORT)->show();
    }

    /* Liveness TOKEN: the shared_ptr control block outlives the object, so
     * the portal-listener closure can test aliveness after deletion. */
    std::shared_ptr<std::atomic<bool>> mAlive = std::make_shared<std::atomic<bool>>(false);
    int64_t mListenerTicket = 0;
    cdroid::AlertDialog* mAddDialog = nullptr;   // caller-owns (see showAddDialog)
    cdroid::TextView* mStatus = nullptr;
    cdroid::LinearLayout* mList = nullptr;
};

REGISTER_FRAGMENT(PrintersFragment);
