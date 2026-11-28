#ifndef __PREFDEMO_PREFDIALOGFRAGMENTS_H__
#define __PREFDEMO_PREFDIALOGFRAGMENTS_H__
/*********************************************************************************
 * The app's AlertDialog screens as DialogFragments (the deskclock
 * LabelDialogFragment shape): the fragment owns the dialog from
 * onCreateDialog on (DialogFragment deletes it in ~DialogFragment and posts
 * the delete on a standalone Handler in onDestroyView — the post is
 * load-bearing, a synchronous delete faults under the unwinding dismiss).
 *
 * This replaces the showAutoDelete fire-and-forget shells: that helper
 * existed because a dropped Builder chain leaks the shell every show; with
 * the fragment owning the dialog the leak class is gone at every converted
 * site, and the fragment survives configuration/host relaunch semantics the
 * raw dialog form does not have.
 *
 * One generic message-confirm fragment covers the pure-title/message sites;
 * the EditText-carrying sites subclass it to add their input box.
 *********************************************************************************/
#include <fragment/dialogfragment.h>
#include <app/alertdialog.h>
#include <functional>
#include <string>

namespace cdroid {
class EditText;
class View;
}

namespace preferencedemo {

/** The generic confirm dialog: title + optional message + two buttons. The
 *  listener contract matches AlertDialog::Builder's: returning from the
 *  listener lets the framework's own auto-dismiss close the dialog. Pass a
 *  nulled std::function for "no listener" (the Builder's nullptr shape). */
class ConfirmDialogFragment : public cdroid::DialogFragment {
public:
    using OnClickListener = std::function<void(cdroid::DialogInterface&, int)>;

    static ConfirmDialogFragment* newInstance(const std::string& title,
            const std::string& message,
            const std::string& positiveText = std::string(),
            const OnClickListener& positive = OnClickListener(),
            const std::string& negativeText = std::string(),
            const OnClickListener& negative = OnClickListener());

    cdroid::Dialog* onCreateDialog(cdroid::Bundle* savedInstanceState) override;

protected:
    /* Subclass hook: the base builds the Builder with title/message/buttons;
     * a subclass may append a custom view (setView) before create(). */
    virtual cdroid::AlertDialog::Builder& decorateBuilder(
            cdroid::AlertDialog::Builder& builder) { return builder; }

    /* Fires after the dialog is created but before it is shown — a subclass
     * that needs the DIALOG's themed context (e.g. a body built with
     * dialog->getContext(), the white-on-white rule) attaches it here via
     * setView: AlertController::setView parks it as the pending view and
     * installs at show time, the old sites' create-then-setView-then-show
     * ordering preserved. */
    virtual void onDialogCreated(cdroid::AlertDialog& /*dialog*/) {}

    std::string mTitle;
    std::string mMessage;
    std::string mPositiveText, mNegativeText;
    OnClickListener mPositive, mNegative;
};

/** Rename dialog: title + prefilled EditText, positive applies the new name. */
class RenameDialogFragment : public ConfirmDialogFragment {
public:
    static RenameDialogFragment* newInstance(const std::string& title,
            const std::string& initialText,
            const std::string& positiveText,
            const std::function<void(const std::string&)>& onApply);

protected:
    cdroid::AlertDialog::Builder& decorateBuilder(
            cdroid::AlertDialog::Builder& builder) override;

private:
    std::string mInitialText;
    std::function<void(const std::string&)> mOnApply;
    cdroid::EditText* mInput = nullptr;
};

/** PIN / passkey entry: title + hinted EditText, positive forwards the text
 *  (numeric passkey sites do their own parsing in the callback). */
class TextInputDialogFragment : public ConfirmDialogFragment {
public:
    static TextInputDialogFragment* newInstance(const std::string& title,
            const std::string& hint,
            const std::string& positiveText,
            const std::function<void(const std::string&)>& onApply,
            const std::function<void()>& onCancel);

protected:
    cdroid::AlertDialog::Builder& decorateBuilder(
            cdroid::AlertDialog::Builder& builder) override;

private:
    std::string mHint;
    std::function<void(const std::string&)> mOnApply;
    std::function<void()> mOnCancel;
    cdroid::EditText* mInput = nullptr;
};

/** The Wi-Fi picker: a scroll list of network rows; a row tap dismisses and
 *  runs the site-specific connect flow (open networks connect immediately,
 *  secured ones open the password fragment). */
class WifiPickerDialogFragment : public cdroid::DialogFragment {
public:
    struct Network {
        std::string SSID;
        std::string capabilities;
        int level;
    };
    using OnPick = std::function<void(const Network&)>;

    static WifiPickerDialogFragment* newInstance(
            const std::vector<Network>& networks, const OnPick& onPick);

    cdroid::Dialog* onCreateDialog(cdroid::Bundle* savedInstanceState) override;

private:
    std::vector<Network> mNetworks;
    OnPick mOnPick;
};

/** Show helper, the app's own PreferenceFragment::onDisplayPreferenceDialog
 *  idiom (preferencefragment.cc: findFragmentByTag already-showing guard +
 *  show(manager, tag)): a second request while the dialog is up is dropped
 *  (the raw-dialog form stacked shells instead). The fragment object is
 *  owned by the FragmentManager once shown; the caller-side leaks the
 *  showAutoDelete helper guarded against cannot happen here. */
void showPrefDialog(cdroid::FragmentManager* manager,
                    cdroid::DialogFragment* fragment, const std::string& tag);

} // namespace preferencedemo
#endif // __PREFDEMO_PREFDIALOGFRAGMENTS_H__
