/*********************************************************************************
 * prefdialogfragments.cc — see the header for the shape and provenance.
 * Every dialog's visible text, theme rule (rows carry the DIALOG's context,
 * not the fragment's — white-on-white otherwise), and button behavior is a
 * verbatim move from the showAutoDelete sites it replaces
 * (settingsfragment.cc / bluetoothscreen.cc / networkscreen.cc).
 *********************************************************************************/
#include "prefdialogfragments.h"

#include <R.h>
#include <core/app.h>
#include <app/dialoginterface.h>
#include <fragment/fragmentmanager.h>
#include <widget/edittext.h>
#include <widget/linearlayout.h>
#include <widget/scrollview.h>
#include <widget/textview.h>
#include <widget/framelayout.h>

using namespace cdroid;

namespace preferencedemo {

// DialogInterface button ids (the header's enum mirrors these).
static constexpr int BTN_POSITIVE = -1;
static constexpr int BTN_NEGATIVE = -2;

ConfirmDialogFragment* ConfirmDialogFragment::newInstance(
        const std::string& title, const std::string& message,
        const std::string& positiveText, const OnClickListener& positive,
        const std::string& negativeText, const OnClickListener& negative) {
    auto* f = new ConfirmDialogFragment();
    f->mTitle = title;
    f->mMessage = message;
    f->mPositiveText = positiveText;
    f->mPositive = positive;
    f->mNegativeText = negativeText;
    f->mNegative = negative;
    return f;
}

Dialog* ConfirmDialogFragment::onCreateDialog(Bundle* savedInstanceState) {
    Context* ctx = getContext();
    AlertDialog::Builder builder(ctx);
    builder.setTitle(mTitle);
    if (!mMessage.empty()) builder.setMessage(mMessage);
    if (!mPositiveText.empty()) {
        builder.setPositiveButton(mPositiveText,
                [this](DialogInterface& d, int which) {
                    if (mPositive) mPositive(d, which);
                });
    }
    if (!mNegativeText.empty()) {
        builder.setNegativeButton(mNegativeText,
                [this](DialogInterface& d, int which) {
                    if (mNegative) mNegative(d, which);
                });
    }
    decorateBuilder(builder);
    AlertDialog* dialog = builder.create();
    onDialogCreated(*dialog);
    return dialog;
}

RenameDialogFragment* RenameDialogFragment::newInstance(const std::string& title,
        const std::string& initialText, const std::string& positiveText,
        const std::function<void(const std::string&)>& onApply) {
    auto* f = new RenameDialogFragment();
    f->mTitle = title;
    f->mInitialText = initialText;
    f->mPositiveText = positiveText;
    /* The dialog auto-dismisses on the positive click (the button listener
     * returning is the framework's own dismiss); the apply callback runs
     * first, same ordering as the old Builder site. */
    f->mPositive = [f](DialogInterface&, int) {
        if (f->mInput != nullptr && f->mOnApply) f->mOnApply(std::string(f->mInput->getText()));
    };
    f->mNegative = OnClickListener();   // nullptr shape: framework auto-dismiss
    f->mOnApply = onApply;
    return f;
}

AlertDialog::Builder& RenameDialogFragment::decorateBuilder(
        AlertDialog::Builder& builder) {
    mInput = new EditText(getContext());
    mInput->setText(mInitialText);
    builder.setView(mInput);
    return builder;
}

TextInputDialogFragment* TextInputDialogFragment::newInstance(
        const std::string& title, const std::string& hint,
        const std::string& positiveText,
        const std::function<void(const std::string&)>& onApply,
        const std::function<void()>& onCancel) {
    auto* f = new TextInputDialogFragment();
    f->mTitle = title;
    f->mHint = hint;
    f->mPositiveText = positiveText;
    f->mPositive = [f](DialogInterface&, int) {
        if (f->mInput != nullptr && f->mOnApply) f->mOnApply(std::string(f->mInput->getText()));
    };
    f->mNegative = [f](DialogInterface&, int) {
        if (f->mOnCancel) f->mOnCancel();
    };
    f->mOnApply = onApply;
    f->mOnCancel = onCancel;
    return f;
}

AlertDialog::Builder& TextInputDialogFragment::decorateBuilder(
        AlertDialog::Builder& builder) {
    mInput = new EditText(getContext());
    mInput->setHint(mHint);
    builder.setView(mInput);
    return builder;
}

WifiPickerDialogFragment* WifiPickerDialogFragment::newInstance(
        const std::vector<Network>& networks, const OnPick& onPick) {
    auto* f = new WifiPickerDialogFragment();
    f->mNetworks = networks;
    f->mOnPick = onPick;
    return f;
}

Dialog* WifiPickerDialogFragment::onCreateDialog(Bundle* savedInstanceState) {
    Context* ctx = getContext();
    AlertDialog::Builder builder(ctx);
    builder.setTitle("选择网络");
    builder.setNegativeButton("取消", [](DialogInterface&, int) {});

    /* Create FIRST: the rows must carry the DIALOG's themed context
     * (dialog->getContext() = the ContextThemeWrapper), NOT the fragment
     * host ctx — the bisected blank-picker rule from the old site: rows
     * built with the fragment ctx render white-on-white under a dark app
     * theme (the dialog resolves the light dialogTheme). No setTextColor,
     * no textAppearance either: the TextView default is the one
     * dark-on-light color that works in this theme chain. The list rides
     * AlertController's pending-view path (setView parks it, installed at
     * show) so the dialog still sizes to the fully-populated content. */
    AlertDialog* dialog = builder.create();
    Context* dctx = dialog->getContext();
    LinearLayout* list = nullptr;
    for (const Network& r : mNetworks) {
        if (list == nullptr) {
            list = new LinearLayout(dctx);
            list->setOrientation(LinearLayout::VERTICAL);
        }
        TextView* row = new TextView(dctx);
        const bool secured = r.capabilities.find("WPA") != std::string::npos
                          || r.capabilities.find("WEP") != std::string::npos
                          || r.capabilities.find("SAE") != std::string::npos;
        row->setText(r.SSID + (secured ? "  🔒" : "") + "   "
                     + std::to_string(r.level) + " dBm");
        row->setTextSize(15);
        row->setPadding(48, 28, 48, 28);
        row->setClickable(true);
        /* The pick closes this dialog first (dismissAllowingStateLoss —
         * same fired-during-own-dispatch shape as the old site's
         * dialog->dismiss() inside the row click), then the host flow runs
         * (the password dialog / direct connect open from there). */
        row->setOnClickListener([this, r](View&) {
            dismissAllowingStateLoss();
            if (mOnPick) mOnPick(r);
        });
        list->addView(row);
    }
    if (list != nullptr) dialog->setView(list);
    return dialog;
}

void showPrefDialog(FragmentManager* manager, DialogFragment* fragment,
                    const std::string& tag) {
    // The app's own PreferenceFragment::onDisplayPreferenceDialog idiom:
    // drop the request when this dialog is already showing, else show.
    if (manager == nullptr) {
        delete fragment;
        return;
    }
    if (manager->findFragmentByTag(tag) != nullptr) {
        delete fragment;
        return;
    }
    fragment->show(manager, tag);
}

} // namespace preferencedemo
