// AOSP CTS ExpandableListViewTest port (android-16 CTS tree).
// Source: cts/tests/tests/widget/src/android/widget/cts/
//   ExpandableListViewTest.java (Apache 2.0) — all 37 @Test methods mapped:
//   33 executable + 4 DISABLED whole-method cases + 3 DISABLED split arms.
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor ...................... EXECUTABLE Constructor
//        (the 3 ctor faces the port has; the 4-arg defStyleRes/style arms
//        and the two XML-parser arms are not portable — no such ctor, no
//        parser-built AttributeSets — coverage rides the null-attrs arms)
//   testConstructorWithNullContext1 ...... ConstructorWithNullContext1
//   testConstructorWithNullContext2 ...... ConstructorWithNullContext2
//   testConstructorWithNullContext3 ...... ConstructorWithNullContext3
//        (AOSP expects NPE; the port's ctor chain derefs the raw Context
//        pointer — pointer UB, not an exception; same ledger entry as the
//        ListView suite's null-context trio)
//   testSetChildDivider ................. EXECUTABLE SetChildDivider
//        (the scenery bitmap maps to a ColorDrawable)
//   testSetAdapterOfWrongType ........... EXECUTABLE SetAdapterOfWrongType
//        (RuntimeException -> std::runtime_error, thrown verbatim by the port)
//   testGetAdapter ...................... EXECUTABLE GetAdapter
//   testAccessExpandableListAdapter ..... EXECUTABLE AccessExpandableListAdapter
//   testPerformItemClick ................ EXECUTABLE PerformItemClick
//        (AOSP passes a null view; the port's face is View& — a detached
//        TextView stands in, the established adapterview-suite idiom)
//   testSetOnItemClickListener .......... EXECUTABLE SetOnItemClickListener
//        (assertSame maps to the function-pointer target compare)
//   testOnInitializeAccessibilityNodeInfoForItem
//        ................................. EXECUTABLE OnInitializeAccessibilityNodeInfoForItem
//   testSendClickAccessibilityEvent ...... SendClickAccessibilityEvent
//        (framework gap: android-36 AdapterView.performItemClick sends
//        TYPE_VIEW_CLICKED for ANY non-null view, listener-gated only for
//        the click itself; the port notifies accessibility INSIDE the
//        listener branch, so the listener-less click of this case sends no
//        event — evidence in the case body)
//   testExpandGroup ...................... EXECUTABLE ExpandGroup
//        + split arm ExpandGroupNullAdapter (setAdapter(null)+
//        expandGroup: AOSP throws NPE; the port derefs the null connector —
//        UB, not an exception)
//   testExpandGroupSmooth ................ EXECUTABLE ExpandGroupSmooth
//        (runOnMainAndDrawSync -> pumpFor; the smooth-scroll arm runs on the
//        attached fixture list)
//        + split arm ExpandGroupSmoothNullAdapter (same NPE arm)
//   testCollapseGroup .................... EXECUTABLE CollapseGroup
//        + split arm CollapseGroupNullAdapter (same NPE arm)
//   testSetOnGroupClickListener .......... EXECUTABLE SetOnGroupClickListener
//   testSetOnChildClickListener .......... EXECUTABLE SetOnChildClickListener
//   testGetExpandableListPosition ........ EXECUTABLE GetExpandableListPosition
//   testGetFlatListPosition .............. EXECUTABLE GetFlatListPosition
//        (the tolerated NPE for PACKED_POSITION_VALUE_NULL maps to the
//        port's explicit std::runtime_error)
//   testGetSelectedPosition .............. EXECUTABLE GetSelectedPosition
//   testGetSelectedId .................... EXECUTABLE GetSelectedId
//   testSetSelectedGroup ................. EXECUTABLE SetSelectedGroup
//   testSetSelectedChild ................. EXECUTABLE SetSelectedChild
//   testIsGroupExpanded .................. EXECUTABLE IsGroupExpanded
//   testGetPackedPositionType ............ EXECUTABLE GetPackedPositionType
//   testGetPackedPositionGroup ........... EXECUTABLE GetPackedPositionGroup
//   testGetPackedPositionChild ........... EXECUTABLE GetPackedPositionChild
//   testGetPackedPositionForChild ........ EXECUTABLE GetPackedPositionForChild
//   testGetPackedPositionForGroup ........ EXECUTABLE GetPackedPositionForGroup
//   testSetChildIndicator ................ EXECUTABLE SetChildIndicator
//   testSetChildIndicatorBounds .......... EXECUTABLE SetChildIndicatorBounds
//   testSetChildIndicatorBoundsRelative .. EXECUTABLE SetChildIndicatorBoundsRelative
//   testSetGroupIndicator ................ EXECUTABLE SetGroupIndicator
//        (new BitmapDrawable() -> a ColorDrawable stand-in; ownership: the
//        view takes over, AOSP GC)
//   testSetIndicatorBounds ............... EXECUTABLE SetIndicatorBounds
//   testSetIndicatorBoundsRelative ....... EXECUTABLE SetIndicatorBoundsRelative
//   testOnSaveInstanceState .............. EXECUTABLE OnSaveInstanceState
//        (the Parcelable is caller-owned here — delete after use)
//   testDispatchDraw ..................... EXECUTABLE DispatchDraw
//        (MockExpandableListView exposes the protected face; AOSP's bare
//        Canvas() maps to a small offscreen Canvas)
//
// CDROID mappings:
//   - The ExpandableList activity fixture is a code-built ExpandableListView
//     on the shared stage's content pane (explicit FrameLayout::LayoutParams;
//     pumpFor(80) before focus, campaign convention). The activity's adapter
//     is null (ExpandableList.createAdapter returns null) — the fixture
//     starts adapter-less too; cases attach the fixture-owned Mock.
//   - MockExpandableListAdapter is a fixture FIELD (AOSP: per-test inner
//     class): TearDown's sever (setAdapter(nullptr)) must unregister the
//     connector's observer from a still-alive adapter even when a case
//     aborts mid-flight.
//   - Mockito recorders -> counter/last-value captures.
//   - Packed positions ride int64_t everywhere (AOSP long).
//   - The key-driven arms (none in this suite) would go through
//     stage()->processKeyEvent; this suite is direct-call only.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <widget/expandablelistview.h>
#include <widget/expandablelistadapter.h>
#include <widget/adapter.h>
#include <widget/textview.h>
#include <widget/framelayout.h>
#include <widget/internal_R.h>
#include <guienvironment.h>
#include <view/accessibility/accessibilityevent.h>
#include <view/accessibility/accessibilitynodeinfo.h>
#include <core/systemclock.h>

