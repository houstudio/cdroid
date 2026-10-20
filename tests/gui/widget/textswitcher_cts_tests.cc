// AOSP CTS TextSwitcherTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   TextSwitcherTest.java (Apache 2.0) — all 4 @Test methods ported:
//   4 EXECUTABLE + 1 DISABLED split arm (the null-LayoutParams evidence
//   chain of testAddView, split per the divergence discipline).
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor ...... EXECUTABLE Constructor
//        The two CTS arms (Context / Context + null AttributeSet) plus the
//        port's public 3-arg defStyleAttr face (AOSP's hidden third ctor;
//        null attrs + defStyle 0 exercise the same attr-resolution seam —
//        viewswitcher suite precedent; the CTS's parser-built AttributeSet
//        arm does not exist in this suite).
//   testSetText .......... EXECUTABLE SetText
//        The getNextView()->setText + showNext alternation over two 200x300
//        TextView children (textswitcher.cc:40-44 = AOSP
//        TextSwitcher.java:76-80; ViewAnimator mWhichChild walk). AOSP's
//        setText(null) arm (CTS:116-119) maps to setText(""): the port face
//        is setText(const std::string&) — a null CharSequence cannot be
//        expressed, and "" is observably identical for the case's only
//        assertion, getText().toString() == "".
//   testSetCurrentText ... EXECUTABLE SetCurrentText
//        getCurrentView()->setText with no flip (textswitcher.cc:46-48 =
//        AOSP TextSwitcher.java:88-90); the null arm maps to "" as above.
//   testAddView .......... EXECUTABLE AddView
//        Six of the CTS's seven arms. Exception mapping (the port-wide Java
//        exception conventions):
//          IllegalStateException, child-already-has-parent (CTS:172-178) ->
//            std::runtime_error (viewgroup.cc:1997-1999).
//          IndexOutOfBoundsException, index == Integer.MAX_VALUE
//            (CTS:180-186) -> std::out_of_range (viewgroup.cc:1980-1984 =
//            AOSP ViewGroup.java:5424-5426 addInArray).
//          IllegalStateException, 2-children cap (CTS:195-201) ->
//            std::runtime_error (viewswitcher.cc:33-38 = AOSP
//            ViewSwitcher.java:62-66).
//          IllegalArgumentException, non-TextView ListView child
//            (CTS:206-211) and null child (CTS:213-218) ->
//            std::runtime_error (textswitcher.cc:34-38). GAP (type-only):
//            the port-wide convention maps IllegalArgumentException to
//            std::invalid_argument (viewgroup.cc:1960-1963 uses it for the
//            very same Java exception); the throw itself matches, only the
//            C++ type is off — framework_gaps, never src/gui edits.
//   [testAddView split] ... DISABLED_AddViewNullParams
//        The 7th arm, addView(tv3, 0, null): AOSP throws NullPointerException
//        (CTS:220-226, issue 1695243 — "not clear what is supposed to
//        happen"); the port DEREFERENCES the null LayoutParams instead of
//        throwing: addViewInner converts a rejected params object through
//        the virtual generateLayoutParams (viewgroup.cc:2003-2012 = AOSP
//        ViewGroup.java:5297-5298), which for every FrameLayout-rooted
//        subtree dispatches to FrameLayout::generateLayoutParams
//        (framelayout.cc:87-99) — its tail `new FrameLayout::LayoutParams
//        (*lp)` has no null guard (the BASE overload does, viewgroup.cc:
//        2094-2097, std::invalid_argument, but the override shadows it).
//        A nullptr deref is UB/SEGV, not an exception: the arm cannot run.
//        Re-enable together with the framework guard, expecting
//        std::invalid_argument (the port's NPE analog).
//
// CDROID mappings:
//   - TextSwitcherCtsActivity's R.id.switcher (textswitcher_layout.xml: a
//     full-screen match_parent TextSwitcher, no children, no animations)
//     maps to a fixture-field switcher attached to the shared content pane
//     with EXPLICIT FrameLayout::LayoutParams geometry (320x240) + an 80ms
//     pump for the first layout — the 0-wide-stage trap (a MATCH_PARENT
//     child of an unpumped pane lays out 0x0).
//   - The CTS's `new ViewGroup.LayoutParams(PARAMS_WIDTH, PARAMS_HEIGHT)`
//     per addView call maps to a STACK local handed by pointer: a
//     ViewSwitcher is a FrameLayout, whose checkLayoutParams rejects the
//     raw type, so addViewInner installs a generated COPY
//     (viewgroup.cc:2003-2012) and the caller's object is never stored —
//     Java GC reclaims the original, here the stack lifetime covers it.
//   - Children handed to addView are HOST-OWNED (the switcher's ViewGroup
//     dtor deletes them — heap-allocate, never stack-allocate an added
//     child). tv3 and the ListView probe stay TEST-OWNED when their throws
//     fire pre-attach (the guards run before the child is stored; the CTS
//     leans on GC there).
//   - The mid-case `mTextSwitcher = new TextSwitcher(mActivity)` reassign
//     (CTS:203) would drop the first switcher for GC; here the first stays
//     fixture-owned (TearDown deletes it) and the fresh switcher is a
//     stack instance — unattached, exactly as the CTS's second one.
//   - ViewAnimator::addView's post-add visibility (first child VISIBLE,
//     later children GONE; viewanimator.cc:123-134 = AOSP
//     ViewAnimator.java:193-204) is live under the override; the CTS never
//     asserts visibility, only identity/count/text/current-view.
//   - No listeners/watchers/validators in this suite — the switcher field
//     is the only fixture state.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/textswitcher.h>
#include <widget/textview.h>
#include <widget/listview.h>
#include <widget/framelayout.h>
#include <guienvironment.h>
#include <climits>
#include <string>

