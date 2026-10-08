/*********************************************************************************
 * PrintOptionsFragment — the app's mini print dialog: preview card (real
 * thumbnail for images, first lines for text, a note for PDF), printer picker
 * over the live discovery list, copies stepper, paper/color radios, submit via
 * PrinterPortal::printFile(path, params). The file under configuration travels
 * on the activity-scoped PrinterViewModel (browser -> options handoff).
 *********************************************************************************/
#include <cdroid.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <atomic>
#include <memory>
#include <fragment/fragment.h>
#include <fragment/fragmentfactory.h>
#include <navigation/navcontroller.h>
#include <transition/slide.h>
#include <widget/linearlayout.h>
#include <widget/textview.h>
#include <widget/imageview.h>
#include <widget/button.h>
#include <widget/radiogroup.h>
#include <codecs/imagedecoder.h>
#include "printer_common.h"
#include "printerportal.h"
#include "R.h"

namespace {

std::string humanSize(long long bytes) {
    char buf[32];
    if (bytes >= 1024 * 1024) snprintf(buf, sizeof(buf), "%.1f MB", bytes / (1024.0 * 1024.0));
    else if (bytes >= 1024) snprintf(buf, sizeof(buf), "%.1f KB", bytes / 1024.0);
    else snprintf(buf, sizeof(buf), "%lld B", bytes);
    return buf;
}

std::string kindLabel(printerdemo::PrinterPortal::DocKind kind) {
    switch (kind) {
        case printerdemo::PrinterPortal::DOC_IMAGE: return cdroid::App::getInstance().getString(printerdemo::R::string::filetype_image);
        case printerdemo::PrinterPortal::DOC_TEXT:  return cdroid::App::getInstance().getString(printerdemo::R::string::filetype_text);
        case printerdemo::PrinterPortal::DOC_PDF:   return "PDF";
    }
    return "?";
}

}  // namespace

// ---------------------------------------------------------------------------
class PrintOptionsFragment : public cdroid::Fragment{
    printerdemo::PrinterPortal::PrintParams mParams;
    int mCopies = 1;
    bool mPrinterListOpen = false;
    cdroid::LinearLayout* mPrinterList = nullptr;
    cdroid::TextView* mPrinterName = nullptr;
    /* Liveness token + portal listener ticket (the printers-changed feed
     * keeps the dropdown live; see onViewCreated). */
    std::shared_ptr<std::atomic<bool>> mAlive = std::make_shared<std::atomic<bool>>(false);
    int64_t mListenerTicket = 0;

public:
    void onCreate(cdroid::Bundle* savedInstanceState) override{
        cdroid::Fragment::onCreate(savedInstanceState);
        setEnterTransition(new cdroid::Slide(cdroid::Gravity::START));
        setExitTransition(new cdroid::Slide(cdroid::Gravity::START));
    }

    cdroid::View* onCreateView(cdroid::LayoutInflater* inflater, cdroid::ViewGroup* container,
                               cdroid::Bundle*) override{
        return inflater->inflate(printerdemo::R::layout::fragment_print_options, container, false);
    }