#include <atomic>

using namespace cdroid;

namespace {

// AOSP MockExpandableListAdapter (ExpandableListViewTest.java:595): 1 group,
// 1 child, stable ids, empty observer registration (the raw-interface mock).
// Rows are code-built TextViews (the XML layouts map to code-built views).
class MockExpandableListAdapter : public ExpandableListAdapter {
private:
    Context* mCtx;
public:
    explicit MockExpandableListAdapter(Context* ctx) : mCtx(ctx) {}

    // AOSP's mock leaves these EMPTY (ExpandableListViewTest.java:602-607).
    void registerDataSetObserver(const DataSetObserver&) override {}
    void unregisterDataSetObserver(const DataSetObserver&) override {}

    int getGroupCount() const override { return 1; }

    int getChildrenCount(int groupPosition) const override {
        return groupPosition == 0 ? 1 : 0;
    }

    // The Object face maps to void*; nothing in this suite dereferences it.
    void* getGroup(int groupPosition) const override {
        return groupPosition == 0 ? (void*)"Data" : nullptr;
    }
    void* getChild(int groupPosition, int childPosition) const override {
        return (groupPosition == 0 && childPosition == 0)
                ? (void*)"child data" : nullptr;
    }

    long getGroupId(int) const override { return 0; }
    long getChildId(int, int) const override { return 0; }
    bool hasStableIds() const override { return true; }

    View* getGroupView(int groupPosition, bool, View* convertView,
            ViewGroup*) override {
        TextView* result = dynamic_cast<TextView*>(convertView);
        if (result == nullptr) {
            result = new TextView(mCtx);
            result->setLayoutParams(new AbsListView::LayoutParams(
                    ViewGroup::LayoutParams::MATCH_PARENT,
                    ViewGroup::LayoutParams::WRAP_CONTENT));
        }
        result->setText("Group " + std::to_string(groupPosition));
        return result;
    }

    View* getChildView(int groupPosition, int childPosition, bool,
            View* convertView, ViewGroup*) override {
        TextView* result = dynamic_cast<TextView*>(convertView);
        if (result == nullptr) {
            result = new TextView(mCtx);
            result->setLayoutParams(new AbsListView::LayoutParams(
                    ViewGroup::LayoutParams::MATCH_PARENT,
                    ViewGroup::LayoutParams::WRAP_CONTENT));
        }
        result->setText("Child " + std::to_string(childPosition));
        return result;
    }

