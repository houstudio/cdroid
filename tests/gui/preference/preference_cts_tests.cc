// Port of AOSP CTS android.preference.PreferenceTest (deprecated framework
// android.preference tree, CTS android-16.0.0_r4):
//   tests/tests/preference/src/android/preference/cts/PreferenceTest.java
//     -> PreferenceCts (29 cases)
//
// Cross-cutting adaptations (each case that hits one names it again):
//  - The CTS drives PreferenceFromCodeActivity through
//    ActivityInstrumentationTestCase2 + SystemUtil.runWithShellPermissionIdentity;
//    CDROID has no Activity, so PreferenceFromCodeActivity is ported as a
//    local class building the exact hierarchy its onCreate() builds, and
//    findPreference() resolves against it (pure object level — no window is
//    shown, which none of these cases needs).
//  - The CTS resource values live in the CTS APK (tests/tests/preference/res),
//    not in the gui_test pak. The three string resources the suite asserts
//    through (title_checkbox_preference, summary_checkbox_preference,
//    title_my_preference) map to existing gui_test pak strings so the
//    setTitle(resId)/getString(resId) round-trip through Resources is kept
//    verbatim on both the setter side (activity) and the expected side (test):
//      R.string.title_checkbox_preference     -> gui_test::R::string::hello
//      R.string.summary_checkbox_preference   -> gui_test::R::string::go
//      R.string.title_my_preference           -> gui_test::R::string::world
//    R.drawable.ic_launcher -> gui_test::R::drawable::cts_vector_size_1
//    (same mapping as the sibling checkboxpreference_cts_tests.cc).
//    All other activity strings are inlined as literals (same approach as the
//    sibling file; no case in this suite asserts them).
//  - runTestOnUiThread wrappers collapse to direct calls (single-threaded).
//  - Ownership: the port's PreferenceManager owns the root screen and each
//    PreferenceGroup owns its children (Java relied on GC), so the activity
//    members need no manual cleanup; preferences detached via removePreference
//    are handed back and deleted by the test.
//  - CustomPreference (the CTS helper that widened protected framework
//    members) is ported below. The androidx-shaped port already exposes
//    persist*/getPersisted*/shouldPersist/findPreferenceInHierarchy/callChangeListener
//    publicly, so the widening overrides collapse; framework-only members with
//    no port counterpart (onAttachedToActivity, onBindView, onCreateView) are
//    not ported.
//  - Math.random() keys -> fixed unique literals (same collision avoidance;
//    repeated runs still pass because the persisted-vs-default probe is
//    idempotent).
#include <gtest/gtest.h>
#include <core/app.h>
#include <core/attributeset.h>
#include <drawable/drawable.h>
#include <preference/preference.h>
#include <preference/preferencegroup.h>
#include <preference/preferencecategory.h>
#include <preference/preferencemanager.h>
#include <preference/preferencescreen.h>
#include <preference/checkboxpreference.h>
#include <preference/switchpreference.h>
#include <preference/edittextpreference.h>
#include <preference/listpreference.h>
#include <guienvironment.h>
#include "R.h"

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace cdroid;

namespace {

// CTS R.string.title_checkbox_preference -> gui_test pak string (round-trips
// through Resources::getString on both the setter and the expected side).
constexpr int RES_TITLE_CHECKBOX_PREFERENCE = gui_test::R::string::hello;
// CTS R.string.summary_checkbox_preference.
constexpr int RES_SUMMARY_CHECKBOX_PREFERENCE = gui_test::R::string::go;
// CTS R.string.title_my_preference.
constexpr int RES_TITLE_MY_PREFERENCE = gui_test::R::string::world;
// CTS R.drawable.ic_launcher -> an icon that exists in the test pak.
constexpr int RES_IC_LAUNCHER = gui_test::R::drawable::cts_vector_size_1;

// The CTS's CustomPreference: subclasses Preference to widen the protected
// persist/getPersisted surface. The port already exposes those publicly, so
// this stands in for the type only; framework-only members
// (onAttachedToActivity, onBindView, onCreateView) have no port counterpart.
class CustomPreference : public Preference {
public:
    explicit CustomPreference(Context& context)
        : Preference(context, AttributeSet(), 0) {}
};

// The CTS's CustomPreferenceGroup: flags onPrepareAddPreference() invocations.
// The port already exposes isOnSameScreenAsChildren() publicly (Java widened
// it through this helper), so only the flag override remains.
class CustomPreferenceGroup : public PreferenceGroup {
public:
    explicit CustomPreferenceGroup(Context& context)
        : PreferenceGroup(context, AttributeSet(), 0) {}

