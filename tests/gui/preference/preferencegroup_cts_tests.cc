// Port of AOSP CTS android.preference group suites (deprecated framework
// android.preference tree, CTS android-16.0.0_r4):
//   tests/tests/preference/src/android/preference/cts/PreferenceGroupTest.java
//     -> PreferenceGroupCts    (8 cases)
//   tests/tests/preference/src/android/preference/cts/PreferenceCategoryTest.java
//     -> PreferenceCategoryCts (1 case)
//
// Cross-cutting adaptations (each case that hits one names it again):
//  - The CTS drives PreferenceFromCodeActivity through
//    ActivityInstrumentationTestCase2 + SystemUtil.runWithShellPermissionIdentity;
//    CDROID has no Activity, so PreferenceFromCodeActivity is ported as a
//    local class building the exact hierarchy its onCreate() builds, and
//    findPreference() resolves against it (pure object level — no window is
//    shown, which none of these cases needs).
//  - The CTS resource values live in the CTS APK (tests/tests/preference/res),
//    not in the gui_test pak; the setUp() string resources map to existing
//    gui_test pak strings (setter side and any expected side agree, exactly
//    like the CTS's setX(R.string.x)):
//      R.string.title_checkbox_preference    -> gui_test::R::string::hello
//      R.string.summary_checkbox_preference  -> gui_test::R::string::go
//      R.string.title_my_preference          -> gui_test::R::string::world
//    R.drawable.ic_launcher -> gui_test::R::drawable::cts_vector_size_1
//    (same mapping as the sibling checkboxpreference_cts_tests.cc).
//  - Ownership: the port's PreferenceManager owns the root screen and each
//    PreferenceGroup owns its children (Java relied on GC). The setUp()
//    checkbox is therefore detached (removePreference) before being deleted
//    when a test (removeAll/removePreference) has not already detached it.
//  - CustomPreferenceGroup.isOnSameScreenAsChildren(): the port already
//    exposes PreferenceGroup#isOnSameScreenAsChildren() publicly, so the
//    helper's widening override is not needed.
#include <gtest/gtest.h>
#include <core/app.h>
#include <core/attributeset.h>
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

#include <memory>
#include <string>
#include <vector>

using namespace cdroid;

namespace {

// CTS R.string.title_checkbox_preference -> gui_test pak string.
constexpr int RES_TITLE_CHECKBOX_PREFERENCE = gui_test::R::string::hello;
// CTS R.string.summary_checkbox_preference.
constexpr int RES_SUMMARY_CHECKBOX_PREFERENCE = gui_test::R::string::go;
// CTS R.string.title_my_preference (used for summaryOn/summaryOff resource
// round-trips; the CTS used summary_on/off_checkbox_preference).
constexpr int RES_TITLE_MY_PREFERENCE = gui_test::R::string::world;
// CTS R.drawable.ic_launcher -> an icon that exists in the test pak.
constexpr int RES_IC_LAUNCHER = gui_test::R::drawable::cts_vector_size_1;

// The CTS's CustomPreference (title/icon fixture riding the CTS-APK-only
// R.styleable.CustPref, which has no counterpart in the test pak — the port
// keeps the plain Preference surface; no case here asserts its extras).
class CustomPreference : public Preference {
public:
    explicit CustomPreference(Context& context)
        : Preference(context, AttributeSet(), 0) {}
};

// The CTS's CustomPreferenceGroup: flags onPrepareAddPreference() invocations.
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

class PreferenceGroupCts : public testing::Test {
protected:
    void SetUp() override {
        mContext = &App::getInstance();
        mActivity = std::make_unique<PreferenceFromCodeActivity>(*mContext);
        mPreferenceGroup = static_cast<PreferenceGroup*>(
                mActivity->findPreference("pref-group"));
        CheckBoxPreference* checkboxPref = new CheckBoxPreference(*mContext);
        checkboxPref->setKey("checkbox_preference_group");
        checkboxPref->setIcon(RES_IC_LAUNCHER); // R.drawable.ic_launcher
        checkboxPref->setTitle(RES_TITLE_CHECKBOX_PREFERENCE); // R.string.title_checkbox_preference
        checkboxPref->setSummary(RES_SUMMARY_CHECKBOX_PREFERENCE); // R.string.summary_checkbox_preference
        checkboxPref->setSummaryOn(RES_TITLE_MY_PREFERENCE); // R.string.summary_on_checkbox_preference
        checkboxPref->setSummaryOff(RES_SUMMARY_CHECKBOX_PREFERENCE); // R.string.summary_off_checkbox_preference
        checkboxPref->setChecked(true);
        mPreferenceGroup->addPreference(checkboxPref);
        mCheckboxPref = checkboxPref;
    }

