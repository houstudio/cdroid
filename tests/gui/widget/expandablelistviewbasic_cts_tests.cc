// AOSP CTS ExpandableListViewBasicTest port (android-16 CTS tree).
// Source: cts/tests/tests/widget/src/android/widget/cts/
//   ExpandableListViewBasicTest.java (Apache 2.0) — all 7 @Test methods
//   executable. The ExpandableListTester helpers the suite delegates to
//   (context menus, flat<->packed conversion, selected position) are ported
//   as fixture helpers (ExpandableListTester.java).
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testPreconditions .................... EXECUTABLE Preconditions
//   testExpandGroup ...................... EXECUTABLE ExpandGroup
//        (the DPAD_CENTER key-driven expansion path)
//   testCollapseGroup .................... EXECUTABLE CollapseGroup
//   testExpandedGroupMovement ............ EXECUTABLE ExpandedGroupMovement
//        (insert a collapsed group in front of the expanded one +
//        notifyDataSetChanged; the expanded state must follow the group id)
//   testContextMenus ..................... EXECUTABLE ContextMenus
//        (ExpandableListTester.testContextMenus: a PositionTester listener
//        walks every flat position — groups, their children — and checks
//        the packed position the context menu info carries)
//   testConvertionBetweenFlatAndPacked ... EXECUTABLE ConvertionBetweenFlatAndPacked
//        (tester conversion checks on groups and on an expanded group's
//        children)
//   testSelectedPosition ................. EXECUTABLE SelectedPosition
//        (tester selection checks on groups and children)
//
// CDROID mappings:
//   - The ExpandableListBasic activity (ExpandableListScenario with
//     CHILD_COUNT {4,3,2,1,0}, itemScreenSizeFactor 0.14, adapter connected
//     in onCreate) becomes a code-built ExpandableListView on the shared
//     stage's content pane: explicit FrameLayout::LayoutParams (360x300),
//     fixed 42px rows (0.14 of a 300px-tall screen), groups built with the
//     AOSP id scheme (groups 1000+, children 2000+).
//   - Scenario adapter = AOSP MyAdapter (BaseExpandableListAdapter with
//     stable ids); adapter is caller-owned (severed in TearDown).
//   - ListUtil.arrowScrollToSelectedPosition: DPAD key events through the
//     WINDOW entry (stage()->processKeyEvent), 20 presses max per call.
//   - CtsKeyEventUtil.sendKeys(DPAD_CENTER) -> the same sendKey.
//   - WidgetTestUtils.runOnMainAndDrawSync -> pumpFor after each key.
//   - The key-driven runs are NON-TOUCH (hardware-key instrumentation);
//     touch mode restored in TearDown.
//   - PositionTesterContextMenuListener -> a struct with expect* setters and
//     an empty-error-message contract.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/expandablelistview.h>
#include <widget/baseexpandablelistadapter.h>
#include <widget/textview.h>
#include <widget/framelayout.h>
#include <guienvironment.h>
#include <view/gravity.h>
#include <core/systemclock.h>

#include <string>
#include <vector>

using namespace cdroid;

namespace {

constexpr int ITEM_HEIGHT = 42;   // ~0.14 of a 300px-tall screen (the CTS factor)

// AOSP MyChild (ExpandableListScenario.java:369).
struct ScenarioChild {
    long id;
    std::string name;
};

// AOSP MyGroup (ExpandableListScenario.java:353).
struct ScenarioGroup {
    long id;
    std::string name;
    std::vector<ScenarioChild> children;
};

// AOSP's static id counters (sNextId=1000 / mNextId=2000), scoped per
// process like the AOSP class fields; only distinctness matters.
long nextGroupId() { static long sNextId = 1000; return sNextId++; }
long nextChildId() { static long sNextId = 2000; return sNextId++; }

ScenarioGroup makeGroup(int numChildren) {
    ScenarioGroup g;
    g.id = nextGroupId();
    g.name = "Group " + std::to_string(g.id);
    for (int i = 0; i < numChildren; i++) {
        ScenarioChild c;
        c.id = nextChildId();
        c.name = "Child " + std::to_string(c.id);
        g.children.push_back(c);
    }
    return g;
}

// AOSP MyAdapter (ExpandableListScenario.java:305): rows are TextViews with
// AbsListView.LayoutParams(MATCH_PARENT, height).
class ScenarioAdapter : public BaseExpandableListAdapter {
private:
    Context* mCtx;
public:
    std::vector<ScenarioGroup> mGroups;   // the activity's mGroups list