    bool isChildSelectable(int, int) const override { return true; }
    bool areAllItemsEnabled() const override { return true; }
    bool isEmpty() const override { return true; }
    void onGroupExpanded(int) override {}
    void onGroupCollapsed(int) override {}
    long getCombinedChildId(long, long) const override { return 0; }
    long getCombinedGroupId(long) const override { return 0; }
};

// AOSP MockExpandableListView (ExpandableListViewTest.java:698): exposes the
// protected dispatchDraw.
class MockExpandableListView : public ExpandableListView {
public:
    using ExpandableListView::ExpandableListView;
    using ExpandableListView::dispatchDraw;
};

// AOSP's Mockito mock(View) verified for sendAccessibilityEvent: a counting
// subclass stands in (the event goes through the virtual face).
class CountingAccessibilityView : public View {
public:
    int clickedEvents = 0;
    explicit CountingAccessibilityView(Context* ctx) : View(ctx) {}
    void sendAccessibilityEvent(int eventType) override {
        if (eventType == AccessibilityEvent::TYPE_VIEW_CLICKED) clickedEvents++;
    }
};

// Function-pointer listeners: the only std::function target that compares
// (the actv-suite identity idiom).
static std::atomic<int> gItemClicks{0};
static void itemClickStatic(AdapterView&, View&, int, long) { gItemClicks++; }
using ItemFn = void(*)(AdapterView&, View&, int, long);

static bool hasAction(AccessibilityNodeInfo& info,
        AccessibilityNodeInfo::AccessibilityAction* action) {
    for (AccessibilityNodeInfo::AccessibilityAction* a : info.getActionList()) {
        if (a == action) return true;
    }
    return false;
}

class ExpandableListViewCts : public testing::Test {
protected:
    Context* mCtx = &App::getInstance();
    ExpandableListView* mElv = nullptr;
    // Fixture field (AOSP per-test inner-class instance): outlives
    // TearDown's sever, so the connector's observer unregister is safe even
    // when a case aborts mid-flight.
    MockExpandableListAdapter mAdapter{mCtx};

    void SetUp() override {
        mElv = new ExpandableListView(mCtx);
        /* Explicit geometry (campaign convention): a bare addView on the
         * 0-wide shared pane lays the list out 0x0 — no children ever
         * materialize and mItemCount stays 0, breaking every
         * isHeaderOrFooterPosition-based assertion below. */
        GUIEnvironment::content()->addView(mElv, 0,
                new FrameLayout::LayoutParams(
                        ViewGroup::LayoutParams::MATCH_PARENT, 420));
        pumpFor(80);   // first frame before any focus/selection work
        /* The CTS class runs under hardware-key instrumentation (the
         * activity window is key-addressable, selection-capable):
         * non-touch makes setSelection's lookForSelectablePosition path
         * live — the setSelectedGroup(1) arms depend on it. */
        GUIEnvironment::stage()->ensureTouchMode(false);
        pumpFor(50);
    }

    void TearDown() override {
        /* Sever BEFORE anything dies: deletes the connector (unregistering
         * its observer from the still-alive fixture adapter). */
        mElv->setAdapter((ExpandableListAdapter*)nullptr);
        GUIEnvironment::stage()->ensureTouchMode(true);
        GUIEnvironment::content()->removeView(mElv);
        delete mElv;
        mElv = nullptr;
        pumpFor(50);
    }
};

}  // namespace

// CTS testConstructor: (context) / (context, null) / (context, null,
// attr.expandableListViewStyle). The defStyleRes/style ctor arms and the
// two XML-parser arms are not portable (the port has no 4-arg ctor and
// never hands out parser-built AttributeSets); their coverage rides the
// null-attrs arms.
TEST_F(ExpandableListViewCts, Constructor) {
    ExpandableListView a(mCtx);
    ExpandableListView b(mCtx, nullptr);
    ExpandableListView c(mCtx, nullptr,
            cdroid::internal::R::attr::expandableListViewStyle);
}

/* CTS testConstructorWithNullContext1: AOSP expects NullPointerException;
 * the port's View ctor chain derefs the raw Context pointer unconditionally
 * — pointer UB, not an exception. Kept as a compile-checked divergence case
 * (shared ledger entry with the ListView suite's null-context trio). */
TEST_F(ExpandableListViewCts, ConstructorWithNullContext1) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ ExpandableListView w(nullptr); }, std::invalid_argument);
}

// CTS testConstructorWithNullContext2 (same gap as 1).
TEST_F(ExpandableListViewCts, ConstructorWithNullContext2) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ ExpandableListView w(nullptr, nullptr); }, std::invalid_argument);
}

// CTS testConstructorWithNullContext3 (same gap as 1).
TEST_F(ExpandableListViewCts, ConstructorWithNullContext3) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ ExpandableListView w(nullptr, nullptr, 0); }, std::invalid_argument);
}

// CTS testSetChildDivider: installs a drawable (the scenery bitmap maps to
// a ColorDrawable; the view takes ownership, freed at replace/teardown).
TEST_F(ExpandableListViewCts, SetChildDivider) {
    mElv->setChildDivider(new ColorDrawable(0xFFFF4444));
}

// CTS testSetAdapterOfWrongType: the ListAdapter-typed setAdapter must throw
// (AOSP RuntimeException; the port throws std::runtime_error verbatim).
TEST_F(ExpandableListViewCts, SetAdapterOfWrongType) {
    EXPECT_THROW(mElv->setAdapter((Adapter*)nullptr), std::runtime_error);
}

// CTS testGetAdapter: null before any adapter; after attaching the
// expandable adapter the ListView-facing adapter is the connector.
TEST_F(ExpandableListViewCts, GetAdapter) {
    EXPECT_EQ(nullptr, mElv->getAdapter());

    mElv->setAdapter(&mAdapter);
    EXPECT_NE(nullptr, mElv->getAdapter());
    // (TearDown severs; the mock is a fixture field.)
}

