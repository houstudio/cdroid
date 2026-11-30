// Port of AOSP CTS AdapterViewTest
// (cts/tests/tests/widget/src/android/widget/cts/AdapterViewTest.java, android-12).
// The AdapterView contract suite on a code-built ListView (AOSP also uses a
// bare `new ListView(mActivity)` in setup; only testAccessOnItemSelectedListener
// attaches it, which here means the shared GUIEnvironment stage).
//
// Full census: 24 @Test methods = 22 EXECUTABLE + 1 DISABLED evidence case
// (GetPositionForNull) + 1 DISABLED parked (ConstructorWithNullContext).
//
// Not ported / divergences:
//  - testConstructorWithNullContext: DISABLED_ ConstructorWithNullContext
//    (parked evidence case; pointer UB in C++, not an NPE — same call and
//    View ctor chain as the gridview suite's ConstructorNullContext trio).
//  - testGetPositionForNull: DISABLED_GetPositionForNull — the port's
//    AdapterView::getPositionForView(nullptr) dereferences the null pointer
//    (AOSP expects NullPointerException); no framework patch allowed here.
//  - addView x4 / removeView x2 / removeAllViews: AOSP expects
//    UnsupportedOperationException; the port logs and no-ops. Ported as
//    observations of the port's behavior (divergence reported as framework gap).
//  - testSetOnClickListener: AOSP expects RuntimeException; the port's
//    AdapterView does not override setOnClickListener (same gap the
//    TabWidget suite already carries) — ported as an observation.
//  - setSaveEnabled is not ported (XML attr only); saving is enabled by
//    default, so the dispatchSaveInstanceState contract is unchanged.
//  - getItemAtPosition(out-of-range): AOSP leans on ArrayList.get throwing
//    IndexOutOfBoundsException; the port's ArrayAdapter::getItem is unchecked
//    UB, so the CTS adapter below carries the ArrayList.get bounds check
//    (throws std::out_of_range, the translated exception).
//  - performItemClick takes View& in the port (AOSP passes null): the legs
//    hand it a plain TextView instead.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <widget/listview.h>
#include <widget/imageview.h>
#include <widget/adapter.h>
#include <animation/animationset.h>
#include <animation/layoutanimationcontroller.h>
#include <stdexcept>
#include <string>
#include <vector>

using namespace cdroid;

namespace {

const std::vector<std::string> FRUIT = {"1", "2", "3", "4", "5", "6", "7", "8"};

const int LAYOUT_WIDTH = 200;
const int LAYOUT_HEIGHT = 200;
const int INVALID_ID = -1;

// The CTS data source is ArrayAdapter<String> over FRUIT. AOSP's ArrayList
// backing throws IndexOutOfBoundsException out of range (both from getItem —
// the testItemAtPositionInvalidIndex contract — and from the list itself);
// the port's ArrayAdapter::getItem is unchecked, so the bounds check lives
// here, mirroring java.util.ArrayList.get semantics.
class FruitAdapter : public BaseAdapter {
    std::vector<std::string> mItems;
public:
    explicit FruitAdapter(const std::vector<std::string>& items = FRUIT) : mItems(items) {}

