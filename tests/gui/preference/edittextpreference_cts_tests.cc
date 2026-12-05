// Port of AOSP CTS android.preference widget suites (deprecated framework
// android.preference tree, CTS android-16.0.0_r4):
//   tests/tests/preference/src/android/preference/cts/EditTextPreferenceTest.java
//     -> EditTextPreferenceCts          (1 case)
//   tests/tests/preference/src/android/preference/cts/CustomEditTextPreferenceTest.java
//     -> CustomEditTextPreferenceCts    (1 case)
//
// Cross-cutting adaptations (each case that hits one names it again):
//  - The CTS drives PreferenceFromCodeActivity / PreferencesFromXml through
//    ActivityInstrumentationTestCase2 + SystemUtil.runWithShellPermissionIdentity;
//    CDROID has no Activity, so both activities are ported as local classes
//    building the exact hierarchy their onCreate()/addPreferencesFromResource()
//    builds, and findPreference() resolves against it (pure object level — no
//    dialog is shown, which none of these cases needs).
//  - The CTS resource values (R.string/R.array/R.drawable) live in the CTS APK
//    (tests/tests/preference/res), not in the gui_test pak; the equivalent
//    literal values from res/values/strings.xml are inlined at the setter call
//    sites (the activity side). The expected side still sees the same value
//    the activity set, exactly like the CTS's
//    setX(R.string.x) ... getString(R.string.x) pairing.
//  - R.drawable.ic_launcher maps to gui_test::R::drawable::cts_vector_size_1
//    (an icon that exists in the test pak); no case in this file asserts the
//    icon.
//  - CustomEditTextPreference.init()'s R.styleable.CustPref read is CTS-APK
//    res (values/attrs.xml + the in: custom namespace in res/xml/pref_cb.xml);
//    neither exists in the test pak, so the (ctx, attrs) ctor keeps the
//    super(attrs) path with the custom-attr read dormant (mIcon/mTitle stay
//    default and the setIcon/setTitle from init() are not re-applied).
#include <gtest/gtest.h>
#include <core/app.h>
#include <core/attributeset.h>
#include <preference/preference.h>
#include <preference/preferencecategory.h>
#include <preference/preferencegroup.h>
#include <preference/preferencemanager.h>
#include <preference/preferencescreen.h>
#include <preference/checkboxpreference.h>
#include <preference/switchpreference.h>
#include <preference/edittextpreference.h>
#include <preference/listpreference.h>
#include "R.h"

using namespace cdroid;

namespace {

// The CTS's PreferenceFromCodeActivity: a PreferenceScreen populated from
// code. The manager owns the root screen and each group owns its children,
// so the members below need no manual cleanup (Java relied on GC).
class PreferenceFromCodeActivity {
public:
    explicit PreferenceFromCodeActivity(Context& context)
            : mContext(context), mPreferenceManager(context) {
        // onCreate()
        mPrefScreen = mPreferenceManager.createPreferenceScreen(mContext);
        addPreferenceCategory();
        mPreferenceManager.setPreferences(mPrefScreen);
    }

    Preference* findPreference(const std::string& key) const {
        return mPreferenceManager.findPreference(key);
    }