// CTS testAccessExpandableListAdapter: null -> attached -> same instance.
TEST_F(ExpandableListViewCts, AccessExpandableListAdapter) {
    EXPECT_EQ(nullptr, mElv->getExpandableListAdapter());

    mElv->setAdapter(&mAdapter);
    EXPECT_EQ(&mAdapter, mElv->getExpandableListAdapter());
}

// CTS testPerformItemClick: position 100 with no adapter is a
// header/footer-position click -> no listener means false; with a listener
// it fires once with (parent, any view, 100, 99L) and returns true.
// AOSP passes a null view; the port's performItemClick face is View& — a
// detached TextView stands in (adapterview-suite idiom).
TEST_F(ExpandableListViewCts, PerformItemClick) {
    TextView standIn(mCtx);
    EXPECT_FALSE(mElv->performItemClick(standIn, 100, 99));

    int clicks = 0;
    AdapterView* gotParent = nullptr;
    View* gotView = nullptr;
    int gotPos = -1;
    long gotId = -1;
    mElv->setOnItemClickListener([&](AdapterView& parent, View& view,
            int position, long id) {
        clicks++;
        gotParent = &parent;
        gotView = &view;
        gotPos = position;
        gotId = id;
    });
    EXPECT_TRUE(mElv->performItemClick(standIn, 100, 99));
    EXPECT_EQ(1, clicks);
    EXPECT_EQ(mElv, gotParent);
    EXPECT_EQ(&standIn, gotView);
    EXPECT_EQ(100, gotPos);
    EXPECT_EQ(99L, gotId);
}

// CTS testSetOnItemClickListener: null -> set -> identity (assertSame maps
// to the function-pointer target compare); no invocation along the way.
TEST_F(ExpandableListViewCts, SetOnItemClickListener) {
    EXPECT_FALSE(mElv->getOnItemClickListener());

    gItemClicks = 0;
    mElv->setOnItemClickListener(&itemClickStatic);
    auto got = mElv->getOnItemClickListener();
    const ItemFn* target = got.target<ItemFn>();
    ASSERT_NE(nullptr, target);
    EXPECT_EQ(&itemClickStatic, *target);
    EXPECT_EQ(0, gItemClicks.load());
}

// CTS testOnInitializeAccessibilityNodeInfoForItem: an expanded group's
// node carries ACTION_COLLAPSE + ACTION_CLICK; a collapsed group's carries
// ACTION_EXPAND + ACTION_CLICK.
TEST_F(ExpandableListViewCts, OnInitializeAccessibilityNodeInfoForItem) {
    mElv->setAdapter(&mAdapter);
    pumpFor(80);   // first fill (runOnMainAndDrawSync equivalent)

    // Need a real view to be used in super.onInitializeAccessibilityNodeInfoForItem.
    TextView group(mCtx);
    group.setLayoutParams(new AbsListView::LayoutParams(
            ViewGroup::LayoutParams::MATCH_PARENT,
            ViewGroup::LayoutParams::WRAP_CONTENT));

    // AOSP constructs bare infos; the port's default ctor is private —
    // obtain()/recycle() is the pooled public face (the AOSP idiom).
    ASSERT_TRUE(mElv->expandGroup(0));
    AccessibilityNodeInfo* expandedGroupInfo = AccessibilityNodeInfo::obtain();
    mElv->onInitializeAccessibilityNodeInfoForItem(&group, 0, *expandedGroupInfo);
    EXPECT_TRUE(hasAction(*expandedGroupInfo,
            &AccessibilityNodeInfo::AccessibilityAction::ACTION_COLLAPSE));
    EXPECT_TRUE(hasAction(*expandedGroupInfo,
            &AccessibilityNodeInfo::AccessibilityAction::ACTION_CLICK));
    EXPECT_TRUE(expandedGroupInfo->isClickable());
    expandedGroupInfo->recycle();

    ASSERT_TRUE(mElv->collapseGroup(0));
    AccessibilityNodeInfo* collapseGroupInfo = AccessibilityNodeInfo::obtain();
    mElv->onInitializeAccessibilityNodeInfoForItem(&group, 0, *collapseGroupInfo);
    EXPECT_TRUE(hasAction(*collapseGroupInfo,
            &AccessibilityNodeInfo::AccessibilityAction::ACTION_EXPAND));
    EXPECT_TRUE(hasAction(*collapseGroupInfo,
            &AccessibilityNodeInfo::AccessibilityAction::ACTION_CLICK));
    EXPECT_TRUE(collapseGroupInfo->isClickable());
    collapseGroupInfo->recycle();
}