    ScenarioAdapter(Context* ctx, std::vector<ScenarioGroup> groups)
        : mCtx(ctx), mGroups(std::move(groups)) {}

    // The Object face maps to void*; nothing dereferences it.
    void* getChild(int, int) const override { return nullptr; }
    long getChildId(int groupPosition, int childPosition) const override {
        return mGroups[groupPosition].children[childPosition].id;
    }
    int getChildrenCount(int groupPosition) const override {
        return (int)mGroups[groupPosition].children.size();
    }
    View* getChildView(int groupPosition, int childPosition, bool,
            View* convertView, ViewGroup*) override {
        return row(convertView, mGroups[groupPosition].children[childPosition].name);
    }
    void* getGroup(int) const override { return nullptr; }
    int getGroupCount() const override { return (int)mGroups.size(); }
    long getGroupId(int groupPosition) const override {
        return mGroups[groupPosition].id;
    }
    View* getGroupView(int groupPosition, bool, View* convertView,
            ViewGroup*) override {
        return row(convertView, mGroups[groupPosition].name);
    }
    bool isChildSelectable(int, int) const override { return true; }
    bool hasStableIds() const override { return true; }

private:
    View* row(View* convertView, const std::string& text) {
        TextView* result = dynamic_cast<TextView*>(convertView);
        if (result == nullptr) {
            result = new TextView(mCtx);
            result->setLayoutParams(new AbsListView::LayoutParams(
                    ViewGroup::LayoutParams::MATCH_PARENT, ITEM_HEIGHT));
            result->setGravity(Gravity::CENTER_VERTICAL);
            result->setPadding(36, 0, 0, 0);
        }
        result->setText(text);
        return result;
    }
};

// AOSP PositionTesterContextMenuListener (PositionTesterContextMenuListener.java:26).
class PositionTesterContextMenuListener {
private:
    static constexpr int ADAPTER_TYPE = -1;
    int mGroupPosition = 0, mChildPosition = 0;
    int mTestType = 0;   // as returned by getPackedPositionType
    std::string mErrorMessage;   // empty = no error
public:
    void expectGroupContextMenu(int groupPosition) {
        mGroupPosition = groupPosition;
        mTestType = ExpandableListView::PACKED_POSITION_TYPE_GROUP;
    }
    void expectChildContextMenu(int groupPosition, int childPosition) {
        mGroupPosition = groupPosition;
        mChildPosition = childPosition;
        mTestType = ExpandableListView::PACKED_POSITION_TYPE_CHILD;
    }
    void expectAdapterContextMenu(int flatPosition) {
        mGroupPosition = flatPosition;
        mTestType = ADAPTER_TYPE;
    }

    void onCreateContextMenu(ContextMenu&, View&, ContextMenuInfo* menuInfo) {
        mErrorMessage.clear();
        if (mTestType == ADAPTER_TYPE) {
            auto* info = dynamic_cast<AdapterView::AdapterContextMenuInfo*>(menuInfo);
            if (info == nullptr) {
                mErrorMessage = "MenuInfo is not an AdapterContextMenuInfo";
            } else if (mGroupPosition != info->position) {
                mErrorMessage = "Wrong flat position";
            }
            return;
        }
        auto* info = dynamic_cast<
                ExpandableListView::ExpandableListContextMenuInfo*>(menuInfo);
        if (info == nullptr) {
            mErrorMessage = "MenuInfo is not an ExpandableListContextMenuInfo";
            return;
        }
        const int64_t packedPosition = info->packedPosition;
        if (mTestType != ExpandableListView::getPackedPositionType(packedPosition)) {
            mErrorMessage = "Wrong packed position type";
        } else if (mGroupPosition !=
                ExpandableListView::getPackedPositionGroup(packedPosition)) {
            mErrorMessage = "Wrong group position";
        } else if (mTestType == ExpandableListView::PACKED_POSITION_TYPE_CHILD
                && mChildPosition !=
                        ExpandableListView::getPackedPositionChild(packedPosition)) {
            mErrorMessage = "Wrong child position";
        }
    }