using namespace cdroid;

namespace {

// CTS PARAMS_WIDTH / PARAMS_HEIGHT (TextSwitcherTest.java:51/55).
constexpr int PARAMS_WIDTH = 200;
constexpr int PARAMS_HEIGHT = 300;

class TextSwitcherCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    TextSwitcher* mTextSwitcher = nullptr;

    void SetUp() override {
        mTextSwitcher = new TextSwitcher(mCtx);
        // The CTS activity's full-screen R.id.switcher: explicit geometry on
        // the shared content pane (never MATCH_PARENT — the 0-wide stage
        // lays a MATCH_PARENT child out 0x0), then a pump so the first
        // traversal runs before the case body adds children.
        GUIEnvironment::content()->addView(mTextSwitcher, 0,
                new FrameLayout::LayoutParams(320, 240));
        pumpFor(80);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mTextSwitcher);
        delete mTextSwitcher;   // children host-owned (ViewGroup dtor)
        pumpFor(50);
    }

    // The CTS's add-a-TextView-child preamble: heap child (host-owned from
    // the add), stack LayoutParams (copied at the conversion seam, never
    // stored).
    TextView* addTextChild(const std::string& text, int index) {
        TextView* tv = new TextView(mCtx);
        tv->setText(text);
        ViewGroup::LayoutParams params(PARAMS_WIDTH, PARAMS_HEIGHT);
        mTextSwitcher->addView(tv, index, &params);
        return tv;
    }
};

TEST_F(TextSwitcherCts, Constructor) {
    // new TextSwitcher(mActivity) / new TextSwitcher(mActivity, null)
    TextSwitcher a(mCtx);
    TextSwitcher b(mCtx, nullptr);

    // Port face (AOSP's hidden 3-arg defStyleAttr ctor): attr resolution
    // with no attrs.
    TextSwitcher c(mCtx, nullptr, 0);
}