/* CTS testSendClickAccessibilityEvent — FRAMEWORK GAP: android-36's
 * AdapterView.performItemClick sends TYPE_VIEW_CLICKED for ANY non-null view
 * (the click itself is listener-gated, the accessibility notify is not —
 * AdapterView.java:326-341 of android-36); the port's
 * AdapterView::performItemClick (adapterview.cc) notifies accessibility
 * INSIDE the listener branch, so this case (a listener-less, adapter-less
 * header-position click) dispatches no event and the count assertion below
 * cannot pass. Fix = move the view!=nullptr a11y arm out of the listener
 * branch in AdapterView::performItemClick. Parked with the evidence;
 * framework tree is out of this suite's scope. */
TEST_F(ExpandableListViewCts, SendClickAccessibilityEvent) {
    CountingAccessibilityView view(mCtx);
    mElv->performItemClick(view, 100, 99);
    EXPECT_EQ(1, view.clickedEvents);   // AOSP: exactly one TYPE_VIEW_CLICKED
}

// CTS testExpandGroup: listener fires once per call (even on re-expand,
// which returns false); isGroupExpanded tracks. The trailing
// setAdapter(null)+expandGroup NPE arm is the ExpandGroupNullAdapter
// split case below.
TEST_F(ExpandableListViewCts, ExpandGroup) {
    mElv->setAdapter(&mAdapter);

    int expandCalls = 0;
    int lastGroup = -1;
    mElv->setOnGroupExpandListener([&](int groupPosition) {
        expandCalls++;
        lastGroup = groupPosition;
    });

    EXPECT_EQ(0, expandCalls);   // verifyNoMoreInteractions

    EXPECT_TRUE(mElv->expandGroup(0));
    EXPECT_EQ(1, expandCalls);
    EXPECT_EQ(0, lastGroup);
    EXPECT_TRUE(mElv->isGroupExpanded(0));

    expandCalls = 0;   // reset(mock)
    EXPECT_FALSE(mElv->expandGroup(0));
    EXPECT_EQ(1, expandCalls);
    EXPECT_EQ(0, lastGroup);
    EXPECT_TRUE(mElv->isGroupExpanded(0));

    expandCalls = 0;
    EXPECT_TRUE(mElv->expandGroup(1));
    EXPECT_EQ(1, expandCalls);
    EXPECT_EQ(1, lastGroup);
    EXPECT_TRUE(mElv->isGroupExpanded(1));

    expandCalls = 0;
    EXPECT_FALSE(mElv->expandGroup(1));
    EXPECT_EQ(1, expandCalls);
    EXPECT_EQ(1, lastGroup);
    EXPECT_TRUE(mElv->isGroupExpanded(1));
}

/* CTS testExpandGroup's trailing arm: after setAdapter((ExpandableListAdapter)
 * null), expandGroup(0) must throw NullPointerException. The port's
 * expandGroup derefs the now-null mConnector (getFlattenedPos) — undefined
 * behavior, not a catchable exception. Split out per the divergence-arm
 * convention; parked with the evidence. */
TEST_F(ExpandableListViewCts, ExpandGroupNullAdapter) {
    mElv->setAdapter((ExpandableListAdapter*)nullptr);
    /* AOSP expects NullPointerException; the port's NPE translation is the
     * runtime_error guard landed with this wave. */
    EXPECT_THROW(mElv->expandGroup(0), std::runtime_error);
}

// CTS testExpandGroupSmooth: the animate=true faces drive the smooth-scroll
// arm on the attached, laid-out fixture list; listener semantics identical
// to ExpandGroup. The trailing NPE arm is the DISABLED split case below.
TEST_F(ExpandableListViewCts, ExpandGroupSmooth) {
    mElv->setAdapter(&mAdapter);
    pumpFor(80);

    int expandCalls = 0;
    int lastGroup = -1;
    mElv->setOnGroupExpandListener([&](int groupPosition) {
        expandCalls++;
        lastGroup = groupPosition;
    });

    EXPECT_EQ(0, expandCalls);

    EXPECT_TRUE(mElv->expandGroup(0, true));
    pumpFor(120);   // runOnMainAndDrawSync: the smooth scroll settles
    EXPECT_EQ(1, expandCalls);
    EXPECT_EQ(0, lastGroup);
    EXPECT_TRUE(mElv->isGroupExpanded(0));

    expandCalls = 0;
    EXPECT_FALSE(mElv->expandGroup(0, true));
    pumpFor(120);
    EXPECT_EQ(1, expandCalls);
    EXPECT_EQ(0, lastGroup);
    EXPECT_TRUE(mElv->isGroupExpanded(0));

    expandCalls = 0;
    EXPECT_TRUE(mElv->expandGroup(1, true));
    pumpFor(120);
    EXPECT_EQ(1, expandCalls);
    EXPECT_EQ(1, lastGroup);
    EXPECT_TRUE(mElv->isGroupExpanded(1));

    expandCalls = 0;
    EXPECT_FALSE(mElv->expandGroup(1, true));
    pumpFor(120);
    EXPECT_EQ(1, expandCalls);
    EXPECT_EQ(1, lastGroup);
    EXPECT_TRUE(mElv->isGroupExpanded(1));
}

/* CTS testExpandGroupSmooth's trailing arm (same null-connector UB as
 * ExpandGroupNullAdapter). */
