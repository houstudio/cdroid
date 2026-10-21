// AOSP CTS ExpandableListViewWithHeadersTest port (android-16 CTS tree).
// Source: cts/tests/tests/widget/src/android/widget/cts/
//   ExpandableListViewWithHeadersTest.java (Apache 2.0) — all 6 @Test
//   methods executable (the @LargeTest testExpandOnFirstGroup included).
//   The ExpandableListTester helpers the suite delegates to are ported as
//   fixture helpers (ExpandableListTester.java).
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testPreconditions .................... EXECUTABLE Preconditions
//   testExpandOnFirstPosition ............ EXECUTABLE ExpandOnFirstPosition
//        (CENTER on a header position must NOT expand group 0 —
//        ExpandableListView.performItemClick's header branch)
//   testExpandOnFirstGroup ............... EXECUTABLE ExpandOnFirstGroup
//        (arrow to headerCount, CENTER expands group 0)
//   testContextMenus ..................... EXECUTABLE ContextMenus
//        (headers/footers expect AdapterContextMenuInfo, groups/children
//        expect ExpandableListContextMenuInfo — the full walk)
//   testConvertionBetweenFlatAndPacked ... EXECUTABLE ConvertionBetweenFlatAndPacked
//   testSelectedPosition ................. EXECUTABLE SelectedPosition
//
// CDROID mappings (same family as expandablelistviewbasic_cts_tests.cc):
//   - The ExpandableListWithHeaders activity (CHILD_COUNT {1,4,3,2,6},
//     HEADER_FOOTER_COUNT 12, setItemsCanFocus(true), adapter connected
//     AFTER the header/footer views) becomes a code-built ExpandableListView
//     on the shared stage's content pane: 12 Button headers + 12 Button
//     footers added before setAdapter (the ListView wraps the connector in
//     its HeaderViewListAdapter), fixed 42px rows (the 0.14 screen factor).
//   - Header/footer buttons are LIST-OWNED once added (the
//     ~ViewGroup/teardown frees them; the test never deletes them).
//   - ListUtil.arrowScrollToSelectedPosition / CtsKeyEventUtil.sendKeys /
//     runOnMainAndDrawSync -> key pairs through stage()->processKeyEvent +
//     pumpFor; NON-TOUCH runs, restored in TearDown.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/expandablelistview.h>
#include <widget/baseexpandablelistadapter.h>
#include <widget/textview.h>
#include <widget/button.h>
#include <widget/framelayout.h>
#include <guienvironment.h>
#include <view/gravity.h>
#include <core/systemclock.h>

#include <string>
#include <vector>

using namespace cdroid;

namespace {

constexpr int ITEM_HEIGHT = 42;        // ~0.14 of a 300px-tall screen
constexpr int HEADER_FOOTER_COUNT = 12;

// AOSP MyChild / MyGroup (ExpandableListScenario).
struct ScenarioChild {
    long id;
    std::string name;
};
struct ScenarioGroup {
    long id;
    std::string name;
    std::vector<ScenarioChild> children;
};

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

// AOSP MyAdapter.
class ScenarioAdapter : public BaseExpandableListAdapter {
private:
    Context* mCtx;
public:
    std::vector<ScenarioGroup> mGroups;

    ScenarioAdapter(Context* ctx, std::vector<ScenarioGroup> groups)
        : mCtx(ctx), mGroups(std::move(groups)) {}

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

// AOSP PositionTesterContextMenuListener.
class PositionTesterContextMenuListener {
private:
    static constexpr int ADAPTER_TYPE = -1;
    int mGroupPosition = 0, mChildPosition = 0;
    int mTestType = 0;
    std::string mErrorMessage;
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

class ElvWithHeadersCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    ExpandableListView* mElv = nullptr;
    int mPanelFocusability = ViewGroup::FOCUS_AFTER_DESCENDANTS;
    ScenarioAdapter* mAdapter = nullptr;

    void SetUp() override {
        /* Stage parity (the InitialFocusCts idiom): the shared stage's
         * results pane is focusable and sits ahead of the content pane -
         * key-driven selection walks stall against it in the shared-order
         * run (in long order the stall outlives the 60s harness watchdog:
         * every full-batch run since the ELV commit died here). Block the
         * pane for the suite's duration, restore in TearDown. */
        /* -ci mode: panel() is nullptr (no results pane) - nothing to block. */
        if (GUIEnvironment::panel() != nullptr) {
            mPanelFocusability = GUIEnvironment::panel()->getDescendantFocusability();
            GUIEnvironment::panel()->setDescendantFocusability(
                    ViewGroup::FOCUS_BLOCK_DESCENDANTS);
        }
        mElv = new ExpandableListView(mCtx);
        GUIEnvironment::content()->addView(mElv, 0,
                new FrameLayout::LayoutParams(360, 300));
        // AOSP ExpandableListWithHeaders.onCreate: itemsCanFocus, then the
        // header/footer views, then the adapter (AFTER headers and footers).
        mElv->setItemsCanFocus(true);
        for (int i = 0; i < HEADER_FOOTER_COUNT; i++) {
            Button* header = new Button(mCtx);
            header->setText("Header View");
            mElv->addHeaderView(header);
        }
        for (int i = 0; i < HEADER_FOOTER_COUNT; i++) {
            Button* footer = new Button(mCtx);
            footer->setText("Footer View");
            mElv->addFooterView(footer);
        }
        // Set adapter here AFTER we set header and footer views
        // (CHILD_COUNT = {1, 4, 3, 2, 6}).
        mAdapter = new ScenarioAdapter(mCtx, {makeGroup(1), makeGroup(4),
                makeGroup(3), makeGroup(2), makeGroup(6)});
        mElv->setAdapter(mAdapter);
        pumpFor(200);   // first fill with the header wrap
        // NON-TOUCH (hardware-key instrumentation); the list takes focus so
        // the window key route reaches it (the row TextViews are not
        // focusable, so itemsCanFocus does not steal the focus chain).
        mElv->requestFocus();
        GUIEnvironment::stage()->ensureTouchMode(false);
        pumpFor(50);
    }

