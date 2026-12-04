// Port of AOSP CTS TextViewTest — PART 5: the HALF-B track audit file
// (cts/tests/tests/widget/src/android/widget/cts/TextViewTest.java,
// android-16.0.0_r4 tree). Siblings: part 1 = textview_cts_tests.cc,
// part 2/3 = textview_cts_part2/part3_cts_tests.cc, part 4 = the HALF-A
// audit file (textview_cts_part4_cts_tests.cc, select-handle family).
//
// ---------------------------------------------------------------------------
// ASSIGNMENT AUDIT — read before touching this file.
//
// This track was handed 82 "missing" AOSP method names (/tmp/tv_half_b.txt,
// computed 2026-10-17 13:41). That delta was computed against the STALE
// inventory /tmp/tv_ported.txt (2026-10-15 18:25, 193 names), which predates
// commit 1ed4ab0cf "CTS TextView wave: the 366-case giant, first complete
// run" — the trilogy already carries 355 TextView tests. An exact-name audit
// of the current tree (2026-10-17) shows ALL 82 assigned names ALREADY
// PORTED, every one of them in part 3 (testQ*..testZ* slice); re-porting
// them here would double-count the suite (summary-line accounting: per-case
// greps across files count twice — the four-tuple discipline). They are
// therefore LEDGERED below with their existing homes and NOT re-ported.
//
// Status census of the 82: 38 executable + 44 whole-body GTEST_SKIP (every
// skip carries its android-36 evidence in place — see part3's disposition
// header at textview_cts_part3_cts_tests.cc:16-97; the undo family is the
// user-adjudicated permanent-skip class of 2026-10-15, the rest are
// framework-surface or XML-fixture gaps).
//
// NEW IN THIS FILE — 4 census-closure entries, OUTSIDE the assigned 82:
// with those 82 already home, an underscore-insensitive sweep of the whole
// AOSP @Test census (332 methods) against the four textview_cts* files
// leaves exactly four methods with no TEST_F anywhere in the tree, all in
// the user-adjudicated IME/handwriting permanent-skip families (part1
// header, textview_cts_tests.cc:18-19) and all with zero API surface in
// src/gui (grep-clean for both names):
//   setSetImeConsumesInput                      (CTS TextViewTest.java:3436)
//   isAutoHandwritingEnabled_default_returnsTrue     (CTS :5764)
//   isAutoHandwritingEnabled_password_returnsFalse   (CTS :5774)
//   isAutoHandwritingEnabled_visiblePassword_returnsFalse (CTS :5785)
// They join here as ledgered skips so the next name-based survey finds a
// closed census (332/332 mapped) instead of re-reporting the same delta.
// ---------------------------------------------------------------------------
// FULL 82-NAME LEDGER (AOSP method -> disposition).
//
// [A] ALREADY PORTED in part 3 — all 82 names. part3 =
//     textview_cts_part3_cts_tests.cc; the number is the TEST_F site,
//     (exe) = executable body, (skip) = whole-body GTEST_SKIP with
//     in-place evidence (audited 2026-10-17):
//       testSetIsTextSelectable                                     [part3:1410]  (exe)
//       testSetLastBaselineToBottomHeight                           [part3:1671]  (exe)
//       testSetLastBaselineToBottomHeight_negative                  [part3:1717]  (exe)
//       testSetLastBaselineToBottomHeight_tooSmall                  [part3:1697]  (exe)
//       testSetLetterSpacingChangesTextWidth                        [part3:1351]  (exe)
//       testSetLineHeight                                           [part3:1724]  (exe)
//       testSetLineHeightInUnits                                    [part3:1752]  (skip)
//       testSetLineHeight_negative                                  [part3:1760]  (exe)
//       testSetLineHeight_negativeDp                                [part3:1773]  (skip)
//       testSetLineHeight_negativePx                                [part3:1779]  (skip)
//       testSetLineHeight_negativeSp                                [part3:1767]  (skip)
//       testSetLines                                                [part3:1569]  (exe)
//       testSetLinesException                                       [part3:1583]  (exe)
//       testSetLineSpacing                                          [part3:618]  (exe)
//       testSetMaxEms                                               [part3:572]  (exe)
//       testSetMaxLinesException                                    [part3:1554]  (exe)
//       testSetMaxLines_toZero_shouldNotDisplayAnyLines             [part3:486]  (exe)
//       testSetMinEms                                               [part3:551]  (exe)
//       testSetOnEditorActionListener                               [part3:1861]  (skip)
//       testSetPadding                                              [part3:1598]  (exe)
//       testSetSelectAllOnFocus                                     [part3:400]  (exe)
//       testSetShadowLayer                                          [part3:361]  (exe)
//       testSetSpannableFactory                                     [part3:708]  (exe)
//       testSetText                                                 [part3:1241]  (exe)
//       testSetText1                                                [part3:899]  (exe)
//       testSetText2                                                [part3:865]  (exe)
//       testSetText3                                                [part3:1000]  (exe)
//       testSetTextAppearance                                       [part3:1785]  (skip)
//       testSetTextKeepState1                                       [part3:812]  (exe)
//       testSetText_PrecomputedText                                 [part3:1015]  (skip)
//       testSetTextUpdatesHeightAfterRemovingImageSpan              [part3:1026]  (exe)
//       testShiftDrawingOffsetForStartOverhang_ByXml_false          [part3:2356]  (skip)
//       testShiftDrawingOffsetForStartOverhang_ByXml_true           [part3:2364]  (skip)
//       testSingleLine                                              [part3:1481]  (exe)
//       testSmartSelection                                          [part3:2552]  (skip)
//       testSmartSelection_dragSelection                            [part3:2559]  (skip)
//       testSmartSelection_resetSelection                           [part3:2564]  (skip)
//       testTextActionModeCallback_loadsHandleDrawables             [part3:1471]  (skip)
//       testTextAlignmentDefault                                    [part3:2208]  (exe)
//       testTextAttr                                                [part3:1334]  (skip)
//       testTextAttr_zeroTextSize                                   [part3:1344]  (skip)
//       testTextChangedListener                                     [part3:739]  (exe)
//       testTextDirectionDefault                                    [part3:1985]  (exe)
//       testTextDirectionFirstStrongLtr                             [part3:2054]  (exe)
//       testTextDirectionFirstStrongRtl                             [part3:2116]  (exe)
//       testTextIsSelectableFocusAndOnClick                         [part3:2470]  (exe)
//       testTextLayoutParam                                         [part3:2569]  (skip)
//       testTextLocales                                             [part3:2178]  (exe)
//       testTextShadows                                             [part3:2444]  (exe)
//       testUndo_delete                                             [part3:1120]  (skip)
//       testUndo_directAppend                                       [part3:1180]  (skip)
//       testUndo_directInsert                                       [part3:1186]  (skip)
//       testUndo_imeAutoCompletion                                  [part3:1150]  (skip)
//       testUndo_imeAutoCorrection                                  [part3:1144]  (skip)
//       testUndo_imeCancel                                          [part3:1156]  (skip)
//       testUndo_imeEmptyBatch                                      [part3:1162]  (skip)
//       testUndo_imeInsertAndDeleteLatin                            [part3:1138]  (skip)
//       testUndo_imeInsertJapanese                                  [part3:1132]  (skip)
//       testUndo_imeInsertLatin                                     [part3:1126]  (skip)
//       testUndo_insert                                             [part3:1114]  (skip)
//       testUndo_noCursor                                           [part3:1192]  (skip)
//       testUndo_saveInstanceState                                  [part3:1216]  (skip)
//       testUndo_saveInstanceStateEmpty                             [part3:1222]  (skip)
//       testUndo_setText                                            [part3:1168]  (skip)
//       testUndo_shortcuts                                          [part3:1210]  (skip)
//       testUndo_textWatcher                                        [part3:1198]  (skip)
//       testUndo_textWatcherDirectAppend                            [part3:1204]  (skip)
//       testUpdateLineBreakConfigBuilder                            [part3:2600]  (exe)
//       testUseBoundsForWidth_ByXml_false                           [part3:2342]  (skip)
//       testUseBoundsForWidth_ByXml_true                            [part3:2350]  (skip)
//       testUseLocalePreferredLineHeightForMinimumDefaultEditText   [part3:2394]  (exe)
//       testUseLocalePreferredLineHeightForMinimumDefaultTextView   [part3:2371]  (exe)
//       testUseLocalePreferredLineHeightForMinimumFalseEditText     [part3:2408]  (skip)
//       testUseLocalePreferredLineHeightForMinimumFalseTextView     [part3:2386]  (skip)
//       testUseLocalePreferredLineHeightForMinimumTrueEditText      [part3:2401]  (skip)
//       testUseLocalePreferredLineHeightForMinimumTrueTextView      [part3:2378]  (skip)
//       testVerifyDrawable                                          [part3:1846]  (exe)
//       testWidth                                                   [part3:507]  (exe)
//       testXmlIsSingleLineFalse                                    [part3:1546]  (skip)
//       testXmlIsSingleLineTrue                                     [part3:1538]  (skip)
//       testXmlTextAppearance                                       [part3:1791]  (skip)
//       testXmlTypefaceFontFamilyHierarchy                          [part3:1799]  (skip)
//
// [B] NEW IN THIS FILE — 4 names, all permanent-family skips (group above):
//       SetSetImeConsumesInput                          (CTS :3436)
//       IsAutoHandwritingEnabledDefaultReturnsTrue      (CTS :5764)
//       IsAutoHandwritingEnabledPasswordReturnsFalse    (CTS :5774)
//       IsAutoHandwritingEnabledVisiblePasswordReturnsFalse (CTS :5785)
//
// No executable cases in this slice: every candidate body bottoms out on
// unported IME/handwriting API surface (framework_gaps, not test gaps).
// ---------------------------------------------------------------------------