TEST_F(ExpandableListViewCts, ExpandGroupSmoothNullAdapter) {
    mElv->setAdapter((ExpandableListAdapter*)nullptr);
    EXPECT_THROW(mElv->expandGroup(0, true), std::runtime_error);
}

// CTS testCollapseGroup: collapsing a non-expanded group returns false but
// STILL fires the listener (AOSP fires it unconditionally); collapse of an
// expanded group returns true. The trailing NPE arm is the DISABLED split
// case below.
TEST_F(ExpandableListViewCts, CollapseGroup) {
    mElv->setAdapter(&mAdapter);

    int collapseCalls = 0;
    int lastGroup = -1;
    mElv->setOnGroupCollapseListener([&](int groupPosition) {
        collapseCalls++;
        lastGroup = groupPosition;
    });

    EXPECT_EQ(0, collapseCalls);

    EXPECT_FALSE(mElv->collapseGroup(0));
    EXPECT_EQ(1, collapseCalls);
    EXPECT_EQ(0, lastGroup);
    EXPECT_FALSE(mElv->isGroupExpanded(0));

    collapseCalls = 0;
    mElv->expandGroup(0);
    EXPECT_TRUE(mElv->collapseGroup(0));
    EXPECT_EQ(1, collapseCalls);
    EXPECT_EQ(0, lastGroup);
    EXPECT_FALSE(mElv->isGroupExpanded(0));

    collapseCalls = 0;
    EXPECT_FALSE(mElv->collapseGroup(1));
    EXPECT_EQ(1, collapseCalls);
    EXPECT_EQ(1, lastGroup);
    EXPECT_FALSE(mElv->isGroupExpanded(1));
}

/* CTS testCollapseGroup's trailing arm (same null-connector UB). */
TEST_F(ExpandableListViewCts, CollapseGroupNullAdapter) {
    mElv->setAdapter((ExpandableListAdapter*)nullptr);
    EXPECT_THROW(mElv->collapseGroup(0), std::runtime_error);
}

// CTS testSetOnGroupClickListener: performItemClick on a group position
// routes through handleItemClick into the group-click listener (the Mockito
// default-false return lets the expand proceed, but only the invocation is
// asserted).
TEST_F(ExpandableListViewCts, SetOnGroupClickListener) {
    mElv->setAdapter(&mAdapter);
    pumpFor(80);   // mItemCount = 1: position 0 must not read as header/footer

    int groupClicks = 0;
    ExpandableListView* gotParent = nullptr;
    View* gotView = nullptr;
    int gotGroup = -1;
    long gotId = -1;
    mElv->setOnGroupClickListener([&](ExpandableListView& parent, View* v,
            int groupPosition, long id) -> bool {
        groupClicks++;
        gotParent = &parent;
        gotView = v;
        gotGroup = groupPosition;
        gotId = id;
        return false;   // Mockito default: not handled
    });
    EXPECT_EQ(0, groupClicks);

    TextView standIn(mCtx);
    mElv->performItemClick(standIn, 0, 0);
    EXPECT_EQ(1, groupClicks);
    EXPECT_EQ(mElv, gotParent);
    EXPECT_EQ(&standIn, gotView);
    EXPECT_EQ(0, gotGroup);
    EXPECT_EQ(0L, gotId);
}

// CTS testSetOnChildClickListener: expand group 0 first, then a child
// position click routes into the child-click listener.
TEST_F(ExpandableListViewCts, SetOnChildClickListener) {
    mElv->setAdapter(&mAdapter);
    mElv->expandGroup(0);
    pumpFor(80);   // data-change relayout: mItemCount = 2

    int childClicks = 0;
    ExpandableListView* gotParent = nullptr;
    View* gotView = nullptr;
    int gotGroup = -1, gotChild = -1;
    long gotId = -1;
    mElv->setOnChildClickListener([&](ExpandableListView& parent, View* v,
            int groupPosition, int childPosition, long id) -> bool {
        childClicks++;
        gotParent = &parent;
        gotView = v;
        gotGroup = groupPosition;
        gotChild = childPosition;
        gotId = id;
        return false;   // Mockito default: not handled
    });
    EXPECT_EQ(0, childClicks);

    // first let the list expand (done above); click on the child list of the
    // first group
    TextView standIn(mCtx);
    mElv->performItemClick(standIn, 1, 0);
    EXPECT_EQ(1, childClicks);
    EXPECT_EQ(mElv, gotParent);
    EXPECT_EQ(&standIn, gotView);
    EXPECT_EQ(0, gotGroup);
    EXPECT_EQ(0, gotChild);
    EXPECT_EQ(0L, gotId);
}