    const std::string& getErrorMessage() const { return mErrorMessage; }
};

class ElvBasicCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    ExpandableListView* mElv = nullptr;
    ScenarioAdapter* mAdapter = nullptr;

    void SetUp() override {
        mElv = new ExpandableListView(mCtx);
        // Explicit geometry (campaign convention; the 0-wide-pane trap).
        GUIEnvironment::content()->addView(mElv, 0,
                new FrameLayout::LayoutParams(360, 300));
        // ListScenario connects the adapter in onCreate (after createListView);
        // ExpandableListBasic's CHILD_COUNT = {4, 3, 2, 1, 0}.
        mAdapter = new ScenarioAdapter(mCtx, {makeGroup(4), makeGroup(3),
                makeGroup(2), makeGroup(1), makeGroup(0)});
        mElv->setAdapter(mAdapter);
        pumpFor(150);   // first fill
        /* The key-driven CTS runs NON-TOUCH (hardware-key instrumentation
         * leaves touch mode for the whole class); the list takes focus so
         * the window key route reaches it. */
        mElv->requestFocus();
        GUIEnvironment::stage()->ensureTouchMode(false);
        pumpFor(50);
    }

    void TearDown() override {
        mElv->setAdapter((ExpandableListAdapter*)nullptr);   // sever (delete connector)
        GUIEnvironment::stage()->ensureTouchMode(true);
        GUIEnvironment::content()->removeView(mElv);
        delete mElv;
        delete mAdapter;   // caller-owned adapter
        mElv = nullptr;
        mAdapter = nullptr;
        pumpFor(50);
    }

    // AOSP sendKeyDownUpSync / CtsKeyEventUtil.sendKeys: a DOWN+UP KeyEvent
    // pair through the WINDOW's key entry (the whole dispatch stack runs);
    // the trailing pump is the runOnMainAndDrawSync equivalent.
    void sendKey(int keyCode) {
        const nsecs_t now = SystemClock::uptimeMillis();
        KeyEvent* down = KeyEvent::obtain(now, now, KeyEvent::ACTION_DOWN,
                keyCode, 0, 0, 0, 0, 0, InputDevice::SOURCE_KEYBOARD);
        GUIEnvironment::stage()->processKeyEvent(*down);
        down->recycle();
        KeyEvent* up = KeyEvent::obtain(now, now + 10, KeyEvent::ACTION_UP,
                keyCode, 0, 0, 0, 0, 0, InputDevice::SOURCE_KEYBOARD);
        GUIEnvironment::stage()->processKeyEvent(*up);
        up->recycle();
        pumpFor(80);
    }

    void sendCenterKey() { sendKey(KeyEvent::KEYCODE_DPAD_CENTER); }

    // AOSP ListUtil.arrowScrollToSelectedPosition: arrow (up or down as
    // appropriate) to the desired position; 20 presses max.
    void arrowScrollToSelectedPosition(int desiredPos) {
        const bool down = desiredPos > mElv->getSelectedItemPosition();
        int maxPresses = 20;
        if (down) {
            while (mElv->getSelectedItemPosition() < desiredPos && --maxPresses > 0) {
                sendKey(KeyEvent::KEYCODE_DPAD_DOWN);
            }
        } else {
            while (mElv->getSelectedItemPosition() > desiredPos && --maxPresses > 0) {
                sendKey(KeyEvent::KEYCODE_DPAD_UP);
            }
        }
        // AOSP throws IllegalStateException; the port maps it to an assert.
        ASSERT_EQ(desiredPos, mElv->getSelectedItemPosition())
                << "couldn't get to item within 20 presses";
    }

    // AOSP ExpandableListScenario.findGroupWithNumChildren.
    int findGroupWithNumChildren(int numChildren, bool atLeastOneChild) {
        if (mAdapter == nullptr) return -1;
        for (int i = mAdapter->getGroupCount() - 1; i >= 0; i--) {
            const int curNumChildren = mAdapter->getChildrenCount(i);
            if (numChildren == curNumChildren || (atLeastOneChild && curNumChildren > 0)) {
                return i;
            }
        }
        return -1;
    }