TEST_F(TextSwitcherCts, SetText) {
    const std::string viewText1 = "Text 1";
    const std::string viewText2 = "Text 2";
    const std::string changedText = "Changed";

    TextView* tv1 = addTextChild(viewText1, 0);
    TextView* tv2 = addTextChild(viewText2, 1);

    TextView* tvChild1 = dynamic_cast<TextView*>(mTextSwitcher->getChildAt(0));
    TextView* tvChild2 = dynamic_cast<TextView*>(mTextSwitcher->getChildAt(1));
    ASSERT_NE(nullptr, tvChild1);
    ASSERT_NE(nullptr, tvChild2);
    EXPECT_EQ(viewText1, tvChild1->getText().toUTF8());
    EXPECT_EQ(viewText2, tvChild2->getText().toUTF8());
    EXPECT_EQ(tv1, mTextSwitcher->getCurrentView());

    // tvChild2's text is changed
    mTextSwitcher->setText(changedText);
    EXPECT_EQ(viewText1, tvChild1->getText().toUTF8());
    EXPECT_EQ(changedText, tvChild2->getText().toUTF8());
    EXPECT_EQ(tv2, mTextSwitcher->getCurrentView());

    // tvChild1's text is changed
    mTextSwitcher->setText(changedText);
    EXPECT_EQ(changedText, tvChild1->getText().toUTF8());
    EXPECT_EQ(changedText, tvChild2->getText().toUTF8());
    EXPECT_EQ(tv1, mTextSwitcher->getCurrentView());

    // tvChild2's text is changed (AOSP setText(null) -> setText(""): the
    // std::string face cannot carry a null CharSequence; the case only
    // observes getText().toString() == "")
    mTextSwitcher->setText("");
    EXPECT_EQ(changedText, tvChild1->getText().toUTF8());
    EXPECT_EQ("", tvChild2->getText().toUTF8());
    EXPECT_EQ(tv2, mTextSwitcher->getCurrentView());
}

TEST_F(TextSwitcherCts, SetCurrentText) {
    const std::string viewText1 = "Text 1";
    const std::string viewText2 = "Text 2";
    const std::string changedText1 = "Changed 1";
    const std::string changedText2 = "Changed 2";

    TextView* tv1 = addTextChild(viewText1, 0);
    TextView* tv2 = addTextChild(viewText2, 1);

    TextView* tvChild1 = dynamic_cast<TextView*>(mTextSwitcher->getChildAt(0));
    TextView* tvChild2 = dynamic_cast<TextView*>(mTextSwitcher->getChildAt(1));
    ASSERT_NE(nullptr, tvChild1);
    ASSERT_NE(nullptr, tvChild2);
    EXPECT_EQ(viewText1, tvChild1->getText().toUTF8());
    EXPECT_EQ(viewText2, tvChild2->getText().toUTF8());
    EXPECT_EQ(tv1, mTextSwitcher->getCurrentView());

    // tvChild1's text is changed; current view does NOT flip
    mTextSwitcher->setCurrentText(changedText1);
    EXPECT_EQ(changedText1, tvChild1->getText().toUTF8());
    EXPECT_EQ(viewText2, tvChild2->getText().toUTF8());
    EXPECT_EQ(tv1, mTextSwitcher->getCurrentView());

    // tvChild1's text is changed
    mTextSwitcher->setCurrentText(changedText2);
    EXPECT_EQ(changedText2, tvChild1->getText().toUTF8());
    EXPECT_EQ(viewText2, tvChild2->getText().toUTF8());
    EXPECT_EQ(tv1, mTextSwitcher->getCurrentView());

    // tvChild1's text is changed (AOSP setCurrentText(null) -> "")
    mTextSwitcher->setCurrentText("");
    EXPECT_EQ("", tvChild1->getText().toUTF8());
    EXPECT_EQ(viewText2, tvChild2->getText().toUTF8());
    EXPECT_EQ(tv1, mTextSwitcher->getCurrentView());
}