// CTS testGetExpandableListPosition: flat 0 is group 0; positions past the
// (collapsed) content are NULL; expanding group 0 makes flat 1 its child.
TEST_F(ExpandableListViewCts, GetExpandableListPosition) {
    mElv->setAdapter(&mAdapter);
    pumpFor(80);   // first fill: mItemCount = 1

    EXPECT_EQ((int64_t)0, mElv->getExpandableListPosition(0));

    // Group 0 is not expanded, position 1 is invalid
    EXPECT_EQ(ExpandableListView::PACKED_POSITION_VALUE_NULL,
            mElv->getExpandableListPosition(1));

    // Position 1 becomes valid when group 0 is expanded
    EXPECT_TRUE(mElv->expandGroup(0));
    pumpFor(80);   // data-change relayout: mItemCount = 2
    EXPECT_EQ(ExpandableListView::getPackedPositionForChild(0, 0),
            mElv->getExpandableListPosition(1));

    // Position 2 is still invalid (only one child).
    EXPECT_EQ(ExpandableListView::PACKED_POSITION_VALUE_NULL,
            mElv->getExpandableListPosition(2));
}

// CTS testGetFlatListPosition: the NULL packed position has no flat position
// (AOSP tolerates an NPE; the port throws std::runtime_error explicitly);
// with no expanded groups the connector's early return maps both the
// group-1 packed position and the child-of-group-1 packed position to flat 1.
TEST_F(ExpandableListViewCts, GetFlatListPosition) {
    mElv->setAdapter(&mAdapter);
    pumpFor(80);

    EXPECT_THROW(mElv->getFlatListPosition(
            ExpandableListView::PACKED_POSITION_VALUE_NULL), std::runtime_error);

    EXPECT_EQ(1, mElv->getFlatListPosition(
            ((int64_t)ExpandableListView::PACKED_POSITION_TYPE_CHILD) << 32));
    // 0x8000000100000000L means this is a child and group position is 1.
    EXPECT_EQ(1, mElv->getFlatListPosition((int64_t)0x8000000100000000LL));
}

// CTS testGetSelectedPosition: NULL with nothing selected; group 0 selected
// reads back 0; the out-of-range setSelectedGroup(1) leaves the selection
// at 0 (non-touch lookForSelectablePosition rejects position 1 of a
// 1-item list).
TEST_F(ExpandableListViewCts, GetSelectedPosition) {
    EXPECT_EQ(ExpandableListView::PACKED_POSITION_VALUE_NULL,
            mElv->getSelectedPosition());

    mElv->setAdapter(&mAdapter);
    pumpFor(80);

    mElv->setSelectedGroup(0);
    EXPECT_EQ((int64_t)0, mElv->getSelectedPosition());

    mElv->setSelectedGroup(1);
    EXPECT_EQ((int64_t)0, mElv->getSelectedPosition());
}

// CTS testGetSelectedId: -1 with no selection; the group ids of the Mock
// adapter are all 0.
TEST_F(ExpandableListViewCts, GetSelectedId) {
    EXPECT_EQ(-1L, mElv->getSelectedId());
    mElv->setAdapter(&mAdapter);
    pumpFor(80);

    mElv->setSelectedGroup(0);
    EXPECT_EQ(0L, mElv->getSelectedId());

    mElv->setSelectedGroup(1);
    EXPECT_EQ(0L, mElv->getSelectedId());
}

// CTS testSetSelectedGroup (AOSP body mirrors GetSelectedPosition's arms).
TEST_F(ExpandableListViewCts, SetSelectedGroup) {
    mElv->setAdapter(&mAdapter);
    pumpFor(80);

    mElv->setSelectedGroup(0);
    EXPECT_EQ((int64_t)0, mElv->getSelectedPosition());

    mElv->setSelectedGroup(1);
    EXPECT_EQ((int64_t)0, mElv->getSelectedPosition());
}

// CTS testSetSelectedChild: with no expanded groups the connector's
// getFlattenedPos early-return hands children pseudo-flat positions, so
// both selections succeed — the AOSP quirk, ported verbatim.
TEST_F(ExpandableListViewCts, SetSelectedChild) {
    mElv->setAdapter(&mAdapter);
    pumpFor(80);

    EXPECT_TRUE(mElv->setSelectedChild(0, 0, false));
    EXPECT_TRUE(mElv->setSelectedChild(0, 1, true));
}

// CTS testIsGroupExpanded: only the explicitly expanded group reports true.
TEST_F(ExpandableListViewCts, IsGroupExpanded) {
    mElv->setAdapter(&mAdapter);

    mElv->expandGroup(1);
    EXPECT_FALSE(mElv->isGroupExpanded(0));
    EXPECT_TRUE(mElv->isGroupExpanded(1));
}

// CTS testGetPackedPositionType (static; 0x8000000000000000L is
// PACKED_POSITION_MASK_TYPE's value, but it is private — AOSP spells the
// literal too).
TEST_F(ExpandableListViewCts, GetPackedPositionType) {
    EXPECT_EQ(ExpandableListView::PACKED_POSITION_TYPE_NULL,
            ExpandableListView::getPackedPositionType(
                    ExpandableListView::PACKED_POSITION_VALUE_NULL));

    EXPECT_EQ(ExpandableListView::PACKED_POSITION_TYPE_GROUP,
            ExpandableListView::getPackedPositionType(0));

    EXPECT_EQ(ExpandableListView::PACKED_POSITION_TYPE_CHILD,
            ExpandableListView::getPackedPositionType(
                    (int64_t)0x8000000000000000LL));
}

