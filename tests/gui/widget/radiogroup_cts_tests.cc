// Port of AOSP CTS RadioGroupTest.java (android.widget.cts.RadioGroupTest,
// android-16.0.0_r4) — check()/clearCheck() sibling-uncheck semantics, the
// group-level OnCheckedChangeListener(RadioGroup&, int checkedId) contract
// (fires unconditionally, including clearCheck() -> NO_ID), the pass-through
// hierarchy listener, the CheckedStateTracker attach/detach on add/remove,
// the layout-params family, and the a11y collection readback. The CTS
// activity fixture (R.id.radio_group, four RadioButtons) is replaced by a
// programmatically built group whose buttons carry the ids below standing
// in for R.id.radio_button_0..3.
//
// FULL @Test LEDGER (16/16 AOSP android-16 methods -> case, all EXECUTABLE):
//   testConstructors ............................ EXECUTABLE Constructor
//   testSetOnHierarchyChangeListener ............ EXECUTABLE SetOnHierarchyChangeListener
//   testInternalPassThroughHierarchyChangeListener EXECUTABLE InternalPassThroughHierarchyChangeListener
//   testInternalCheckedStateTracker ............. EXECUTABLE InternalCheckedStateTracker
//   testGetCheckedRadioButtonId ................. EXECUTABLE GetCheckedRadioButtonId
//   testClearCheck .............................. EXECUTABLE ClearCheck
//   testCheck ................................... EXECUTABLE Check
//   testSetOnCheckedChangeListener .............. EXECUTABLE SetOnCheckedChangeListener
//   testGenerateLayoutParams .................... EXECUTABLE GenerateLayoutParams
//   testCheckLayoutParams ....................... EXECUTABLE CheckLayoutParams
//   testGenerateDefaultLayoutParams ............. EXECUTABLE GenerateDefaultLayoutParams
//   testOnFinishInflate ......................... EXECUTABLE OnFinishInflate
//   testAddView ................................. EXECUTABLE AddView
//   testOnInitializeAccessibilityNodeInfo_populatesCollectionInfo
//        -> OnInitializeAccessibilityNodeInfoPopulatesCollectionInfo
//   testOnInitializeAccessibilityNodeInfo_populatesCollectionItemInfo
//        -> OnInitializeAccessibilityNodeInfoPopulatesCollectionItemInfo
//   testOnInitializeAccessibilityNodeInfo_populatesColInfoWithInvalidCount
//        -> OnInitializeAccessibilityNodeInfoPopulatesColInfoWithInvalidCount
//        (the three a11y cases were formerly skipped as "out of scope for
//        this wave"; the framework now carries the android-36 readback they
//        probe — RadioGroup::onInitializeAccessibilityNodeInfo builds
//        CollectionInfo from getVisibleChildWithTextCount()
//        (radiogroup.cc:185-197) and RadioButton::
//        onInitializeAccessibilityNodeInfo builds CollectionItemInfo from
//        getIndexWithinVisibleButtons() + isChecked() (compoundbutton.cc,
//        RadioButton section; AOSP android-36 RadioButton.java:90-106) —
//        so they are ported as executable cases. The CTS activity's four
//        buttons carry text while this fixture's are bare; the a11y tests
//        setAllButtonsText() first to restore that precondition, since the
//        visible-with-text accounting keys on it.)
//
// Partial-arm notes (method stays EXECUTABLE, the ARM is not portable):
//  - the R.layout.radiogroup_1 AttributeSet arms of testConstructors and
//    testGenerateLayoutParams — no radiogroup layout exists in the test pak
//    and the port's generateLayoutParams takes `const AttributeSet&` (no
//    null form), so the default-value arm pins the same defaults through
//    generateDefaultLayoutParams() instead.
//  - null-context ctor NPE arms — the port ctors dereference the Context*
//    (obtainStyledAttributes) with no guard; a null call would segfault
//    (shared pointer-UB ledger note; no such arm exists in the android-16
//    method list).
//
// C++ port note: RadioGroup::addView(View*, int, LayoutParams*) hides the
// inherited addView overloads (C++ name hiding; Java overloads instead), so
// the CTS's 1-/2-arg addView calls go through a ViewGroup* below — same
// overload resolution as Java, still virtually dispatched into the
// RadioGroup override.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/radiogroup.h>
#include <widget/radiobutton.h>
#include <widget/linearlayout.h>
#include <widget/relativelayout.h>
#include <guienvironment.h>