    void onViewCreated(cdroid::View* view, cdroid::Bundle*) override{
        namespace R = printerdemo::R;
        cdroid::Fragment::onViewCreated(view, nullptr);
        auto* vm = sharedPrinterVM(this);
        const printerdemo::PendingPrintFile& file = vm->pendingPrint;

        // ---- preview card -------------------------------------------------
        if (cdroid::TextView* name = (cdroid::TextView*)view->findViewById(printerdemo::R::id::preview_name))
            name->setText(file.name + " · " + kindLabel(
                    printerdemo::PrinterPortal::classify(file.path)));
        if (cdroid::TextView* size = (cdroid::TextView*)view->findViewById(printerdemo::R::id::preview_size))
            size->setText(humanSize(file.size));
        switch (printerdemo::PrinterPortal::classify(file.path)) {
            case printerdemo::PrinterPortal::DOC_IMAGE:
                showImagePreview(view, file.path);
                break;
            case printerdemo::PrinterPortal::DOC_TEXT:
                showTextPreview(view, file.path);
                break;
            case printerdemo::PrinterPortal::DOC_PDF:
                if (cdroid::View* note = view->findViewById(printerdemo::R::id::preview_pdf_note))
                    note->setVisibility(cdroid::View::VISIBLE);
                break;
        }

        // ---- printer picker -----------------------------------------------
        mAlive->store(true);
        mPrinterList = (cdroid::LinearLayout*)view->findViewById(printerdemo::R::id::printer_list);
        mPrinterName = (cdroid::TextView*)view->findViewById(printerdemo::R::id::printer_name);
        if (cdroid::View* row = view->findViewById(printerdemo::R::id::printer_row)) {
            row->setOnClickListener([this](cdroid::View&) { togglePrinterList(); });
        }
        rebuildPrinterRows();
        refreshDefaultLabel();
        // Live dropdown: mDNS printers landing later (or a default picked on
        // the search page) refresh the rows and the label without re-entry.
        // The portal fires on the main thread already; rebuild directly.
        mListenerTicket = printerdemo::PrinterPortal::addPrintersChangedListener(
                [this, alive = mAlive] {
                    if (!alive->load()) return;
                    rebuildPrinterRows();
                    refreshDefaultLabel();
                });

        // ---- copies stepper -----------------------------------------------
        if (cdroid::Button* minus = (cdroid::Button*)view->findViewById(printerdemo::R::id::copies_minus)) {
            minus->setOnClickListener([this, view](cdroid::View&) {
                if (mCopies > 1) { --mCopies; updateCopies(view); }
            });
        }
        if (cdroid::Button* plus = (cdroid::Button*)view->findViewById(printerdemo::R::id::copies_plus)) {
            plus->setOnClickListener([this, view](cdroid::View&) {
                if (mCopies < 99) { ++mCopies; updateCopies(view); }
            });
        }

        // ---- paper / color: read at submit time (copy page idiom — the
        // RadioGroup listener surface is CompoundButton-shaped here, polling
        // on action keeps it simple). ---------------------------------------

        // ---- actions --------------------------------------------------------
        if (cdroid::Button* cancel = (cdroid::Button*)view->findViewById(printerdemo::R::id::btn_cancel)) {
            cancel->setOnClickListener([this](cdroid::View&) {
                if (cdroid::NavController* nc = navControllerOf(this)) nc->popBackStack();
            });
        }
        if (cdroid::Button* print = (cdroid::Button*)view->findViewById(printerdemo::R::id::btn_print)) {
            print->setOnClickListener([this, view](cdroid::View&) {
                if (getContext() == nullptr || view == nullptr) return;
                auto* live = sharedPrinterVM(this);
                if (!live->pendingPrint.valid) return;
                mParams.copies = mCopies;
                if (cdroid::RadioGroup* paper = (cdroid::RadioGroup*)view->findViewById(
                        printerdemo::R::id::rg_paper)) {
                    const int id = paper->getCheckedRadioButtonId();
                    if (id == printerdemo::R::id::rb_a5) mParams.mediaIndex = 1;
                    else if (id == printerdemo::R::id::rb_b4) mParams.mediaIndex = 2;
                    else if (id == printerdemo::R::id::rb_letter) mParams.mediaIndex = 3;
                    else mParams.mediaIndex = 0;
                }
                if (cdroid::RadioGroup* color = (cdroid::RadioGroup*)view->findViewById(
                        printerdemo::R::id::rg_color)) {
                    mParams.color = (color->getCheckedRadioButtonId()
                            == printerdemo::R::id::rb_colorful);
                }
                if (printerdemo::PrinterPortal::printFile(*getContext(),
                        live->pendingPrint.path, mParams)) {
                    cdroid::Toast::makeText(getContext(), getContext()->getString(printerdemo::R::string::opt_submitted))->show();
                } else {
                    cdroid::Toast::makeText(getContext(),
                            getContext()->getString(printerdemo::R::string::maintain_no_printer))->show();
                }
            });
        }
    }

    void onDestroyView() override {
        detach();
        cdroid::Fragment::onDestroyView();
    }

    ~PrintOptionsFragment() override {
        /* onDestroyView covers the normal path; a FragmentManager purge can
         * delete the fragment without it (wifi page precedent). */
        detach();
    }

private:
    void detach() {
        mAlive->store(false);
        if (mListenerTicket != 0) {
            printerdemo::PrinterPortal::removePrintersChangedListener(mListenerTicket);
            mListenerTicket = 0;
        }
    }

    /* The collapsed row's label: the explicit pick, else the latched
     * default, else the first seen, else the not-found note. */
    void refreshDefaultLabel() {
        if (mPrinterName == nullptr || !mParams.printerLocalId.empty()) return;
        const auto printers = printerdemo::PrinterPortal::getPrinters();
        const std::string defaultName = printerdemo::PrinterPortal::getDefaultPrinterName();
        if (!defaultName.empty()) mPrinterName->setText(defaultName);
        else mPrinterName->setText(printers.empty() ? std::string(getContext()->getString(printerdemo::R::string::opt_default_missing))
                                                    : printers.front().name);
    }

    void updateCopies(cdroid::View* view) {
        if (cdroid::TextView* value = (cdroid::TextView*)view->findViewById(
                printerdemo::R::id::copies_value)) {
            value->setText(std::to_string(mCopies));
        }
    }