    Context& getContext() const { return mContext; }

private:
    void addPreferenceCategory() {
        PreferenceCategory* prefCat = new PreferenceCategory(mContext);
        prefCat->setTitle(std::string("In-line preferences")); // R.string.inline_preferences
        prefCat->setKey("pref-1");
        mPrefScreen->addPreference(prefCat);

        // CheckBox Preference (built here for hierarchy fidelity; asserted by
        // checkboxpreference_cts_tests.cc).
        CheckBoxPreference* checkboxPref = new CheckBoxPreference(mContext);
        checkboxPref->setKey("checkbox_preference");
        checkboxPref->setIcon(gui_test::R::drawable::cts_vector_size_1); // ic_launcher
        checkboxPref->setTitle(std::string("Checkbox preference")); // R.string.title_checkbox_preference
        checkboxPref->setSummary(std::string("This is a checkbox")); // R.string.summary_checkbox_preference
        checkboxPref->setSummaryOn(std::string("Checkbox preference On")); // summary_on_checkbox_preference
        checkboxPref->setSummaryOff(std::string("Checkbox preference Off")); // summary_off_checkbox_preference
        checkboxPref->setChecked(true);
        // The CTS calls this and discards the result.
        checkboxPref->shouldDisableDependents();
        prefCat->addPreference(checkboxPref);

        // Switch preference (built here for hierarchy fidelity; asserted by
        // switchpreference_cts_tests.cc).
        SwitchPreference* switchPref = new SwitchPreference(mContext);
        switchPref->setKey("switch_preference");
        switchPref->setTitle(std::string("Switch preference")); // R.string.title_switch_preference
        switchPref->setSummary(std::string("This is a switch")); // R.string.summary_switch_preference
        switchPref->setSummaryOn(std::string("Switch Summary On")); // summary_on_switch_preference
        switchPref->setSummaryOff(std::string("Switch Summary Off")); // summary_off_switch_preference
        switchPref->setSwitchTextOff(std::string("Switch Text Off")); // R.string.switchtext_off
        switchPref->setSwitchTextOn(std::string("Switch Text On")); // R.string.switchtext_on
        prefCat->addPreference(switchPref);

        SwitchPreference* switchPref2 = new SwitchPreference(mContext);
        switchPref2->setKey("switch_preference_2");
        switchPref2->setTitle(std::string("Switch preference")); // R.string.title_switch_preference
        switchPref2->setSummary(std::string("This is a switch")); // R.string.summary_switch_preference
        switchPref2->setSummaryOn(std::string("Switch Summary On")); // summary_on_switch_preference
        switchPref2->setSummaryOff(std::string("Switch Summary Off")); // summary_off_switch_preference
        prefCat->addPreference(switchPref2);

        // Dialog based preferences
        PreferenceCategory* dialogBasedPrefCat = new PreferenceCategory(mContext);
        dialogBasedPrefCat->setTitle(std::string("Dialog-based preferences")); // R.string.dialog_based_preferences
        mPrefScreen->addPreference(dialogBasedPrefCat);

        // Edit text preference
        EditTextPreference* editTextPref = new EditTextPreference(mContext);
        editTextPref->setDialogTitle(std::string("Enter your favorite animal")); // dialog_title_edittext_preference
        editTextPref->setKey("edittext_preference");
        editTextPref->setTitle(std::string("Edit text preference")); // R.string.title_edittext_preference
        editTextPref->setSummary(std::string("An example that uses an edit text dialog")); // summary_edittext_preference
        editTextPref->setText(std::string("Edit Text")); // R.string.text_edittext_preference
        dialogBasedPrefCat->addPreference(editTextPref);

        EditTextPreference* dialogPref = new EditTextPreference(mContext);
        dialogPref->setDialogTitle(std::string("Dialog Title")); // R.string.dialogtitle_dialog_preference
        dialogPref->setKey("dialog_preference");
        dialogPref->setTitle(std::string("Dialog preference")); // R.string.title_dialog_preference
        dialogPref->setSummary(std::string("An example that uses a dialog")); // summary_dialog_preference
        dialogPref->setDialogIcon(gui_test::R::drawable::cts_vector_size_1); // ic_launcher
        dialogPref->setDialogMessage(std::string("Dialog Message")); // R.string.dialog_message
        dialogPref->setNegativeButtonText(std::string("Decline")); // R.string.negative_button_text
        dialogPref->setPositiveButtonText(std::string("Accept")); // R.string.positive_button_text
        dialogBasedPrefCat->addPreference(dialogPref);

        ListPreference* listPref = new ListPreference(mContext);
        listPref->setEntries(std::vector<std::string>{
                "Alpha Option 01", "Beta Option 02", "Charlie Option 03"}); // R.array.entries_list_preference
        listPref->setEntryValues(std::vector<std::string>{
                "alpha", "beta", "charlie"}); // R.array.entryvalues_list_preference
        listPref->setDialogTitle(std::string("Choose one")); // R.string.dialog_title_list_preference
        listPref->setKey("list_preference");
        listPref->setTitle(std::string("List preference")); // R.string.title_list_preference
        listPref->setSummary(std::string("An example that uses a list dialog")); // R.string.summary_list_preference
        dialogBasedPrefCat->addPreference(listPref);

        PreferenceGroup* prefGroup = new PreferenceCategory(mContext);
        prefGroup->setTitle(std::string("Preference Group Title")); // R.string.preference_group_title
        prefGroup->setKey("pref-group");
        mPrefScreen->addPreference(prefGroup);

        // CustomPreferenceGroup ("custom-pref-group") and CustomPreference
        // ("custom-preference") close out the CTS hierarchy; they are fixtures
        // for PreferenceGroupTest and ride the unavailable CustPref styleable,
        // so they are not ported.
    }