using namespace cdroid;

namespace {

// The CTS's MockRadioGroup: exposes the protected hooks.
class MockRadioGroup : public RadioGroup {
public:
    using RadioGroup::RadioGroup;
    bool pokeCheckLayoutParams(const ViewGroup::LayoutParams* p) const {
        return checkLayoutParams(p);
    }
    LinearLayout::LayoutParams* pokeGenerateDefaultLayoutParams() const {
        return generateDefaultLayoutParams();
    }
    void pokeOnFinishInflate() { onFinishInflate(); }
};

// Stand-ins for the activity layout's R.id.radio_button_0..3. None collides
// with the CTS's probe ids (4, 0, -1, -3), so "none of the buttons inside
// the group has this id" holds for every check() arm below.
constexpr int RADIO_BUTTON_0 = 100;
constexpr int RADIO_BUTTON_1 = 101;
constexpr int RADIO_BUTTON_2 = 102;
constexpr int RADIO_BUTTON_3 = 103;

// The CTS's MockOnCheckedChangeListener — records (group, checkedId) pairs
// so the per-call parameter asserts can index into the fire history.
struct CheckedChangeRecorder {
    std::vector<RadioGroup*> groupParams;
    std::vector<int> checkedIdParams;

    RadioGroup::OnCheckedChangeListener listener() {
        return [this](RadioGroup& group, int checkedId) {
            groupParams.push_back(&group);
            checkedIdParams.push_back(checkedId);
        };
    }
    void reset() {
        groupParams.clear();
        checkedIdParams.clear();
    }
    void assertCalled() const {
        ASSERT_TRUE(groupParams.size() > 0);
        ASSERT_TRUE(checkedIdParams.size() > 0);
    }
    void assertNotCalled() const {
        ASSERT_TRUE(groupParams.empty());
        ASSERT_TRUE(checkedIdParams.empty());
    }
    void assertParams(int time, RadioGroup* group, int checkedId) const {
        ASSERT_EQ(group, groupParams.at(time));
        ASSERT_EQ(checkedId, checkedIdParams.at(time));
    }
};

// The CTS activity fixture's R.id.radio_button_0..3 carry text; this suite's
// buttons are created bare. The a11y readback tests below key on the
// visible-with-text accounting (getVisibleChildWithTextCount() /
// getIndexWithinVisibleButtons()), so they restore that precondition first.
void setAllButtonsText(RadioGroup* group, const std::string& text) {
    for (int i = 0; i < group->getChildCount(); i++) {
        static_cast<RadioButton*>(group->getChildAt(i))->setText(text);
    }
}

class RadioGroupCts : public testing::Test {
protected:
    RadioGroup* mRadioGroup = nullptr;

    void SetUp() override {
        mRadioGroup = new RadioGroup(&App::getInstance());
        ViewGroup* group = mRadioGroup;  // un-hide the addView overloads
        const int ids[] = {RADIO_BUTTON_0, RADIO_BUTTON_1, RADIO_BUTTON_2,
                           RADIO_BUTTON_3};
        for (int id : ids) {
            RadioButton* button = new RadioButton(&App::getInstance());
            button->setId(id);
            group->addView(button, new RadioGroup::LayoutParams(
                    ViewGroup::LayoutParams::WRAP_CONTENT,
                    ViewGroup::LayoutParams::WRAP_CONTENT));
        }
        GUIEnvironment::content()->addView(mRadioGroup, 0);
        pumpFor(100);
    }

