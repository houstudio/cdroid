// AOSP CTS SearchViewTest port (android-16).
// Source: cts/tests/tests/widget/src/android/widget/cts/SearchViewTest.java
// (Apache 2.0) — all 12 @Test methods: 12 executable (AttributesFromXml
// inflates the ported searchview_cts.xml layout, the imageview_cts idiom).
//
// NOT PORTABLE — SearchView_CursorTest.java (3 @Test methods:
// testSuggestionFiltering / testSuggestionSelection / testSuggestionEnterKey)
// ride a CursorAdapter-backed suggestions setup (MatrixCursor + swapCursor +
// SimpleCursorAdapter in setUp); the cursor-backed adapter family is not
// ported (SearchView's suggestions seam is typed Adapter* with
// TODO(suggestions) — see searchview.cc). Revisit when CursorAdapter lands.
//
// CDROID mappings:
//   - SearchViewCtsActivity's R.id.search_view is the fixture-built view
//     (explicit FrameLayout geometry — the shared content pane can measure
//     0-wide in panel-less runs); R.id.search_view_with_defaults inflates
//     from assets/layout/searchview_cts.xml (AOSP searchview_layout.xml).
//   - Mockito mocks -> counter/vector recorder structs (fixture fields: the
//     TearDown removeView -> unFocus chain may outlive test locals).
//   - WidgetTestUtils.runOnMainAndLayoutSync -> hand-driven measure+layout
//     (adapterview_cts idiom — the shared content pane does not re-traverse
//     children mid-case); PollingCheck.waitFor(hasWindowFocus) -> the
//     fixture's initial pump.
//   - CtsKeyEventUtil.sendKeyDownUp -> sendKey(): a DOWN+UP pair through the
//     window's key entry (stage->processKeyEvent, actv_cts pattern).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/searchview.h>
#include <widget/framelayout.h>
#include <widget/editorinfo.h>
#include <widget/internal_R.h>
#include "R.h"
#include <guienvironment.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

using namespace cdroid;

namespace {

// AOSP mock(SearchView.OnQueryTextListener) with onQueryTextSubmit -> TRUE.
struct QueryRecorder {
    std::atomic<int> submits{0};
    std::atomic<int> changes{0};
    std::vector<std::string> submitted;
    std::vector<std::string> changed;
    std::mutex m;

    SearchView::OnQueryTextListener listener() {
        return {
            /*onQueryTextSubmit*/ [this](const std::string& q) {
                { std::lock_guard<std::mutex> l(m); submitted.push_back(q); }
                submits++;
                return true;   // AOSP: when(...).thenReturn(TRUE)
            },
            /*onQueryTextChange*/ [this](const std::string& q) {
                { std::lock_guard<std::mutex> l(m); changed.push_back(q); }
                changes++;
                return false;
            },
        };
    }
};

// AOSP mock(SearchView.OnCloseListener) with a configurable onClose return.
struct CloseRecorder {
    std::atomic<int> closes{0};
    bool consume;   // AOSP: when(onClose()).thenReturn(TRUE/FALSE)
    explicit CloseRecorder(bool consumeOnClose) : consume(consumeOnClose) {}

    SearchView::OnCloseListener listener() {
        return {[this]() {
            closes++;
            return consume;
        }};
    }
};

/* AOSP sendKeyDownUp: a DOWN+UP pair through the window's key entry. */
void sendKey(int keyCode) {
    KeyEvent* down = KeyEvent::obtain(0, 0, KeyEvent::ACTION_DOWN, keyCode, 0, 0, 0, 0,
            0, InputDevice::SOURCE_KEYBOARD);
    GUIEnvironment::stage()->processKeyEvent(*down);
    delete down;
    KeyEvent* up = KeyEvent::obtain(0, 10, KeyEvent::ACTION_UP, keyCode, 0, 0, 0, 0,
            0, InputDevice::SOURCE_KEYBOARD);
    GUIEnvironment::stage()->processKeyEvent(*up);
    delete up;
}

class SearchViewCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    SearchView* mSearchView = nullptr;
    QueryRecorder mQueryRecorder;   // fixture field: outlives TearDown's unFocus

