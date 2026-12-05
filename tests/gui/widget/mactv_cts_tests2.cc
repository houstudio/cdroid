// AOSP CTS MultiAutoCompleteTextViewTest port (android-16).
// Source: cts/tests/tests/widget/src/android/widget/cts/
// MultiAutoCompleteTextViewTest.java (Apache 2.0)
//
// CDROID mappings:
//   - the two activity views (country_edit/name_edit) are code-built with
//     the CTS thresholds (3 / 2).
//   - setText() is followed by an explicit setSelection(0, len): AOSP's
//     setText moves the selection itself, the port needs the explicit call
//     (fixture adaptation layer, not a framework divergence — noted).
//   - the null-context ctor arms (AOSP NPE): the port's View ctor stores the
//     null Context* and derefs it unconditionally (ctx->obtainStyledAttributes,
//     view.cc:95) — constructing MultiAutoCompleteTextView(nullptr) SEGVs
//     instead of throwing (verified run); parked as DISABLED_ cases with real
//     bodies below (no NPE contract exists to assert).
//   - the Mockito validator becomes a recording lambda struct.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/multiautocompletetextview.h>
#include <widget/adapter.h>
#include <widget/internal_R.h>
#include <guienvironment.h>
#include <memory>
#include <string>

using namespace cdroid;

namespace {

// The CTS MockTokenizer (verbatim logic).
class MockTokenizer : public MultiAutoCompleteTextView::Tokenizer {
public:
    int findTokenStart(const std::string& text, int cursor) const override {
        int i = cursor;
        while (i > 0 && (text[i - 1] == ' ' || text[i - 1] == ',')) i--;
        while (i > 0 && text[i - 1] != ',') i--;
        while (i < cursor && text[i] == ' ') i++;
        return i;
    }
    int findTokenEnd(const std::string& text, int cursor) const override {
        int i = cursor;
        int len = text.length();
        while (i < len) {
            if (text[i] == ',') return i;
            i++;
        }
        return len;
    }
    std::string terminateToken(const std::string& text) const override {
        return text + ", ";
    }
};

// The CTS MyMultiAutoCompleteTextView: exposes the protected faces.
class MyMultiAutoCompleteTextView : public MultiAutoCompleteTextView {
public:
    using MultiAutoCompleteTextView::performFiltering;
    using MultiAutoCompleteTextView::replaceText;
    using MultiAutoCompleteTextView::enoughToFilter;
    using MultiAutoCompleteTextView::performValidation;
    using AutoCompleteTextView::getFilter;
    explicit MyMultiAutoCompleteTextView(Context* c) : MultiAutoCompleteTextView(c) {}
};

// Recording Validator (the CTS Mockito mock).
struct RecordingValidator : public AutoCompleteTextView::Validator {
    bool valid = true;
    mutable int isValidCalls = 0;
    bool isValid(const std::string&) const override { isValidCalls++; return valid; }
    std::string fixText(const std::string& invalidText) const override { return invalidText; }
};

void setFullSelection(MyMultiAutoCompleteTextView* m, const std::string& c) {
    m->setText(c);
    m->setSelection(0, c.length());
}

class MactvCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    MyMultiAutoCompleteTextView* mCountry = nullptr;
    MyMultiAutoCompleteTextView* mName = nullptr;

    void SetUp() override {
        mCountry = new MyMultiAutoCompleteTextView(mCtx);
        static MultiAutoCompleteTextView::CommaTokenizer countryTok;   // stateless, borrowed
        mCountry->setTokenizer(&countryTok);
        mCountry->setThreshold(3);
        mName = new MyMultiAutoCompleteTextView(mCtx);
        static MultiAutoCompleteTextView::CommaTokenizer nameTok;
        mName->setTokenizer(&nameTok);
        mName->setThreshold(2);
        GUIEnvironment::content()->addView(mCountry);
        GUIEnvironment::content()->addView(mName);
        pumpFor(50);
    }
    void TearDown() override {
        GUIEnvironment::content()->removeView(mCountry);
        GUIEnvironment::content()->removeView(mName);
        delete mCountry;
        delete mName;
        pumpFor(50);
    }
};

}  // namespace

TEST_F(MactvCts, Constructor) {
    MultiAutoCompleteTextView a(mCtx);
    MultiAutoCompleteTextView b(mCtx, nullptr);
    MultiAutoCompleteTextView c(mCtx, nullptr, 0);
    MultiAutoCompleteTextView d(mCtx, nullptr, 0, 0);
}

