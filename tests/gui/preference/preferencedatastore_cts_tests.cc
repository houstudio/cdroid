// Port of AOSP CTS android.preference.PreferenceDataStoreTest (deprecated
// framework android.preference tree, CTS android-16.0.0_r4):
//   tests/tests/preference/src/android/preference/cts/PreferenceDataStoreTest.java
//     -> PreferenceDataStoreCts (36 cases)
//
// Cross-cutting adaptations (each case that hits one names it again):
//  - The CTS drives PreferenceFragmentActivity through ActivityTestRule +
//    AdoptShellPermissionsRule; CDROID has no Activity/Fragment, so the
//    setup() equivalent builds the same object graph directly: a
//    PreferenceManager, its createPreferenceScreen() screen, the screen's
//    manager (CTS: mScreen.getPreferenceManager()) and its SharedPreferences.
//    mScreen.addPreference() plays the fragment assignment.
//  - Mockito's mock(PreferenceDataStore.class) is ported as
//    MockPreferenceDataStore below: every virtual records its (key, arg)
//    pairs and returns the configured value (Mockito defaults: "" / {} / 0 /
//    0L / 0f / false — the CTS only stubs getBoolean to true). Mockito's
//    verify(mock, atLeastOnce()).m(eq(KEY), eq(V))) becomes counter >= 1 plus
//    per-call argument checks; verifyNoMoreInteractions becomes the
//    total-calls count equaling the verified methods' counts.
//  - PreferenceWrapper (the CTS's private static wrapper widening the
//    protected persist/getPersisted surface) is ported 1:1; the port already
//    exposes those methods publicly, so the wrappers are thin passthroughs
//    kept for name fidelity, plus the captured onSetInitialValue default.
//  - Ownership: the created screen owns added preferences (Java relied on
//    GC); TearDown deletes the screen first, then any still-unattached
//    wrapper, then the manager and the mock.
//  - Framework API Preference#getEditor() was missing in the androidx-shaped
//    port; ported 2026-10-15 per android-36 android/preference/
//    Preference.java:1256 (null when not attached or a data store is set,
//    else mPreferenceManager.getEditor()) and the two cases asserting it
//    revived (testSharedPrefNotNullIfNoDS / testSharedPrefNullIfWithDS).
#include <gtest/gtest.h>
#include <core/app.h>
#include <content/sharedpreferences.h>
#include <preference/preference.h>
#include <preference/preferencegroup.h>
#include <preference/preferencedatastore.h>
#include <preference/preferencemanager.h>
#include <preference/preferencescreen.h>
#include <preference/checkboxpreference.h>
#include "R.h"

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace cdroid;

namespace {

constexpr const char* KEY = "TestPrefKey";
constexpr const char* TEST_STR = "Test";
constexpr const char* TEST_DEFAULT_STR = "TestDefault";
constexpr const char* TEST_WRONG_STR = "TestFromSharedPref";

// Mockito mock(PreferenceDataStore.class): records every interaction and
// returns the configured value (Mockito's null/0/false defaults map to
// "" / {} / 0 / 0L / 0f / false here — same branch outcomes for the
// persist-vs-persisted probes).
class MockPreferenceDataStore : public PreferenceDataStore {
public:
    // put* call records: (key, value).
    std::vector<std::pair<std::string, std::string>> putStringCalls;
    std::vector<std::pair<std::string, std::set<std::string>>> putStringSetCalls;
    std::vector<std::pair<std::string, int>> putIntCalls;
    std::vector<std::pair<std::string, int64_t>> putLongCalls;
    std::vector<std::pair<std::string, float>> putFloatCalls;
    std::vector<std::pair<std::string, bool>> putBooleanCalls;
    // get* call records: (key, defValue). The getters are const overrides.
    mutable std::vector<std::pair<std::string, std::string>> getStringCalls;
    mutable std::vector<std::pair<std::string, std::set<std::string>>> getStringSetCalls;
    mutable std::vector<std::pair<std::string, int>> getIntCalls;
    mutable std::vector<std::pair<std::string, int64_t>> getLongCalls;
    mutable std::vector<std::pair<std::string, float>> getFloatCalls;
    mutable std::vector<std::pair<std::string, bool>> getBooleanCalls;