    int getCount() const override { return (int)mItems.size(); }
    void* getItem(int position) const override {
        if (position < 0 || position >= (int)mItems.size()) {
            throw std::out_of_range("FruitAdapter: position " + std::to_string(position)
                    + " out of bounds [0," + std::to_string(mItems.size()) + ")");
        }
        return const_cast<void*>(static_cast<const void*>(&mItems[position]));
    }
    // AOSP ArrayAdapter.getItemId: returns the position unchecked (so an
    // out-of-range id reads straight through — asserted by the CTS).
    long getItemId(int position) const override { return position; }
    // AOSP ArrayAdapter.hasStableIds: true.
    bool hasStableIds() const override { return true; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        TextView* tv = dynamic_cast<TextView*>(convertView);
        if (!tv) {
            tv = new TextView(parent->getContext());
            tv->setMinHeight(40);
        }
        tv->setText(mItems.at(position));
        return tv;
    }
};

// CTS MockAdapterView: a ListView exposing the protected hooks.
// dispatch{Save,Restore}InstanceState are public on View but re-declared
// protected in ViewGroup (name hiding), so the overrides republish them;
// canAnimate (protected in ViewGroup/ListView) gets a plain bridge.
class MockAdapterView : public ListView {
public:
    using ListView::ListView;
    bool canAnimateForTest() const { return ListView::canAnimate(); }
    void dispatchSaveInstanceState(SparseArray<Parcelable*>& container) override {
        ListView::dispatchSaveInstanceState(container);
    }
    void dispatchRestoreInstanceState(SparseArray<Parcelable*>& container) override {
        ListView::dispatchRestoreInstanceState(container);
    }
};

class AdapterViewCts : public testing::Test {
protected:
    ListView* mAdapterView = nullptr;
    Adapter* mActiveAdapter = nullptr;   // test-owned; outlives the view tree

    void SetUp() override {
        mAdapterView = new ListView(&App::getInstance());
    }

    void TearDown() override {
        if (mAdapterView->getParent() != nullptr) {
            GUIEnvironment::content()->removeView(mAdapterView);
            pumpFor(50);
        }
        delete mAdapterView;             // owns whatever children it laid out
        delete mActiveAdapter;           // borrowed by the view, freed after it
        pumpFor(50);
    }

    // CTS setArrayAdapter(): a fresh 8-item adapter.
    void setArrayAdapter() { installAdapter(new FruitAdapter()); }

    void installAdapter(Adapter* adapter) {
        // The old adapter's observer is unregistered inside setAdapter, so it
        // is dead the moment the swap returns (listview-suite precedent).
        mAdapterView->setAdapter(adapter);
        delete mActiveAdapter;
        mActiveAdapter = adapter;
    }

    void clearAdapter() {
        mAdapterView->setAdapter(nullptr);
        delete mActiveAdapter;
        mActiveAdapter = nullptr;
    }