#include <gtest/gtest.h>

#include <core/app.h>                    // fine-grained (no umbrella cdroid.h)
#include <text/String.h>
#include <text/layout.h>                 // Layout::BREAK_STRATEGY_SIMPLE
#include <view/viewgroup.h>
#include <widget/textview.h>

#include <guienvironment.h>

using namespace cdroid;

namespace {

// Part-file convention: this slice's own self-contained fixture, mirroring
// part4's TextViewCts4 shape (the R.id.textview_text arm: a plain TextView
// with "Hello! Text view!", breakStrategy=simple, wrap/wrap —
// res/layout/textview_layout.xml:68). Every body below currently GTEST_SKIPs
// on the missing IME/handwriting API, so nothing consumes the staged view
// yet; the fixture stands ready for the wave that lands that API.
class TextViewCts5 : public testing::Test {
protected:
    TextView* mTextView = nullptr;  // the R.id.textview_text fixture

    void SetUp() override {
        mTextView = newTextViewFixture();
        GUIEnvironment::content()->addView(mTextView, 0);
        pumpFor(100);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mTextView);
        pumpFor(50);
        delete mTextView;
        pumpFor(50);
    }

    static TextView* newTextViewFixture() {
        TextView* tv = new TextView(&App::getInstance());
        tv->setText("Hello! Text view!");
        tv->setBreakStrategy(Layout::BREAK_STRATEGY_SIMPLE);
        tv->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::WRAP_CONTENT,
                ViewGroup::LayoutParams::WRAP_CONTENT));
        return tv;
    }
};

}  // namespace