    // when(...).thenReturn(...) configuration points.
    std::string stringReturn;
    std::set<std::string> stringSetReturn;
    int intReturn = 0;
    int64_t longReturn = 0;
    float floatReturn = 0.0f;
    bool booleanReturn = false;

    size_t totalCalls() const {
        return putStringCalls.size() + putStringSetCalls.size() + putIntCalls.size()
                + putLongCalls.size() + putFloatCalls.size() + putBooleanCalls.size()
                + getStringCalls.size() + getStringSetCalls.size() + getIntCalls.size()
                + getLongCalls.size() + getFloatCalls.size() + getBooleanCalls.size();
    }

    void putString(const std::string& key, const std::string& value) override {
        putStringCalls.emplace_back(key, value);
    }

    void putStringSet(const std::string& key, const std::set<std::string>& values) override {
        putStringSetCalls.emplace_back(key, values);
    }

    void putInt(const std::string& key, int value) override {
        putIntCalls.emplace_back(key, value);
    }

    void putLong(const std::string& key, int64_t value) override {
        putLongCalls.emplace_back(key, value);
    }

    void putFloat(const std::string& key, float value) override {
        putFloatCalls.emplace_back(key, value);
    }

    void putBoolean(const std::string& key, bool value) override {
        putBooleanCalls.emplace_back(key, value);
    }

    // The getters record the received (key, defValue) — Mockito verify()
    // matches the arguments the mock was called with — and return the
    // configured value regardless of the arguments (Mockito stub behavior).
    std::string getString(const std::string& key, const std::string& defValue) const override {
        getStringCalls.emplace_back(key, defValue);
        return stringReturn;
    }

    std::set<std::string> getStringSet(const std::string& key,
            const std::set<std::string>& defValues) const override {
        getStringSetCalls.emplace_back(key, defValues);
        return stringSetReturn;
    }

    int getInt(const std::string& key, int defValue) const override {
        getIntCalls.emplace_back(key, defValue);
        return intReturn;
    }

    int64_t getLong(const std::string& key, int64_t defValue) const override {
        getLongCalls.emplace_back(key, defValue);
        return longReturn;
    }

    float getFloat(const std::string& key, float defValue) const override {
        getFloatCalls.emplace_back(key, defValue);
        return floatReturn;
    }

    bool getBoolean(const std::string& key, bool defValue) const override {
        getBooleanCalls.emplace_back(key, defValue);
        return booleanReturn;
    }
};

// The CTS's private static PreferenceWrapper: allows calling the (already
// public in the port) persist/getPersisted methods by their CTS names and
// captures the defaultValue passed to onSetInitialValue.
class PreferenceWrapper : public Preference {
public:
    any defaultValue;

    explicit PreferenceWrapper(Context& context) : Preference(context) {}

    void putString(const std::string& value) { persistString(value); }
    std::string getString(const std::string& defaultValue) {
        return getPersistedString(defaultValue);
    }

    void putStringSet(const std::set<std::string>& values) { persistStringSet(values); }
    std::set<std::string> getStringSet(const std::set<std::string>& defaultValues) {
        return getPersistedStringSet(defaultValues);
    }

    void putInt(int value) { persistInt(value); }
    int getInt(int defaultValue) { return getPersistedInt(defaultValue); }

    void putLong(int64_t value) { persistLong(value); }
    int64_t getLong(int64_t defaultValue) { return getPersistedLong(defaultValue); }

    void putFloat(float value) { persistFloat(value); }
    float getFloat(float defaultValue) { return getPersistedFloat(defaultValue); }

    void putBoolean(bool value) { persistBoolean(value); }
    bool getBoolean(bool defaultValue) { return getPersistedBoolean(defaultValue); }