    void TearDown() override {
        if (GUIEnvironment::panel() != nullptr)   // -ci: nothing was blocked
            GUIEnvironment::panel()->setDescendantFocusability(mPanelFocusability);
        mElv->setAdapter((ExpandableListAdapter*)nullptr);   // sever (header wrap + connector)
        GUIEnvironment::stage()->ensureTouchMode(true);
        GUIEnvironment::content()->removeView(mElv);
        delete mElv;   // frees the still-registered header/footer buttons
        delete mAdapter;
        mElv = nullptr;
        mAdapter = nullptr;
        pumpFor(50);
    }

    // AOSP getNumOfHeadersAndFooters.
    int getNumOfHeadersAndFooters() const { return HEADER_FOOTER_COUNT; }

    // CtsKeyEventUtil.sendKeys / sendKeyDownUpSync: a DOWN+UP pair through
    // the WINDOW key entry + the draw-sync pump.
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

    // AOSP ListUtil.arrowScrollToSelectedPosition (20 presses max).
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
        ASSERT_EQ(desiredPos, mElv->getSelectedItemPosition())
                << "couldn't get to item within 20 presses";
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

    // AOSP ExpandableListTester.testContextMenus (the full walk: headers,
    // groups, their children, footers).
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
            arrowScrollToSelectedPosition(index);
            View* groupChild = mElv->getChildAt(index - mElv->getFirstVisiblePosition());
            ASSERT_NE(nullptr, groupChild);
            mElv->showContextMenuForChild(groupChild);
            EXPECT_TRUE(menuListener.getErrorMessage().empty())
                    << menuListener.getErrorMessage();
            index++;

            const int childrenCount = mAdapter->getChildrenCount(groupIndex);
            for (int childIndex = 0; childIndex < childrenCount; childIndex++) {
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

    // AOSP ExpandableListTester.testConversionBetweenFlatAndPackedOnGroups.
    void conversionBetweenFlatAndPackedOnGroups() {
        const int headerCount = mElv->getHeaderViewsCount();

        for (int i = 0; i < headerCount; i++) {
            EXPECT_EQ(ExpandableListView::PACKED_POSITION_VALUE_NULL,
                    mElv->getExpandableListPosition(i)) << "Non NULL position for header item";
        }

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

    // AOSP ExpandableListTester.testConversionBetweenFlatAndPackedOnChildren.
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

    // AOSP ExpandableListTester.testSelectedPositionOnGroups.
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

    // AOSP ExpandableListTester.testSelectedPositionOnChildren.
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
TEST_F(ElvWithHeadersCts, Preconditions) {
    EXPECT_NE(nullptr, mElv);
}

// CTS testExpandOnFirstPosition: the first flat position is a header, and
// hence the first group should NOT have expanded.
TEST_F(ElvWithHeadersCts, ExpandOnFirstPosition) {
    arrowScrollToSelectedPosition(0);
    pumpFor(50);   // draw sync

    sendCenterKey();

    EXPECT_FALSE(mElv->isGroupExpanded(0));
}

// CTS testExpandOnFirstGroup (@LargeTest: 12 arrow presses to cross the
// headers): CENTER on the first group position expands group 0.
TEST_F(ElvWithHeadersCts, ExpandOnFirstGroup) {
    arrowScrollToSelectedPosition(getNumOfHeadersAndFooters());
    pumpFor(50);

    sendCenterKey();

    EXPECT_TRUE(mElv->isGroupExpanded(0));
}

// CTS testContextMenus (ExpandableListTester.testContextMenus).
TEST_F(ElvWithHeadersCts, ContextMenus) {
    contextMenus();
}

// CTS testConvertionBetweenFlatAndPacked.
TEST_F(ElvWithHeadersCts, ConvertionBetweenFlatAndPacked) {
    conversionBetweenFlatAndPackedOnGroups();
    conversionBetweenFlatAndPackedOnChildren();
}

// CTS testSelectedPosition.
TEST_F(ElvWithHeadersCts, SelectedPosition) {
    selectedPositionOnGroups();
    selectedPositionOnChildren();
}