    void TearDown() override {
        GUIEnvironment::content()->removeView(mRadioGroup);
        delete mRadioGroup;
        pumpFor(50);
    }
};

TEST_F(RadioGroupCts, Constructor) {
    RadioGroup a(&App::getInstance());
    RadioGroup b(&App::getInstance(), nullptr);
    RadioGroup c(&App::getInstance(), nullptr, 0);
    // The CTS's getAttributeSet(R.layout.radiogroup_1) arm is not portable:
    // no radiogroup layout exists in the test pak (see file header).
}

TEST_F(RadioGroupCts, SetOnHierarchyChangeListener) {
    View* addedParent = nullptr;
    View* addedChild = nullptr;
    View* removedParent = nullptr;
    View* removedChild = nullptr;
    ViewGroup::OnHierarchyChangeListener listener;
    listener.onChildViewAdded = [&](View& parent, View* child) {
        addedParent = &parent;
        addedChild = child;
    };
    listener.onChildViewRemoved = [&](View& parent, View* child) {
        removedParent = &parent;
        removedChild = child;
    };
    mRadioGroup->setOnHierarchyChangeListener(listener);

    View* button3 = mRadioGroup->findViewById(RADIO_BUTTON_3);
    ASSERT_NE(nullptr, button3);
    mRadioGroup->removeView(button3);
    ASSERT_EQ(mRadioGroup, removedParent);
    ASSERT_EQ(button3, removedChild);

    ViewGroup* group = mRadioGroup;  // un-hide the addView overloads
    group->addView(button3);
    ASSERT_EQ(mRadioGroup, addedParent);
    ASSERT_EQ(button3, addedChild);

    // Set listener to null; no exceptions in the following calls.
    mRadioGroup->setOnHierarchyChangeListener(ViewGroup::OnHierarchyChangeListener());
    mRadioGroup->removeView(button3);
    group->addView(button3);
}

TEST_F(RadioGroupCts, InternalPassThroughHierarchyChangeListener) {
    RadioButton* newButton = new RadioButton(&App::getInstance());

    ASSERT_EQ(View::NO_ID, newButton->getId());
    ViewGroup* group = mRadioGroup;  // un-hide the addView overloads
    group->addView(newButton, new RadioGroup::LayoutParams(
            RadioGroup::LayoutParams::WRAP_CONTENT,
            RadioGroup::LayoutParams::WRAP_CONTENT));
    // aapt-generated IDs have a nonzero high byte; the ID generated by
    // RadioGroup's pass-through listener must stay below that range.
    ASSERT_EQ(0, newButton->getId() & 0xFF000000);
}

TEST_F(RadioGroupCts, InternalCheckedStateTracker) {
    // The tracker is injected into the button when it is added
    // (CompoundButton#setOnCheckedChangeWidgetListener) and removed again
    // when the button leaves the group.
    RadioButton* newButton = new RadioButton(&App::getInstance());
    ViewGroup* group = mRadioGroup;  // un-hide the addView overloads
    group->addView(newButton, new RadioGroup::LayoutParams(
            RadioGroup::LayoutParams::WRAP_CONTENT,
            RadioGroup::LayoutParams::WRAP_CONTENT));
    CheckedChangeRecorder recorder;
    mRadioGroup->setOnCheckedChangeListener(recorder.listener());

    recorder.reset();
    newButton->setChecked(true);
    // the tracker informs the checked state change of the button to the group
    recorder.assertCalled();

    recorder.reset();
    newButton->setChecked(false);
    recorder.assertCalled();

    // remove the tracker from the button when the button is removed
    mRadioGroup->removeView(newButton);
    recorder.reset();
    newButton->setChecked(true);
    recorder.assertNotCalled();

    recorder.reset();
    newButton->setChecked(false);
    recorder.assertNotCalled();

    delete newButton;
}

TEST_F(RadioGroupCts, GetCheckedRadioButtonId) {
    ASSERT_EQ(-1, mRadioGroup->getCheckedRadioButtonId());

    mRadioGroup->check(RADIO_BUTTON_0);
    ASSERT_EQ(RADIO_BUTTON_0, mRadioGroup->getCheckedRadioButtonId());

    mRadioGroup->check(RADIO_BUTTON_3);
    ASSERT_EQ(RADIO_BUTTON_3, mRadioGroup->getCheckedRadioButtonId());

    // None of the buttons inside the group has one of the following ids.
    mRadioGroup->check(4);
    ASSERT_EQ(4, mRadioGroup->getCheckedRadioButtonId());

    mRadioGroup->check(-1);
    ASSERT_EQ(-1, mRadioGroup->getCheckedRadioButtonId());

    mRadioGroup->check(-3);
    ASSERT_EQ(-3, mRadioGroup->getCheckedRadioButtonId());
}

TEST_F(RadioGroupCts, ClearCheck) {
    CheckedChangeRecorder recorder;
    mRadioGroup->setOnCheckedChangeListener(recorder.listener());

    mRadioGroup->check(RADIO_BUTTON_3);
    ASSERT_EQ(RADIO_BUTTON_3, mRadioGroup->getCheckedRadioButtonId());

    recorder.reset();
    mRadioGroup->clearCheck();
    ASSERT_EQ(-1, mRadioGroup->getCheckedRadioButtonId());
    recorder.assertCalled();
    // the listener first observes the uncheck of the original button
    recorder.assertParams(0, mRadioGroup, RADIO_BUTTON_3);

    // None of the buttons inside the group has id 4.
    mRadioGroup->check(4);
    ASSERT_EQ(4, mRadioGroup->getCheckedRadioButtonId());

    recorder.reset();
    mRadioGroup->clearCheck();
    ASSERT_EQ(-1, mRadioGroup->getCheckedRadioButtonId());
    // the CTS asks why the method is called while none of the buttons was
    // checked or unchecked — AOSP clearCheck() always notifies with -1.
    recorder.assertCalled();
    recorder.assertParams(0, mRadioGroup, -1);

    mRadioGroup->check(-1);
    ASSERT_EQ(-1, mRadioGroup->getCheckedRadioButtonId());

    recorder.reset();
    mRadioGroup->clearCheck();
    ASSERT_EQ(-1, mRadioGroup->getCheckedRadioButtonId());
    recorder.assertCalled();
    recorder.assertParams(0, mRadioGroup, -1);
}

TEST_F(RadioGroupCts, Check) {
    CheckedChangeRecorder recorder;
    mRadioGroup->setOnCheckedChangeListener(recorder.listener());
    ASSERT_EQ(-1, mRadioGroup->getCheckedRadioButtonId());

    recorder.reset();
    mRadioGroup->check(RADIO_BUTTON_0);
    recorder.assertCalled();
    recorder.assertParams(0, mRadioGroup, RADIO_BUTTON_0);

    recorder.reset();
    mRadioGroup->check(RADIO_BUTTON_1);
    recorder.assertCalled();
    // uncheck the original button
    recorder.assertParams(0, mRadioGroup, RADIO_BUTTON_0);
    // check the new button
    recorder.assertParams(1, mRadioGroup, RADIO_BUTTON_1);

    recorder.reset();
    mRadioGroup->check(-1);
    recorder.assertCalled();
    // uncheck the original button
    recorder.assertParams(0, mRadioGroup, RADIO_BUTTON_1);
    recorder.assertParams(1, mRadioGroup, -1);

    // None of the buttons inside the group has one of the following ids.
    recorder.reset();
    mRadioGroup->check(-1);
    // the CTS asks why the method is called while none of the inside
    // buttons changed — AOSP check() always notifies with the new id.
    recorder.assertCalled();
    recorder.assertParams(0, mRadioGroup, -1);

    recorder.reset();
    mRadioGroup->check(4);
    recorder.assertCalled();
    recorder.assertParams(0, mRadioGroup, 4);

    // Set listener to null; no exception in the following call.
    mRadioGroup->setOnCheckedChangeListener(RadioGroup::OnCheckedChangeListener());
    mRadioGroup->check(0);
}

// Pins the freshly ported android-36 contract: the group-level listener is
// (RadioGroup&, int checkedId) and fires unconditionally from setCheckedId,
// including clearCheck()/check(-1) with NO_ID.
TEST_F(RadioGroupCts, SetOnCheckedChangeListener) {
    CheckedChangeRecorder recorder;
    mRadioGroup->setOnCheckedChangeListener(recorder.listener());

    recorder.reset();
    mRadioGroup->check(RADIO_BUTTON_0);
    recorder.assertCalled();

    // does not call the method if the button with the id is already checked
    recorder.reset();
    mRadioGroup->check(RADIO_BUTTON_0);
    recorder.assertNotCalled();

    // calls the method if none of the buttons inside the group has the id
    recorder.reset();
    mRadioGroup->check(-3);
    recorder.assertCalled();

    // does not call the method if that id is already the recorded one and
    // none of the buttons inside the group has it
    recorder.reset();
    mRadioGroup->check(-3);
    recorder.assertNotCalled();

    // always calls the method when the checked id is -1
    recorder.reset();
    mRadioGroup->clearCheck();
    recorder.assertCalled();

    recorder.reset();
    mRadioGroup->check(-1);
    recorder.assertCalled();

    // Set listener to null; no exception in the following call.
    mRadioGroup->setOnCheckedChangeListener(RadioGroup::OnCheckedChangeListener());
    mRadioGroup->check(0);
}

// The CTS's null-AttributeSet arm cannot be expressed (the port's
// generateLayoutParams takes `const AttributeSet&`), so the default values
// are pinned through generateDefaultLayoutParams() — the same defaults the
// null-attrs arm observes. The values-from-layout arm (radiogroup_1) has no
// asset in the test pak.
TEST_F(RadioGroupCts, GenerateLayoutParams) {
    MockRadioGroup wrapper(&App::getInstance());
    LinearLayout::LayoutParams* p = wrapper.pokeGenerateDefaultLayoutParams();
    ASSERT_NE(nullptr, p);
    RadioGroup::LayoutParams* layoutParams = dynamic_cast<RadioGroup::LayoutParams*>(p);
    ASSERT_NE(nullptr, layoutParams);
    // default values
    ASSERT_FLOAT_EQ(0.0f, layoutParams->weight);
    ASSERT_EQ(-1, layoutParams->gravity);
    ASSERT_EQ(0, layoutParams->leftMargin);
    ASSERT_EQ(0, layoutParams->topMargin);
    ASSERT_EQ(0, layoutParams->rightMargin);
    ASSERT_EQ(0, layoutParams->bottomMargin);
    ASSERT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, layoutParams->width);
    ASSERT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, layoutParams->height);
    delete p;
}