    void SetUp() override {
        mSearchView = new SearchView(mCtx);
        /* Explicit geometry (the CTS activity's laid-out search view). */
        GUIEnvironment::content()->addView(mSearchView, 0,
                new FrameLayout::LayoutParams(360, 56));
        /* Layout before any focus: a requestFocus ahead of the first frame
         * swallows the pending traversal (no PFLAG_HAS_BOUNDS, and the whole
         * key machinery dead-ends — see actv_cts). */
        pumpFor(80);
    }

    void TearDown() override {
        GUIEnvironment::stage()->ensureTouchMode(true);   // leave key mode
        GUIEnvironment::content()->removeView(mSearchView);
        delete mSearchView;
        pumpFor(50);
    }
};

}  // namespace

// CTS testConstructor: every overload arm.
TEST_F(SearchViewCts, Constructor) {
    SearchView a(mCtx);
    SearchView b(mCtx, nullptr);
    SearchView c(mCtx, nullptr, (int)cdroid::internal::R::attr::searchViewStyle);
    SearchView d(mCtx, nullptr, 0, (int)cdroid::internal::R::style::Widget_Material_SearchView);
    SearchView e(mCtx, nullptr, 0,
            (int)cdroid::internal::R::style::Widget_Material_Light_SearchView);
}

// CTS testAttributesFromXml: the attribute-carrying arm of the activity
// layout, inflated from the ported searchview_cts.xml.
TEST_F(SearchViewCts, AttributesFromXml) {
    std::unique_ptr<View> root(LayoutInflater::from(mCtx)->inflate(
            gui_test::R::layout::searchview_cts, nullptr, false));
    ASSERT_NE(nullptr, root.get());
    auto* withDefaults = dynamic_cast<SearchView*>(
            root->findViewById(gui_test::R::id::search_view_with_defaults));
    ASSERT_NE(nullptr, withDefaults);

    ASSERT_EQ(mCtx->getString(gui_test::R::string::search_query_hint),
            withDefaults->getQueryHint());
    ASSERT_FALSE(withDefaults->isIconfiedByDefault());
    ASSERT_EQ(EditorInfo::TYPE_TEXT_FLAG_CAP_CHARACTERS | EditorInfo::TYPE_CLASS_TEXT,
            withDefaults->getInputType());
    ASSERT_EQ(EditorInfo::IME_ACTION_DONE, withDefaults->getImeOptions());
    ASSERT_EQ(mCtx->getDimensionPixelSize(gui_test::R::dimen::search_view_max_width),
            withDefaults->getMaxWidth());
}

// CTS testAccessIconified.
TEST_F(SearchViewCts, AccessIconified) {
    mSearchView->setIconified(true);
    ASSERT_TRUE(mSearchView->isIconified());

    mSearchView->setIconified(false);
    ASSERT_FALSE(mSearchView->isIconified());
}

// CTS testAccessIconifiedByDefault.
TEST_F(SearchViewCts, AccessIconifiedByDefault) {
    mSearchView->setIconifiedByDefault(true);
    ASSERT_TRUE(mSearchView->isIconfiedByDefault());

    mSearchView->setIconifiedByDefault(false);
    ASSERT_FALSE(mSearchView->isIconfiedByDefault());
}

// CTS testDenyIconifyingNonInconifiableView: a view that is not iconified
// by default ignores setIconified(true).
TEST_F(SearchViewCts, DenyIconifyingNonInconifiableView) {
    mSearchView->setIconifiedByDefault(false);
    mSearchView->setIconified(false);
    pumpFor(50);

    mSearchView->setIconified(true);
    pumpFor(50);
    ASSERT_FALSE(mSearchView->isIconified());
}

