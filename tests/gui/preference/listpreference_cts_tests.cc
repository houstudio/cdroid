// Port of AOSP CTS android.preference widget suite (deprecated framework
// android.preference tree, CTS android-16.0.0_r4):
//   tests/tests/preference/src/android/preference/cts/ListPreferenceTest.java
//     -> ListPreferenceCts   (3 cases)
//
// Cross-cutting adaptations (each case that hits one names it again):
//  - The CTS drives PreferenceFromCodeActivity through
//    ActivityInstrumentationTestCase2 + SystemUtil.runWithShellPermissionIdentity;
//    CDROID has no Activity, so the activity is ported as a local class
//    building the exact hierarchy its onCreate()/addPreferenceCategory()
//    builds, and findPreference() resolves against it (pure object level — no
//    dialog is shown, which none of these cases needs).
//  - The CTS resource values (R.string/R.array/R.drawable) live in the CTS APK
//    (tests/tests/preference/res), not in the gui_test pak; the equivalent
//    literal values from res/values/strings.xml and res/values/arrays.xml are
//    inlined at the setter call sites (the activity side) and at the expected
//    side (the test side). Both sides still see the same value, exactly like
//    the CTS's setEntries(R.array.x) ... assertEquals(getStringArray(R.array.x)).
//  - convertToStringArray/compareArrays helpers collapse onto std::vector
//    comparison (the port's getEntries()/getEntryValues() already return
//    std::vector<std::string>; the CTS's CharSequence[] round-trip is a Java
//    typing artifact).
//  - R.drawable.ic_launcher maps to gui_test::R::drawable::cts_vector_size_1
//    (an icon that exists in the test pak); no case in this file asserts the
//    icon.
//  - CustomPreferenceGroup / CustomPreference at the end of the FromCode
//    hierarchy are fixtures for PreferenceGroupTest and ride the unavailable
//    CustPref styleable, so they are not ported.
#include <gtest/gtest.h>
#include <core/app.h>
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

// The CTS resource arrays (tests/tests/preference/res/values/arrays.xml):
// R.array.entries_list_preference / R.array.entryvalues_list_preference.
const std::vector<std::string> ENTRIES_LIST_PREFERENCE = {
        "Alpha Option 01", "Beta Option 02", "Charlie Option 03"};
const std::vector<std::string> ENTRY_VALUES_LIST_PREFERENCE = {
        "alpha", "beta", "charlie"};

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
        listPref->setEntries(ENTRIES_LIST_PREFERENCE); // R.array.entries_list_preference
        listPref->setEntryValues(ENTRY_VALUES_LIST_PREFERENCE); // R.array.entryvalues_list_preference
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

} // namespace

class ListPreferenceCts : public testing::Test {
protected:
    // The CTS's setUp(): getActivity() + findPreference cast.
    PreferenceFromCodeActivity mActivity;
    ListPreference* mListPref = nullptr;

    ListPreferenceCts() : mActivity(App::getInstance()) {
        mListPref = dynamic_cast<ListPreference*>(
                mActivity.findPreference("list_preference"));
    }
};

TEST_F(ListPreferenceCts, testGetEntries) {
    ASSERT_NE(nullptr, mListPref);
    std::vector<std::string> entries = mListPref->getEntries();
    // mActivity.getResources().getStringArray(R.array.entries_list_preference)
    std::vector<std::string> entriesExp = ENTRIES_LIST_PREFERENCE;
    // compareArrays: length then element-by-element.
    ASSERT_EQ(entriesExp.size(), entries.size());
    for (size_t i = 0; i < entriesExp.size(); i++) {
        EXPECT_EQ(entriesExp[i], entries[i]);
    }
}

TEST_F(ListPreferenceCts, testGetEntryValues) {
    ASSERT_NE(nullptr, mListPref);
    std::vector<std::string> entryValues = mListPref->getEntryValues();
    // mActivity.getResources().getStringArray(R.array.entryvalues_list_preference)
    std::vector<std::string> entryValuesExp = ENTRY_VALUES_LIST_PREFERENCE;
    ASSERT_EQ(entryValuesExp.size(), entryValues.size());
    for (size_t i = 0; i < entryValuesExp.size(); i++) {
        EXPECT_EQ(entryValuesExp[i], entryValues[i]);
    }
}

TEST_F(ListPreferenceCts, testIsEnabled) {
    ASSERT_NE(nullptr, mListPref);
    bool isEnabled = mListPref->isEnabled();
    EXPECT_TRUE(isEnabled);
}