    // AOSP ExpandableListViewBasicTest.expandGroup(numChildren, atLeastOneChild):
    // find the group, arrow to it, expand it with DPAD_CENTER.
    int expandGroupWithKeys(int numChildren, bool atLeastOneChild) {
        const int groupPos = findGroupWithNumChildren(numChildren, atLeastOneChild);
        if (groupPos < 0) {   // AOSP: assertTrue("Could not find group to expand")
            ADD_FAILURE() << "Could not find group to expand";
            return -1;
        }
        EXPECT_FALSE(mElv->isGroupExpanded(groupPos)) << "Group is already expanded";

        arrowScrollToSelectedPosition(groupPos);
        pumpFor(50);   // draw sync before the key
        sendCenterKey();

        EXPECT_TRUE(mElv->isGroupExpanded(groupPos)) << "Group did not expand";
        return groupPos;
    }

    // AOSP ExpandableListTester.expandGroup(groupIndex, flatPosition).
    bool expandGroupAt(int groupIndex, int flatPosition) {
        if (mElv->isGroupExpanded(groupIndex)) {
            ADD_FAILURE() << "Group is already expanded";
            return false;
        }
        arrowScrollToSelectedPosition(flatPosition);
        pumpFor(50);
        sendCenterKey();
        if (!mElv->isGroupExpanded(groupIndex)) {
            ADD_FAILURE() << "Group did not expand " << groupIndex;
            return false;
        }
        return true;
    }

    // AOSP ExpandableListTester.expandAGroup.
    int expandAGroup() {
        const int groupIndex = 2;
        const int headerCount = mElv->getHeaderViewsCount();
        if (groupIndex >= mAdapter->getGroupCount()) {   // AOSP: assertTrue("Not enough groups")
            ADD_FAILURE() << "Not enough groups";
            return -1;
        }
        if (!expandGroupAt(groupIndex, groupIndex + headerCount)) return -1;
        return groupIndex;
    }

    // AOSP ExpandableListTester.testContextMenus (headers 0, footers 0 in
    // this scenario).
    void contextMenus() {
        PositionTesterContextMenuListener menuListener;
        mElv->setOnCreateContextMenuListener(
                [&menuListener](ContextMenu& menu, View& v, ContextMenuInfo* info) {
            menuListener.onCreateContextMenu(menu, v, info);
        });

        int index = 0;

        // Scrolling on header elements should trigger an AdapterContextMenu
        for (int i = 0; i < mElv->getHeaderViewsCount(); i++) {
            menuListener.expectAdapterContextMenu(i);
            // Make sure the group is visible so that getChild finds it
            arrowScrollToSelectedPosition(index);
            View* headerChild = mElv->getChildAt(index - mElv->getFirstVisiblePosition());
            ASSERT_NE(nullptr, headerChild);
            mElv->showContextMenuForChild(headerChild);
            EXPECT_TRUE(menuListener.getErrorMessage().empty())
                    << menuListener.getErrorMessage();
            index++;
        }

        const int groupCount = mAdapter->getGroupCount();
        for (int groupIndex = 0; groupIndex < groupCount; groupIndex++) {
            // Expand group
            ASSERT_TRUE(expandGroupAt(groupIndex, index));

            // Check group index in context menu
            menuListener.expectGroupContextMenu(groupIndex);
            // Make sure the group is visible so that getChild finds it
            arrowScrollToSelectedPosition(index);
            View* groupChild = mElv->getChildAt(index - mElv->getFirstVisiblePosition());
            ASSERT_NE(nullptr, groupChild);
            mElv->showContextMenuForChild(groupChild);
            EXPECT_TRUE(menuListener.getErrorMessage().empty())
                    << menuListener.getErrorMessage();
            index++;

            const int childrenCount = mAdapter->getChildrenCount(groupIndex);
            for (int childIndex = 0; childIndex < childrenCount; childIndex++) {
                // Check child index in context menu
                const int curIndex = index;
                arrowScrollToSelectedPosition(index);
                menuListener.expectChildContextMenu(groupIndex, childIndex);
                View* child = mElv->getChildAt(curIndex - mElv->getFirstVisiblePosition());
                ASSERT_NE(nullptr, child);
                mElv->showContextMenuForChild(child);
                EXPECT_TRUE(menuListener.getErrorMessage().empty())
                        << menuListener.getErrorMessage();
                index++;
            }
        }

        // Scrolling on footer elements should trigger an AdapterContextMenu
        for (int i = 0; i < mElv->getFooterViewsCount(); i++) {
            menuListener.expectAdapterContextMenu(index);
            arrowScrollToSelectedPosition(index);
            View* footerChild = mElv->getChildAt(index - mElv->getFirstVisiblePosition());
            ASSERT_NE(nullptr, footerChild);
            mElv->showContextMenuForChild(footerChild);
            EXPECT_TRUE(menuListener.getErrorMessage().empty())
                    << menuListener.getErrorMessage();
            index++;
        }

        // Cleanup: remove the listener we added.
        mElv->setOnCreateContextMenuListener(nullptr);
    }