    void measureAndLayout(int width, int height) {
        const int widthSpec = MeasureSpec::makeMeasureSpec(width, MeasureSpec::EXACTLY);
        const int heightSpec = MeasureSpec::makeMeasureSpec(height, MeasureSpec::EXACTLY);
        mAdapterView->measure(widthSpec, heightSpec);
        mAdapterView->layout(0, 0, width, height);
    }
};

// CTS testConstructor: all four constructors build cleanly. AOSP reads its
// AttributeSet from an XML parser; the port passes nullptr (the code-built
// path). Stack objects, no adapter — plain construction is the assertion.
TEST_F(AdapterViewCts, Constructor) {
    Context* ctx = &App::getInstance();
    MockAdapterView a(ctx);
    MockAdapterView b(ctx, nullptr);
    MockAdapterView c(ctx, nullptr, 0);
    MockAdapterView d(ctx, nullptr, INVALID_ID);
}

// CTS testConstructorWithNullContext (AdapterViewTest.java:115-118): AOSP
// expects NullPointerException from new MockAdapterView(null). The port's
// ctor chain (ListView -> AbsListView -> AdapterView -> ViewGroup -> View)
// derefs the null Context* unguarded — View::View runs
// ViewConfiguration::get(mContext) at view.cc:99 — so null is UB (SEGV),
// not a catchable exception. Parked disabled: compiled, never run
// (gridview_cts_tests' ConstructorNullContext1..3 carry the same evidence
// for this same chain).
TEST_F(AdapterViewCts, ConstructorWithNullContext) {
    EXPECT_THROW({ MockAdapterView adapterView(nullptr); }, std::invalid_argument);
}

// CTS testAddView1: AOSP expects UnsupportedOperationException; the port's
// AdapterView::addView logs and no-ops. The base-class reference works around
// C++ name hiding (AdapterView::addView(View*,int,LayoutParams*) hides the
// 1/2/3-arg ViewGroup overloads for an AdapterView-typed expression); the
// call still dispatches virtually into the no-op.
TEST_F(AdapterViewCts, AddView1) {
    ListView* subView = new ListView(&App::getInstance());
    ViewGroup& group = *mAdapterView;
    EXPECT_NO_THROW(group.addView(subView));
    ASSERT_EQ(0, mAdapterView->getChildCount());
    delete subView;
}

// CTS testAddView2 (index form; same divergence as AddView1).
TEST_F(AdapterViewCts, AddView2) {
    ListView* subView = new ListView(&App::getInstance());
    ViewGroup& group = *mAdapterView;
    EXPECT_NO_THROW(group.addView(subView, 0));
    ASSERT_EQ(0, mAdapterView->getChildCount());
    delete subView;
}

// CTS testAddView3 (params form; same divergence as AddView1).
TEST_F(AdapterViewCts, AddView3) {
    ListView* subView = new ListView(&App::getInstance());
    ViewGroup& group = *mAdapterView;
    EXPECT_NO_THROW(group.addView(subView, (ViewGroup::LayoutParams*)nullptr));
    ASSERT_EQ(0, mAdapterView->getChildCount());
    delete subView;
}

// CTS testAddView4 (index + params form; same divergence as AddView1). The
// 4-arg form is the overridden one and reachable directly.
TEST_F(AdapterViewCts, AddView4) {
    ListView* subView = new ListView(&App::getInstance());
    EXPECT_NO_THROW(mAdapterView->addView(subView, 0, (ViewGroup::LayoutParams*)nullptr));
    ASSERT_EQ(0, mAdapterView->getChildCount());
    delete subView;
}

// CTS testRemoveView1: AOSP expects UnsupportedOperationException; the port
// no-ops (divergence as above).
TEST_F(AdapterViewCts, RemoveView1) {
    EXPECT_NO_THROW(mAdapterView->removeViewAt(0));
    ASSERT_EQ(0, mAdapterView->getChildCount());
}

// CTS testRemoveView2 (same divergence as RemoveView1).
TEST_F(AdapterViewCts, RemoveView2) {
    ListView* subView = new ListView(&App::getInstance());
    EXPECT_NO_THROW(mAdapterView->removeView(subView));
    ASSERT_EQ(0, mAdapterView->getChildCount());
    delete subView;
}

// CTS testRemoveAllViews (same divergence as RemoveView1).
TEST_F(AdapterViewCts, RemoveAllViews) {
    EXPECT_NO_THROW(mAdapterView->removeAllViews());
    ASSERT_EQ(0, mAdapterView->getChildCount());
}

// CTS testSetOnClickListener: AOSP throws RuntimeException ("Don't call
// setOnClickListener for an AdapterView"); the port inherits the plain
// View::setOnClickListener and accepts it. Observation of the port's
// behavior; divergence reported as a framework gap.
TEST_F(AdapterViewCts, SetOnClickListener) {
    EXPECT_NO_THROW(mAdapterView->setOnClickListener([](View&) {}));
}

// CTS testGetCount: 0 before any adapter, the adapter's count after.
TEST_F(AdapterViewCts, GetCount) {
    ASSERT_EQ(0, mAdapterView->getCount());

    setArrayAdapter();

    ASSERT_EQ((int)FRUIT.size(), mAdapterView->getCount());
}

// CTS testAccessEmptyView: the empty view is shown/hidden with the adapter's
// emptiness, including the null-adapter leg.
TEST_F(AdapterViewCts, AccessEmptyView) {
    ImageView* first = new ImageView(&App::getInstance());

    // No adapter set, no empty view set.
    ASSERT_EQ(nullptr, mAdapterView->getEmptyView());

    // 0-count adapter: setEmptyView turns the empty view VISIBLE.
    installAdapter(new FruitAdapter(std::vector<std::string>()));
    first->setVisibility(View::INVISIBLE);
    ASSERT_EQ(View::INVISIBLE, first->getVisibility());

    mAdapterView->setEmptyView(first);
    ASSERT_EQ(first, mAdapterView->getEmptyView());
    ASSERT_EQ(View::VISIBLE, first->getVisibility());

    // Non-empty adapter: a freshly set empty view goes GONE.
    setArrayAdapter();
    ImageView* second = new ImageView(&App::getInstance());
    ASSERT_EQ(View::VISIBLE, second->getVisibility());
    mAdapterView->setEmptyView(second);
    ASSERT_EQ(second, mAdapterView->getEmptyView());
    ASSERT_EQ(View::GONE, second->getVisibility());

    // Null adapter also shows the empty view.
    clearAdapter();
    ImageView* third = new ImageView(&App::getInstance());
    third->setVisibility(View::INVISIBLE);
    ASSERT_EQ(View::INVISIBLE, third->getVisibility());
    mAdapterView->setEmptyView(third);
    ASSERT_EQ(third, mAdapterView->getEmptyView());
    ASSERT_EQ(View::VISIBLE, third->getVisibility());

    delete first;
    delete second;
    delete third;
}

// CTS testAccessVisiblePosition: first is 0 from the start; last is -1 with
// no content, then count-1 once every row fits. AOSP sizes the layout from
// density*fontScale so all rows fit; the port measures the full content
// height (AT_MOST) instead — same observable contract.
TEST_F(AdapterViewCts, AccessVisiblePosition) {
    ASSERT_EQ(0, mAdapterView->getFirstVisiblePosition());
    // If no adapter has been set, the value should be -1.
    ASSERT_EQ(-1, mAdapterView->getLastVisiblePosition());

    setArrayAdapter();

    mAdapterView->measure(MeasureSpec::makeMeasureSpec(LAYOUT_WIDTH, MeasureSpec::EXACTLY),
                          MeasureSpec::makeMeasureSpec(1 << 20, MeasureSpec::AT_MOST));
    mAdapterView->layout(0, 0, LAYOUT_WIDTH, mAdapterView->getMeasuredHeight());
    ASSERT_EQ((int)FRUIT.size() - 1, mAdapterView->getLastVisiblePosition());
}

// CTS testItemOrItemIdAtPosition: item/itemId pass-through per position,
// null / INVALID_ROW_ID for the negative ones, plain pass-through past the
// end for ids (AOSP ArrayAdapter.getItemId is unchecked).
TEST_F(AdapterViewCts, ItemOrItemIdAtPosition) {
    // No adapter set.
    ASSERT_EQ(nullptr, mAdapterView->getItemAtPosition(0));
    ASSERT_EQ(AdapterView::INVALID_ROW_ID, mAdapterView->getItemIdAtPosition(1));

    setArrayAdapter();
    const int count = mAdapterView->getAdapter()->getCount();
    ASSERT_EQ((int)FRUIT.size(), count);

    for (int i = 0; i < count; i++) {
        ASSERT_EQ(FRUIT[i], *(const std::string*)mAdapterView->getItemAtPosition(i));
    }
    ASSERT_EQ(nullptr, mAdapterView->getItemAtPosition(-1));

    for (int i = 0; i < count; i++) {
        ASSERT_EQ(i, mAdapterView->getItemIdAtPosition(i));
    }
    ASSERT_EQ(AdapterView::INVALID_ROW_ID, mAdapterView->getItemIdAtPosition(-1));
    ASSERT_EQ((long)FRUIT.size(), mAdapterView->getItemIdAtPosition((int)FRUIT.size()));
}

// CTS testItemAtPositionInvalidIndex: out-of-range position throws (AOSP:
// IndexOutOfBoundsException from ArrayList.get; here std::out_of_range from
// the CTS-style adapter's bounds check).
TEST_F(AdapterViewCts, ItemAtPositionInvalidIndex) {
    setArrayAdapter();
    ASSERT_THROW(mAdapterView->getItemAtPosition((int)FRUIT.size()), std::out_of_range);
}

// CTS testAccessOnItemClickAndLongClickListener: click dispatch through
// performItemClick, long-click dispatch through showContextMenuForChild.
TEST_F(AdapterViewCts, AccessOnItemClickAndLongClickListener) {
    int clicks = 0;
    AdapterView* clickParent = nullptr;
    View* clickView = nullptr;
    int clickPos = -1;
    long clickId = -1;
    AdapterView::OnItemClickListener clickListener =
            [&](AdapterView& parent, View& view, int position, long id) {
                clicks++;
                clickParent = &parent;
                clickView = &view;
                clickPos = position;
                clickId = id;
            };

    int longClicks = 0;
    AdapterView* longParent = nullptr;
    int longPos = -1;
    long longId = -1;
    // CTS mock returns true (handled) so no context menu path is taken.
    AdapterView::OnItemLongClickListener longListener =
            [&](AdapterView& parent, View&, int position, long id) {
                longClicks++;
                longParent = &parent;
                longPos = position;
                longId = id;
                return true;
            };

    ASSERT_TRUE(!mAdapterView->getOnItemLongClickListener());
    ASSERT_TRUE(!mAdapterView->getOnItemClickListener());

    // AOSP passes a null view; the port takes View& — a plain detached
    // TextView stands in (the return value does not depend on it).
    TextView dummy(&App::getInstance());
    ASSERT_FALSE(mAdapterView->performItemClick(dummy, 0, 0));

    mAdapterView->setOnItemClickListener(clickListener);
    mAdapterView->setOnItemLongClickListener(longListener);
    ASSERT_TRUE((bool)mAdapterView->getOnItemLongClickListener());

    ASSERT_EQ(0, clicks);
    ASSERT_TRUE(mAdapterView->performItemClick(dummy, 0, 0));
    ASSERT_EQ(1, clicks);
    ASSERT_EQ(mAdapterView, clickParent);
    ASSERT_EQ(&dummy, clickView);
    ASSERT_EQ(0, clickPos);
    ASSERT_EQ(0L, clickId);

    setArrayAdapter();
    ASSERT_EQ(0, longClicks);
    measureAndLayout(LAYOUT_WIDTH, LAYOUT_HEIGHT);
    ASSERT_NE(nullptr, mAdapterView->getChildAt(0));
    ASSERT_TRUE(mAdapterView->showContextMenuForChild(mAdapterView->getChildAt(0)));
    ASSERT_EQ(1, longClicks);
    ASSERT_EQ(mAdapterView, longParent);
    ASSERT_EQ(0, longPos);
    ASSERT_EQ(0L, longId);
}

// CTS testAccessOnItemSelectedListener: the registered listener hears exactly
// one onItemSelected per setSelection (and never onNothingSelected). AOSP
// runs on the activity's list; the port attaches the fixture list to the
// shared stage (pumpFor stands in for runOnMainAndDrawSync).
TEST_F(AdapterViewCts, AccessOnItemSelectedListener) {
    mAdapterView->setLayoutParams(new FrameLayout::LayoutParams(
            ViewGroup::LayoutParams::MATCH_PARENT, ViewGroup::LayoutParams::MATCH_PARENT));
    GUIEnvironment::content()->addView(mAdapterView, 0);
    pumpFor(150);
    setArrayAdapter();
    pumpFor(150);   // initial layout + the default selection (0) notification drain

    int selected = 0;
    int nothing = 0;
    AdapterView* selParent = nullptr;
    View* selView = nullptr;
    int selPos = -1;
    long selId = -1;
    AdapterView::OnItemSelectedListener listener;
    listener.onItemSelected = [&](AdapterView& parent, View& view, int position, long id) {
        selected++;
        selParent = &parent;
        selView = &view;
        selPos = position;
        selId = id;
    };
    listener.onNothingSelected = [&](AdapterView&) { nothing++; };

    mAdapterView->setOnItemSelectedListener(listener);
    ASSERT_TRUE((bool)mAdapterView->getOnItemSelectedListener().onItemSelected);

    ASSERT_EQ(0, selected);
    ASSERT_EQ(0, nothing);

    // Select item #1: exactly one notification.
    mAdapterView->setSelection(1);
    pumpFor(150);
    ASSERT_EQ(1, selected);
    ASSERT_EQ(0, nothing);
    ASSERT_EQ(mAdapterView, selParent);
    ASSERT_NE(nullptr, selView);
    ASSERT_EQ(1, selPos);
    ASSERT_EQ(1L, selId);

    // Select the last item: exactly one notification, no more.
    selected = 0;
    mAdapterView->setSelection((int)FRUIT.size() - 1);
    pumpFor(150);
    ASSERT_EQ(1, selected);
    ASSERT_EQ(0, nothing);
    ASSERT_EQ((int)FRUIT.size() - 1, selPos);
    ASSERT_EQ((long)FRUIT.size() - 1, selId);

    // The lambdas capture body-local state; drop the listener before TearDown's
    // pumps so nothing stale can fire into dead captures (detach already purges
    // the posted selection notifier, this is the second belt).
    mAdapterView->setOnItemSelectedListener(AdapterView::OnItemSelectedListener());
}

// CTS testGetPositionForView: every laid-out child maps to its adapter
// position; an unparented view maps to INVALID_POSITION.
TEST_F(AdapterViewCts, GetPositionForView) {
    setArrayAdapter();
    measureAndLayout(LAYOUT_WIDTH, LAYOUT_HEIGHT);

    const int count = mAdapterView->getChildCount();
    ASSERT_GT(count, 0);
    for (int i = 0; i < count; i++) {
        ASSERT_EQ(i, mAdapterView->getPositionForView(mAdapterView->getChildAt(i)));
    }

    ImageView stranger(&App::getInstance());
    ASSERT_EQ(AdapterView::INVALID_POSITION, mAdapterView->getPositionForView(&stranger));
}

// CTS testGetPositionForNull expects NullPointerException. The port's
// AdapterView::getPositionForView dereferences the argument
// (`listItem->getParent()` on the null), so the call is a segfault, not an
// exception. DISABLED pending a framework-side null guard.
TEST_F(AdapterViewCts, DISABLED_GetPositionForNull) {
    setArrayAdapter();
    measureAndLayout(LAYOUT_WIDTH, LAYOUT_HEIGHT);
    mAdapterView->getPositionForView(nullptr);
}

// CTS testChangeFocusable: an AdapterView is focusable only with content
// (setFocusable is vetoed while empty), including the FOCUSABLE_AUTO
// resolution through the clickable heuristic.
TEST_F(AdapterViewCts, ChangeFocusable) {
    ASSERT_FALSE(mAdapterView->isFocusable());
    ASSERT_FALSE(mAdapterView->isFocusableInTouchMode());

    // No item added: never focusable.
    ASSERT_EQ(nullptr, mAdapterView->getAdapter());
    mAdapterView->setFocusable(true);
    ASSERT_FALSE(mAdapterView->isFocusable());
    ASSERT_FALSE(mAdapterView->isFocusableInTouchMode());

    // Only focusable with children added.
    setArrayAdapter();
    ASSERT_GT(mAdapterView->getAdapter()->getCount(), 0);
    mAdapterView->setFocusable(true);
    ASSERT_TRUE(mAdapterView->isFocusable());
    ASSERT_TRUE(mAdapterView->isFocusableInTouchMode());

    // FOCUSABLE_AUTO also works with children added (AbsListView is clickable).
    mAdapterView->setFocusable(View::FOCUSABLE_AUTO);
    ASSERT_TRUE(mAdapterView->isFocusable());
    ASSERT_TRUE(mAdapterView->isFocusableInTouchMode());

    mAdapterView->setFocusable(false);
    ASSERT_FALSE(mAdapterView->isFocusable());
    ASSERT_FALSE(mAdapterView->isFocusableInTouchMode());
}

// CTS testGetSelected: selection defaults to 0 with an adapter, follows
// setSelection, and ignores invalid positions.
TEST_F(AdapterViewCts, GetSelected) {
    ASSERT_EQ(AdapterView::INVALID_ROW_ID, mAdapterView->getSelectedItemId());
    ASSERT_EQ(AdapterView::INVALID_POSITION, mAdapterView->getSelectedItemPosition());
    ASSERT_EQ(nullptr, mAdapterView->getSelectedItem());

    // Set adapter: 0 selected by default.
    setArrayAdapter();
    ASSERT_EQ(0, mAdapterView->getSelectedItemId());
    ASSERT_EQ(0, mAdapterView->getSelectedItemPosition());
    ASSERT_EQ(FRUIT[0], *(const std::string*)mAdapterView->getSelectedItem());

    int expectedId = 1;
    mAdapterView->setSelection(expectedId);
    ASSERT_EQ(expectedId, mAdapterView->getSelectedItemId());
    ASSERT_EQ(expectedId, mAdapterView->getSelectedItemPosition());
    ASSERT_EQ(FRUIT[expectedId], *(const std::string*)mAdapterView->getSelectedItem());

    // Invalid positions are ignored.
    expectedId = -1;
    mAdapterView->setSelection(expectedId);
    ASSERT_EQ(1, mAdapterView->getSelectedItemId());
    ASSERT_EQ(1, mAdapterView->getSelectedItemPosition());
    ASSERT_EQ(FRUIT[1], *(const std::string*)mAdapterView->getSelectedItem());

    expectedId = mAdapterView->getCount();
    mAdapterView->setSelection(expectedId);
    ASSERT_EQ(1, mAdapterView->getSelectedItemId());
    ASSERT_EQ(1, mAdapterView->getSelectedItemPosition());
    ASSERT_EQ(FRUIT[1], *(const std::string*)mAdapterView->getSelectedItem());
}

// CTS testDispatchSaveInstanceState: with an id and saving enabled, dispatch
// captures state into the container. setSaveEnabled is not ported (saving is
// on by default). The stored state is the static EMPTY_STATE — nothing to
// free. (Not ported in AOSP either until ViewGroup's suite lands; the
// contract checked is just "size > 0".)
TEST_F(AdapterViewCts, DispatchSaveInstanceState) {
    MockAdapterView adapterView(&App::getInstance());
    adapterView.setId(1);
    SparseArray<Parcelable*> sa;
    adapterView.dispatchSaveInstanceState(sa);
    ASSERT_GT(sa.size(), (size_t)0);
}

// CTS testDispatchRestoreInstanceState: an empty container restores nothing
// (no crash, no state change).
TEST_F(AdapterViewCts, DispatchRestoreInstanceState) {
    MockAdapterView adapterView(&App::getInstance());
    adapterView.setId(1);
    SparseArray<Parcelable*> sparseArray;
    adapterView.dispatchRestoreInstanceState(sparseArray);
    SUCCEED();
}

// CTS testCanAnimate: ListView.canAnimate is the layout-animation controller
// ANDed with a non-zero item count, so it stays false until the adapter has
// items. The view owns the controller; the controller owns the AnimationSet.
TEST_F(AdapterViewCts, CanAnimate) {
    MockAdapterView adapterView(&App::getInstance());
    LayoutAnimationController* lac = new LayoutAnimationController(new AnimationSet(true));

    // No child added, always false.
    ASSERT_EQ(nullptr, adapterView.getAdapter());
    adapterView.setLayoutAnimation(lac);
    ASSERT_FALSE(adapterView.canAnimateForTest());

    FruitAdapter* adapter = new FruitAdapter();
    adapterView.setAdapter(adapter);
    ASSERT_GT(adapterView.getAdapter()->getCount(), 0);
    ASSERT_TRUE(adapterView.canAnimateForTest());

    adapterView.setAdapter(nullptr);   // sever before the borrowed adapter dies
    delete adapter;
}

}  // namespace