// ---------------------------------------------------------------------------
// Census-closure entries (file order; none belong to the assigned 82).
// ---------------------------------------------------------------------------

// CTS setSetImeConsumesInput (TextViewTest.java:3436): through a simulated
// IME (initTextViewForSimulatedIme -> an InputConnection), setCursorVisible
// must keep working while imeConsumesInput hides the caret. Both the
// InputConnection injection path and TextView.setImeConsumesInput are
// unported; the port's key/char pipeline has no IMM client at all
// (CLAUDE.md: InputMethodManager is the on-screen IME manager only).
TEST_F(TextViewCts5, SetSetImeConsumesInput) {
    GTEST_SKIP() << "TextView.setImeConsumesInput(boolean) not ported "
                    "(android-36 TextView.java:12597) and the CTS arm needs "
                    "initTextViewForSimulatedIme's InputConnection injection "
                    "(TextViewTest.java:1952) — IME family, campaign-standard "
                    "permanent skip";
}

// CTS isAutoHandwritingEnabled_default_returnsTrue (TextViewTest.java:5764):
// an EDITABLE TYPE_CLASS_TEXT view defaults to handwriting enabled.
TEST_F(TextViewCts5, IsAutoHandwritingEnabledDefaultReturnsTrue) {
    GTEST_SKIP() << "TextView.isAutoHandwritingEnabled() not ported (android-36 "
                    "TextView.java:13735; backed by the unported "
                    "android.view.inputmethod handwriting surface) — Handwriting "
                    "family, campaign-standard permanent skip";
}

// CTS isAutoHandwritingEnabled_password_returnsFalse (TextViewTest.java:
// 5774): the PASSWORD variation opts out of handwriting.
TEST_F(TextViewCts5, IsAutoHandwritingEnabledPasswordReturnsFalse) {
    GTEST_SKIP() << "TextView.isAutoHandwritingEnabled() not ported (android-36 "
                    "TextView.java:13735) — Handwriting family, "
                    "campaign-standard permanent skip";
}

// CTS isAutoHandwritingEnabled_visiblePassword_returnsFalse
// (TextViewTest.java:5785): the VISIBLE_PASSWORD variation opts out too.
TEST_F(TextViewCts5, IsAutoHandwritingEnabledVisiblePasswordReturnsFalse) {
    GTEST_SKIP() << "TextView.isAutoHandwritingEnabled() not ported (android-36 "
                    "TextView.java:13735) — Handwriting family, "
                    "campaign-standard permanent skip";
}