    bool onPrepareAddPreference(Preference* preference) override {
        mOnPrepareCalled = true;
        return PreferenceGroup::onPrepareAddPreference(preference);
    }

    bool mOnPrepareCalled = false;
};

// The CTS's PreferenceFromCodeActivity (onCreate + addPreferenceCategory):
// a PreferenceScreen populated from code. The manager owns the root screen
// and each group owns its children, so no manual cleanup is needed.
class PreferenceFromCodeActivity {
public:
    explicit PreferenceFromCodeActivity(Context& context)
        : mContext(context), mPreferenceManager(context) {
        // onCreate()
        mPrefScreen = mPreferenceManager.createPreferenceScreen(mContext);
        addPreferenceCategory();
        mPreferenceManager.setPreferences(mPrefScreen); // setPreferenceScreen()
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

        // CheckBox Preference
        CheckBoxPreference* checkboxPref = new CheckBoxPreference(mContext);
        checkboxPref->setKey("checkbox_preference");
        checkboxPref->setIcon(RES_IC_LAUNCHER); // R.drawable.ic_launcher
        checkboxPref->setTitle(RES_TITLE_CHECKBOX_PREFERENCE); // R.string.title_checkbox_preference
        checkboxPref->setSummary(RES_SUMMARY_CHECKBOX_PREFERENCE); // R.string.summary_checkbox_preference
        checkboxPref->setSummaryOn(RES_TITLE_MY_PREFERENCE); // R.string.summary_on_checkbox_preference
        checkboxPref->setSummaryOff(RES_SUMMARY_CHECKBOX_PREFERENCE); // R.string.summary_off_checkbox_preference
        checkboxPref->setChecked(true);
        // The CTS calls this and discards the result.
        checkboxPref->shouldDisableDependents();
        prefCat->addPreference(checkboxPref);

        // Switch preference (kept for hierarchy fidelity; asserted by
        // switchpreference_cts_tests.cc).
        SwitchPreference* switchPref = new SwitchPreference(mContext);
        switchPref->setKey("switch_preference");
        switchPref->setTitle(std::string("Switch preference")); // R.string.title_switch_preference
        switchPref->setSummary(std::string("This is a switch")); // R.string.summary_switch_preference
        switchPref->setSummaryOn(std::string("Switch Summary On")); // R.string.summary_on_switch_preference
        switchPref->setSummaryOff(std::string("Switch Summary Off")); // R.string.summary_off_switch_preference
        switchPref->setSwitchTextOff(std::string("Switch Text Off")); // R.string.switchtext_off
        switchPref->setSwitchTextOn(std::string("Switch Text On")); // R.string.switchtext_on
        prefCat->addPreference(switchPref);

        SwitchPreference* switchPref2 = new SwitchPreference(mContext);
        switchPref2->setKey("switch_preference_2");
        switchPref2->setTitle(std::string("Switch preference")); // R.string.title_switch_preference
        switchPref2->setSummary(std::string("This is a switch")); // R.string.summary_switch_preference
        switchPref2->setSummaryOn(std::string("Switch Summary On")); // R.string.summary_on_switch_preference
        switchPref2->setSummaryOff(std::string("Switch Summary Off")); // R.string.summary_off_switch_preference
        prefCat->addPreference(switchPref2);

        // Dialog based preferences
        PreferenceCategory* dialogBasedPrefCat = new PreferenceCategory(mContext);
        dialogBasedPrefCat->setTitle(std::string("Dialog-based preferences")); // R.string.dialog_based_preferences
        mPrefScreen->addPreference(dialogBasedPrefCat);

        // Edit text preference
        EditTextPreference* editTextPref = new EditTextPreference(mContext);
        editTextPref->setDialogTitle(std::string("Enter your favorite animal")); // R.string.dialog_title_edittext_preference
        editTextPref->setKey("edittext_preference");
        editTextPref->setTitle(std::string("Edit text preference")); // R.string.title_edittext_preference
        editTextPref->setSummary(std::string("An example that uses an edit text dialog")); // R.string.summary_edittext_preference
        editTextPref->setText(std::string("Edit Text")); // R.string.text_edittext_preference
        dialogBasedPrefCat->addPreference(editTextPref);

        EditTextPreference* dialogPref = new EditTextPreference(mContext);
        dialogPref->setDialogTitle(std::string("Dialog Title")); // R.string.dialogtitle_dialog_preference
        dialogPref->setKey("dialog_preference");
        dialogPref->setTitle(std::string("Dialog preference")); // R.string.title_dialog_preference
        dialogPref->setSummary(std::string("An example that uses a dialog")); // R.string.summary_dialog_preference
        dialogPref->setDialogIcon(RES_IC_LAUNCHER); // R.drawable.ic_launcher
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

        CustomPreferenceGroup* customPrefGroup = new CustomPreferenceGroup(mContext);
        customPrefGroup->setTitle(std::string("Custom Preference Group")); // R.string.custom_preference_group_title
        customPrefGroup->setKey("custom-pref-group");
        mPrefScreen->addPreference(customPrefGroup);

        CustomPreference* customPreference = new CustomPreference(mContext);
        customPreference->setTitle(std::string("Custom Preference")); // R.string.custom_preference
        customPreference->setKey("custom-preference");
        mPrefScreen->addPreference(customPreference);
    }

