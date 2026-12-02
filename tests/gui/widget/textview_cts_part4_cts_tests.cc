// Port of AOSP CTS TextViewTest — PART 4: the select-handle drawable family
// (cts/tests/tests/widget/src/android/widget/cts/TextViewTest.java,
// android-16.0.0_r4 tree). Siblings: part 1 = textview_cts_tests.cc,
// part 2/3 = textview_cts_part2/part3_cts_tests.cc.
//
// ---------------------------------------------------------------------------
// ASSIGNMENT AUDIT — read before touching this file.
//
// This track was handed 82 "missing" AOSP method names (/tmp/tv_half_a.txt,
// computed 2026-10-17 13:41). That delta was computed against the STALE
// inventory /tmp/tv_ported.txt (2026-10-15 18:25, 193 names), which predates
// commit 1ed4ab0cf "CTS TextView wave: the 366-case giant, first complete
// run" — the trilogy already carries 355 TextView tests. An exact-name audit
// of the current tree shows 77 of the 82 assigned names ALREADY PORTED;
// duplicating them here would double-count the suite (summary-line
// accounting: per-case greps across files count twice). They are therefore
// LEDGERED below with their existing homes and NOT re-ported.
//
// The 5 genuinely missing names are all in the testHandleDrawables* family;
// they join their six testSelectHandleDrawable_* cannot-arms siblings
// (already skipped in part3:1431-1468) under the same framework-gap
// disposition: TextView's public select-handle surface is not ported —
//   setTextSelectHandle(Drawable)   android-36 TextView.java:3944
//   setTextSelectHandle(int resId)  android-36 TextView.java:3965
//   getTextSelectHandle()           android-36 TextView.java:3983
//   setTextSelectHandleLeft(Drawable/int)  :4001 / :4022, getter :4040
//   setTextSelectHandleRight(Drawable/int) :4058 / :4079, getter :4097
// The port's Editor DECLARES mSelectHandle{Left,Right,Center}
// (src/gui/widget/editor.h:59-61) but no widget .cc references those fields,
// and while the theme points at the three material drawables
// (src/gui/res/values/themes.xml:248-250) nothing loads them. The two
// when*HandlesAreShown cases additionally need the Editor handle-population
// path (insertion handle shown after a tap, selection pair after a
// long-press) and per-drawable draw recording (AOSP TestHandleDrawable).
// ---------------------------------------------------------------------------
// FULL 82-NAME LEDGER (AOSP method -> disposition).
//
// [A] ALREADY PORTED elsewhere in the committed trilogy — 77 names.
//     part2 = textview_cts_part2_cts_tests.cc, part3 = textview_cts_part3_
//     cts_tests.cc; the number is the TEST_F site (audited 2026-10-17):
//       testHeight                                  [part2:255]
//       testHyphenationFrequencyDefaultValue        [part2:327]
//       testHyphenationNotHappen_breakStrategySimple [part2:372]
//       testHyphenationNotHappen_frequencyNone      [part2:386]
//       testImeOptions                              [part2:406]
//       testIsInputMethodTarget                     [part2:478]
//       testIsSingleLineFalse                       [part2:491]
//       testIsSingleLineTrue                        [part2:499]
//       testIsSuggestionsEnabled                    [part2:509]
//       testIsTextSelectable_returnsFalseByDefault  [part2:603]
//       testIsTextSelectable_returnsTrueIfSetTextIsSelectableCalledWithTrue
//                                                [part2:612]
//       testJustificationByStyle                    [part2:627]
//       testJustificationByStyle_InterCharacter     [part2:645]
//       testKeyNavigation                           [part2:662]
//       testLength                                  [part2:736]
//       testLineBreakConfigByStyle                  [part2:750]
//       testLineBreakConfigDefaultValue             [part2:804]
//       testLineBreakConfigEquals_returnFalseIfValueOfConfigIsDifferent
//                                                [part2:815]
//       testLineBreakConfigWithTextAppearance       [part2:854]
//       testLineBreakStyleEquals_returnsFalseIfStyleIsDifferent [part2:865]
//       testLineBreakStyleEquals_returnsTrueIfStyleIsNotDifferent [part2:889]
//       testLineBreakWordStyleEquals_returnsFalseIfWordStyleIsDifferent
//                                                [part2:929]
//       testLineBreakWordStyleEquals_returnsTrueIfWordStyleIsNotDifferent
//                                                [part2:946]
//       testMarquee                                 [part2:968]
//       testMoveCursorToVisibleOffset               [part2:1046]
//       testOnBackInvokedCallback                   [part2:1079]
//       testOnInitializeA11yNodeInfo_keepsClickabilityWithMovementMethod
//                                                [part2:1107]
//       testOnInitializeA11yNodeInfo_keepsClickabilityWithOnClickListener
//                                                [part2:1115]
//       testOnInitializeA11yNodeInfo_keepsLongClickabilityWithOnLongClickListener
//                                                [part2:1123]
//       testOnInitializeA11yNodeInfo_populatesHintTextProperly [part2:1090]
//       testOnInitializeA11yNodeInfo_removesClickabilityWithLinkMovementMethod
//                                                [part2:1099]
//       testOnPopulateA11yEvent_checksAccessibilityDataSensitiveBeforePopulating
//                                                [part2:1131]
//       testOnResolvePointerIcon                    [part2:1139]
//       testOnSaveInstanceState_doesNotRestoreSelectionWhenTextIsAbsent
//                                                [part2:1165]
//       testOnSaveInstanceState_doesNotSaveSelectionWhenDoesNotExist
//                                                [part2:1157]
//       testOnSaveInstanceState_savesSelectionWhenExists [part2:1173]
//       testOnSaveInstanceState_whenFreezesTextIsFalse [part2:1149]
//       testOnSelectionChangedIsTriggeredWhenSelectionChanges [part2:1182]
//       testPerformLongClick                        [part2:1219]
//       testPressKey                                [part2:1262]
//       testRedo_setText                            [part3:1174]
//       testRemoveSelectionWithSelectionHandles     [part3:1088]
//       testResetTextAlignment                      [part3:2243]
//       testResetTextDirection                      [part3:2024]
//       testRespectsViewFocusability                [part3:2432]
//       testSaveInstanceState                       [part3:1232]
//       testScroll                                  [part3:1277]
//       testSelectAllJustAfterTap                   [part3:1932]
//       testSelectHandleDrawable_cannotBeSetToNull  [part3:1432]
//       testSelectHandleDrawable_cannotBeSetToZeroResId [part3:1439]
//       testSelectHandleDrawableLeft_cannotBeSetToNull [part3:1445]
//       testSelectHandleDrawableLeft_cannotBeSetToZeroResId [part3:1451]
//       testSelectHandleDrawableRight_cannotBeSetToNull [part3:1458]
//       testSelectHandleDrawableRight_cannotBeSetToZeroResId [part3:1464]
//       testSelection                               [part3:1307]
//       testSendAccessibilityContentChangeTypeErrorAndInvalid [part3:2541]
//       testSetAndGetCustomInsertionActionMode      [part3:2423]
//       testSetAndGetCustomSelectionActionModeCallback [part3:2415]
//       testSetEditableFactory                      [part3:676]
//       testSetEms                                  [part3:595]
//       testSetExtractedText                        [part3:1925]
//       testSetFirstBaselineToTopHeight             [part3:1617]
//       testSetFirstBaselineToTopHeight_negative    [part3:1664]
//       testSetFirstBaselineToTopHeight_tooSmall    [part3:1643]
//       testSetFrame                                [part3:1822]
//       testSetGetBreakStrategy                     [part3:2276]
//       testSetGetFontVariationSettings             [part3:1403]
//       testSetGetFontVariationSettings_Api35       [part3:1394]
//       testSetGetHyphenationFrequency              [part3:2311]
//       testSetGetJustify                           [part3:2329]
//       testSetGetLineBreakConfig                   [part3:2576]
//       testSetGetTextAlignment                     [part3:2217]
//       testSetGetTextDirection                     [part3:1992]
//       testSetHorizontallyScrolling                [part3:1807]
//       testSetImeHintLocalesChangesInputType       [part3:1868]
//       testSetImeHintLocalesDoesntLoseInputType    [part3:1909]
//       testSetIncludeFontPadding                   [part3:1261]
//
// [B] NEW IN THIS FILE — 5 names, all framework-gap skips (group B of the
//     disposition above):
//       testHandleDrawable_canBeSet_whenInsertionHandleIsShown (CTS :4460)
//       testHandleDrawables_areNotNullByDefault          (CTS :4381)
//       testHandleDrawables_canBeSet_toDrawableResources (CTS :4408)
//       testHandleDrawables_canBeSet_toDrawables         (CTS :4390)
//       testHandleDrawables_canBeSet_whenSelectionHandlesAreShown (CTS :4488)
//
// No executable cases and no not-portable (a11y/content-capture) notes in
// this slice: every candidate body bottoms out on the missing API above.
// ---------------------------------------------------------------------------