    // AOSP ExpandableListTester.testConversionBetweenFlatAndPackedOnGroups
    // (assumes NO group is expanded when called).
    void conversionBetweenFlatAndPackedOnGroups() {
        const int headerCount = mElv->getHeaderViewsCount();

        for (int i = 0; i < headerCount; i++) {
            EXPECT_EQ(ExpandableListView::PACKED_POSITION_VALUE_NULL,
                    mElv->getExpandableListPosition(i)) << "Non NULL position for header item";
        }

        // Test all (non expanded) groups
        const int groupCount = mAdapter->getGroupCount();
        for (int groupIndex = 0; groupIndex < groupCount; groupIndex++) {
            const int expectedFlatPosition = headerCount + groupIndex;
            const int64_t packedPositionForGroup =
                    ExpandableListView::getPackedPositionForGroup(groupIndex);
            EXPECT_EQ(packedPositionForGroup,
                    mElv->getExpandableListPosition(expectedFlatPosition))
                    << "Group not found at flat position " << expectedFlatPosition;

            EXPECT_EQ(expectedFlatPosition,
                    mElv->getFlatListPosition(packedPositionForGroup))
                    << "Wrong flat position for group " << groupIndex;
        }

        for (int i = 0; i < mElv->getFooterViewsCount(); i++) {
            EXPECT_EQ(ExpandableListView::PACKED_POSITION_VALUE_NULL,
                    mElv->getExpandableListPosition(headerCount + groupCount + i))
                    << "Non NULL position for header item";
        }
    }

    // AOSP ExpandableListTester.testConversionBetweenFlatAndPackedOnChildren
    // (assumes NO group is expanded when called).
    void conversionBetweenFlatAndPackedOnChildren() {
        const int headerCount = mElv->getHeaderViewsCount();
        const int groupIndex = expandAGroup();

        const int childrenCount = mAdapter->getChildrenCount(groupIndex);
        for (int childIndex = 0; childIndex < childrenCount; childIndex++) {
            const int expectedFlatPosition = headerCount + groupIndex + 1 + childIndex;
            const int64_t childPos =
                    ExpandableListView::getPackedPositionForChild(groupIndex, childIndex);

            EXPECT_EQ(childPos, mElv->getExpandableListPosition(expectedFlatPosition))
                    << "Wrong flat position for child ";

            EXPECT_EQ(expectedFlatPosition, mElv->getFlatListPosition(childPos))
                    << "Wrong flat position for child ";
        }
    }