    Context& mContext;
    PreferenceManager mPreferenceManager;
    PreferenceScreen* mPrefScreen = nullptr;
};

// The CTS's CustomEditTextPreference (helper for CustomEditTextPreferenceTest).
class CustomEditTextPreference : public EditTextPreference {
public:
    CustomEditTextPreference(Context& context, const AttributeSet& attrs)
            : EditTextPreference(context, attrs) {
        // init(attrs): obtainStyledAttributes(attrs, R.styleable.CustPref)
        // then setIcon(mIcon)/setTitle(mTitle) — CustPref styleable is CTS-APK
        // res, absent from the test pak; see the file header.
    }
    explicit CustomEditTextPreference(Context& context) : EditTextPreference(context) {}
    CustomEditTextPreference(Context& context, const AttributeSet& attrs, int defStyleAttr)
            : EditTextPreference(context, attrs, defStyleAttr) {
        // Same dormant CustPref read as above.
    }
};

// The CTS's PreferencesFromXml: addPreferencesFromResource(R.xml.pref_cb).
// The test pak has no preference XML, so the hierarchy pref_cb.xml declares is
// built in code: one PreferenceCategory titled "@string/inline_preferences"
// holding the custom preference with its XML key. The other three custom
// prefs in pref_cb.xml belong to the checkbox/dialog/switch Custom suites.
class PreferencesFromXml {
public:
    explicit PreferencesFromXml(Context& context)
            : mContext(context), mPreferenceManager(context) {
        mPrefScreen = mPreferenceManager.createPreferenceScreen(mContext);
        PreferenceCategory* prefCat = new PreferenceCategory(mContext);
        prefCat->setTitle(std::string("In-line preferences")); // @string/inline_preferences
        mPrefScreen->addPreference(prefCat);

        CustomEditTextPreference* customEditTextPref =
                new CustomEditTextPreference(mContext, AttributeSet(), 0);
        customEditTextPref->setKey("custom_edittext_pref_1");
        // in:title=@string/preset_title / in:icon=@drawable/ic_launcher ride
        // the CustPref styleable read that is dormant in this port.
        prefCat->addPreference(customEditTextPref);

        mPreferenceManager.setPreferences(mPrefScreen);
    }

    Preference* findPreference(const std::string& key) const {
        return mPreferenceManager.findPreference(key);
    }

private:
    Context& mContext;
    PreferenceManager mPreferenceManager;
    PreferenceScreen* mPrefScreen = nullptr;
};

} // namespace

class EditTextPreferenceCts : public testing::Test {
protected:
    // The CTS's setUp(): getActivity() + findPreference cast.
    PreferenceFromCodeActivity mActivity;
    EditTextPreference* mEditTextPref = nullptr;

    EditTextPreferenceCts() : mActivity(App::getInstance()) {
        mEditTextPref = dynamic_cast<EditTextPreference*>(
                mActivity.findPreference("edittext_preference"));
    }
};

TEST_F(EditTextPreferenceCts, testGetEditText) {
    // Framework API, ported per android-36 (deprecated framework package):
    //   ~/Android/Sdk/sources/android-36/android/preference/EditTextPreference.java
    //     :60  @UnsupportedAppUsage private EditText mEditText;
    //     :68  mEditText = new EditText(context, attrs);   // 4-arg ctor (:65)
    //     :71  mEditText.setId(com.android.internal.R.id.edit);
    //     :79  mEditText.setEnabled(true);
    //     :191 public EditText getEditText() { return mEditText; }  // :191-193
    // The member was filled into the port (2026-10-15, daytime gap-fill
    // policy) alongside the androidx shape it coexists with.
    EditText* editText = mEditTextPref->getEditText();
    EXPECT_NE(nullptr, editText);
}

class CustomEditTextPreferenceCts : public testing::Test {
protected:
    // The CTS's setUp(): PreferencesFromXml activity + findPreference cast.
    PreferencesFromXml mActivity;
    CustomEditTextPreference* mEditTextPref = nullptr;

    CustomEditTextPreferenceCts() : mActivity(App::getInstance()) {
        mEditTextPref = dynamic_cast<CustomEditTextPreference*>(
                mActivity.findPreference("custom_edittext_pref_1"));
    }
};

TEST_F(CustomEditTextPreferenceCts, testNotNull) {
    EXPECT_NE(nullptr, mEditTextPref);
}