    Context& mContext;
    PreferenceManager mPreferenceManager;
    PreferenceScreen* mPrefScreen = nullptr;
};

} // namespace

class PreferenceCts : public testing::Test {
protected:
    void SetUp() override {
        mContext = &App::getInstance();
        mActivity = std::make_unique<PreferenceFromCodeActivity>(*mContext);
        mPreference = static_cast<CheckBoxPreference*>(
                mActivity->findPreference("checkbox_preference"));
    }

    void TearDown() override {
        // PreferenceGroup#removePreference posts a mClearRecycleCacheRunnable
        // that captures the group; drain the main looper while the tree is
        // still alive so a later test's pump cannot fire it post-free.
        pumpFor(1);
    }

    Context* mContext = nullptr;
    std::unique_ptr<PreferenceFromCodeActivity> mActivity;
    // Owned by the activity's preference tree.
    CheckBoxPreference* mPreference = nullptr;
};

TEST_F(PreferenceCts, testNotNull) {
    ASSERT_NE(nullptr, mPreference);
}

TEST_F(PreferenceCts, testGetSummary) {
    const std::string summary = mPreference->getSummary();
    // mActivity.getResources().getString(R.string.summary_checkbox_preference)
    const std::string summaryExp = mContext->getString(RES_SUMMARY_CHECKBOX_PREFERENCE);
    EXPECT_EQ(summaryExp, summary);
}

TEST_F(PreferenceCts, testSetSummary) {
    const std::string summary = "New Summary";
    mPreference->setSummary(summary);
    EXPECT_EQ(summary, mPreference->getSummary());
}

TEST_F(PreferenceCts, testIsEnabled) {
    EXPECT_TRUE(mPreference->isEnabled());
}

TEST_F(PreferenceCts, testSetEnabled) {
    mPreference->setEnabled(false);
    EXPECT_FALSE(mPreference->isEnabled());
}

TEST_F(PreferenceCts, testIsPersistent) {
    EXPECT_TRUE(mPreference->isPersistent());
}

TEST_F(PreferenceCts, testIsSelectable) {
    EXPECT_TRUE(mPreference->isSelectable());
}

TEST_F(PreferenceCts, testGetTitle) {
    const std::string title = mPreference->getTitle();
    // mActivity.getResources().getString(R.string.title_checkbox_preference)
    const std::string titleExp = mContext->getString(RES_TITLE_CHECKBOX_PREFERENCE);
    EXPECT_EQ(titleExp, title);
}