    void onSetInitialValue(bool restorePersistedValue, const any& defaultValue) override {
        this->defaultValue = defaultValue;
        Preference::onSetInitialValue(restorePersistedValue, defaultValue);
    }
};

} // namespace

class PreferenceDataStoreCts : public testing::Test {
protected:
    void SetUp() override {
        mContext = &App::getInstance();
        mDataStore = std::make_unique<MockPreferenceDataStore>();

        // Assign the Preference to the PreferenceFragment: the fragment's
        // manager creates the screen; CTS reads the manager back from it.
        mManager = std::make_unique<PreferenceManager>(*mContext);
        mScreen = mManager->createPreferenceScreen(*mContext);
        mMgr = mScreen->getPreferenceManager();
        ASSERT_NE(nullptr, mMgr);
        ASSERT_EQ(mManager.get(), mMgr);
        mSharedPref = mMgr->getSharedPreferences();
        ASSERT_NE(nullptr, mSharedPref);

        mPreference = new PreferenceWrapper(*mContext);
        mPreference->setKey(KEY);

        // Make sure that the key is not present in SharedPreferences to
        // ensure test correctness.
        mSharedPref->edit().remove(KEY).commit();
    }

    void TearDown() override {
        // The screen owns whatever was added to it (Java relied on GC).
        const bool added = mPreference->getParent() != nullptr;
        delete mScreen;
        if (!added) delete mPreference;
        mManager.reset();
        mDataStore.reset();
    }

    // verify(mDataStore, atLeast(0)).getString(eq(KEY), any()) — every
    // getString interaction must be on KEY.
    void verifyGetStringCallsOnKey() {
        for (const auto& call : mDataStore->getStringCalls) {
            EXPECT_EQ(KEY, call.first);
        }
    }

    void putStringTestCommon() {
        mPreference->putString(TEST_STR);

        // verify(mDataStore, atLeast(0)).getString(eq(KEY), nullable(String.class))
        verifyGetStringCallsOnKey();
        // verify(mDataStore, atLeastOnce()).putString(eq(KEY), anyString())
        ASSERT_GE(mDataStore->putStringCalls.size(), 1u);
        for (const auto& call : mDataStore->putStringCalls) {
            EXPECT_EQ(KEY, call.first);
        }
        // verifyNoMoreInteractions(mDataStore)
        EXPECT_EQ(mDataStore->getStringCalls.size() + mDataStore->putStringCalls.size(),
                mDataStore->totalCalls());

        // Test that the value was NOT propagated to SharedPreferences.
        EXPECT_EQ(std::string(), mSharedPref->getString(KEY, std::string()));
    }

    void putStringSetTestCommon() {
        std::set<std::string> testSet;
        testSet.insert(TEST_STR);
        mPreference->putStringSet(testSet);

        for (const auto& call : mDataStore->getStringSetCalls) {
            EXPECT_EQ(KEY, call.first);
        }
        ASSERT_GE(mDataStore->putStringSetCalls.size(), 1u);
        for (const auto& call : mDataStore->putStringSetCalls) {
            EXPECT_EQ(KEY, call.first);
        }
        EXPECT_EQ(mDataStore->getStringSetCalls.size() + mDataStore->putStringSetCalls.size(),
                mDataStore->totalCalls());

        // Test that the value was NOT propagated to SharedPreferences.
        // assertNull(mSharedPref.getStringSet(KEY, null)) — absent == default
        // (empty) set.
        EXPECT_TRUE(mSharedPref->getStringSet(KEY, std::set<std::string>()).empty());
    }

    void putIntTestCommon() {
        mPreference->putInt(1);

        for (const auto& call : mDataStore->getIntCalls) {
            EXPECT_EQ(KEY, call.first);
        }
        ASSERT_GE(mDataStore->putIntCalls.size(), 1u);
        for (const auto& call : mDataStore->putIntCalls) {
            EXPECT_EQ(KEY, call.first);
        }
        EXPECT_EQ(mDataStore->getIntCalls.size() + mDataStore->putIntCalls.size(),
                mDataStore->totalCalls());

        // Test that the value was NOT propagated to SharedPreferences.
        EXPECT_EQ(-1, mSharedPref->getInt(KEY, -1));
    }