    void showImagePreview(cdroid::View* view, const std::string& path) {
        auto stream = std::make_unique<std::ifstream>(path, std::ios::binary);
        if (!stream || !*stream) return;
        cdroid::Drawable* drawable = cdroid::ImageDecoder::decodeDrawableStream(
                getContext(), std::move(stream), path);
        if (drawable == nullptr) return;
        if (cdroid::ImageView* image = (cdroid::ImageView*)view->findViewById(
                printerdemo::R::id::preview_image)) {
            image->setImageDrawable(drawable);
            image->setVisibility(cdroid::View::VISIBLE);
        }
    }

    void showTextPreview(cdroid::View* view, const std::string& path) {
        std::ifstream in(path, std::ios::binary);
        if (!in) return;
        std::string text(400, '\0');
        in.read(&text[0], 400);
        text.resize(in.gcount());
        if (cdroid::TextView* preview = (cdroid::TextView*)view->findViewById(
                printerdemo::R::id::preview_text)) {
            preview->setText(text);
            preview->setVisibility(cdroid::View::VISIBLE);
        }
    }

    void togglePrinterList() {
        mPrinterListOpen = !mPrinterListOpen;
        if (mPrinterList != nullptr) {
            mPrinterList->setVisibility(mPrinterListOpen ? cdroid::View::VISIBLE
                                                         : cdroid::View::GONE);
        }
    }

    void rebuildPrinterRows() {
        if (mPrinterList == nullptr) return;
        /* This page owns its rows: collect, detach, free (the port's
         * removeAllViews keeps child ownership — and this rebuild now also
         * runs on every discovery change, so a leak would compound). */
        std::vector<cdroid::View*> oldRows;
        for (int i = 0; i < mPrinterList->getChildCount(); i++) {
            oldRows.push_back(mPrinterList->getChildAt(i));
        }
        mPrinterList->removeAllViews();
        for (cdroid::View* row : oldRows) delete row;

        const auto printers = printerdemo::PrinterPortal::getPrinters();
        // The ✓ rides the explicit pick while one is set, else the default.
        const std::string pickedId = mParams.printerLocalId.empty()
                ? printerdemo::PrinterPortal::getDefaultPrinter()
                : mParams.printerLocalId;
        for (const auto& target : printers) {
            cdroid::TextView* row = new cdroid::TextView(getContext());
            const std::string text = target.localId == pickedId ? "✓ " : "";
            row->setText(text + target.name);
            row->setTextSize(14);
            row->setPadding(20, 14, 20, 14);
            row->setClickable(true);
            row->setOnClickListener([this, target](cdroid::View&) {
                mParams.printerLocalId = target.localId;
                if (mPrinterName != nullptr) mPrinterName->setText(target.name);
                togglePrinterList();
            });
            mPrinterList->addView(row, new cdroid::LinearLayout::LayoutParams(
                    cdroid::ViewGroup::LayoutParams::MATCH_PARENT,
                    cdroid::ViewGroup::LayoutParams::WRAP_CONTENT));
        }
        if (printers.empty() && mPrinterListOpen) {
            cdroid::TextView* empty = new cdroid::TextView(getContext());
            empty->setText(getContext()->getString(printerdemo::R::string::opt_no_printer));
            empty->setTextSize(13);
            empty->setPadding(20, 12, 20, 12);
            mPrinterList->addView(empty, new cdroid::LinearLayout::LayoutParams(
                    cdroid::ViewGroup::LayoutParams::MATCH_PARENT,
                    cdroid::ViewGroup::LayoutParams::WRAP_CONTENT));
        }
        // The system picker's "All printers…" escape hatch: the search page
        // (live list, rescan, manual add) sits one hop deeper.
        cdroid::TextView* all = new cdroid::TextView(getContext());
        if (getContext() != nullptr) {
            all->setText(getContext()->getString(
                    printerdemo::R::string::printers_all));
        }
        all->setTextSize(13);
        all->setPadding(20, 12, 20, 12);
        all->setClickable(true);
        all->setOnClickListener([this](cdroid::View&) {
            if (mPrinterListOpen) togglePrinterList();   // collapse first: the view may be rebuilt on return
            if (cdroid::NavController* nc = navControllerOf(this))
                nc->navigate(printerdemo::R::id::action_options_to_printers);
        });
        mPrinterList->addView(all, new cdroid::LinearLayout::LayoutParams(
                cdroid::ViewGroup::LayoutParams::MATCH_PARENT,
                cdroid::ViewGroup::LayoutParams::WRAP_CONTENT));
    }
};
REGISTER_FRAGMENT(PrintOptionsFragment);