TEST_F(PreferenceCts, testSetTitle) {
    mPreference->setTitle(RES_TITLE_MY_PREFERENCE); // R.string.title_my_preference
    // mActivity.getResources().getString(R.string.title_my_preference)
    const std::string titleExp = mContext->getString(RES_TITLE_MY_PREFERENCE);
    const std::string title = mPreference->getTitle();
    EXPECT_EQ(titleExp, title);
}

TEST_F(PreferenceCts, testHasKey) {
    EXPECT_TRUE(mPreference->hasKey());
}

TEST_F(PreferenceCts, testGetKey) {
    const std::string key = mPreference->getKey();
    const std::string keyExp = "checkbox_preference";
    EXPECT_EQ(keyExp, key);
}

TEST_F(PreferenceCts, testSetKey) {
    const std::string key = "key1";
    mPreference->setKey(key);
    EXPECT_EQ(key, mPreference->getKey());
}

TEST_F(PreferenceCts, testGetPreferenceManager) {
    ASSERT_NE(nullptr, mPreference->getPreferenceManager());
}

TEST_F(PreferenceCts, testGetSharedPreferences) {
    ASSERT_NE(nullptr, mPreference->getSharedPreferences());
}

TEST_F(PreferenceCts, testSetTitle_CharSequence) {
    const std::string titleExp = "Test Title";
    mPreference->setTitle(titleExp);
    EXPECT_EQ(titleExp, mPreference->getTitle());
}

TEST_F(PreferenceCts, testGetContext) {
    ASSERT_NE(nullptr, &mPreference->getContext());
}

TEST_F(PreferenceCts, testGetOrder) {
    const int order = mPreference->getOrder();
    EXPECT_EQ(0, order);
}

TEST_F(PreferenceCts, testSetOrder) {
    const int orderExp = 1;
    mPreference->setOrder(orderExp);
    const int order = mPreference->getOrder();
    EXPECT_EQ(orderExp, order);
}

TEST_F(PreferenceCts, testGetIcon) {
    // mActivity.getResources().getDrawable(R.drawable.ic_launcher)
    Drawable* iconExp = mContext->getDrawable(RES_IC_LAUNCHER);
    Drawable* icon = mPreference->getIcon();
    ASSERT_NE(nullptr, iconExp);
    ASSERT_NE(nullptr, icon);
    EXPECT_EQ(iconExp->getIntrinsicHeight(), icon->getIntrinsicHeight());
    EXPECT_EQ(iconExp->getIntrinsicWidth(), icon->getIntrinsicWidth());
    EXPECT_EQ(iconExp->getOpacity(), icon->getOpacity());
    // Fresh instance from getDrawable; the preference keeps its own.
    delete iconExp;
}

TEST_F(PreferenceCts, testgetShouldDisableView) {
    EXPECT_TRUE(mPreference->getShouldDisableView());
}

TEST_F(PreferenceCts, testSetShouldDisableView) {
    mPreference->setShouldDisableView(false);
    EXPECT_FALSE(mPreference->getShouldDisableView());
}

TEST_F(PreferenceCts, testPersistInt) {
    CustomPreference* customPreference = new CustomPreference(*mContext);
    const std::string key = "cts.preference.persist.int"; // CTS: "" + Math.random()
    customPreference->setKey(key);
    PreferenceGroup* preferenceGroup = static_cast<PreferenceGroup*>(
            mActivity->findPreference("pref-group"));
    preferenceGroup->addPreference(customPreference);
    const int expected = 1;
    customPreference->persistInt(expected);
    const int actual = customPreference->getPersistedInt(0);
    EXPECT_EQ(expected, actual);
    // finally { removePreference } — a removed preference is handed back
    // (Java relied on GC), so delete it here.
    preferenceGroup->removePreference(customPreference);
    delete customPreference;
}

TEST_F(PreferenceCts, testPersistBoolean) {
    CustomPreference* customPreference = new CustomPreference(*mContext);
    const std::string key = "cts.preference.persist.boolean"; // CTS: "" + Math.random()
    customPreference->setKey(key);
    PreferenceGroup* preferenceGroup = static_cast<PreferenceGroup*>(
            mActivity->findPreference("pref-group"));
    preferenceGroup->addPreference(customPreference);
    const bool expected = true;
    const bool result = customPreference->persistBoolean(expected);
    EXPECT_TRUE(result);
    const bool actual = customPreference->getPersistedBoolean(false);
    EXPECT_EQ(expected, actual);
    preferenceGroup->removePreference(customPreference);
    delete customPreference;
}