TEST_F(RadioGroupCts, CheckLayoutParams) {
    MockRadioGroup wrapper(&App::getInstance());

    ASSERT_FALSE(wrapper.pokeCheckLayoutParams(nullptr));

    RelativeLayout::LayoutParams relativeParams(
            ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::MATCH_PARENT);
    ASSERT_FALSE(wrapper.pokeCheckLayoutParams(&relativeParams));

    LinearLayout::LayoutParams linearParams(
            ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::MATCH_PARENT);
    ASSERT_FALSE(wrapper.pokeCheckLayoutParams(&linearParams));

    RadioGroup::LayoutParams radioParams(
            ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::MATCH_PARENT);
    ASSERT_TRUE(wrapper.pokeCheckLayoutParams(&radioParams));
}

TEST_F(RadioGroupCts, GenerateDefaultLayoutParams) {
    MockRadioGroup wrapper(&App::getInstance());
    LinearLayout::LayoutParams* p = wrapper.pokeGenerateDefaultLayoutParams();

    ASSERT_TRUE(dynamic_cast<RadioGroup::LayoutParams*>(p) != nullptr);
    ASSERT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, p->width);
    ASSERT_EQ(ViewGroup::LayoutParams::WRAP_CONTENT, p->height);
    delete p;
}

TEST_F(RadioGroupCts, OnFinishInflate) {
    MockRadioGroup* radioGroup = new MockRadioGroup(&App::getInstance());
    ViewGroup* group = radioGroup;  // un-hide the addView overloads
    const int checkId = 100;
    radioGroup->check(checkId);
    // the button is added after the check(int) call and is not checked
    // though it has exactly the checkId
    RadioButton* button = new RadioButton(&App::getInstance());
    button->setId(checkId);
    /* RadioGroup::checkLayoutParams accepts only RadioGroup::LayoutParams
       (radiogroup.cc:40) - a LinearLayout::LayoutParams converts
       caller-owned and leaks (viewgroup.cc:2003-2012). */
    group->addView(button, new RadioGroup::LayoutParams(
            RadioGroup::LayoutParams::WRAP_CONTENT,
            RadioGroup::LayoutParams::WRAP_CONTENT));
    CheckedChangeRecorder recorder;
    radioGroup->setOnCheckedChangeListener(recorder.listener());

    // check the button whose id is checkedRadioButtonId
    recorder.reset();
    ASSERT_FALSE(button->isChecked());
    radioGroup->pokeOnFinishInflate();
    ASSERT_TRUE(button->isChecked());
    recorder.assertCalled();
    ASSERT_EQ(checkId, radioGroup->getCheckedRadioButtonId());
    delete radioGroup;  // owns its children (button)

    radioGroup = new MockRadioGroup(&App::getInstance());
    group = radioGroup;
    button = new RadioButton(&App::getInstance());
    /* RadioGroup::checkLayoutParams accepts only RadioGroup::LayoutParams
       (radiogroup.cc:40) - a LinearLayout::LayoutParams converts
       caller-owned and leaks (viewgroup.cc:2003-2012). */
    group->addView(button, new RadioGroup::LayoutParams(
            RadioGroup::LayoutParams::WRAP_CONTENT,
            RadioGroup::LayoutParams::WRAP_CONTENT));
    recorder.reset();
    radioGroup->setOnCheckedChangeListener(recorder.listener());

    // nothing happens if checkedRadioButtonId is -1
    ASSERT_EQ(-1, radioGroup->getCheckedRadioButtonId());
    ASSERT_FALSE(button->isChecked());
    recorder.reset();
    radioGroup->pokeOnFinishInflate();
    recorder.assertNotCalled();
    ASSERT_EQ(-1, radioGroup->getCheckedRadioButtonId());
    ASSERT_FALSE(button->isChecked());
    delete radioGroup;
}