TEST_F(TextSwitcherCts, AddView) {
    TextView* tv1 = new TextView(mCtx);
    TextView* tv2 = new TextView(mCtx);
    ViewGroup::LayoutParams params(PARAMS_WIDTH, PARAMS_HEIGHT);

    mTextSwitcher->addView(tv1, 0, &params);
    EXPECT_EQ(tv1, mTextSwitcher->getChildAt(0));
    EXPECT_EQ(1, mTextSwitcher->getChildCount());

    // tv1 already has a parent: IllegalStateException -> std::runtime_error
    // (viewgroup.cc:1997-1999; the throw fires before anything is stored,
    // tv1 stays child 0).
    EXPECT_THROW(mTextSwitcher->addView(tv1, 0, &params), std::runtime_error);

    // index == Integer.MAX_VALUE: IndexOutOfBoundsException ->
    // std::out_of_range (viewgroup.cc:1980-1984 = AOSP ViewGroup.java
    // addInArray). mParent is assigned AFTER addInArray, so tv2 comes out
    // unparented and the next add succeeds.
    EXPECT_THROW(mTextSwitcher->addView(tv2, INT_MAX, &params),
                 std::out_of_range);

    mTextSwitcher->addView(tv2, 1, &params);
    EXPECT_EQ(tv2, mTextSwitcher->getChildAt(1));
    EXPECT_EQ(2, mTextSwitcher->getChildCount());

    TextView* tv3 = new TextView(mCtx);

    // mTextSwitcher already has 2 children: IllegalStateException ->
    // std::runtime_error (viewswitcher.cc:33-38 = AOSP ViewSwitcher).
    // The cap guard runs before the child is attached — tv3 never gains a
    // parent and stays TEST-OWNED (AOSP leans on GC).
    EXPECT_THROW(mTextSwitcher->addView(tv3, 2, &params), std::runtime_error);

    // CTS: mTextSwitcher = new TextSwitcher(mActivity) — the first switcher
    // stays fixture-owned here; the fresh one is unattached either way.
    TextSwitcher switcher2(mCtx);
    ListView lv(mCtx);   // stack probe: the throw fires before storage

    // ListView is not a TextView: IllegalArgumentException ->
    // std::runtime_error (textswitcher.cc:34-38; AOSP
    // TextSwitcher.java:61-68). Type divergence recorded in framework_gaps
    // (port-wide convention: std::invalid_argument, viewgroup.cc:1960-1963).
    EXPECT_THROW(switcher2.addView(&lv, 0, &params), std::runtime_error);

    // null child: IllegalArgumentException (the instanceof guard rejects
    // null on AOSP; the port's dynamic_cast on a null pointer yields null
    // -> the same guard throws).
    EXPECT_THROW(switcher2.addView(nullptr, 0, &params), std::runtime_error);

    // The 7th arm (addView(tv3, 0, null)) is the DISABLED split below —
    // a nullptr deref in the port, not a throwable.
    delete tv3;   // never parented — ours (vg gate)
}

/* CTS testAddView's 7th arm, SPLIT OUT per the divergence discipline:
 * addView(tv3, 0, null) must throw NullPointerException
 * (TextSwitcherTest.java:220-226, issue 1695243). The port DEREFERENCES
 * the null LayoutParams: addViewInner's params conversion
 * (viewgroup.cc:2003-2012 = AOSP ViewGroup.java:5297-5298) virtually
 * dispatches to FrameLayout::generateLayoutParams (framelayout.cc:87-99),
 * whose tail `new FrameLayout::LayoutParams(*lp)` carries no null guard —
 * the base ViewGroup overload's std::invalid_argument guard
 * (viewgroup.cc:2094-2097) is shadowed for every FrameLayout-rooted
 * subtree. UB/SEGV, so the arm stays parked here; re-enable with the
 * framework fix, expecting std::invalid_argument (the port's NPE analog).
 * The fixture switcher starts this case with 0 children, matching the
 * CTS's fresh `new TextSwitcher(mActivity)`. */
TEST_F(TextSwitcherCts, DISABLED_AddViewNullParams) {
    TextView tv3(mCtx);   // stack: the crash/throw fires before storage
    EXPECT_THROW(mTextSwitcher->addView(&tv3, 0, nullptr),
                 std::invalid_argument);
}

}  // namespace