TEST_F(PreferenceCts, testPersistString) {
    CustomPreference* customPreference = new CustomPreference(*mContext);
    const std::string key = "cts.preference.persist.string"; // CTS: "" + Math.random()
    customPreference->setKey(key);
    PreferenceGroup* preferenceGroup = static_cast<PreferenceGroup*>(
            mActivity->findPreference("pref-group"));
    preferenceGroup->addPreference(customPreference);
    const std::string expected = "a";
    const bool result = customPreference->persistString(expected);
    EXPECT_TRUE(result);
    const std::string actual = customPreference->getPersistedString("b");
    EXPECT_EQ(expected, actual);
    preferenceGroup->removePreference(customPreference);
    delete customPreference;
}

TEST_F(PreferenceCts, testPersistStringSet) {
    CustomPreference* customPreference = new CustomPreference(*mContext);
    const std::string key = "cts.preference.persist.stringset"; // CTS: "" + Math.random()
    customPreference->setKey(key);
    PreferenceGroup* preferenceGroup = static_cast<PreferenceGroup*>(
            mActivity->findPreference("pref-group"));
    preferenceGroup->addPreference(customPreference);
    const std::set<std::string> expected{"a", "b", "c"};
    const bool result = customPreference->persistStringSet(expected);
    EXPECT_TRUE(result);
    const std::set<std::string> actual = customPreference->getPersistedStringSet(
            std::set<std::string>());
    EXPECT_EQ(expected, actual);
    preferenceGroup->removePreference(customPreference);
    delete customPreference;
}

TEST_F(PreferenceCts, testPersistFloat) {
    CustomPreference* customPreference = new CustomPreference(*mContext);
    const std::string key = "cts.preference.persist.float"; // CTS: "" + Math.random()
    customPreference->setKey(key);
    PreferenceGroup* preferenceGroup = static_cast<PreferenceGroup*>(
            mActivity->findPreference("pref-group"));
    preferenceGroup->addPreference(customPreference);
    const float expected = 9.999f;
    const bool result = customPreference->persistFloat(expected);
    EXPECT_TRUE(result);
    const float actual = customPreference->getPersistedFloat(0.000f);
    EXPECT_FLOAT_EQ(expected, actual);
    preferenceGroup->removePreference(customPreference);
    delete customPreference;
}

TEST_F(PreferenceCts, testPersistLong) {
    CustomPreference* customPreference = new CustomPreference(*mContext);
    const std::string key = "cts.preference.persist.long"; // CTS: "" + Math.random()
    customPreference->setKey(key);
    PreferenceGroup* preferenceGroup = static_cast<PreferenceGroup*>(
            mActivity->findPreference("pref-group"));
    preferenceGroup->addPreference(customPreference);
    const int64_t expected = 99999999L;
    const bool result = customPreference->persistLong(expected);
    EXPECT_TRUE(result);
    const int64_t actual = customPreference->getPersistedLong(10000000L);
    EXPECT_EQ(expected, actual);
    preferenceGroup->removePreference(customPreference);
    delete customPreference;
}

TEST_F(PreferenceCts, testShouldCommit) {
    // Framework API, ported per android-36 Preference.java:1274-1278
    // (forwards to PreferenceManager#shouldCommit(); false when detached).
    // The member was filled into the port (2026-10-15, daytime gap-fill
    // policy) alongside the androidx shape it coexists with.
    CustomPreference* customPreference = static_cast<CustomPreference*>(
            mActivity->findPreference("custom-preference"));
    EXPECT_TRUE(customPreference->shouldCommit());
}

TEST_F(PreferenceCts, testShouldPersist) {
    CustomPreference* customPreference = static_cast<CustomPreference*>(
            mActivity->findPreference("custom-preference"));
    ASSERT_NE(nullptr, customPreference);
    EXPECT_TRUE(customPreference->shouldPersist());
}