    void putLongTestCommon() {
        mPreference->putLong(1L);

        for (const auto& call : mDataStore->getLongCalls) {
            EXPECT_EQ(KEY, call.first);
        }
        ASSERT_GE(mDataStore->putLongCalls.size(), 1u);
        for (const auto& call : mDataStore->putLongCalls) {
            EXPECT_EQ(KEY, call.first);
        }
        EXPECT_EQ(mDataStore->getLongCalls.size() + mDataStore->putLongCalls.size(),
                mDataStore->totalCalls());

        // Test that the value was NOT propagated to SharedPreferences.
        EXPECT_EQ(-1L, mSharedPref->getLong(KEY, -1L));
    }

    void putFloatTestCommon() {
        mPreference->putFloat(1.f);

        for (const auto& call : mDataStore->getFloatCalls) {
            EXPECT_EQ(KEY, call.first);
        }
        ASSERT_GE(mDataStore->putFloatCalls.size(), 1u);
        for (const auto& call : mDataStore->putFloatCalls) {
            EXPECT_EQ(KEY, call.first);
        }
        EXPECT_EQ(mDataStore->getFloatCalls.size() + mDataStore->putFloatCalls.size(),
                mDataStore->totalCalls());

        // Test that the value was NOT propagated to SharedPreferences.
        EXPECT_NEAR(-1.f, mSharedPref->getFloat(KEY, -1.f), 0.1f /* epsilon */);
    }

    void putBooleanTestCommon() {
        mPreference->putBoolean(true);

        for (const auto& call : mDataStore->getBooleanCalls) {
            EXPECT_EQ(KEY, call.first);
        }
        ASSERT_GE(mDataStore->putBooleanCalls.size(), 1u);
        for (const auto& call : mDataStore->putBooleanCalls) {
            EXPECT_EQ(KEY, call.first);
        }
        EXPECT_EQ(mDataStore->getBooleanCalls.size() + mDataStore->putBooleanCalls.size(),
                mDataStore->totalCalls());

        // Test that the value was NOT propagated to SharedPreferences.
        EXPECT_FALSE(mSharedPref->getBoolean(KEY, false));
    }

    Context* mContext = nullptr;
    std::unique_ptr<MockPreferenceDataStore> mDataStore;
    std::unique_ptr<PreferenceManager> mManager;
    PreferenceScreen* mScreen = nullptr; // attached to *mManager, freed in TearDown
    PreferenceManager* mMgr = nullptr;   // == mManager.get()
    SharedPreferences* mSharedPref = nullptr;
    PreferenceWrapper* mPreference = nullptr;
};

TEST_F(PreferenceDataStoreCts, testThatDataStoreIsNullByDefault) {
    Preference* preference = new Preference(*mContext); // freed with the screen
    mScreen->addPreference(preference);

    EXPECT_EQ(nullptr, preference->getPreferenceDataStore());
    EXPECT_NE(nullptr, preference->getSharedPreferences());

    EXPECT_EQ(nullptr, mMgr->getPreferenceDataStore());
    EXPECT_NE(nullptr, mMgr->getSharedPreferences());
}

TEST_F(PreferenceDataStoreCts, testSetGetOnPreference) {
    Preference preference(*mContext); // never attached — stack is fine
    preference.setPreferenceDataStore(mDataStore.get());

    EXPECT_EQ(mDataStore.get(), preference.getPreferenceDataStore());
    EXPECT_EQ(nullptr, preference.getSharedPreferences());
}

TEST_F(PreferenceDataStoreCts, testSetGetOnPreferenceManager) {
    mMgr->setPreferenceDataStore(mDataStore.get());

    EXPECT_EQ(mDataStore.get(), mMgr->getPreferenceDataStore());
    EXPECT_EQ(nullptr, mMgr->getSharedPreferences());
}