    // AOSP ExpandableListTester.testSelectedPositionOnGroups (assumes NO
    // group is expanded when called).
    void selectedPositionOnGroups() {
        int index = 0;

        // Scrolling on header elements should not give a valid selected position.
        for (int i = 0; i < mElv->getHeaderViewsCount(); i++) {
            arrowScrollToSelectedPosition(index);
            EXPECT_EQ(ExpandableListView::PACKED_POSITION_VALUE_NULL,
                    mElv->getSelectedPosition()) << "Header item is selected";
            index++;
        }

        // Check selection on group items
        const int groupCount = mAdapter->getGroupCount();
        for (int groupIndex = 0; groupIndex < groupCount; groupIndex++) {
            arrowScrollToSelectedPosition(index);
            EXPECT_EQ(ExpandableListView::getPackedPositionForGroup(groupIndex),
                    mElv->getSelectedPosition()) << "Group item is not selected";
            index++;
        }

        // Scrolling on footer elements should not give a valid selected position.
        for (int i = 0; i < mElv->getFooterViewsCount(); i++) {
            arrowScrollToSelectedPosition(index);
            EXPECT_EQ(ExpandableListView::PACKED_POSITION_VALUE_NULL,
                    mElv->getSelectedPosition()) << "Footer item is selected";
            index++;
        }
    }

    // AOSP ExpandableListTester.testSelectedPositionOnChildren (assumes NO
    // group is expanded when called).
    void selectedPositionOnChildren() {
        const int headerCount = mElv->getHeaderViewsCount();
        const int groupIndex = expandAGroup();

        const int childrenCount = mAdapter->getChildrenCount(groupIndex);
        for (int childIndex = 0; childIndex < childrenCount; childIndex++) {
            const int childFlatPosition = headerCount + groupIndex + 1 + childIndex;
            arrowScrollToSelectedPosition(childFlatPosition);
            EXPECT_EQ(ExpandableListView::getPackedPositionForChild(groupIndex, childIndex),
                    mElv->getSelectedPosition()) << "Group item is not selected";
        }
    }
};

}  // namespace

// CTS testPreconditions.
TEST_F(ElvBasicCts, Preconditions) {
    EXPECT_NE(nullptr, mElv);
    EXPECT_NE(nullptr, mAdapter);
}

// CTS testExpandGroup: the DPAD_CENTER key-driven expansion of a group with
// at least one child ({4,3,2,1,0} -> group 3).
TEST_F(ElvBasicCts, ExpandGroup) {
    expandGroupWithKeys(-1, true);
}

// CTS testCollapseGroup: a second DPAD_CENTER collapses the group again.
TEST_F(ElvBasicCts, CollapseGroup) {
    const int groupPos = expandGroupWithKeys(-1, true);

    sendCenterKey();

    EXPECT_FALSE(mElv->isGroupExpanded(groupPos)) << "Group did not collapse";
}

// CTS testExpandedGroupMovement: expanding group 0, then inserting a
// collapsed group in front of it + notifyDataSetChanged — the expanded
// state must follow the group (stable ids), not the position.
TEST_F(ElvBasicCts, ExpandedGroupMovement) {
    // Expand the first group
    arrowScrollToSelectedPosition(0);
    sendCenterKey();

    // Ensure it expanded
    EXPECT_TRUE(mElv->isGroupExpanded(0)) << "Group did not expand";

    // Insert a collapsed group in front of the one just expanded
    // (AOSP: mGroups.add(0, new MyGroup(1)))
    mAdapter->mGroups.insert(mAdapter->mGroups.begin(), makeGroup(1));

    // Notify data change (the adapter IS a BaseExpandableListAdapter).
    mAdapter->notifyDataSetChanged();
    pumpFor(150);

    // Make sure the right group is expanded
    EXPECT_TRUE(mElv->isGroupExpanded(1))
            << "The expanded state didn't stay with the proper group";
    EXPECT_FALSE(mElv->isGroupExpanded(0))
            << "The expanded state was given to the inserted group";
}

// CTS testContextMenus (ExpandableListTester.testContextMenus).
TEST_F(ElvBasicCts, ContextMenus) {
    contextMenus();
}

// CTS testConvertionBetweenFlatAndPacked (tester group + children checks).
TEST_F(ElvBasicCts, ConvertionBetweenFlatAndPacked) {
    conversionBetweenFlatAndPackedOnGroups();
    conversionBetweenFlatAndPackedOnChildren();
}

// CTS testSelectedPosition (tester group + children checks).
TEST_F(ElvBasicCts, SelectedPosition) {
    selectedPositionOnGroups();
    selectedPositionOnChildren();
}