TEST_F(RadioGroupCts, AddView) {
    mRadioGroup->check(RADIO_BUTTON_0);
    ASSERT_EQ(RADIO_BUTTON_0, mRadioGroup->getCheckedRadioButtonId());
    ASSERT_EQ(4, mRadioGroup->getChildCount());

    const int id = RADIO_BUTTON_3 + 10;
    RadioButton* choice4 = new RadioButton(&App::getInstance());
    choice4->setText("choice4");
    choice4->setId(id);
    choice4->setChecked(true);
    mRadioGroup->addView(choice4, 4, new RadioGroup::LayoutParams(100, 200));
    ASSERT_EQ(id, mRadioGroup->getCheckedRadioButtonId());
    ASSERT_EQ(5, mRadioGroup->getChildCount());
}

// ---------------------------------------------------------------------------
// testOnInitializeAccessibilityNodeInfo_populatesCollectionInfo
// (RadioGroupTest.java:427-434). A vertical group reports its
// visible-with-text count as the collection row count, so with the CTS
// activity precondition (all four buttons carrying text) it equals
// getChildCount().
// ---------------------------------------------------------------------------
TEST_F(RadioGroupCts, OnInitializeAccessibilityNodeInfoPopulatesCollectionInfo) {
    setAllButtonsText(mRadioGroup, "choice");

    AccessibilityNodeInfo* info = AccessibilityNodeInfo::obtain();
    mRadioGroup->onInitializeAccessibilityNodeInfo(*info);

    AccessibilityNodeInfo::CollectionInfo* colInfo = info->getCollectionInfo();
    ASSERT_NE(nullptr, colInfo);
    ASSERT_EQ(mRadioGroup->getChildCount(), colInfo->getRowCount());
    info->recycle();  // pooled (sPool); also recycles the owned CollectionInfo
}