TEST_F(PreferenceDataStoreCts, testSetOnPreferenceManagerGetOnPreference) {
    Preference* preference = new Preference(*mContext); // freed with the screen
    mScreen->addPreference(preference);
    mMgr->setPreferenceDataStore(mDataStore.get());

    EXPECT_EQ(mDataStore.get(), preference->getPreferenceDataStore());
    EXPECT_EQ(nullptr, preference->getSharedPreferences());
}

TEST_F(PreferenceDataStoreCts, testDataStoresHierarchy) {
    mPreference->setPreferenceDataStore(mDataStore.get());
    MockPreferenceDataStore secondaryDataStore; // stack mock (raw ptr use only)
    mScreen->addPreference(mPreference);
    mMgr->setPreferenceDataStore(&secondaryDataStore);
    mPreference->putString(TEST_STR);

    // Check that the Preference returns the correct data store.
    EXPECT_EQ(mDataStore.get(), mPreference->getPreferenceDataStore());

    // Check that the secondary data store assigned to the manager was NOT
    // used (verifyNoMoreInteractions on a zero-interaction mock).
    EXPECT_EQ(0u, secondaryDataStore.totalCalls());

    // Check that the primary data store assigned directly to the preference
    // was used (verify(mDataStore, atLeastOnce()).getString(eq(KEY), any())).
    ASSERT_GE(mDataStore->getStringCalls.size(), 1u);
    for (const auto& call : mDataStore->getStringCalls) {
        EXPECT_EQ(KEY, call.first);
    }
}

TEST_F(PreferenceDataStoreCts, testPutStringWithDataStoreOnPref) {
    mPreference->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    putStringTestCommon();
}

TEST_F(PreferenceDataStoreCts, testPutStringWithDataStoreOnMgr) {
    mMgr->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    putStringTestCommon();
}

TEST_F(PreferenceDataStoreCts, testGetStringWithDataStoreOnPref) {
    mPreference->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    mPreference->getString(TEST_STR);
    // verify(mDataStore, atLeastOnce()).getString(eq(KEY), eq(TEST_STR))
    ASSERT_GE(mDataStore->getStringCalls.size(), 1u);
    EXPECT_EQ(KEY, mDataStore->getStringCalls.back().first);
    EXPECT_EQ(TEST_STR, mDataStore->getStringCalls.back().second);
}

TEST_F(PreferenceDataStoreCts, testGetStringWithDataStoreOnMgr) {
    mMgr->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    mPreference->getString(TEST_STR);
    ASSERT_GE(mDataStore->getStringCalls.size(), 1u);
    EXPECT_EQ(KEY, mDataStore->getStringCalls.back().first);
    EXPECT_EQ(TEST_STR, mDataStore->getStringCalls.back().second);
}

TEST_F(PreferenceDataStoreCts, testDefaultStringValue) {
    mPreference->setPreferenceDataStore(mDataStore.get());
    // setDefaultValue(any) — wrap explicitly so the any holds a std::string
    // (a const char* would decay-store and fail the any_cast below).
    mPreference->setDefaultValue(std::string(TEST_DEFAULT_STR));
    mSharedPref->edit().putString(KEY, TEST_WRONG_STR).commit();
    mScreen->addPreference(mPreference);
    mSharedPref->edit().remove(KEY).commit();
    EXPECT_EQ(TEST_DEFAULT_STR, any_cast<std::string>(mPreference->defaultValue));
}

TEST_F(PreferenceDataStoreCts, testInitialValueIsFromDataStoreOnPreference) {
    // when(mDataStore.getBoolean(anyString(), anyBoolean())).thenReturn(true)
    mDataStore->booleanReturn = true;

    CheckBoxPreference* pref = new CheckBoxPreference(*mContext); // freed with the screen
    pref->setKey("CheckboxTestPref");
    pref->setPreferenceDataStore(mDataStore.get());

    mScreen->addPreference(pref);

    EXPECT_TRUE(pref->isChecked());
}