// CTS testDenyIconifyingInconifiableView: the close listener consumes the
// iconify request (returns true), the view stays expanded.
TEST_F(SearchViewCts, DenyIconifyingInconifiableView) {
    mSearchView->setIconifiedByDefault(true);
    mSearchView->setIconified(false);

    CloseRecorder denyClose(true);
    mSearchView->setOnCloseListener(denyClose.listener());

    mSearchView->setIconified(true);
    pumpFor(50);
    ASSERT_EQ(1, denyClose.closes.load());
    ASSERT_FALSE(mSearchView->isIconified());
}

// CTS testAllowIconifyingInconifiableView: the close listener lets the
// default collapse run (returns false).
TEST_F(SearchViewCts, AllowIconifyingInconifiableView) {
    mSearchView->setIconifiedByDefault(true);
    mSearchView->setIconified(false);

    CloseRecorder allowClose(false);
    mSearchView->setOnCloseListener(allowClose.listener());

    mSearchView->setIconified(true);
    pumpFor(50);
    ASSERT_EQ(1, allowClose.closes.load());
    ASSERT_TRUE(mSearchView->isIconified());
}

// CTS testAccessMaxWidth (the CTS dimens live in values/searchview_cts_values.xml).
TEST_F(SearchViewCts, AccessMaxWidth) {
    const int maxWidth1 = mCtx->getDimensionPixelSize(gui_test::R::dimen::search_view_max_width);
    const int maxWidth2 = mCtx->getDimensionPixelSize(gui_test::R::dimen::search_view_max_width2);

    mSearchView->setIconified(false);
    /* WidgetTestUtils.runOnMainAndLayoutSync equivalent: hand-driven
       measure+layout (adapterview_cts idiom — the shared content pane does
       not re-traverse children mid-case). EXACTLY 360x56 = the fixture
       geometry, the spec the pane would hand the child. */
    auto layoutSync = [this] {
        mSearchView->measure(MeasureSpec::makeMeasureSpec(360, MeasureSpec::EXACTLY),
                MeasureSpec::makeMeasureSpec(56, MeasureSpec::EXACTLY));
        mSearchView->layout(0, 0, mSearchView->getMeasuredWidth(),
                mSearchView->getMeasuredHeight());
    };

    mSearchView->setMaxWidth(maxWidth1);
    layoutSync();
    ASSERT_EQ(maxWidth1, mSearchView->getMaxWidth());
    ASSERT_TRUE(mSearchView->getWidth() <= maxWidth1)
            << "width=" << mSearchView->getWidth();

    mSearchView->setMaxWidth(maxWidth2);
    layoutSync();
    ASSERT_EQ(maxWidth2, mSearchView->getMaxWidth());
    ASSERT_TRUE(mSearchView->getWidth() <= maxWidth2)
            << "width=" << mSearchView->getWidth();
}

// CTS testAccessQuery: submit=false fires only onQueryTextChange;
// submit=true fires both exactly once per query.
TEST_F(SearchViewCts, AccessQuery) {
    mSearchView->setIconified(false);
    mSearchView->setOnQueryTextListener(mQueryRecorder.listener());

    mSearchView->setQuery("alpha", false);
    ASSERT_EQ("alpha", mSearchView->getQuery());
    ASSERT_EQ(1, mQueryRecorder.changes.load());
    ASSERT_EQ(0, mQueryRecorder.submits.load());

    mSearchView->setQuery("beta", true);
    ASSERT_EQ("beta", mSearchView->getQuery());
    ASSERT_EQ(2, mQueryRecorder.changes.load());
    ASSERT_EQ(1, mQueryRecorder.submits.load());

    mSearchView->setQuery("gamma", true);
    ASSERT_EQ("gamma", mSearchView->getQuery());
    ASSERT_EQ(3, mQueryRecorder.changes.load());
    ASSERT_EQ(2, mQueryRecorder.submits.load());

    // AOSP verifyNoMoreInteractions: every callback carried its query text.
    ASSERT_EQ((std::vector<std::string>{"alpha", "beta", "gamma"}),
            mQueryRecorder.changed);
    ASSERT_EQ((std::vector<std::string>{"beta", "gamma"}),
            mQueryRecorder.submitted);
}