// ---------------------------------------------------------------------------
// testOnInitializeAccessibilityNodeInfo_populatesCollectionItemInfo
// (RadioGroupTest.java:438-448). A checked RadioButton inside a RadioGroup
// reports its index within the visible-with-text buttons as the row index
// and its checked state as the collection-item selection.
// ---------------------------------------------------------------------------
TEST_F(RadioGroupCts, OnInitializeAccessibilityNodeInfoPopulatesCollectionItemInfo) {
    setAllButtonsText(mRadioGroup, "choice");

    RadioButton* child = static_cast<RadioButton*>(mRadioGroup->getChildAt(1));
    child->setChecked(true);

    AccessibilityNodeInfo* info = AccessibilityNodeInfo::obtain();
    child->onInitializeAccessibilityNodeInfo(*info);

    AccessibilityNodeInfo::CollectionItemInfo* colItemInfo = info->getCollectionItemInfo();
    ASSERT_NE(nullptr, colItemInfo);
    ASSERT_EQ(1, colItemInfo->getRowIndex());
    ASSERT_TRUE(colItemInfo->isSelected());
    info->recycle();  // pooled; also recycles the owned CollectionItemInfo
}

// ---------------------------------------------------------------------------
// testOnInitializeAccessibilityNodeInfo_populatesColInfoWithInvalidCount
// (RadioGroupTest.java:452-462). Clearing every button's text empties the
// visible-with-text count, so the collection reports zero rows (AOSP calls
// this the invalid-count contract).
// ---------------------------------------------------------------------------
TEST_F(RadioGroupCts, OnInitializeAccessibilityNodeInfoPopulatesColInfoWithInvalidCount) {
    // Restore the CTS activity precondition, then clear it like the CTS does.
    setAllButtonsText(mRadioGroup, "choice");
    setAllButtonsText(mRadioGroup, "");

    AccessibilityNodeInfo* info = AccessibilityNodeInfo::obtain();
    mRadioGroup->onInitializeAccessibilityNodeInfo(*info);

    AccessibilityNodeInfo::CollectionInfo* colInfo = info->getCollectionInfo();
    ASSERT_NE(nullptr, colInfo);
    ASSERT_EQ(0, colInfo->getRowCount());
    info->recycle();
}

}  // namespace