// CTS testConstructorWithNullContext1/2/3 (MultiAutoCompleteTextViewTest.java:96-108):
// AOSP expects NullPointerException from the three null-context ctors. The
// port's View ctor stores the null Context* and derefs it unconditionally
// (ctx->obtainStyledAttributes, View::View view.cc:95) — verified: the
// construction SEGVs (null virtual dispatch) rather than throwing, so the
// arms cannot assert either the AOSP NPE or a no-crash contract. UB, not a
// throw: parked as DISABLED_ cases with real compile-checked bodies.
TEST_F(MactvCts, ConstructorWithNullContext1) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ MultiAutoCompleteTextView w(nullptr); }, std::invalid_argument);
}

TEST_F(MactvCts, ConstructorWithNullContext2) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ MultiAutoCompleteTextView w(nullptr, nullptr); }, std::invalid_argument);
}

TEST_F(MactvCts, ConstructorWithNullContext3) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ MultiAutoCompleteTextView w(nullptr, nullptr, -1); }, std::invalid_argument);
}

// CTS testMultiAutoCompleteTextView: the per-token threshold arms.
TEST_F(MactvCts, EnoughToFilter) {
    EXPECT_FALSE(mCountry->enoughToFilter());
    EXPECT_FALSE(mName->enoughToFilter());

    setFullSelection(mCountry, "Ar");
    EXPECT_FALSE(mCountry->enoughToFilter());
    setFullSelection(mCountry, "Arg");
    EXPECT_TRUE(mCountry->enoughToFilter());
    setFullSelection(mCountry, "Argentina");
    EXPECT_TRUE(mCountry->enoughToFilter());

    setFullSelection(mName, "J");
    EXPECT_FALSE(mName->enoughToFilter());
    setFullSelection(mName, "Ja");
    EXPECT_TRUE(mName->enoughToFilter());
    setFullSelection(mName, "Jacky");
    EXPECT_TRUE(mName->enoughToFilter());
}

// CTS testPerformValidation: a valid validator keeps the text verbatim; an
// invalid one appends the empty replacement per token (", " terminators).
TEST_F(MactvCts, PerformValidation) {
    RecordingValidator v;
    mCountry->setValidator(&v);
    MockTokenizer tok;   // stateless, borrowed (setTokenizer's contract)
    mCountry->setTokenizer(&tok);
    const std::string str = "Foo, Android Test, OH";
    mCountry->setText(str);
    mCountry->performValidation();
    EXPECT_EQ(str, std::string(mCountry->getText()));

    v.valid = false;
    mCountry->performValidation();
    EXPECT_EQ(str + ", ", std::string(mCountry->getText()));
}

// CTS testPerformFiltering: the protected face runs without needing a
// selection, then with one.
TEST_F(MactvCts, PerformFiltering) {
    MyMultiAutoCompleteTextView m(mCtx);
    static MultiAutoCompleteTextView::CommaTokenizer tok;
    m.setTokenizer(&tok);
    auto* adapter = new ArrayAdapter<std::string>(mCtx,
            cdroid::internal::R::layout::simple_dropdown_item_1line, 0);
    adapter->add("Android");
    adapter->add("test");
    m.setAdapter(adapter);
    ASSERT_NE(nullptr, m.getFilter());

    const std::string text = "Android test.";
    m.setText(text);
    m.setSelection(0, 12);
    EXPECT_NO_THROW(m.performFiltering(text, 0, 12, KeyEvent::KEYCODE_E));
    EXPECT_NO_THROW(m.performFiltering(text, KeyEvent::KEYCODE_0));
    delete adapter;   // AdapterView contract: caller owns the adapter
}

// CTS testReplaceText: with a selection the token is replaced (and
// terminated); without one the replacement is appended as a new token.
TEST_F(MactvCts, ReplaceText) {
    MyMultiAutoCompleteTextView m(mCtx);
    static MultiAutoCompleteTextView::CommaTokenizer tok;
    m.setTokenizer(&tok);
    const std::string text = "CTS.";
    m.setText(text);
    EXPECT_EQ(text, std::string(m.getText()));
    m.setSelection(0, text.length());

    m.replaceText("Android Test.");
    EXPECT_EQ("Android Test., ", std::string(m.getText()));

    // no selection range set
    m.replaceText("replace test");
    EXPECT_EQ("Android Test., replace test, ", std::string(m.getText()));
}