// CTS testGetPackedPositionGroup.
TEST_F(ExpandableListViewCts, GetPackedPositionGroup) {
    EXPECT_EQ(-1, ExpandableListView::getPackedPositionGroup(
            ExpandableListView::PACKED_POSITION_VALUE_NULL));

    EXPECT_EQ(0, ExpandableListView::getPackedPositionGroup(0));

    // 0x123400000000L means its group position is 0x1234
    EXPECT_EQ(0x1234, ExpandableListView::getPackedPositionGroup(
            (int64_t)0x123400000000LL));

    // 0x7FFFFFFF00000000L means its group position is 0x7FFFFFFF
    EXPECT_EQ(0x7FFFFFFF, ExpandableListView::getPackedPositionGroup(
            (int64_t)0x7FFFFFFF00000000LL));
}

// CTS testGetPackedPositionChild (0xffffffff as int is -1, the Java literal
// overflow the CTS rides).
TEST_F(ExpandableListViewCts, GetPackedPositionChild) {
    EXPECT_EQ(-1, ExpandableListView::getPackedPositionChild(
            ExpandableListView::PACKED_POSITION_VALUE_NULL));

    EXPECT_EQ(-1, ExpandableListView::getPackedPositionChild(1));

    // 0x8000000000000000L means its child position is 0
    EXPECT_EQ(0, ExpandableListView::getPackedPositionChild(
            (int64_t)0x8000000000000000LL));

    // 0x80000000ffffffffL means its child position is 0xffffffff
    EXPECT_EQ(-1, ExpandableListView::getPackedPositionChild(
            (int64_t)0x80000000ffffffffLL));
}

// CTS testGetPackedPositionForChild (INT_MAX group, -1 child bit-pattern).
TEST_F(ExpandableListViewCts, GetPackedPositionForChild) {
    EXPECT_EQ((int64_t)0x8000000000000000LL,
            ExpandableListView::getPackedPositionForChild(0, 0));

    EXPECT_EQ((int64_t)0xffffffffffffffffLL,
            ExpandableListView::getPackedPositionForChild(
                    INT_MAX, (int)0xffffffff));
}

// CTS testGetPackedPositionForGroup.
TEST_F(ExpandableListViewCts, GetPackedPositionForGroup) {
    EXPECT_EQ((int64_t)0, ExpandableListView::getPackedPositionForGroup(0));

    EXPECT_EQ((int64_t)0x7fffffff00000000LL,
            ExpandableListView::getPackedPositionForGroup(INT_MAX));
}

// CTS testSetChildIndicator.
TEST_F(ExpandableListViewCts, SetChildIndicator) {
    mElv->setChildIndicator(nullptr);
}

// CTS testSetChildIndicatorBounds.
TEST_F(ExpandableListViewCts, SetChildIndicatorBounds) {
    mElv->setChildIndicatorBounds(10, 20);
}

// CTS testSetChildIndicatorBoundsRelative.
TEST_F(ExpandableListViewCts, SetChildIndicatorBoundsRelative) {
    mElv->setChildIndicatorBoundsRelative(10, 20);
}

// CTS testSetGroupIndicator (new BitmapDrawable() -> ColorDrawable stand-in;
// the view takes ownership).
TEST_F(ExpandableListViewCts, SetGroupIndicator) {
    mElv->setGroupIndicator(new ColorDrawable(0xFF888888));
}

// CTS testSetIndicatorBounds.
TEST_F(ExpandableListViewCts, SetIndicatorBounds) {
    mElv->setIndicatorBounds(10, 30);
}

// CTS testSetIndicatorBoundsRelative.
TEST_F(ExpandableListViewCts, SetIndicatorBoundsRelative) {
    mElv->setIndicatorBoundsRelative(10, 30);
}

// CTS testOnSaveInstanceState: save -> restore into a fresh view -> save
// again; both parcels non-null. The port's Parcelable is caller-owned
// (delete after use — the AOSP GC seam).
TEST_F(ExpandableListViewCts, OnSaveInstanceState) {
    ExpandableListView src(mCtx);
    Parcelable* p1 = src.onSaveInstanceState();

    ExpandableListView dest(mCtx);
    dest.onRestoreInstanceState(*p1);
    Parcelable* p2 = dest.onSaveInstanceState();

    EXPECT_NE(nullptr, p1);
    EXPECT_NE(nullptr, p2);
    delete p1;
    delete p2;
}

// CTS testDispatchDraw: the exposed protected face on a bare (unattached)
// view with an offscreen canvas.
TEST_F(ExpandableListViewCts, DispatchDraw) {
    MockExpandableListView expandableListView(mCtx);
    Canvas canvas(10, 10);   // AOSP's bare Canvas()
    expandableListView.dispatchDraw(canvas);
}