TEST_F(PreferenceDataStoreCts, testInitialValueIsFromDataStoreOnPreferenceManager) {
    mDataStore->booleanReturn = true;
    mMgr->setPreferenceDataStore(mDataStore.get());

    CheckBoxPreference* pref = new CheckBoxPreference(*mContext); // freed with the screen
    pref->setKey("CheckboxTestPref");

    mScreen->addPreference(pref);

    EXPECT_TRUE(pref->isChecked());
}

TEST_F(PreferenceDataStoreCts, testPutStringSetWithDataStoreOnPref) {
    mPreference->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    putStringSetTestCommon();
}

TEST_F(PreferenceDataStoreCts, testPutStringSetWithDataStoreOnMgr) {
    mMgr->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    putStringSetTestCommon();
}

TEST_F(PreferenceDataStoreCts, testGetStringSetWithDataStoreOnPref) {
    mPreference->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    std::set<std::string> testSet;
    mPreference->getStringSet(testSet);
    // verify(mDataStore, atLeastOnce()).getStringSet(eq(KEY), eq(testSet))
    ASSERT_GE(mDataStore->getStringSetCalls.size(), 1u);
    EXPECT_EQ(KEY, mDataStore->getStringSetCalls.back().first);
    EXPECT_EQ(testSet, mDataStore->getStringSetCalls.back().second);
}

TEST_F(PreferenceDataStoreCts, testGetStringSetWithDataStoreOnMgr) {
    mMgr->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    std::set<std::string> testSet;
    mPreference->getStringSet(testSet);
    ASSERT_GE(mDataStore->getStringSetCalls.size(), 1u);
    EXPECT_EQ(KEY, mDataStore->getStringSetCalls.back().first);
    EXPECT_EQ(testSet, mDataStore->getStringSetCalls.back().second);
}

TEST_F(PreferenceDataStoreCts, testPutIntWithDataStoreOnPref) {
    mPreference->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    putIntTestCommon();
}

TEST_F(PreferenceDataStoreCts, testPutIntWithDataStoreOnMgr) {
    mMgr->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    putIntTestCommon();
}

TEST_F(PreferenceDataStoreCts, testGetIntWithDataStoreOnPref) {
    mPreference->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    mPreference->getInt(1);
    // verify(mDataStore, atLeastOnce()).getInt(eq(KEY), eq(1))
    ASSERT_GE(mDataStore->getIntCalls.size(), 1u);
    EXPECT_EQ(KEY, mDataStore->getIntCalls.back().first);
    EXPECT_EQ(1, mDataStore->getIntCalls.back().second);
}

TEST_F(PreferenceDataStoreCts, testGetIntWithDataStoreOnMgr) {
    mMgr->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    mPreference->getInt(1);
    ASSERT_GE(mDataStore->getIntCalls.size(), 1u);
    EXPECT_EQ(KEY, mDataStore->getIntCalls.back().first);
    EXPECT_EQ(1, mDataStore->getIntCalls.back().second);
}

TEST_F(PreferenceDataStoreCts, testPutLongWithDataStoreOnPref) {
    mPreference->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    putLongTestCommon();
}

TEST_F(PreferenceDataStoreCts, testPutLongWithDataStoreOnMgr) {
    mMgr->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    putLongTestCommon();
}

TEST_F(PreferenceDataStoreCts, testGetLongWithDataStoreOnPref) {
    mPreference->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    mPreference->getLong(1L);
    // verify(mDataStore, atLeastOnce()).getLong(eq(KEY), eq(1L))
    ASSERT_GE(mDataStore->getLongCalls.size(), 1u);
    EXPECT_EQ(KEY, mDataStore->getLongCalls.back().first);
    EXPECT_EQ(1L, mDataStore->getLongCalls.back().second);
}

TEST_F(PreferenceDataStoreCts, testGetLongWithDataStoreOnMgr) {
    mMgr->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    mPreference->getLong(1L);
    ASSERT_GE(mDataStore->getLongCalls.size(), 1u);
    EXPECT_EQ(KEY, mDataStore->getLongCalls.back().first);
    EXPECT_EQ(1L, mDataStore->getLongCalls.back().second);
}