// CTS testAccessQueryHint.
TEST_F(SearchViewCts, AccessQueryHint) {
    mSearchView->setQueryHint("hint 1");
    ASSERT_EQ("hint 1", mSearchView->getQueryHint());

    mSearchView->setQueryHint("hint 2");
    ASSERT_EQ("hint 2", mSearchView->getQueryHint());
}

// CTS testAccessInputType.
TEST_F(SearchViewCts, AccessInputType) {
    mSearchView->setInputType(EditorInfo::TYPE_CLASS_NUMBER
            | EditorInfo::TYPE_NUMBER_FLAG_DECIMAL
            | EditorInfo::TYPE_NUMBER_FLAG_SIGNED);
    ASSERT_EQ(EditorInfo::TYPE_CLASS_NUMBER
            | EditorInfo::TYPE_NUMBER_FLAG_DECIMAL
            | EditorInfo::TYPE_NUMBER_FLAG_SIGNED, mSearchView->getInputType());

    mSearchView->setInputType(EditorInfo::TYPE_CLASS_TEXT
            | EditorInfo::TYPE_TEXT_FLAG_CAP_WORDS);
    ASSERT_EQ(EditorInfo::TYPE_CLASS_TEXT
            | EditorInfo::TYPE_TEXT_FLAG_CAP_WORDS, mSearchView->getInputType());

    mSearchView->setInputType(EditorInfo::TYPE_CLASS_PHONE);
    ASSERT_EQ(EditorInfo::TYPE_CLASS_PHONE, mSearchView->getInputType());
}

// CTS testAccessImeOptions.
TEST_F(SearchViewCts, AccessImeOptions) {
    mSearchView->setImeOptions(EditorInfo::IME_ACTION_GO);
    ASSERT_EQ(EditorInfo::IME_ACTION_GO, mSearchView->getImeOptions());

    mSearchView->setImeOptions(EditorInfo::IME_ACTION_DONE);
    ASSERT_EQ(EditorInfo::IME_ACTION_DONE, mSearchView->getImeOptions());

    mSearchView->setImeOptions(EditorInfo::IME_NULL);
    ASSERT_EQ(EditorInfo::IME_NULL, mSearchView->getImeOptions());
}

// CTS testEnterKey: ENTER / NUMPAD_ENTER submit the focused query.
TEST_F(SearchViewCts, EnterKey) {
    mSearchView->setIconifiedByDefault(false);
    mSearchView->setIconified(false);
    /* The just-expanded query field needs bounds before it can take focus
       (layoutSync idiom — see AccessMaxWidth); the CTS activity pipeline
       runs traversal before granting focus, mirror it. */
    mSearchView->measure(MeasureSpec::makeMeasureSpec(360, MeasureSpec::EXACTLY),
            MeasureSpec::makeMeasureSpec(56, MeasureSpec::EXACTLY));
    mSearchView->layout(0, 0, mSearchView->getMeasuredWidth(),
            mSearchView->getMeasuredHeight());

    mSearchView->setOnQueryTextListener(mQueryRecorder.listener());

    mSearchView->setQuery("alpha", false);
    /* Key-driven case: leave touch mode for the focus request (the actv_cts
     * discipline — a preceding suite's TearDown restores touch mode, and the
     * query field is not focusableInTouchMode). */
    GUIEnvironment::stage()->ensureTouchMode(false);
    pumpFor(50);
    ASSERT_TRUE(mSearchView->requestFocus());
    pumpFor(50);

    sendKey(KeyEvent::KEYCODE_ENTER);
    pumpFor(50);
    ASSERT_EQ(1, mQueryRecorder.changes.load());
    ASSERT_GE(mQueryRecorder.submits.load(), 1);

    mSearchView->setQuery("beta", false);
    pumpFor(50);
    sendKey(KeyEvent::KEYCODE_NUMPAD_ENTER);
    pumpFor(50);
    ASSERT_EQ(2, mQueryRecorder.changes.load());
    ASSERT_GE(mQueryRecorder.submits.load(), 2);
}