    void TearDown() override {
        // The group owns attached children (Java relied on GC). If a test has
        // not already detached it, hand it back before deleting.
        if (mCheckboxPref->getParent() != nullptr) {
            mPreferenceGroup->removePreference(mCheckboxPref);
        }
        delete mCheckboxPref;
        // removeAll()/removePreference() post a mClearRecycleCacheRunnable
        // that captures the group; drain the main looper while the activity
        // tree is still alive (a later test's pump would otherwise fire it
        // post-free).
        pumpFor(1);
    }

    Context* mContext = nullptr;
    std::unique_ptr<PreferenceFromCodeActivity> mActivity;
    PreferenceGroup* mPreferenceGroup = nullptr; // owned by the activity tree
    CheckBoxPreference* mCheckboxPref = nullptr; // owned by this fixture
};

TEST_F(PreferenceGroupCts, testAddPreference) {
    Preference* preference = mActivity->findPreference("pref-group");
    ASSERT_NE(nullptr, preference);
}

TEST_F(PreferenceGroupCts, testFindPreference) {
    Preference* preference = mPreferenceGroup->findPreference("checkbox_preference_group");
    ASSERT_NE(nullptr, preference);
}

TEST_F(PreferenceGroupCts, testPreferenceCount) {
    EXPECT_EQ(1, mPreferenceGroup->getPreferenceCount());
}

TEST_F(PreferenceGroupCts, testSetOrderingAsAdded) {
    mPreferenceGroup->setOrderingAsAdded(false);
    EXPECT_FALSE(mPreferenceGroup->isOrderingAsAdded());
}

TEST_F(PreferenceGroupCts, testRemoveAll) {
    mPreferenceGroup->removeAll();
    EXPECT_EQ(0, mPreferenceGroup->getPreferenceCount());
}

TEST_F(PreferenceGroupCts, testRemovePreference) {
    Preference* preference = mPreferenceGroup->findPreference("checkbox_preference_group");
    mPreferenceGroup->removePreference(preference);
    EXPECT_EQ(0, mPreferenceGroup->getPreferenceCount());
}

TEST_F(PreferenceGroupCts, testIsOnSameScreenAsChildren) {
    CustomPreferenceGroup* customPreferenceGroup = static_cast<CustomPreferenceGroup*>(
            mActivity->findPreference("custom-pref-group"));
    ASSERT_NE(nullptr, customPreferenceGroup);
    EXPECT_TRUE(customPreferenceGroup->isOnSameScreenAsChildren());
}

TEST_F(PreferenceGroupCts, testOnPrepareAddPreference) {
    CustomPreferenceGroup* customPreferenceGroup = static_cast<CustomPreferenceGroup*>(
            mActivity->findPreference("custom-pref-group"));
    CheckBoxPreference* checkboxPref = new CheckBoxPreference(*mContext);
    checkboxPref->setKey("checkbox_preference-2");
    customPreferenceGroup->addPreference(checkboxPref); // freed with the tree
    EXPECT_TRUE(customPreferenceGroup->mOnPrepareCalled);
}

// ---------------------------------------------------------------------------
// PreferenceCategoryTest.java -> PreferenceCategoryCts
// ---------------------------------------------------------------------------

class PreferenceCategoryCts : public testing::Test {
protected:
    void SetUp() override {
        mContext = &App::getInstance();
        mActivity = std::make_unique<PreferenceFromCodeActivity>(*mContext);
    }

    Context* mContext = nullptr;
    std::unique_ptr<PreferenceFromCodeActivity> mActivity;
};

TEST_F(PreferenceCategoryCts, testPreferenceCategory) {
    Preference* prefCat = mActivity->findPreference("pref-1");
    ASSERT_NE(nullptr, prefCat);
    // The framework PreferenceCategory is never "enabled" (both the
    // deprecated framework and androidx override isEnabled() to false).
    EXPECT_TRUE(!prefCat->isEnabled());
}