TEST_F(PreferenceDataStoreCts, testPutFloatWithDataStoreOnPref) {
    mPreference->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    putFloatTestCommon();
}

TEST_F(PreferenceDataStoreCts, testPutFloatWithDataStoreOnMgr) {
    mMgr->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    putFloatTestCommon();
}

TEST_F(PreferenceDataStoreCts, testGetFloatWithDataStoreOnPref) {
    mPreference->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    mPreference->getFloat(1.f);
    // verify(mDataStore, atLeastOnce()).getFloat(eq(KEY), eq(1f))
    ASSERT_GE(mDataStore->getFloatCalls.size(), 1u);
    EXPECT_EQ(KEY, mDataStore->getFloatCalls.back().first);
    EXPECT_FLOAT_EQ(1.f, mDataStore->getFloatCalls.back().second);
}

TEST_F(PreferenceDataStoreCts, testGetFloatWithDataStoreOnMgr) {
    mMgr->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    mPreference->getFloat(1.f);
    ASSERT_GE(mDataStore->getFloatCalls.size(), 1u);
    EXPECT_EQ(KEY, mDataStore->getFloatCalls.back().first);
    EXPECT_FLOAT_EQ(1.f, mDataStore->getFloatCalls.back().second);
}

TEST_F(PreferenceDataStoreCts, testPutBooleanWithDataStoreOnPref) {
    mPreference->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    putBooleanTestCommon();
}

TEST_F(PreferenceDataStoreCts, testPutBooleanWithDataStoreOnMgr) {
    mMgr->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    putBooleanTestCommon();
}

TEST_F(PreferenceDataStoreCts, testGetBooleanWithDataStoreOnPref) {
    mPreference->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    mPreference->getBoolean(true);
    // verify(mDataStore, atLeastOnce()).getBoolean(eq(KEY), eq(true))
    ASSERT_GE(mDataStore->getBooleanCalls.size(), 1u);
    EXPECT_EQ(KEY, mDataStore->getBooleanCalls.back().first);
    EXPECT_TRUE(mDataStore->getBooleanCalls.back().second);
}

TEST_F(PreferenceDataStoreCts, testGetBooleanWithDataStoreOnMgr) {
    mMgr->setPreferenceDataStore(mDataStore.get());
    mScreen->addPreference(mPreference);
    mPreference->getBoolean(true);
    ASSERT_GE(mDataStore->getBooleanCalls.size(), 1u);
    EXPECT_EQ(KEY, mDataStore->getBooleanCalls.back().first);
    EXPECT_TRUE(mDataStore->getBooleanCalls.back().second);
}

TEST_F(PreferenceDataStoreCts, testSharedPrefNotNullIfNoDS) {
    mScreen->addPreference(mPreference);
    EXPECT_NE(nullptr, mPreference->getSharedPreferences());
    // assertNotNull(mPreference.getEditor()) - framework API ported per
    // android-36 Preference.java:1256 (2026-10-15, daytime gap-fill).
    EXPECT_NE(nullptr, mPreference->getEditor());
}

TEST_F(PreferenceDataStoreCts, testSharedPrefNotNullIfNoDSMgr) {
    EXPECT_NE(nullptr, mMgr->getSharedPreferences());
}

TEST_F(PreferenceDataStoreCts, testSharedPrefNullIfWithDS) {
    mScreen->addPreference(mPreference);
    mPreference->setPreferenceDataStore(mDataStore.get());
    EXPECT_EQ(nullptr, mPreference->getSharedPreferences());
    // assertNull(mPreference.getEditor()) - framework API ported per
    // android-36 Preference.java:1256 (2026-10-15, daytime gap-fill).
    EXPECT_EQ(nullptr, mPreference->getEditor());
}

TEST_F(PreferenceDataStoreCts, testSharedPrefNullIfWithDSMgr) {
    mMgr->setPreferenceDataStore(mDataStore.get());
    EXPECT_EQ(nullptr, mMgr->getSharedPreferences());
}