#include <gtest/gtest.h>

#include <core/app.h>                    // fine-grained (no umbrella cdroid.h)
#include <text/String.h>
#include <text/layout.h>                 // Layout::BREAK_STRATEGY_SIMPLE
#include <view/viewgroup.h>
#include <widget/textview.h>
#include <drawable/bitmapdrawable.h>     // handle-drawables resource leg
#include "R.h"

#include <guienvironment.h>

using namespace cdroid;

namespace {

// Part-file convention: this slice's own self-contained fixture, mirroring
// part3's TextViewCts3 shape (the R.id.textview_text arm: a plain TextView
// with "Hello! Text view!", breakStrategy=simple, wrap/wrap —
// res/layout/textview_layout.xml:68). Every body below currently GTEST_SKIPs
// on the missing select-handle API, so nothing consumes the staged view yet;
// the fixture stands ready for the wave that lands that API.
class TextViewCts4 : public testing::Test {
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
// The select-handle drawable family (file order).
// ---------------------------------------------------------------------------

// CTS testHandleDrawables_areNotNullByDefault (TextViewTest.java:4381): the
// three getters must return the theme-default material drawables.
// CTS testHandleDrawables_areNotNullByDefault (TextViewTest.java:4381): the
// theme carries the three handle drawables; the ctor stores their res ids
// and the getters materialize lazily. Opened: the attr read
// (TextView.java:1546-1557) and the lazy getters (:3983/:4031/:4085) landed.
TEST_F(TextViewCts4, HandleDrawablesAreNotNullByDefault) {
    TextView* textView = new TextView(&App::getInstance());
    EXPECT_NE(nullptr, textView->getTextSelectHandle());
    EXPECT_NE(nullptr, textView->getTextSelectHandleLeft());
    EXPECT_NE(nullptr, textView->getTextSelectHandleRight());
    delete textView;
}

// CTS testHandleDrawables_canBeSet_toDrawables (TextViewTest.java:4390):
// set-then-assertSame over the three slots (the port adopts ownership).
TEST_F(TextViewCts4, HandleDrawablesCanBeSetToDrawables) {
    TextView* textView = new TextView(&App::getInstance());
    Drawable* blue = App::getInstance().getDrawable(gui_test::R::drawable::icon_blue);
    Drawable* yellow = App::getInstance().getDrawable(gui_test::R::drawable::icon_yellow);
    Drawable* red = App::getInstance().getDrawable(gui_test::R::drawable::icon_red);
    ASSERT_NE(nullptr, blue);
    ASSERT_NE(nullptr, yellow);
    ASSERT_NE(nullptr, red);
    textView->setTextSelectHandle(blue);
    textView->setTextSelectHandleLeft(yellow);
    textView->setTextSelectHandleRight(red);
    EXPECT_EQ(blue, textView->getTextSelectHandle());
    EXPECT_EQ(yellow, textView->getTextSelectHandleLeft());
    EXPECT_EQ(red, textView->getTextSelectHandleRight());
    delete textView;
}

// CTS testHandleDrawables_canBeSet_toDrawableResources
// (TextViewTest.java:4401): the resource flavors decode to the same pixels
// as a direct load (WidgetTestUtils.assertEquals analog: same-dimension
// surfaces, byte-identical content).
TEST_F(TextViewCts4, HandleDrawablesCanBeSetToDrawableResources) {
    TextView* textView = new TextView(&App::getInstance());
    const int res[3] = {gui_test::R::drawable::icon_blue,
            gui_test::R::drawable::icon_yellow, gui_test::R::drawable::icon_red};
    textView->setTextSelectHandle(res[0]);
    textView->setTextSelectHandleLeft(res[1]);
    textView->setTextSelectHandleRight(res[2]);
    Drawable* got[3] = {textView->getTextSelectHandle(),
            textView->getTextSelectHandleLeft(), textView->getTextSelectHandleRight()};
    for (int i = 0; i < 3; i++) {
        auto* actual = dynamic_cast<BitmapDrawable*>(got[i]);
        ASSERT_NE(nullptr, actual) << "slot " << i;
        auto* expected = dynamic_cast<BitmapDrawable*>(
                App::getInstance().getDrawable(res[i]));
        ASSERT_NE(nullptr, expected) << "slot " << i;
        Cairo::RefPtr<Cairo::ImageSurface> a = actual->getBitmap();
        Cairo::RefPtr<Cairo::ImageSurface> e = expected->getBitmap();
        ASSERT_EQ(e->get_width(), a->get_width()) << "slot " << i;
        ASSERT_EQ(e->get_height(), a->get_height()) << "slot " << i;
        const int stride = a->get_stride();
        ASSERT_EQ(0, memcmp(a->get_data(), e->get_data(),
                            (size_t) stride * a->get_height()))
                << "slot " << i << " pixels differ";
    }
    delete textView;
}

// CTS testHandleDrawables_canBeSet_toDrawables (TextViewTest.java:4390):
// setTextSelectHandle{,Left,Right}(Drawable) + assertSame through the
// getters. A code-built ColorDrawable stand-in is ready for the day the
// API lands (the VerifyDrawable idiom, part3:1846).
// (the tap arm is already available — part3's emulateTapOnViewCenter).
TEST_F(TextViewCts4, HandleDrawableCanBeSetWhenInsertionHandleIsShown) {
    GTEST_SKIP() << "the setters landed; what is missing is the Editor "
                    "insertion-handle display path (mSelectHandleCenter is "
                    "never populated/drawn — the handle controllers are "
                    "unported), so the shown-while-swapped oracle has no "
                    "live handle to observe";
}

// CTS testHandleDrawables_canBeSet_whenSelectionHandlesAreShown
// (TextViewTest.java:4488): long-press to select, then only the left/right
// handles may draw. Long-press injection exists (part3:1088 uses it for
// RemoveSelectionWithSelectionHandles); the handle machinery does not.
TEST_F(TextViewCts4, HandleDrawablesCanBeSetWhenSelectionHandlesAreShown) {
    GTEST_SKIP() << "select-handle setters not ported (android-36 "
                    "TextView.java:3944-4097) and Editor has no selection-"
                    "handle pair display path (mSelectHandleLeft/Right "
                    "unused, editor.h:59-60)";
}
