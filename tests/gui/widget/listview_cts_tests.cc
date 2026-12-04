// AOSP CTS ListViewTest port (android-16).
// Source: /home/houzh/Android/Cts/tests/tests/widget/src/android/widget/cts/
//   ListViewTest.java (Apache 2.0) — all 52 @Test methods mapped.
//
// FULL @Test LEDGER (AOSP method -> status/mapping):
//   testConstructor ...................... EXECUTABLE Constructor
//        (the android-16 body has no assertions; the port keeps the older
//        wave's default-state arms — no port divergence in them)
//   testConstructorNullContext1 .......... DISABLED_ ConstructorNullContext1
//   testConstructorNullContext2 .......... DISABLED_ ConstructorNullContext2
//   testConstructorNullContext3 .......... DISABLED_ ConstructorNullContext3
//        (AOSP expects NPE; the port's ctor chain derefs the raw Context
//        pointer — pointer UB, not an exception. Kept as divergence cases.)
//   testGetMaxScrollAmount ............... EXECUTABLE GetMaxScrollAmount
//   testAccessDividerHeight .............. EXECUTABLE AccessDividerHeight
//   testAccessItemsCanFocus .............. EXECUTABLE AccessItemsCanFocus
//   testAccessAdapter .................... EXECUTABLE AccessAdapter
//        (android-16 tail: second adapter is the 5-entry name list and the
//        count assertion rides it)
//   testAccessItemChecked ................ EXECUTABLE AccessItemChecked
//        (NONE/SINGLE/MULTIPLE semantics via isItemChecked /
//        getCheckedItemPosition / getCheckedItemCount / clearChoices; the
//        CTS's live SparseBooleanArray reads map to isItemChecked — the same
//        mCheckStates store. The array-face itself is the DISABLED split
//        case below.)
//   + OUT OF SUITE split arm ............. DISABLED_ AccessItemCheckedGetCheckedPositionsArray
//        (getCheckedItemPositions(SparseBooleanArray&) never fills its
//        out-array — framework gap, evidence in the case body)
//   testAccessFooterView ................. EXECUTABLE AccessFooterView
//        (android-16 body: footerDividersEnabled toggles + two footers +
//        remove cascade; the fixture footers are code-built TextViews — the
//        CTS layout's footerview1/2 holders are an activity seam)
//   testAccessHeaderView ................. EXECUTABLE AccessHeaderView
//        (android-16 body: headerDividersEnabled toggles + two headers)
//   testHeaderFooterType ................. EXECUTABLE HeaderFooterType
//        (android-16 body: the mismatch-recording adapter whose position 0
//        reports ITEM_VIEW_TYPE_HEADER_OR_FOOTER; ListView's recycling must
//        never hand the fixed view a foreign convertView)
//   testAccessDivider .................... EXECUTABLE AccessDivider
//        (android-16 tail: setDividerHeight(10) must retarget the swapped
//        divider's bounds — the CTS scenery drawable maps to a ColorDrawable)
//   testSetSelection ..................... EXECUTABLE SetSelection
//        (android-16 asserts selected-item TEXT via getSelectedItem; the
//        position arms from the older wave stay)
//   testPerformItemClick ................. EXECUTABLE PerformItemClick
//        (Mockito click counter -> counter listener; identical coverage)
//   testSaveAndRestoreInstanceState_positionIsRestored
//        ................................. DISABLED_ SaveAndRestoreInstanceStatePositionIsRestored
//        (framework gap: AbsListView.SavedState is not ported — evidence in
//        the case body)
//   testDispatchKeyEvent ................. EXECUTABLE DispatchKeyEvent
//   testRequestChildRectangleOnScreen .... EXECUTABLE RequestChildRectangleOnScreen
//   testCanAnimate ....................... EXECUTABLE CanAnimate
//        (MyListView -> ExposedListView 'using' exposure; the CTS's
//        XML-attrs LayoutAnimationController maps to the Animation ctor)
//   testFindViewTraversal ................ EXECUTABLE FindViewTraversal
//   testFindViewWithTagTraversal ......... EXECUTABLE FindViewWithTagTraversal
//   testRequestLayoutCallsMeasure ........ EXECUTABLE RequestLayoutCallsMeasure
//   testNoSelectableItems ................ EXECUTABLE NoSelectableItems
//   testFullDetachHeaderViewOnScroll ..... EXECUTABLE FullDetachHeaderViewOnScroll
//   testFullDetachHeaderViewOnRelayout ... EXECUTABLE FullDetachHeaderViewOnRelayout
//   testFullDetachHeaderViewOnScrollForFocus
//        ................................. EXECUTABLE FullDetachHeaderViewOnScrollForFocus
//        (CtsKeyEventUtil.sendKeys -> stage()->processKeyEvent DOWN+UP; the
//        list takes focus after layout)
//   testFullyDetachUnusedViewOnScroll .... EXECUTABLE FullyDetachUnusedViewOnScroll
//   testFullyDetachUnusedViewOnReLayout .. EXECUTABLE FullyDetachUnusedViewOnReLayout
//   testFullyDetachUnusedViewOnScrollForFocus
//        ................................. EXECUTABLE FullyDetachUnusedViewOnScrollForFocus
//   testSetPadding ....................... EXECUTABLE SetPadding
//        (android-16 geometry body: 200x100 list, child 200 -> 185 after
//        padding, isLayoutRequested discipline via handleBoundsChange)
//   testResolveRtlOnReAttach ............. EXECUTABLE ResolveRtlOnReAttach
//   testRequestLayoutWithTemporaryDetach . EXECUTABLE RequestLayoutWithTemporaryDetach
//   testJumpDrawables .................... EXECUTABLE JumpDrawables
//        (Mockito spy -> CountingColorDrawable jump/draw counters; the
//        attach jump rides View::onAttachedToWindow -> jumpDrawablesToCurrentState)
//   testTransientStateUnstableIds ........ EXECUTABLE TransientStateUnstableIds
//   testTransientStateStableIds .......... EXECUTABLE TransientStateStableIds
//        (both over ArrayAdapter<std::string> rows; the row TextView is the
//        simple_list_item_1 root, so text reads go through getChildAt casts)
//   testStretchAtTop ..................... EXECUTABLE StretchAtTop
//   testStretchTopAndCatch ............... EXECUTABLE StretchTopAndCatch
//   testStretchAtBottom .................. EXECUTABLE StretchAtBottom
//   testStretchBottomAndCatch ............ EXECUTABLE StretchBottomAndCatch
//   testFlingWhileStretchedTop ........... EXECUTABLE FlingWhileStretchedTop
//   testFlingWhileStretchedBottom ........ EXECUTABLE FlingWhileStretchedBottom
//   testScrollAfterStretch ............... EXECUTABLE ScrollAfterStretch
//   scrollFromRotaryStretchesTop ......... EXECUTABLE ScrollFromRotaryStretchesTop
//   scrollFromMouseDoesNotStretchTop ..... EXECUTABLE ScrollFromMouseDoesNotStretchTop
//   scrollFromRotaryStretchesBottom ...... EXECUTABLE ScrollFromRotaryStretchesBottom
//   scrollFromMouseDoesNotStretchBottom .. EXECUTABLE ScrollFromMouseDoesNotStretchBottom
//   flingUpWhileStretchedAtTop ........... EXECUTABLE FlingUpWhileStretchedAtTop
//   flingDownWhileStretchedAtBottom ...... EXECUTABLE FlingDownWhileStretchedAtBottom
//        (StretchEdgeUtil gesture choreography -> view-local dispatchTouchEvent;
//        UiAutomation injection is the screen seam. The port's EdgeEffect is
//        glow-flavored, but the CTS stretch assertions are behavioral
//        (distance/isFinished/onRelease/onAbsorb) and hold in both flavors.)
//   testSmoothScrollByOffset ............. EXECUTABLE SmoothScrollByOffset
//        (CountDownLatch+listener -> pumpUntil on the visible-range predicate)
//   testGetCheckItemIds .................. EXECUTABLE GetCheckItemIds
//   testAccessOverscrollHeader ........... EXECUTABLE AccessOverscrollHeader
//        (spy draw() -> CountingColorDrawable draw counter)
//   testAccessOverscrollFooter ........... EXECUTABLE AccessOverscrollFooter
//
// OWNERSHIP (C++ translation of the AOSP/GC model — validated against
// AbsListView/RecycleBin: adapter-produced views handed to the list are
// LIST-OWNED (resetList / scrap clear / ~ViewGroup delete them exactly once);
// test code NEVER deletes a view it handed through getView/addHeaderView
// while it is still attached. A header/footers view the list has FULLY
// detached (parent == nullptr, still registered) is test-owned again and is
// deleted by the case. Stack adapters are severed with setAdapter(nullptr)
// before their frame dies.)
//
// Headless idiom: a code-built ListView on the shared GUIEnvironment stage;
// pumpFor/pumpUntil stand in for runOnMainAndDrawSync / PollingCheck. The
// CTS activity fixture (listview_layout.xml: full-screen listview_default +
// the 90x90 listview_stretch) maps to the fixture list plus a per-case
// StretchListView. No VSYNC: every asynchronous scroll/stretch assertion is
// a pumpUntil on a laid-out-state predicate, bounded at 2s per arm.
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include <view/motionevent.h>
#include <view/keyevent.h>
#include <view/viewconfiguration.h>
#include <view/gravity.h>
#include <core/systemclock.h>
#include <widget/framelayout.h>
#include <widget/internal_R.h>
#include <animation/alphaanimation.h>
#include <animation/layoutanimationcontroller.h>
#include "R.h"

using namespace cdroid;

namespace {

// CTS mCountryList (8 entries — the choice/selection arms ride it).
const std::vector<std::string> COUNTRY_LIST = {
        "Argentina", "Australia", "China", "France", "Germany", "Italy",
        "Japan", "United States"};
// CTS mLongCountryList (53 entries — smoothScrollByOffset needs the depth).
const std::vector<std::string> LONG_COUNTRY_LIST = {
        "Argentina", "Australia", "Belize", "Botswana", "Brazil", "Cameroon",
        "China", "Cyprus", "Denmark", "Djibouti", "Ethiopia", "Fiji",
        "Finland", "France", "Gabon", "Germany", "Ghana", "Haiti",
        "Honduras", "Iceland", "India", "Indonesia", "Ireland", "Italy",
        "Japan", "Kiribati", "Laos", "Lesotho", "Liberia", "Malaysia",
        "Mongolia", "Myanmar", "Nauru", "Norway", "Oman", "Pakistan",
        "Philippines", "Portugal", "Romania", "Russia", "Rwanda", "Singapore",
        "Slovakia", "Slovenia", "Somalia", "Swaziland", "Togo", "Tuvalu",
        "Uganda", "Ukraine", "United States", "Vanuatu", "Venezuela",
        "Zimbabwe"};
// CTS mNameList.
const std::vector<std::string> NAME_LIST = {"Jacky", "David", "Kevin",
        "Michael", "Andy"};
// CTS mColorList (Color.* — the stretch list's ColorAdapter rows).
const int COLOR_LIST[] = {(int)0xFF0000FF, (int)0xFF00FFFF, (int)0xFF00FF00,
        (int)0xFFFFFF00, (int)0xFFFF0000, (int)0xFFFF00FF};
const int COLOR_COUNT = (int)(sizeof(COLOR_LIST) / sizeof(COLOR_LIST[0]));

// AOSP ArrayAdapter<std::string> over simple_list_item_1 — the fixture's
// generic rows (keeps the older wave's code-built shape: one TextView row
// per entry, stable identity ids).
class CountryAdapter : public BaseAdapter {
public:
    int getCount() const override { return (int)COUNTRY_LIST.size(); }
    void* getItem(int position) const override {
        return (void*)&COUNTRY_LIST[position];
    }
    long getItemId(int position) const override { return position; }
    bool hasStableIds() const override { return true; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        TextView* tv = dynamic_cast<TextView*>(convertView);
        if (!tv) {
            tv = new TextView(parent->getContext());
            tv->setMinHeight(40);
        }
        tv->setText(COUNTRY_LIST[position]);
        return tv;
    }
};

// CTS MockAdapter<String>: a mutable backing list (items can be removed
// between notifications — the count-collapse legs depend on it).
class MockAdapter : public BaseAdapter {
    std::vector<std::string> mItems;
public:
    void setItems(const std::vector<std::string>& items) { mItems = items; }
    int getCount() const override { return (int)mItems.size(); }
    void* getItem(int position) const override {
        return position < (int)mItems.size() ? (void*)&mItems[position] : nullptr;
    }
    long getItemId(int position) const override { return position; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        TextView* tv = dynamic_cast<TextView*>(convertView);
        if (!tv) tv = new TextView(parent->getContext());
        tv->setText(mItems[position]);
        return tv;
    }
};

// CTS PositionArrayAdapter (testGetCheckItemIds): stable, position ids.
class PositionArrayAdapter : public ArrayAdapter<std::string> {
public:
    PositionArrayAdapter(Context* ctx, const std::vector<std::string>& items)
            : ArrayAdapter<std::string>(ctx,
                    cdroid::internal::R::layout::simple_list_item_1, 0) {
        addAll(items);
    }
    long getItemId(int position) const override { return position; }
    bool hasStableIds() const override { return true; }
};

// CTS StableArrayAdapter (testTransientStateStableIds): stable, hash ids.
class StableArrayAdapter : public ArrayAdapter<std::string> {
public:
    StableArrayAdapter(Context* ctx, const std::vector<std::string>& items)
            : ArrayAdapter<std::string>(ctx,
                    cdroid::internal::R::layout::simple_list_item_1, 0) {
        addAll(items);
    }
    long getItemId(int position) const override {
        return (long)std::hash<std::string>{}(
                *static_cast<const std::string*>(getItem(position)));
    }
    bool hasStableIds() const override { return true; }
};

// CTS testHeaderFooterType's anonymous ArrayAdapter: position 0 is a fixed
// view reporting ITEM_VIEW_TYPE_HEADER_OR_FOOTER; a foreign convertView
// handed at position 0 is recorded as a mismatch.
class HeaderTypeAdapter : public ArrayAdapter<std::string> {
    View* mFixedView;
    int* mMismatch;
public:
    HeaderTypeAdapter(Context* ctx, View* fixedView, int* mismatch,
            const std::vector<std::string>& items)
            : ArrayAdapter<std::string>(ctx,
                    cdroid::internal::R::layout::simple_list_item_1, 0),
              mFixedView(fixedView), mMismatch(mismatch) {
        addAll(items);
    }
    int getCount() const override {
        return ArrayAdapter<std::string>::getCount() + 1;
    }
    int getItemViewType(int position) const override {
        return position == 0 ? AdapterView::ITEM_VIEW_TYPE_HEADER_OR_FOOTER
                : ArrayAdapter<std::string>::getItemViewType(position - 1);
    }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        if (position == 0) {
            if (convertView != nullptr && convertView != mFixedView) {
                (*mMismatch)++;
            }
            return mFixedView;
        }
        return ArrayAdapter<std::string>::getView(position - 1, convertView, parent);
    }
};

// CTS DummyAdapter: special views at the FRONT positions (per-position view
// types), plain 200px-min rows elsewhere. getItem throws upstream — the port
// has no exception face there and no caller reads it; returns nullptr.
// The special views are LIST-OWNED once handed (see file header).
class DummyAdapter : public BaseAdapter {
    int mCount;
    std::vector<View*> mSpecialViews;
public:
    DummyAdapter(int count, std::vector<View*> specialViews = {})
            : mCount(count), mSpecialViews(std::move(specialViews)) {}
    int getCount() const override { return mCount; }
    void* getItem(int position) const override { return nullptr; }
    long getItemId(int position) const override { return 0; }
    int getViewTypeCount() const override {
        return (int)mSpecialViews.size() + 1;
    }
    int getItemViewType(int position) const override {
        return position < (int)mSpecialViews.size() ? position
                : (int)mSpecialViews.size();
    }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        if (position < (int)mSpecialViews.size()) {
            return mSpecialViews[position];
        }
        if (convertView == nullptr) {
            convertView = new View(parent->getContext());
            convertView->setMinimumHeight(200);
        }
        return convertView;
    }
};

// CTS ColorAdapter: 90x50 color rows (listview_stretch content).
class ColorAdapter : public BaseAdapter {
protected:
    std::vector<int> mColors;
    Context* mContext;
public:
    explicit ColorAdapter(Context* ctx, const int* colors, int count)
            : mColors(colors, colors + count), mContext(ctx) {}
    int getCount() const override { return (int)mColors.size(); }
    void* getItem(int position) const override {
        return (void*)&mColors[position];
    }
    long getItemId(int position) const override { return position; }
    bool hasStableIds() const override { return true; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        const int color = mColors[position];
        if (convertView != nullptr) {
            convertView->setBackgroundColor(color);
            return convertView;
        }
        View* view = new View(mContext);
        view->setBackgroundColor(color);
        view->setLayoutParams(new ViewGroup::LayoutParams(90, 50));
        return view;
    }
};

// CTS ClickColorAdapter (testScrollAfterStretch): clickable color rows.
class ClickColorAdapter : public ColorAdapter {
public:
    using ColorAdapter::ColorAdapter;
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        View* view = ColorAdapter::getView(position, convertView, parent);
        view->setOnClickListener([](View&) {});
        return view;
    }
};

// CTS MockView (testRequestLayoutCallsMeasure): records onMeasure calls.
class MockView : public View {
public:
    bool onMeasureCalled = false;
    explicit MockView(Context* ctx) : View(ctx) {}
protected:
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec) override {
        View::onMeasure(widthMeasureSpec, heightMeasureSpec);
        onMeasureCalled = true;
    }
};

class MockViewAdapter : public BaseAdapter {
    const std::vector<std::string>& mItems;
public:
    explicit MockViewAdapter(const std::vector<std::string>& items)
            : mItems(items) {}
    int getCount() const override { return (int)mItems.size(); }
    void* getItem(int position) const override {
        return (void*)&mItems[position];
    }
    long getItemId(int position) const override { return position; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        return new MockView(parent->getContext());
    }
};

// CTS AttachDetachAwareView (android.widget.cts.AttachDetachAwareView).
class AttachDetachAwareView : public View {
public:
    int mOnAttachCount = 0;
    int mOnDetachCount = 0;
    explicit AttachDetachAwareView(Context* ctx) : View(ctx) {}
protected:
    void onAttachedToWindow() override {
        mOnAttachCount++;
        View::onAttachedToWindow();
    }
    void onDetachedFromWindow() override {
        mOnDetachCount++;
        View::onDetachedFromWindow();
    }
};

// CTS TemporarilyDetachableMockView: onStart/onFinishTemporaryDetach must be
// reached ONLY through their dispatch* wrappers (AOSP throws; the port
// records the contract violation instead).
class TemporarilyDetachableMockView : public View {
    bool mIsDispatchingStartTemporaryDetach = false;
    bool mIsDispatchingFinishTemporaryDetach = false;
public:
    bool mStartDetachContractViolated = false;
    bool mFinishDetachContractViolated = false;
    explicit TemporarilyDetachableMockView(Context* ctx) : View(ctx) {}
    void dispatchStartTemporaryDetach() override {
        mIsDispatchingStartTemporaryDetach = true;
        View::dispatchStartTemporaryDetach();
        mIsDispatchingStartTemporaryDetach = false;
    }
    void dispatchFinishTemporaryDetach() override {
        mIsDispatchingFinishTemporaryDetach = true;
        View::dispatchFinishTemporaryDetach();
        mIsDispatchingFinishTemporaryDetach = false;
    }
    void onStartTemporaryDetach() override {
        View::onStartTemporaryDetach();
        if (!mIsDispatchingStartTemporaryDetach) {
            mStartDetachContractViolated = true;
        }
    }
    void onFinishTemporaryDetach() override {
        View::onFinishTemporaryDetach();
        if (!mIsDispatchingFinishTemporaryDetach) {
            mFinishDetachContractViolated = true;
        }
    }
};

// CTS TemporarilyDetachableMockViewAdapter: one fixed 40px row per item.
// The fixed views are handed to the list and become LIST-OWNED — the adapter
// only ever lends them (AOSP relies on GC for exactly this).
class TemporarilyDetachableMockViewAdapter : public BaseAdapter {
    std::vector<TemporarilyDetachableMockView*> mViews;
public:
    TemporarilyDetachableMockViewAdapter(Context* ctx,
            const std::vector<std::string>& items) {
        for (size_t i = 0; i < items.size(); i++) {
            mViews.push_back(new TemporarilyDetachableMockView(ctx));
            mViews[i]->setFocusable(true);
        }
    }
    int getCount() const override { return (int)mViews.size(); }
    void* getItem(int position) const override { return mViews[position]; }
    long getItemId(int position) const override { return position; }
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        View* result = mViews[position];
        result->setLayoutParams(new ViewGroup::LayoutParams(
                ViewGroup::LayoutParams::MATCH_PARENT, 40));
        return result;
    }
};

// CTS ArrayAdapterWithMockDrawable (testJumpDrawables): Mockito spy ->
// counting drawable. Backgrounds are child-owned once set (host-owned rule);
// counters are read back through the live children.
class CountingColorDrawable : public ColorDrawable {
public:
    int mJumpCount = 0;
    int mDrawCount = 0;
    explicit CountingColorDrawable(int color) : ColorDrawable(color) {}
    void jumpToCurrentState() override {
        mJumpCount++;
        ColorDrawable::jumpToCurrentState();
    }
    void draw(Canvas& canvas) override {
        mDrawCount++;
        ColorDrawable::draw(canvas);
    }
};

class ArrayAdapterWithMockDrawable : public ArrayAdapter<std::string> {
public:
    explicit ArrayAdapterWithMockDrawable(Context* ctx)
            : ArrayAdapter<std::string>(ctx,
                    cdroid::internal::R::layout::simple_list_item_1, 0) {}
    View* getView(int position, View* convertView, ViewGroup* parent) override {
        View* view = ArrayAdapter<std::string>::getView(position, convertView, parent);
        if (convertView == nullptr && view->getBackground() == nullptr) {
            view->setBackground(new CountingColorDrawable(0xFF000000));
        }
        return view;
    }
};

// CTS NoReleaseEdgeEffect (StretchEdgeUtil.kt).
class NoReleaseEdgeEffect : public EdgeEffect {
public:
    bool pauseRelease = true;
    bool onReleaseCalled = false;
    bool onPullDistanceCalled = false;
    explicit NoReleaseEdgeEffect(Context* ctx) : EdgeEffect(ctx) {}
    float onPullDistance(float deltaDistance, float displacement) override {
        onPullDistanceCalled = true;
        return EdgeEffect::onPullDistance(deltaDistance, displacement);
    }
    void onRelease() override {
        onReleaseCalled = true;
        if (!pauseRelease) {
            EdgeEffect::onRelease();
        }
    }
};

// CTS CaptureOnReleaseEdgeEffect.
class CaptureOnReleaseEdgeEffect : public EdgeEffect {
public:
    bool onReleaseCalled = false;
    explicit CaptureOnReleaseEdgeEffect(Context* ctx) : EdgeEffect(ctx) {}
    void onRelease() override {
        onReleaseCalled = true;
        EdgeEffect::onRelease();
    }
};

// CTS ScrollViewTest.CaptureOnAbsorbEdgeEffect.
class CaptureOnAbsorbEdgeEffect : public EdgeEffect {
public:
    int onAbsorbVelocity = 0;
    int onAbsorbCalls = 0;
    explicit CaptureOnAbsorbEdgeEffect(Context* ctx) : EdgeEffect(ctx) {}
    void onAbsorb(int velocity) override {
        onAbsorbVelocity = velocity;
        onAbsorbCalls++;
        EdgeEffect::onAbsorb(velocity);
    }
};

// CTS MyListView: exposes the protected hooks under test.
class ExposedListView : public ListView {
public:
    using ListView::ListView;
    using ListView::canAnimate;
    using ListView::findViewTraversal;
    using View::findViewWithTagTraversal;
};

// The stretch fixture's ListView: 90x90 centered (listview_layout.xml's
// listview_stretch), with installable edge glows (AOSP assigns the
// package-visible mEdgeGlowTop/Bottom fields from the test).
class StretchListView : public ListView {
public:
    using ListView::ListView;
    void installTopGlow(EdgeEffect* effect) {
        delete mEdgeGlowTop;
        mEdgeGlowTop = effect;   // list-owned from here (AbsListView dtor)
    }
    void installBottomGlow(EdgeEffect* effect) {
        delete mEdgeGlowBottom;
        mEdgeGlowBottom = effect;
    }
};

class ListViewCts : public testing::Test {
protected:
    ListView* mListView = nullptr;
    Adapter* mAdapter = nullptr;
    // Fixture-field scroll state (AOSP's scrollStateValue[0]): closures the
    // view stores must not outlive the fixture through TearDown's pumps.
    int mScrollState = -1;

    void SetUp() override {
        mListView = new ListView(&App::getInstance());
        mListView->setMinimumHeight(400);
        /* Explicit geometry (campaign convention): a bare addView on the
         * 0-wide shared pane lays the list out 0x0 - no children ever
         * materialize, headers never attach, and a case whose ASSERT aborts
         * early then skips its setAdapter(nullptr) sever, leaving TearDown's
         * detach walking the header-wrap's dangling inner adapter. */
        GUIEnvironment::content()->addView(mListView, 0,
                new FrameLayout::LayoutParams(
                        ViewGroup::LayoutParams::MATCH_PARENT, 320));
        pumpFor(150);
    }

    void TearDown() override {
        // Remove and delete synchronously: the stage is shared across cases.
        // (No blanket sever here: a case that deleted an info-listed header
        // leaves the info entry dangling, and the sever's clearRecycledState
        // walks it - cases sever BEFORE deleting their header views.)
        GUIEnvironment::content()->removeView(mListView);
        delete mListView;
        delete mAdapter;
        mListView = nullptr;
        mAdapter = nullptr;
        pumpFor(50);
    }

    void setAdapter() {
        mAdapter = new CountryAdapter();
        mListView->setAdapter(mAdapter);
        pumpFor(150);
    }

    // One injected pointer event (Instrumentation.sendPointerSync): dispatch
    // through the list itself, view-local coordinates (abslistview suite
    // idiom — the screen seam of UiAutomation injection maps 1:1 here).
    void dispatchTouch(ListView* list, int action, float x, float y,
            nsecs_t downTime, nsecs_t eventTime) {
        MotionEvent* event = MotionEvent::obtain(downTime, eventTime, action,
                x, y, 0);
        list->dispatchTouchEvent(*event);
        event->recycle();
    }

    // AOSP sendKeyDownUpSync (CtsKeyEventUtil.sendKeys): a DOWN+UP KeyEvent
    // pair through the WINDOW's key entry so the whole dispatch stack runs.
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

    // StretchEdgeUtil.emulateDragGesture: DOWN, moveEventCount MOVEs spread
    // over dragDurationMs (the first MOVE sits at the drag's own fraction 0),
    // UP at the end point. View-local, pace kept with pumps.
    void emulateDragGesture(ListView* list, float startX, float startY,
            int dragAmountX, int dragAmountY, int dragDurationMs,
            int moveEventCount, const std::function<void()>& beforeUp = nullptr) {
        const nsecs_t downTime = SystemClock::uptimeMillis();
        const float dragEndX = startX + dragAmountX;
        const float dragEndY = startY + dragAmountY;
        dispatchTouch(list, MotionEvent::ACTION_DOWN, startX, startY,
                downTime, downTime);
        /* Keep the injected event times strictly increasing. uptimeMillis()
         * has millisecond granularity and a fast drag can put two samples in
         * the same tick; a zero dt makes VelocityTracker's least-squares arm
         * skip the sample (or the impulse arm return 0), so the fling either
         * disappears or absorbs a velocity the gesture never had. One tick of
         * separation is enough for the AOSP estimator to behave. */
        nsecs_t lastEventTime = downTime;
        auto nextEventTime = [&lastEventTime]() {
            const nsecs_t now = SystemClock::uptimeMillis();
            lastEventTime = (now > lastEventTime) ? now : lastEventTime + 1;
            return lastEventTime;
        };
        const int stepMs = dragDurationMs / moveEventCount;
        for (int i = 0; i < moveEventCount; i++) {
            const float moveX = startX + (dragAmountX * i / (float)moveEventCount);
            const float moveY = startY + (dragAmountY * i / (float)moveEventCount);
            pumpFor(stepMs);
            dispatchTouch(list, MotionEvent::ACTION_MOVE, moveX, moveY,
                    downTime, nextEventTime());
        }
        if (beforeUp) beforeUp();
        dispatchTouch(list, MotionEvent::ACTION_UP, dragEndX, dragEndY,
                downTime, nextEventTime());
        pumpFrames(5, 16);   // runOnMainAndDrawSync after the injection
    }

    // StretchEdgeUtil.fling: a 16ms drag of (deltaX, deltaY) — fast enough
    // that the UP always flings.
    void flingGesture(ListView* list, int deltaX, int deltaY,
            const std::function<void()>& beforeUp = nullptr) {
        const float x = list->getWidth() / 2.f;
        const float y = list->getHeight() / 2.f;
        emulateDragGesture(list, x, y, deltaX, deltaY, 16, 4, beforeUp);
    }

    /* Fling that guarantees the edge is pulled before the release. The stretch
     * twins need a live (non-finished) edge at UP; on a slow VM the injected
     * travel can be spent scrolling back to the edge, so the effect reads
     * distance=0/finished=true at UP, the absorb arm is skipped, and the case
     * times out after 20s (measured: firstVisible=4, the fling then rolled the
     * list the other way). Extend the drag in place — same direction, more
     * MOVEs — until the effect reports a pull, then release at the extended
     * point with a fast, strictly increasing event timebase. */
    void flingGesturePulling(ListView* list, EdgeEffect* edge, int deltaX, int deltaY) {
        /* Opt-in trace (CDROID_FLING_TRACE=1): the absorb flake is rare (~1 in
         * 15 runs on a slow VM), so a permanent dump would drown the logs. With
         * the switch on, every injected MOVE records the position and the edge
         * state, which is what a rare failure needs to be explained offline. */
        static const bool trace = getenv("CDROID_FLING_TRACE") != nullptr;
        auto tracePoint = [&](const char* tag, int idx, float px, float py) {
            if (trace) {
                fprintf(stderr, "FLING_TRACE %s i=%d x=%.1f y=%.1f dist=%.3f finished=%d first=%d scrollY=%d\n",
                        tag, idx, px, py, edge->getDistance(), (int) edge->isFinished(),
                        list->getFirstVisiblePosition(), list->getScrollY());
            }
        };
        const float x = list->getWidth() / 2.f;
        const float y = list->getHeight() / 2.f;
        const nsecs_t downTime = SystemClock::uptimeMillis();
        /* Synthetic strictly-increasing event timebase. The gesture's own
         * contract is "a 16ms fast drag" - wall-clock timestamps made the
         * computed velocity machine-dependent: on a fast host two samples
         * landed in the same millisecond (dt=0, the LSQ arm skipped them),
         * while on a slow VM the real gaps spread the same 300px over
         * hundreds of milliseconds, so the tracker's recent window held only
         * {last move, UP-at-the-same-position} and the velocity collapsed to
         * 0 - no fling arm qualified and the absorb never fired
         * (CDROID_FAKE_SLOW=100 reproduces it on any host). A synthetic
         * timebase is deterministic on both ends: the velocity is always
         * 300px per 16ms span. */
        nsecs_t synthEventTime = downTime;
        auto nextEventTime = [&synthEventTime]() {
            synthEventTime += 4;   // monotone by construction, independent of the wall clock
            return synthEventTime;
        };
        dispatchTouch(list, MotionEvent::ACTION_DOWN, x, y, downTime, downTime);
        tracePoint("down", -1, x, y);
        /* Diagnostic knob: simulate the slow-VM inter-event gap so the
         * velocity starvation shape (real-clock timestamps spread over a long
         * span => computed fling velocity under the minimum) reproduces on a
         * fast host. CDROID_FAKE_SLOW=<ms> pads every pump between moves. */
        static const int fakeSlow = getenv("CDROID_FAKE_SLOW") ? atoi(getenv("CDROID_FAKE_SLOW")) : 0;
        float fx = x, fy = y;
        for (int i = 0; i < 4; i++) {
            fx = x + deltaX * i / 4.f;
            fy = y + deltaY * i / 4.f;
            pumpFor(4 + fakeSlow);
            dispatchTouch(list, MotionEvent::ACTION_MOVE, fx, fy, downTime, nextEventTime());
            tracePoint("move", i, fx, fy);
        }
        const float stepX = deltaX / 4.f;
        const float stepY = deltaY / 4.f;
        for (int extra = 0; extra < 8 && edge->getDistance() <= 0.f; extra++) {
            fx += stepX;
            fy += stepY;
            pumpFor(4 + fakeSlow);
            dispatchTouch(list, MotionEvent::ACTION_MOVE, fx, fy, downTime, nextEventTime());
            tracePoint("extra", extra, fx, fy);
        }
        ASSERT_GT(edge->getDistance(), 0.f)
                << "no stretch even after the extended drag: firstVisible="
                << list->getFirstVisiblePosition() << " scrollY=" << list->getScrollY();
        /* CTS contract (StretchEdgeUtil.emulateDragGesture:248-316): the UP
         * lands at the DRAG ENDPOINT - one step beyond the last move - so the
         * tracker's final sample is another +step/4ms of positive velocity,
         * never a same-position zero-displacement sample diluting the fit. */
        tracePoint("preup", -1, fx + stepX, fy + stepY);
        dispatchTouch(list, MotionEvent::ACTION_UP, fx + stepX, fy + stepY,
                downTime, nextEventTime());
        tracePoint("postup", -1, fx + stepX, fy + stepY);   // immediate post-UP state (before settling)
        pumpFrames(5, 16);   // runOnMainAndDrawSync after the injection
        tracePoint("done", -1, fx, fy);
    }

    // StretchEdgeUtil.dragStretches (the cases assert distance > 0 after).
    void dragStretches(ListView* list, int dragX, int dragY) {
        const float x = list->getWidth() / 2.f;
        const float y = list->getHeight() / 2.f;
        emulateDragGesture(list, x, y, dragX, dragY, 160, 20);
    }

    // StretchEdgeUtil.executeWhileDragging: DOWN, 5 MOVEs to the middle,
    // duringDrag, 5 MOVEs to the end, beforeUp, UP.
    void executeWhileDragging(ListView* list, int dragY,
            const std::function<void()>& duringDrag,
            const std::function<void()>& beforeUp) {
        const nsecs_t downTime = SystemClock::uptimeMillis();
        const float screenX = list->getWidth() / 2.f;
        const float screenY = list->getHeight() / 2.f;
        dispatchTouch(list, MotionEvent::ACTION_DOWN, screenX, screenY,
                downTime, downTime);

        const float middleY = screenY + dragY / 2.f;
        for (int i = 0; i < 5; i++) {
            const float moveY = screenY + (dragY / 2.f) * i / 5.f;
            pumpFor(4);
            dispatchTouch(list, MotionEvent::ACTION_MOVE, screenX, moveY,
                    downTime, SystemClock::uptimeMillis());
        }
        if (duringDrag) duringDrag();

        const float endY = screenY + dragY;
        for (int i = 0; i < 5; i++) {
            const float moveY = middleY + (dragY / 2.f) * i / 5.f;
            pumpFor(4);
            dispatchTouch(list, MotionEvent::ACTION_MOVE, screenX, moveY,
                    downTime, SystemClock::uptimeMillis());
        }
        if (beforeUp) beforeUp();

        dispatchTouch(list, MotionEvent::ACTION_UP, screenX, endY,
                downTime, downTime + 50);
        pumpFor(80);
    }

    // CTS createScrollEvent: an ACTION_SCROLL event on TOOL_TYPE_MOUSE with
    // AXIS_SCROLL (rotary encoder) or AXIS_VSCROLL (mouse).
    MotionEvent* createScrollEvent(float scrollAmount, int source) {
        PointerProperties props;
        props.id = 0;
        props.toolType = MotionEvent::TOOL_TYPE_MOUSE;
        PointerCoords coords;
        const int axis = (source == InputDevice::SOURCE_ROTARY_ENCODER)
                ? MotionEvent::AXIS_SCROLL : MotionEvent::AXIS_VSCROLL;
        coords.setAxisValue(axis, scrollAmount);
        return MotionEvent::obtain(0, 0, MotionEvent::ACTION_SCROLL, 1,
                &props, &coords, 0, 0, 0.f, 0.f, 0, 0, source, 0);
    }

    // CTS showOnlyStretch: hide the default list, surface the 90x90 stretch
    // list with ColorAdapter rows and no divider. Caller deletes the
    // adapters after hideStretch().
    StretchListView* showOnlyStretch(ColorAdapter* adapter) {
        mListView->setVisibility(View::GONE);
        StretchListView* stretch = new StretchListView(&App::getInstance());
        stretch->setLayoutParams(new FrameLayout::LayoutParams(90, 90,
                Gravity::CENTER));
        GUIEnvironment::content()->addView(stretch);
        stretch->setAdapter(adapter);
        stretch->setDivider(nullptr);
        stretch->setDividerHeight(0);
        /* Settled-at-top is part of the stretch contract: a fast downward
         * fling only absorbs when the list starts at position 0. Waiting for
         * childCount alone let a slow machine begin the gesture mid-list
         * (VM diagnostic: firstVisible=4) — the travel then scrolled instead
         * of stretching. */
        pumpUntil([stretch] {
            return stretch->getWidth() == 90 && stretch->getChildCount() > 0
                    && stretch->getFirstVisiblePosition() == 0;
        }, 2000);
        EXPECT_EQ(0, stretch->getFirstVisiblePosition())
                << "stretch list did not settle at the top";
        return stretch;
    }

    void hideStretch(StretchListView* stretch) {
        GUIEnvironment::content()->removeView(stretch);
        delete stretch;
        mListView->setVisibility(View::VISIBLE);
        pumpFor(50);
    }

    // CTS scrollToBottomOfStretch: 50px scrolls until the last color row is
    // the row under y=40 (bounded — the AOSP do/while has no guard).
    void scrollToBottomOfStretch(StretchListView* stretch) {
        const int lastPosition = COLOR_COUNT - 1;
        for (int guard = 0; guard < 40; guard++) {
            if (stretch->pointToPosition(0, 40) == lastPosition) return;
            stretch->scrollListBy(50);
        }
    }

    // Selected-item text (AOSP (String) mListView.getSelectedItem()).
    // getSelectedItem() is NULL until a layout lands the selection (AOSP
    // returns null the same way) - a hard deref crashed instead of failing
    // the assert when the layout hadn't caught up under combined-suite load
    // (6-suite combo: ActvCts first). Null-checked with a clear failure.
    static const std::string selectedItemText(ListView* list) {
        return static_cast<const std::string*>(list->getSelectedItem())
                ? *static_cast<const std::string*>(list->getSelectedItem()) : std::string();
    }
    static bool hasSelectedItem(ListView* list) {
        return list->getSelectedItem() != nullptr;
    }
};

// --- testConstructor ----------------------------------------------------------

TEST_F(ListViewCts, Constructor) {
    // AOSP testConstructor: sane post-ctor defaults (the android-16 body is
    // bare construction; these arms carried over from the older wave).
    ASSERT_NE(nullptr, mListView->getDivider());
    ASSERT_TRUE(mListView->areHeaderDividersEnabled());
    ASSERT_TRUE(mListView->areFooterDividersEnabled());
    ASSERT_FALSE(mListView->isStackFromBottom());
    ASSERT_EQ(AbsListView::TRANSCRIPT_MODE_DISABLED, mListView->getTranscriptMode());
}

// AOSP testConstructorNullContext1/2/3 expect NullPointerException; the View ctor
// now guards the null Context with std::invalid_argument (the NPE translation).
TEST_F(ListViewCts, ConstructorNullContext1) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ ListView w(nullptr); }, std::invalid_argument);
}

TEST_F(ListViewCts, ConstructorNullContext2) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ ListView w(nullptr, nullptr); }, std::invalid_argument);
}

TEST_F(ListViewCts, ConstructorNullContext3) {
    // AOSP CTS: null context -> NullPointerException; the port's
    // translation is the View ctor's std::invalid_argument (view.cc).
    EXPECT_THROW({ ListView w(nullptr, nullptr, -1); }, std::invalid_argument);
}

// --- testGetMaxScrollAmount ---------------------------------------------------

TEST_F(ListViewCts, GetMaxScrollAmount) {
    setAdapter();
    ASSERT_GT(mListView->getMaxScrollAmount(), 0);

    // Zero-height: no vertical room, max scroll collapses to 0.
    mListView->getLayoutParams()->height = 0;
    mListView->requestLayout();
    pumpFor(150);
    ASSERT_EQ(0, mListView->getHeight());
    ASSERT_EQ(0, mListView->getMaxScrollAmount());
}

// --- testAccessDividerHeight --------------------------------------------------

TEST_F(ListViewCts, AccessDividerHeight) {
    setAdapter();
    Drawable* d = mListView->getDivider();
    ASSERT_NE(nullptr, d);
    pumpFor(100);
    Rect r = d->getBounds();
    ASSERT_GT(r.bottom() - r.top, 0);   // divider laid out with intrinsic height

    mListView->setDividerHeight(20);
    pumpFor(150);
    ASSERT_EQ(20, mListView->getDividerHeight());
    r = d->getBounds();
    ASSERT_EQ(20, r.bottom() - r.top);

    mListView->setDividerHeight(10);
    pumpFor(150);
    ASSERT_EQ(10, mListView->getDividerHeight());
    r = d->getBounds();
    ASSERT_EQ(10, r.bottom() - r.top);
}

// --- testAccessItemsCanFocus --------------------------------------------------

TEST_F(ListViewCts, AccessItemsCanFocus) {
    mListView->setItemsCanFocus(true);
    ASSERT_TRUE(mListView->getItemsCanFocus());
    mListView->setItemsCanFocus(false);
    ASSERT_FALSE(mListView->getItemsCanFocus());
}

// --- testAccessAdapter --------------------------------------------------------

TEST_F(ListViewCts, AccessAdapter) {
    setAdapter();
    ASSERT_EQ(mAdapter, mListView->getAdapter());
    ASSERT_EQ((int)COUNTRY_LIST.size(), mListView->getCount());

    // AOSP swaps to the 5-entry name adapter and asserts the new count.
    ArrayAdapter<std::string>* names = new ArrayAdapter<std::string>(
            &App::getInstance(),
            cdroid::internal::R::layout::simple_list_item_1, 0);
    names->addAll(NAME_LIST);
    mListView->setAdapter(names);
    pumpFor(150);
    ASSERT_EQ(names, mListView->getAdapter());
    ASSERT_EQ((int)NAME_LIST.size(), mListView->getCount());
    delete mAdapter;
    mAdapter = names;   // TearDown frees whichever is installed
}

// --- testAccessItemChecked ----------------------------------------------------

TEST_F(ListViewCts, AccessItemChecked) {
    // NONE mode
    mListView->setChoiceMode(ListView::CHOICE_MODE_NONE);
    ASSERT_EQ(ListView::CHOICE_MODE_NONE, mListView->getChoiceMode());

    mListView->setItemChecked(1, true);
    ASSERT_EQ(AdapterView::INVALID_POSITION, mListView->getCheckedItemPosition());
    ASSERT_FALSE(mListView->isItemChecked(1));

    // SINGLE mode
    mListView->setChoiceMode(ListView::CHOICE_MODE_SINGLE);
    ASSERT_EQ(ListView::CHOICE_MODE_SINGLE, mListView->getChoiceMode());

    mListView->setItemChecked(2, true);
    ASSERT_EQ(2, mListView->getCheckedItemPosition());
    ASSERT_TRUE(mListView->isItemChecked(2));

    mListView->setItemChecked(3, true);
    ASSERT_EQ(3, mListView->getCheckedItemPosition());
    ASSERT_TRUE(mListView->isItemChecked(3));
    ASSERT_FALSE(mListView->isItemChecked(2));

    // attempt to uncheck an item that was never checked
    mListView->setItemChecked(4, false);
    ASSERT_EQ(3, mListView->getCheckedItemPosition());
    ASSERT_FALSE(mListView->isItemChecked(4));
    ASSERT_TRUE(mListView->isItemChecked(3));
    ASSERT_FALSE(mListView->isItemChecked(2));

    mListView->setItemChecked(4, true);
    ASSERT_TRUE(mListView->isItemChecked(4));
    mListView->clearChoices();
    ASSERT_EQ(AdapterView::INVALID_POSITION, mListView->getCheckedItemPosition());
    ASSERT_FALSE(mListView->isItemChecked(4));

    // MULTIPLE mode
    mListView->setChoiceMode(ListView::CHOICE_MODE_MULTIPLE);
    ASSERT_EQ(ListView::CHOICE_MODE_MULTIPLE, mListView->getChoiceMode());

    mListView->setItemChecked(1, true);
    // AOSP reads its live SparseBooleanArray; the same store is exposed by
    // isItemChecked (see the DISABLED split case for the array face itself).
    ASSERT_EQ(AdapterView::INVALID_POSITION, mListView->getCheckedItemPosition());
    ASSERT_TRUE(mListView->isItemChecked(1));
    ASSERT_FALSE(mListView->isItemChecked(2));

    mListView->setItemChecked(2, true);
    mListView->setItemChecked(3, false);
    mListView->setItemChecked(4, true);

    ASSERT_TRUE(mListView->isItemChecked(1));
    ASSERT_TRUE(mListView->isItemChecked(2));
    ASSERT_FALSE(mListView->isItemChecked(3));
    ASSERT_TRUE(mListView->isItemChecked(4));

    mListView->clearChoices();
    ASSERT_FALSE(mListView->isItemChecked(1));
    ASSERT_FALSE(mListView->isItemChecked(2));
    ASSERT_FALSE(mListView->isItemChecked(3));
    ASSERT_FALSE(mListView->isItemChecked(4));
}

// SPLIT arm of testAccessItemChecked (OUT OF SUITE extra, ACTV precedent):
// the CTS asserts the CONTENT of the array returned by
// getCheckedItemPositions() (AOSP AbsListView.java:1097-1102 returns the
// live mCheckStates reference). The port face
// AbsListView::getCheckedItemPositions(SparseBooleanArray&) (abslistview.cc)
// never fills its out-array — it only returns the size — so every
// array.get(n) assertion would read an empty snapshot. Framework gap; the
// executable case above covers the same state through isItemChecked.
TEST_F(ListViewCts, AccessItemCheckedGetCheckedPositionsArray) {
    mListView->setChoiceMode(ListView::CHOICE_MODE_MULTIPLE);
    mListView->setItemChecked(1, true);
    SparseBooleanArray array;
    mListView->getCheckedItemPositions(array);
    // EXPECTED (AOSP): array.get(1) == true, array.get(2) == false.
    // ACTUAL port: array is left empty by the getter.
    ASSERT_TRUE(array.get(1, false));
    ASSERT_FALSE(array.get(2, false));
}

// --- testAccessFooterView -----------------------------------------------------

TEST_F(ListViewCts, AccessFooterView) {
    TextView* footerView1 = new TextView(&App::getInstance());
    footerView1->setText("footerview1");
    TextView* footerView2 = new TextView(&App::getInstance());
    footerView2->setText("footerview2");

    mListView->setFooterDividersEnabled(true);
    ASSERT_TRUE(mListView->areFooterDividersEnabled());
    ASSERT_EQ(0, mListView->getFooterViewsCount());

    mListView->addFooterView(footerView1, nullptr, true);
    ASSERT_TRUE(mListView->areFooterDividersEnabled());
    ASSERT_EQ(1, mListView->getFooterViewsCount());

    mListView->setFooterDividersEnabled(false);
    mListView->addFooterView(footerView2);
    ASSERT_FALSE(mListView->areFooterDividersEnabled());
    ASSERT_EQ(2, mListView->getFooterViewsCount());

    setAdapter();

    mListView->removeFooterView(footerView1);
    pumpFor(150);
    ASSERT_FALSE(mListView->areFooterDividersEnabled());
    ASSERT_EQ(1, mListView->getFooterViewsCount());
    delete footerView1;   // removed from the list: ours again

    mListView->removeFooterView(footerView2);
    pumpFor(150);
    ASSERT_FALSE(mListView->areFooterDividersEnabled());
    ASSERT_EQ(0, mListView->getFooterViewsCount());
    delete footerView2;
}

// --- testAccessHeaderView -----------------------------------------------------

TEST_F(ListViewCts, AccessHeaderView) {
    TextView* headerView1 = new TextView(&App::getInstance());
    headerView1->setText("headerview1");
    TextView* headerView2 = new TextView(&App::getInstance());
    headerView2->setText("headerview2");

    mListView->setHeaderDividersEnabled(true);
    ASSERT_TRUE(mListView->areHeaderDividersEnabled());
    ASSERT_EQ(0, mListView->getHeaderViewsCount());

    mListView->addHeaderView(headerView2, nullptr, true);
    ASSERT_TRUE(mListView->areHeaderDividersEnabled());
    ASSERT_EQ(1, mListView->getHeaderViewsCount());

    mListView->setHeaderDividersEnabled(false);
    mListView->addHeaderView(headerView1);
    ASSERT_FALSE(mListView->areHeaderDividersEnabled());
    ASSERT_EQ(2, mListView->getHeaderViewsCount());

    mListView->removeHeaderView(headerView2);
    pumpFor(150);
    ASSERT_FALSE(mListView->areHeaderDividersEnabled());
    ASSERT_EQ(1, mListView->getHeaderViewsCount());
    delete headerView2;   // removed: ours again

    // headerView1 is STILL in the info list - and the list's dtor frees the
    // INFO structs without the views (the established contract), so the view
    // is ours: remove it from the list, then free it (vg definite 2456B).
    mListView->removeHeaderView(headerView1);
    pumpFor(50);
    ASSERT_EQ(0, mListView->getHeaderViewsCount());
    delete headerView1;
}

// --- testHeaderFooterType -----------------------------------------------------

TEST_F(ListViewCts, HeaderFooterType) {
    // android-16 body: the adapter's fixed position-0 view must never be
    // handed a foreign convertView while it reports HEADER_OR_FOOTER type.
    TextView* fixedView = new TextView(&App::getInstance());
    fixedView->setText("fixed header-type row");
    int mismatch = 0;
    HeaderTypeAdapter adapter(&App::getInstance(), fixedView, &mismatch,
            NAME_LIST);

    mListView->setAdapter(&adapter);
    pumpFor(150);
    adapter.notifyDataSetChanged();
    pumpFor(150);
    ASSERT_EQ(0, mismatch);

    // Sever the stack adapter before the frame dies (AOSP leans on GC); the
    // resetList that follows deletes the still-attached fixedView — the list
    // owns it from the moment the adapter handed it over.
    mListView->setAdapter(nullptr);
    pumpFor(50);
}

// --- testAccessDivider --------------------------------------------------------

TEST_F(ListViewCts, AccessDivider) {
    setAdapter();
    Drawable* defaultDrawable = mListView->getDivider();
    ASSERT_NE(nullptr, defaultDrawable);
    pumpFor(100);
    Rect r = defaultDrawable->getBounds();
    ASSERT_GT(r.bottom() - r.top, 0);

    // AOSP swaps in R.drawable.scenery; a ColorDrawable is the seam-free
    // equivalent. Handing it over transfers ownership (guarded takeover).
    CountingColorDrawable* d = new CountingColorDrawable(0xFF00FF00);
    mListView->setDivider(d);
    pumpFor(100);
    ASSERT_EQ(d, mListView->getDivider());

    // android-16 tail: a later setDividerHeight retargets the swapped
    // divider's bounds (the CTS's d.getBounds().height() == 10 arm).
    mListView->setDividerHeight(10);
    pumpFor(150);
    ASSERT_EQ(10, mListView->getDividerHeight());
    ASSERT_EQ(10, d->getBounds().height);   // port Rect: height is a field
}

// --- testSetSelection ---------------------------------------------------------

TEST_F(ListViewCts, SetSelection) {
    setAdapter();

    mListView->setSelection(1);
    pumpFor(150);
    ASSERT_EQ(1, mListView->getSelectedItemPosition());
    ASSERT_EQ(mAdapter->getItemId(1), mListView->getSelectedItemId());
    ASSERT_EQ(COUNTRY_LIST[1], selectedItemText(mListView));

    mListView->setSelectionFromTop(5, 0);
    pumpFor(150);
    ASSERT_EQ(5, mListView->getSelectedItemPosition());
    ASSERT_EQ(COUNTRY_LIST[5], selectedItemText(mListView));

    mListView->setSelectionAfterHeaderView();
    pumpFor(150);
    ASSERT_EQ(0, mListView->getSelectedItemPosition());
    ASSERT_EQ(COUNTRY_LIST[0], selectedItemText(mListView));
}

// --- testPerformItemClick -----------------------------------------------------

TEST_F(ListViewCts, PerformItemClick) {
    setAdapter();
    mListView->setChoiceMode(ListView::CHOICE_MODE_SINGLE);
    mListView->setSelection(2);
    pumpFor(100);

    TextView* row = dynamic_cast<TextView*>(mAdapter->getView(2, nullptr, mListView));
    ASSERT_NE(nullptr, row);
    ASSERT_EQ(COUNTRY_LIST[2], std::string(row->getText()));
    const long itemId = mAdapter->getItemId(2);
    ASSERT_EQ(2, itemId);

    int clicks = 0;
    AdapterView::OnItemClickListener listener =
            [&clicks](AdapterView& parent, View& view, int position, long id) {
                clicks++;
            };
    mListView->setOnItemClickListener(listener);
    ASSERT_EQ(0, clicks);

    mListView->performItemClick(*row, 2, itemId);
    ASSERT_EQ(1, clicks);

    mListView->performItemClick(*row, 2, itemId);
    ASSERT_EQ(2, clicks);
    delete row;   // created by the test via getView, never attached
}

// --- testSaveAndRestoreInstanceState_positionIsRestored ----------------------

// Framework gap: AOSP AbsListView.SavedState (android-36
// AbsListView.java:1797 `static class SavedState extends BaseSavedState`
// carrying selectedPosition/firstId/viewTop/position + the checked-id
// bundle, saved by AbsListView.onSaveInstanceState and applied by
// AbsListView::SavedState landed (AOSP AbsListView.java:1797-1887, the
// save/restore pair on AbsListView) — the restored selection holds.
TEST_F(ListViewCts, SaveAndRestoreInstanceStatePositionIsRestored) {
    setAdapter();
    EXPECT_EQ(0, mListView->getSelectedItemPosition());

    const int positionToTest = (int)COUNTRY_LIST.size() - 1;
    mListView->setSelection(positionToTest);
    EXPECT_EQ(positionToTest, mListView->getSelectedItemPosition());
    Parcelable* savedState = mListView->onSaveInstanceState();

    mListView->setSelection(positionToTest - 1);
    EXPECT_EQ(positionToTest - 1, mListView->getSelectedItemPosition());

    mListView->onRestoreInstanceState(*savedState);
    // AOSP instrumentation waits for idle after restore (the requestLayout
    // the restore issues lands through the traversal frame); pump here the
    // same way before laying the list out directly.
    pumpFor(50);
    const int spec = MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY);
    mListView->measure(spec, spec);
    mListView->layout(0, 0, 100, 100);
    EXPECT_EQ(positionToTest, mListView->getSelectedItemPosition());
    delete savedState;
}

// --- testDispatchKeyEvent -----------------------------------------------------

TEST_F(ListViewCts, DispatchKeyEvent) {
    setAdapter();
    mListView->requestFocus();
    pumpFor(80);
    ASSERT_TRUE(mListView->hasFocus());

    mListView->setSelection(1);
    pumpUntil([&]{ return mListView->getSelectedItem() != nullptr; }, 2000);
    ASSERT_TRUE(hasSelectedItem(mListView));
    ASSERT_EQ(COUNTRY_LIST[1], selectedItemText(mListView));

    // An unhandled key changes nothing.
    KeyEvent* keyA = KeyEvent::obtain(SystemClock::uptimeMillis(),
            SystemClock::uptimeMillis(), KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_A, 0, 0, 0, 0, 0, InputDevice::SOURCE_KEYBOARD);
    mListView->dispatchKeyEvent(*keyA);
    keyA->recycle();
    pumpFor(80);

    // Three DPAD_DOWNs move the selection 1 -> 4 (AOSP dispatches the same
    // DOWN event three times).
    for (int i = 0; i < 3; i++) {
        KeyEvent* event = KeyEvent::obtain(SystemClock::uptimeMillis(),
                SystemClock::uptimeMillis(), KeyEvent::ACTION_DOWN,
                KeyEvent::KEYCODE_DPAD_DOWN, 0, 0, 0, 0, 0,
                InputDevice::SOURCE_KEYBOARD);
        mListView->dispatchKeyEvent(*event);
        event->recycle();
        pumpFor(80);
    }
    ASSERT_EQ(COUNTRY_LIST[4], selectedItemText(mListView));
}

// --- testRequestChildRectangleOnScreen ----------------------------------------

TEST_F(ListViewCts, RequestChildRectangleOnScreen) {
    setAdapter();

    TextView* row = dynamic_cast<TextView*>(mAdapter->getView(0, nullptr, mListView));
    ASSERT_NE(nullptr, row);
    ASSERT_EQ(COUNTRY_LIST[0], std::string(row->getText()));

    Rect rect = Rect::Make(0, 0, 10, 10);
    // The rectangle is already fully on screen: no scroll requested.
    ASSERT_FALSE(mListView->requestChildRectangleOnScreen(row, rect, false));
    delete row;   // test-created, never attached
}

// --- testCanAnimate -----------------------------------------------------------

TEST_F(ListViewCts, CanAnimate) {
    ExposedListView listView(&App::getInstance());

    // No layout animation controller and no items: cannot animate.
    ASSERT_FALSE(listView.canAnimate());
    CountryAdapter adapter;
    listView.setAdapter(&adapter);
    ASSERT_FALSE(listView.canAnimate());

    LayoutAnimationController* controller =
            new LayoutAnimationController(new AlphaAnimation(0.f, 1.f));
    listView.setLayoutAnimation(controller);
    ASSERT_TRUE(listView.canAnimate());

    listView.setAdapter(nullptr);   // sever the stack adapter
}

// --- testFindViewTraversal ----------------------------------------------------

TEST_F(ListViewCts, FindViewTraversal) {
    ExposedListView listView(&App::getInstance());
    // Any stable non-framework id stands in for the CTS layout's
    // R.id.headerview1 resource.
    constexpr int HEADERVIEW1_ID = 0x00ff1001;
    TextView* headerView = new TextView(&App::getInstance());
    headerView->setId(HEADERVIEW1_ID);

    ASSERT_EQ(nullptr, listView.findViewTraversal(HEADERVIEW1_ID));

    listView.addHeaderView(headerView);
    View* found = listView.findViewTraversal(HEADERVIEW1_ID);
    ASSERT_NE(nullptr, found);
    ASSERT_EQ(headerView, found);

    listView.removeHeaderView(headerView);
    delete headerView;
}

// --- testFindViewWithTagTraversal ---------------------------------------------

TEST_F(ListViewCts, FindViewWithTagTraversal) {
    ExposedListView listView(&App::getInstance());
    // AOSP tags are Objects; the port's tags are void* — one stable literal
    // pointer plays the "header" String instance.
    static const char kHeaderTag[] = "header";
    TextView* headerView = new TextView(&App::getInstance());

    ASSERT_EQ(nullptr, listView.findViewWithTagTraversal((void*)kHeaderTag));

    headerView->setTag((void*)kHeaderTag);
    listView.addHeaderView(headerView);
    View* found = listView.findViewWithTagTraversal((void*)kHeaderTag);
    ASSERT_NE(nullptr, found);
    ASSERT_EQ(headerView, found);

    listView.removeHeaderView(headerView);
    delete headerView;
}

// --- testRequestLayoutCallsMeasure --------------------------------------------

TEST_F(ListViewCts, RequestLayoutCallsMeasure) {
    const std::vector<std::string> items = {"hello"};
    MockViewAdapter adapter(items);
    mListView->setAdapter(&adapter);

    const int spec = MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY);

    adapter.notifyDataSetChanged();
    mListView->measure(spec, spec);
    mListView->layout(0, 0, 100, 100);

    MockView* childView = dynamic_cast<MockView*>(mListView->getChildAt(0));
    ASSERT_NE(nullptr, childView);

    childView->requestLayout();
    childView->onMeasureCalled = false;
    mListView->measure(spec, spec);
    mListView->layout(0, 0, 100, 100);
    ASSERT_TRUE(childView->onMeasureCalled);

    mListView->setAdapter(nullptr);   // sever the stack adapter (its views
    pumpFor(50);                      // are deleted by the resetList)
}

// --- testNoSelectableItems ----------------------------------------------------

TEST_F(ListViewCts, NoSelectableItems) {
    // AOSP: a header (unselectable) remains after the only selectable item is
    // removed from the SAME adapter; the re-layout must be clean.
    View* header = new View(&App::getInstance());
    mListView->addHeaderView(header, nullptr, false);

    MockAdapter adapter;
    adapter.setItems({"hello"});
    mListView->setAdapter(&adapter);
    pumpFor(100);
    mListView->setSelection(1);
    pumpFor(50);

    const int spec = MeasureSpec::makeMeasureSpec(100, MeasureSpec::EXACTLY);
    adapter.notifyDataSetChanged();
    mListView->measure(spec, spec);
    mListView->layout(0, 0, 100, 100);

    adapter.setItems({});   // items.remove(0)
    adapter.notifyDataSetChanged();
    mListView->measure(spec, spec);
    mListView->layout(0, 0, 100, 100);
    // No assertion beyond survival, as upstream. The header stays attached —
    // TearDown's delete of mListView owns the tree — and the stack adapter
    // must be severed BEFORE it dies (AOSP leans on GC here).
    mListView->setAdapter(nullptr);
}

// --- testFullDetachHeaderViewOnScroll -----------------------------------------

/* Reopened (1202): NOT the 1016 seam. gdb forensics: the flag flows CORRECTLY
 * (dataChanged=true enters the post-add layout); the failure was the port's
 * extra pumpFor(100) BETWEEN setAdapter and addHeaderView — AOSP runs both
 * inside one runOnMainAndDrawSync (no layout in between). With a layout
 * between them, selection materializes at data row 0; the wrap's
 * findSyncPosition then re-pins the fill at position 1 (DummyAdapter's
 * constant rowId 0 matches through the header offset), and fillUp has no
 * room above the selection row to ever bind position 0 = the header. Same
 * order as upstream now: setAdapter + addHeaderView before any pump. */
TEST_F(ListViewCts, FullDetachHeaderViewOnScroll) {
    AttachDetachAwareView* header = new AttachDetachAwareView(&App::getInstance());
    DummyAdapter adapter(1000);
    mListView->setAdapter(&adapter);
    mListView->addHeaderView(header);
    pumpFor(150);
    ASSERT_EQ(1, header->mOnAttachCount);
    ASSERT_EQ(0, header->mOnDetachCount);

    mListView->scrollListBy(mListView->getHeight() * 3);
    pumpFor(150);
    ASSERT_EQ(nullptr, header->getParent());
    ASSERT_EQ(1, header->mOnDetachCount);
    ASSERT_FALSE(header->isTemporarilyDetached());

    // The header left the child array but STAYS in the info list - remove it
    // there too, or the info entry dangles after the delete and every later
    // adapter op (including a sever's clearRecycledState) walks freed memory.
    // The stack adapter must be severed before its resetList frees children.
    mListView->setAdapter(nullptr);
    mListView->removeHeaderView(header);
    pumpFor(50);
    delete header;
}

// --- testFullDetachHeaderViewOnRelayout ---------------------------------------

/* Reopened (1202): same 1016-reclassification as OnScroll above - the flag
 * flow was never broken; the port's extra pumpFor(100) between setAdapter
 * and addHeaderView (upstream runs both in one frame) let selection pin the
 * refill at the pre-wrap row and the header never bound. AOSP order now. */
TEST_F(ListViewCts, FullDetachHeaderViewOnRelayout) {
    AttachDetachAwareView* header = new AttachDetachAwareView(&App::getInstance());
    DummyAdapter adapter(1000);
    mListView->setAdapter(&adapter);
    mListView->addHeaderView(header);
    pumpFor(150);
    ASSERT_EQ(1, header->mOnAttachCount);
    ASSERT_EQ(0, header->mOnDetachCount);

    mListView->setSelection(800);
    pumpFor(200);
    ASSERT_EQ(nullptr, header->getParent());
    ASSERT_EQ(1, header->mOnDetachCount);
    ASSERT_FALSE(header->isTemporarilyDetached());

    mListView->setAdapter(nullptr);
    mListView->removeHeaderView(header);   // clear the dangling info entry
    pumpFor(50);
    delete header;
}

// --- testFullDetachHeaderViewOnScrollForFocus ---------------------------------

/* Reopened (1202): same 1016-reclassification as OnScroll above - the flag
 * flow was never broken; the port's extra pumpFor(100) between setAdapter
 * and addHeaderView (upstream runs both in one frame) let selection pin the
 * refill at the pre-wrap row and the header never bound. AOSP order now. */
TEST_F(ListViewCts, FullDetachHeaderViewOnScrollForFocus) {
    AttachDetachAwareView* header = new AttachDetachAwareView(&App::getInstance());
    DummyAdapter adapter(1000);
    mListView->setAdapter(&adapter);
    mListView->addHeaderView(header);
    pumpFor(150);
    ASSERT_EQ(1, header->mOnAttachCount);
    ASSERT_EQ(0, header->mOnDetachCount);

    mListView->setFocusable(true);
    mListView->requestFocus();
    pumpFor(80);
    for (int guard = 0; header->getParent() != nullptr && guard < 40; guard++) {
        ASSERT_EQ(0, header->mOnDetachCount) << "detached while still parented";
        sendKey(KeyEvent::KEYCODE_DPAD_DOWN);
    }
    ASSERT_EQ(nullptr, header->getParent());
    ASSERT_EQ(1, header->mOnDetachCount);
    ASSERT_FALSE(header->isTemporarilyDetached());

    mListView->setAdapter(nullptr);
    mListView->removeHeaderView(header);   // clear the dangling info entry
    pumpFor(50);
    delete header;
}

// --- testFullyDetachUnusedViewOnScroll ----------------------------------------

TEST_F(ListViewCts, FullyDetachUnusedViewOnScroll) {
    AttachDetachAwareView* theView = new AttachDetachAwareView(&App::getInstance());
    DummyAdapter adapter(1000, {theView});
    mListView->setAdapter(&adapter);
    pumpFor(150);
    ASSERT_EQ(1, theView->mOnAttachCount);
    ASSERT_EQ(0, theView->mOnDetachCount);

    mListView->scrollListBy(mListView->getHeight() * 2);
    pumpFor(150);
    ASSERT_EQ(nullptr, theView->getParent());
    ASSERT_EQ(1, theView->mOnDetachCount);
    ASSERT_FALSE(theView->isTemporarilyDetached());

    mListView->scrollListBy(-mListView->getHeight() * 2);
    // listview limits scroll to 1 page which is why we call it twice here.
    mListView->scrollListBy(-mListView->getHeight() * 2);
    pumpFor(150);
    ASSERT_NE(nullptr, theView->getParent());
    ASSERT_EQ(2, theView->mOnAttachCount);
    ASSERT_EQ(1, theView->mOnDetachCount);
    ASSERT_FALSE(theView->isTemporarilyDetached());

    // theView ends re-attached: LIST-OWNED (TearDown's ~ListView frees it);
    // never deleted here. Sever the stack adapter.
    mListView->setAdapter(nullptr);
    pumpFor(50);
}

// --- testFullyDetachUnusedViewOnReLayout --------------------------------------

TEST_F(ListViewCts, FullyDetachUnusedViewOnReLayout) {
    AttachDetachAwareView* theView = new AttachDetachAwareView(&App::getInstance());
    DummyAdapter adapter(1000, {theView});
    mListView->setAdapter(&adapter);
    pumpFor(150);
    ASSERT_EQ(1, theView->mOnAttachCount);
    ASSERT_EQ(0, theView->mOnDetachCount);

    mListView->setSelection(800);
    pumpFor(200);
    ASSERT_EQ(nullptr, theView->getParent());
    ASSERT_EQ(1, theView->mOnDetachCount);
    ASSERT_FALSE(theView->isTemporarilyDetached());

    mListView->setSelection(0);
    pumpFor(200);
    ASSERT_NE(nullptr, theView->getParent());
    ASSERT_EQ(2, theView->mOnAttachCount);
    ASSERT_EQ(1, theView->mOnDetachCount);
    ASSERT_FALSE(theView->isTemporarilyDetached());

    mListView->setAdapter(nullptr);
    pumpFor(50);
}

// --- testFullyDetachUnusedViewOnScrollForFocus --------------------------------

TEST_F(ListViewCts, FullyDetachUnusedViewOnScrollForFocus) {
    AttachDetachAwareView* theView = new AttachDetachAwareView(&App::getInstance());
    DummyAdapter adapter(1000, {theView});
    mListView->setAdapter(&adapter);
    pumpFor(150);
    ASSERT_EQ(1, theView->mOnAttachCount);
    ASSERT_EQ(0, theView->mOnDetachCount);

    mListView->setFocusable(true);
    mListView->requestFocus();
    pumpFor(80);
    for (int guard = 0; theView->getParent() != nullptr && guard < 40; guard++) {
        ASSERT_EQ(0, theView->mOnDetachCount) << "detached while still parented";
        sendKey(KeyEvent::KEYCODE_DPAD_DOWN);
    }
    ASSERT_EQ(nullptr, theView->getParent());
    ASSERT_EQ(1, theView->mOnDetachCount);
    ASSERT_FALSE(theView->isTemporarilyDetached());

    for (int guard = 0; theView->getParent() == nullptr && guard < 40; guard++) {
        sendKey(KeyEvent::KEYCODE_DPAD_UP);
    }
    ASSERT_NE(nullptr, theView->getParent());
    ASSERT_EQ(2, theView->mOnAttachCount);
    ASSERT_EQ(1, theView->mOnDetachCount);
    ASSERT_FALSE(theView->isTemporarilyDetached());

    mListView->setAdapter(nullptr);
    pumpFor(50);
}

// --- testSetPadding -----------------------------------------------------------

TEST_F(ListViewCts, SetPadding) {
    // android-16 geometry body: a 200x100 list whose single row fills the
    // width; padding must shrink the row to 185 and drive the
    // isLayoutRequested discipline (handleBoundsChange force-layouts the
    // wrap/match children synchronously).
    View* view = new View(&App::getInstance());
    view->setLayoutParams(new ViewGroup::LayoutParams(
            ViewGroup::LayoutParams::MATCH_PARENT,
            ViewGroup::LayoutParams::WRAP_CONTENT));
    view->setMinimumHeight(30);
    DummyAdapter adapter(2, {view});
    mListView->setLayoutParams(new FrameLayout::LayoutParams(200, 100));
    mListView->setAdapter(&adapter);
    pumpFor(150);
    ASSERT_EQ(200, mListView->getWidth());
    ASSERT_EQ(200, view->getWidth());

    mListView->setPadding(10, 0, 5, 0);
    ASSERT_TRUE(view->isLayoutRequested());
    pumpFor(150);
    ASSERT_EQ(185, view->getWidth());
    ASSERT_FALSE(view->isLayoutRequested());

    // Same padding again: nothing changes, nothing re-requested.
    mListView->setPadding(10, 0, 5, 0);
    ASSERT_FALSE(view->isLayoutRequested());

    // view ends attached: LIST-OWNED (the sever's resetList frees it).
    mListView->setAdapter(nullptr);
    pumpFor(50);
}

// --- testResolveRtlOnReAttach -------------------------------------------------

TEST_F(ListViewCts, ResolveRtlOnReAttach) {
    View* spacer = new View(&App::getInstance());
    spacer->setLayoutParams(new ViewGroup::LayoutParams(
            ViewGroup::LayoutParams::MATCH_PARENT, 250));
    DummyAdapter adapter(50, {spacer});
    mListView->setLayoutDirection(View::LAYOUT_DIRECTION_RTL);
    mListView->setLayoutParams(new FrameLayout::LayoutParams(200, 150));
    mListView->setAdapter(&adapter);
    pumpFor(150);
    ASSERT_EQ(1, mListView->getChildCount());

    // we scroll in pieces because list view caps scroll by its height
    mListView->scrollListBy(100);
    mListView->scrollListBy(100);
    mListView->scrollListBy(60);
    pumpFor(100);
    ASSERT_EQ(1, mListView->getChildCount());
    ASSERT_EQ(1, mListView->getFirstVisiblePosition());

    mListView->scrollListBy(-100);
    mListView->scrollListBy(-100);
    mListView->scrollListBy(-60);
    pumpFor(100);
    ASSERT_EQ(1, mListView->getChildCount());
    ASSERT_EQ(0, mListView->getFirstVisiblePosition());

    mListView->scrollListBy(100);
    mListView->scrollListBy(100);
    mListView->scrollListBy(60);
    pumpFor(100);
    ASSERT_EQ(1, mListView->getChildCount());
    ASSERT_EQ(1, mListView->getFirstVisiblePosition());

    ASSERT_EQ(View::LAYOUT_DIRECTION_RTL,
              mListView->getChildAt(0)->getLayoutDirection());

    mListView->setAdapter(nullptr);
    pumpFor(50);
}

// --- testRequestLayoutWithTemporaryDetach -------------------------------------

TEST_F(ListViewCts, RequestLayoutWithTemporaryDetach) {
    const std::vector<std::string> items = {"0", "1", "2"};
    TemporarilyDetachableMockViewAdapter adapter(&App::getInstance(), items);
    mListView->setAdapter(&adapter);
    pumpFor(150);

    ASSERT_EQ((int)items.size(), mListView->getCount());
    TemporarilyDetachableMockView* childView0 =
            dynamic_cast<TemporarilyDetachableMockView*>(mListView->getChildAt(0));
    TemporarilyDetachableMockView* childView1 =
            dynamic_cast<TemporarilyDetachableMockView*>(mListView->getChildAt(1));
    TemporarilyDetachableMockView* childView2 =
            dynamic_cast<TemporarilyDetachableMockView*>(mListView->getChildAt(2));
    ASSERT_NE(nullptr, childView0);
    ASSERT_NE(nullptr, childView1);
    ASSERT_NE(nullptr, childView2);

    // Make sure that ListView#requestLayout() is optimized when nothing
    // changed: same children, same order (the fixed-view adapter hands back
    // the same pointers; the scrap dance must preserve their order).
    mListView->requestLayout();
    pumpFor(150);
    ASSERT_EQ(childView0, mListView->getChildAt(0));
    ASSERT_EQ(childView1, mListView->getChildAt(1));
    ASSERT_EQ(childView2, mListView->getChildAt(2));

    // The dispatch-wrapping contract the AOSP asserts by throwing.
    ASSERT_FALSE(childView0->mStartDetachContractViolated);
    ASSERT_FALSE(childView0->mFinishDetachContractViolated);
    ASSERT_FALSE(childView1->mStartDetachContractViolated);
    ASSERT_FALSE(childView1->mFinishDetachContractViolated);
    ASSERT_FALSE(childView2->mStartDetachContractViolated);
    ASSERT_FALSE(childView2->mFinishDetachContractViolated);

    mListView->setAdapter(nullptr);   // sever the stack adapter (its fixed
    pumpFor(50);                      // views are freed by the resetList)
}

TEST_F(ListViewCts, JumpDrawables) {
    ArrayAdapterWithMockDrawable adapter(&App::getInstance());
    for (int i = 0; i < 50; i++) {
        adapter.add(std::to_string(i));
    }

    // Stack-adapter sever guard (AOSP's GC counterpart): an ASSERT failure
    // below returns early and skips the tail sever - without this, TearDown's
    // removeView -> onDetachedFromWindow -> unregisterAdapterObserver would
    // dereference the dead stack adapter (the -ci battery SEGV family).
    struct SeverOnExit {
        ListView* lv;
        ~SeverOnExit() {
            lv->setAdapter(nullptr);
            pumpFor(50);
            // restore the stage focusability the case blocked (see below)
            GUIEnvironment::content()->setDescendantFocusability(
                    ViewGroup::FOCUS_BEFORE_DESCENDANTS);
        }
    } severOnExit{mListView};

    // AOSP parity: on a real device the fresh activity's window focus arrives
    // asynchronously - at the first layout the list is NOT yet focused, so
    // shouldShowSelector() is false and setupChild does not select row 0 (the
    // jump count stays 1). The -ci stage grants focus synchronously and the
    // traversal re-grants it even after clearFocus (the list is the only
    // focusable); block descendants for the case instead - the InitialFocus
    // convention.
    mListView->clearFocus();
    GUIEnvironment::content()->setDescendantFocusability(
            ViewGroup::FOCUS_BLOCK_DESCENDANTS);

    // Initial state should jump exactly once during attach (View's
    // onAttachedToWindow -> jumpDrawablesToCurrentState).
    mListView->setAdapter(&adapter);
    pumpFor(150);
    ASSERT_GT(mListView->getChildCount(), 0);
    CountingColorDrawable* firstBackground =
            dynamic_cast<CountingColorDrawable*>(mListView->getChildAt(0)->getBackground());
    ASSERT_NE(nullptr, firstBackground);
    ASSERT_EQ(1, firstBackground->mJumpCount);

    // Lay out views without recycling: this should not jump again.
    mListView->requestLayout();
    pumpFor(150);
    ASSERT_EQ(firstBackground, mListView->getChildAt(0)->getBackground());
    ASSERT_EQ(1, firstBackground->mJumpCount);

    // If the target is already visible (huge display), the recycling arms
    // below would never fire — AOSP returns early there too.
    const int targetPosition = adapter.getCount() - 1;
    const int lastVisiblePosition = mListView->getLastVisiblePosition();
    if (targetPosition <= lastVisiblePosition) {
        mListView->setAdapter(nullptr);
        return;
    }

    // Scroll so that new views land on screen: recycled-in-a-new-position
    // views jump at least once (setupChild's manual jump).
    mListView->setSelection(targetPosition);
    pumpUntil([this] { return !mListView->isLayoutRequested(); }, 2000);
    pumpFor(150);
    CountingColorDrawable* lastBackground =
            dynamic_cast<CountingColorDrawable*>(
                    mListView->getChildAt(mListView->getChildCount() - 1)->getBackground());
    ASSERT_NE(nullptr, lastBackground);
    ASSERT_GE(lastBackground->mJumpCount, 1);

    // Scroll back to the top: the recycled view jumps at least once more.
    mListView->setSelection(0);
    pumpUntil([this] { return !mListView->isLayoutRequested(); }, 2000);
    pumpFor(150);
    CountingColorDrawable* firstChildBackground =
            dynamic_cast<CountingColorDrawable*>(mListView->getChildAt(0)->getBackground());
    ASSERT_NE(nullptr, firstChildBackground);
    ASSERT_GE(firstChildBackground->mJumpCount, 1);

    mListView->setAdapter(nullptr);
    pumpFor(50);
}

// --- testTransientStateUnstableIds --------------------------------------------

TEST_F(ListViewCts, TransientStateUnstableIds) {
    ArrayAdapter<std::string> adapter(&App::getInstance(),
            cdroid::internal::R::layout::simple_list_item_1, 0);
    adapter.addAll(COUNTRY_LIST);
    mListView->setAdapter(&adapter);
    pumpFor(150);

    TextView* oldItem = dynamic_cast<TextView*>(mListView->getChildAt(2));
    ASSERT_NE(nullptr, oldItem);
    const std::string oldText(oldItem->getText());
    oldItem->setHasTransientState(true);

    adapter.remove(adapter.getItemAt(0));
    adapter.notifyDataSetChanged();
    pumpFor(150);

    TextView* newItem = dynamic_cast<TextView*>(mListView->getChildAt(2));
    ASSERT_NE(nullptr, newItem);
    const std::string newText(newItem->getText());
    ASSERT_NE(oldText, newText);

    mListView->setAdapter(nullptr);   // sever the stack adapter
    pumpFor(50);
}

// --- testTransientStateStableIds ----------------------------------------------

TEST_F(ListViewCts, TransientStateStableIds) {
    StableArrayAdapter adapter(&App::getInstance(), COUNTRY_LIST);
    mListView->setAdapter(&adapter);
    pumpFor(150);

    static const char kTag[] = "transient-tag";
    TextView* oldItem = dynamic_cast<TextView*>(mListView->getChildAt(2));
    ASSERT_NE(nullptr, oldItem);
    const std::string oldText(oldItem->getText());
    oldItem->setHasTransientState(true);
    oldItem->setTag((void*)kTag);

    adapter.remove(adapter.getItemAt(0));
    adapter.notifyDataSetChanged();
    pumpFor(150);

    TextView* newItem = dynamic_cast<TextView*>(mListView->getChildAt(1));
    ASSERT_NE(nullptr, newItem);
    ASSERT_TRUE(newItem->hasTransientState());
    ASSERT_EQ(oldText, std::string(newItem->getText()));
    ASSERT_EQ((void*)kTag, newItem->getTag());

    mListView->setAdapter(nullptr);
    pumpFor(50);
}

// --- testStretchAtTop ---------------------------------------------------------

TEST_F(ListViewCts, StretchAtTop) {
    /* Fixture-held (a3c33b6fd convention): an ASSERT abort mid-body returns
     * before hideStretch(), and a stack adapter is already dead when the
     * harness cleanup's detach unregisters it — the teardown SEGV that
     * masked this suite's load-induced reds as process crashes. */
    auto* colorAdapter = new ColorAdapter(&App::getInstance(), COLOR_LIST, COLOR_COUNT);
    mAdapter = colorAdapter;   // TearDown frees whichever is installed
    StretchListView* stretch = showOnlyStretch(colorAdapter);
    NoReleaseEdgeEffect* edgeEffect = new NoReleaseEdgeEffect(&App::getInstance());
    stretch->installTopGlow(edgeEffect);

    dragStretches(stretch, 0, 300);
    ASSERT_TRUE(edgeEffect->onPullDistanceCalled);
    ASSERT_GT(edgeEffect->getDistance(), 0.f);

    hideStretch(stretch);
}

// --- testStretchTopAndCatch ---------------------------------------------------

TEST_F(ListViewCts, StretchTopAndCatch) {
    /* Fixture-held (a3c33b6fd convention): an ASSERT abort mid-body returns
     * before hideStretch(), and a stack adapter is already dead when the
     * harness cleanup's detach unregisters it — the teardown SEGV that
     * masked this suite's load-induced reds as process crashes. */
    auto* colorAdapter = new ColorAdapter(&App::getInstance(), COLOR_LIST, COLOR_COUNT);
    mAdapter = colorAdapter;   // TearDown frees whichever is installed
    StretchListView* stretch = showOnlyStretch(colorAdapter);
    NoReleaseEdgeEffect* edgeEffect = new NoReleaseEdgeEffect(&App::getInstance());
    stretch->installTopGlow(edgeEffect);

    // Drag, then allow the recorded release, then tap-and-hold: the stretch
    // must not change while the finger is back down (the two AOSP reads are
    // synchronous; no frame may elapse between them).
    emulateDragGesture(stretch, stretch->getWidth() / 2.f,
            stretch->getHeight() / 2.f, 0, 300, 160, 20);
    ASSERT_GT(edgeEffect->getDistance(), 0.f);
    edgeEffect->pauseRelease = false;
    edgeEffect->onRelease();

    const nsecs_t downTime = SystemClock::uptimeMillis();
    dispatchTouch(stretch, MotionEvent::ACTION_DOWN, stretch->getWidth() / 2.f,
            stretch->getHeight() / 2.f, downTime, downTime);
    const float startDistance = edgeEffect->getDistance();
    const float nextFrameDistance = edgeEffect->getDistance();
    dispatchTouch(stretch, MotionEvent::ACTION_UP, stretch->getWidth() / 2.f,
            stretch->getHeight() / 2.f, downTime, downTime + 10);
    pumpFor(80);

    ASSERT_FLOAT_EQ(startDistance, nextFrameDistance);
    ASSERT_GT(startDistance, 0.f);

    hideStretch(stretch);
}

// --- testStretchAtBottom ------------------------------------------------------

TEST_F(ListViewCts, StretchAtBottom) {
    /* Fixture-held (a3c33b6fd convention): an ASSERT abort mid-body returns
     * before hideStretch(), and a stack adapter is already dead when the
     * harness cleanup's detach unregisters it — the teardown SEGV that
     * masked this suite's load-induced reds as process crashes. */
    auto* colorAdapter = new ColorAdapter(&App::getInstance(), COLOR_LIST, COLOR_COUNT);
    mAdapter = colorAdapter;   // TearDown frees whichever is installed
    StretchListView* stretch = showOnlyStretch(colorAdapter);
    scrollToBottomOfStretch(stretch);
    NoReleaseEdgeEffect* edgeEffect = new NoReleaseEdgeEffect(&App::getInstance());
    stretch->installBottomGlow(edgeEffect);

    dragStretches(stretch, 0, -300);
    ASSERT_TRUE(edgeEffect->onPullDistanceCalled);
    ASSERT_GT(edgeEffect->getDistance(), 0.f);

    hideStretch(stretch);
}

// --- testStretchBottomAndCatch ------------------------------------------------

TEST_F(ListViewCts, StretchBottomAndCatch) {
    /* Fixture-held (a3c33b6fd convention): an ASSERT abort mid-body returns
     * before hideStretch(), and a stack adapter is already dead when the
     * harness cleanup's detach unregisters it — the teardown SEGV that
     * masked this suite's load-induced reds as process crashes. */
    auto* colorAdapter = new ColorAdapter(&App::getInstance(), COLOR_LIST, COLOR_COUNT);
    mAdapter = colorAdapter;   // TearDown frees whichever is installed
    StretchListView* stretch = showOnlyStretch(colorAdapter);
    scrollToBottomOfStretch(stretch);
    NoReleaseEdgeEffect* edgeEffect = new NoReleaseEdgeEffect(&App::getInstance());
    stretch->installBottomGlow(edgeEffect);

    emulateDragGesture(stretch, stretch->getWidth() / 2.f,
            stretch->getHeight() / 2.f, 0, -300, 160, 20);
    ASSERT_GT(edgeEffect->getDistance(), 0.f);
    edgeEffect->pauseRelease = false;
    edgeEffect->onRelease();

    const nsecs_t downTime = SystemClock::uptimeMillis();
    dispatchTouch(stretch, MotionEvent::ACTION_DOWN, stretch->getWidth() / 2.f,
            stretch->getHeight() / 2.f, downTime, downTime);
    const float startDistance = edgeEffect->getDistance();
    const float nextFrameDistance = edgeEffect->getDistance();
    dispatchTouch(stretch, MotionEvent::ACTION_UP, stretch->getWidth() / 2.f,
            stretch->getHeight() / 2.f, downTime, downTime + 10);
    pumpFor(80);

    ASSERT_FLOAT_EQ(startDistance, nextFrameDistance);
    ASSERT_GT(startDistance, 0.f);

    hideStretch(stretch);
}

// --- testFlingWhileStretchedTop -----------------------------------------------

TEST_F(ListViewCts, FlingWhileStretchedTop) {
    /* Fixture-held (a3c33b6fd convention): an ASSERT abort mid-body returns
     * before hideStretch(), and a stack adapter is already dead when the
     * harness cleanup's detach unregisters it — the teardown SEGV that
     * masked this suite's load-induced reds as process crashes. */
    auto* colorAdapter = new ColorAdapter(&App::getInstance(), COLOR_LIST, COLOR_COUNT);
    mAdapter = colorAdapter;   // TearDown frees whichever is installed
    StretchListView* stretch = showOnlyStretch(colorAdapter);
    CaptureOnAbsorbEdgeEffect* edgeEffect =
            new CaptureOnAbsorbEdgeEffect(&App::getInstance());
    stretch->installTopGlow(edgeEffect);

    // A fast downward fling at the top: the stretch absorbs the velocity.
    flingGesturePulling(stretch, edgeEffect, 0, 300);
    /* Step the fling in explicit 16ms frames before polling. A single long
     * pump can collapse the fling into one step where FlingRunnable::run()
     * sees the scroller already finished (`more == false`) and skips the
     * `if (more) edgeReached(delta)` edge notification — the absorb then
     * never arrives at all, which read as a 20s timeout instead of a red
     * assertion. */
    pumpFrames(6, 16);
    /* AOSP latches within 20 SECONDS; the 2000ms cut false-timed-out the
     * fling-to-edge + absorb on slow VMs (a3c33b6fd precedent for the
     * scroll-settle twins). */
    pumpUntil([edgeEffect] { return edgeEffect->onAbsorbCalls > 0; }, 20000);
    ASSERT_GT(edgeEffect->onAbsorbCalls, 0)
            << "absorb never arrived: distance=" << edgeEffect->getDistance()
            << " finished=" << edgeEffect->isFinished()
            << " firstVisible=" << stretch->getFirstVisiblePosition()
            << " scrollY=" << stretch->getScrollY();
    /* The absorbed velocity is SIGNED, and which sign arrives depends on the
     * path the absorb took — both are AOSP-faithful:
     *   - touch-up arm: AbsListView.java:4310 pass the tracker's signed Y
     *     velocity (positive for a downward fling at the top);
     *   - fling arm: AbsListView.java:5040 edgeReached passes
     *     mScroller.getCurrVelocity(), negative while the fling travels up.
     * EdgeEffect.onAbsorb only takes abs in its GLOW branch; the STRETCH branch
     * keeps the sign - but the CTS contract (ListViewTest.java:1281) asserts
     * STRICTLY POSITIVE: the synthetic-timebase gesture guarantees the UP
     * touch-up arm fires synchronously with the tracker's signed positive
     * velocity, so the original assertion is restored. */
    ASSERT_GT(edgeEffect->onAbsorbVelocity, 0);

    hideStretch(stretch);
}

// --- testFlingWhileStretchedBottom --------------------------------------------

TEST_F(ListViewCts, FlingWhileStretchedBottom) {
    /* Fixture-held (a3c33b6fd convention): an ASSERT abort mid-body returns
     * before hideStretch(), and a stack adapter is already dead when the
     * harness cleanup's detach unregisters it — the teardown SEGV that
     * masked this suite's load-induced reds as process crashes. */
    auto* colorAdapter = new ColorAdapter(&App::getInstance(), COLOR_LIST, COLOR_COUNT);
    mAdapter = colorAdapter;   // TearDown frees whichever is installed
    StretchListView* stretch = showOnlyStretch(colorAdapter);
    scrollToBottomOfStretch(stretch);
    CaptureOnAbsorbEdgeEffect* edgeEffect =
            new CaptureOnAbsorbEdgeEffect(&App::getInstance());
    stretch->installBottomGlow(edgeEffect);

    flingGesturePulling(stretch, edgeEffect, 0, -300);
    /* Same explicit frame stepping as the Top twin (see its note). */
    pumpFrames(6, 16);
    /* Same 20s latch as the Top twin (a3c33b6fd precedent). */
    pumpUntil([edgeEffect] { return edgeEffect->onAbsorbCalls > 0; }, 20000);
    ASSERT_GT(edgeEffect->onAbsorbCalls, 0)
            << "absorb never arrived: distance=" << edgeEffect->getDistance()
            << " finished=" << edgeEffect->isFinished()
            << " firstVisible=" << stretch->getFirstVisiblePosition()
            << " scrollY=" << stretch->getScrollY();
    /* CTS contract: strictly positive (see the Top twin's note). */
    ASSERT_GT(edgeEffect->onAbsorbVelocity, 0);

    hideStretch(stretch);
}

// --- testScrollAfterStretch ---------------------------------------------------

TEST_F(ListViewCts, ScrollAfterStretch) {
    /* Fixture-held (a3c33b6fd convention): an ASSERT abort mid-body returns
     * before hideStretch(), and a stack adapter is already dead when the
     * harness cleanup's detach unregisters it — the teardown SEGV that
     * masked this suite's load-induced reds as process crashes. */
    auto* colorAdapter = new ColorAdapter(&App::getInstance(), COLOR_LIST, COLOR_COUNT);
    mAdapter = colorAdapter;   // TearDown frees whichever is installed
    StretchListView* stretch = showOnlyStretch(colorAdapter);
    ClickColorAdapter clickAdapter(&App::getInstance(), COLOR_LIST, COLOR_COUNT);
    NoReleaseEdgeEffect* edgeEffect = new NoReleaseEdgeEffect(&App::getInstance());
    stretch->setAdapter(&clickAdapter);
    stretch->installTopGlow(edgeEffect);
    pumpFor(150);

    const int lastVisiblePositionBeforeScroll = stretch->getLastVisiblePosition();
    const int firstVisiblePositionBeforeScroll = stretch->getFirstVisiblePosition();

    // Cause a stretch (slow 300px drag down at the top)...
    emulateDragGesture(stretch, stretch->getWidth() / 2.f,
            stretch->getHeight() / 2.f, 0, 300, 300, 20);
    // ...then scroll the other direction (fast): the list must follow.
    emulateDragGesture(stretch, stretch->getWidth() / 2.f,
            stretch->getHeight() / 2.f, 0, -600, 160, 20);

    const int lastVisiblePositionAfterScroll = stretch->getLastVisiblePosition();
    const int firstVisiblePositionAfterScroll = stretch->getFirstVisiblePosition();

    ASSERT_GT(lastVisiblePositionAfterScroll, lastVisiblePositionBeforeScroll);
    ASSERT_GT(firstVisiblePositionAfterScroll, firstVisiblePositionBeforeScroll);

    hideStretch(stretch);
}

// --- scrollFromRotaryStretchesTop ---------------------------------------------

TEST_F(ListViewCts, ScrollFromRotaryStretchesTop) {
    /* Fixture-held (a3c33b6fd convention): an ASSERT abort mid-body returns
     * before hideStretch(), and a stack adapter is already dead when the
     * harness cleanup's detach unregisters it — the teardown SEGV that
     * masked this suite's load-induced reds as process crashes. */
    auto* colorAdapter = new ColorAdapter(&App::getInstance(), COLOR_LIST, COLOR_COUNT);
    mAdapter = colorAdapter;   // TearDown frees whichever is installed
    StretchListView* stretch = showOnlyStretch(colorAdapter);
    CaptureOnReleaseEdgeEffect* edgeEffect =
            new CaptureOnReleaseEdgeEffect(&App::getInstance());
    stretch->installTopGlow(edgeEffect);

    MotionEvent* event = createScrollEvent(2.f, InputDevice::SOURCE_ROTARY_ENCODER);
    ASSERT_TRUE(stretch->dispatchGenericMotionEvent(*event));
    event->recycle();
    pumpFor(80);
    ASSERT_FALSE(edgeEffect->isFinished());
    ASSERT_GT(edgeEffect->getDistance(), 0.f);
    ASSERT_TRUE(edgeEffect->onReleaseCalled);

    hideStretch(stretch);
}

// --- scrollFromMouseDoesNotStretchTop -----------------------------------------

TEST_F(ListViewCts, ScrollFromMouseDoesNotStretchTop) {
    /* Fixture-held (a3c33b6fd convention): an ASSERT abort mid-body returns
     * before hideStretch(), and a stack adapter is already dead when the
     * harness cleanup's detach unregisters it — the teardown SEGV that
     * masked this suite's load-induced reds as process crashes. */
    auto* colorAdapter = new ColorAdapter(&App::getInstance(), COLOR_LIST, COLOR_COUNT);
    mAdapter = colorAdapter;   // TearDown frees whichever is installed
    StretchListView* stretch = showOnlyStretch(colorAdapter);
    CaptureOnReleaseEdgeEffect* edgeEffect =
            new CaptureOnReleaseEdgeEffect(&App::getInstance());
    stretch->installTopGlow(edgeEffect);

    MotionEvent* event = createScrollEvent(2.f, InputDevice::SOURCE_MOUSE);
    ASSERT_FALSE(stretch->dispatchGenericMotionEvent(*event));
    event->recycle();
    pumpFor(80);
    ASSERT_TRUE(edgeEffect->isFinished());
    ASSERT_FALSE(edgeEffect->onReleaseCalled);

    hideStretch(stretch);
}

// --- scrollFromRotaryStretchesBottom ------------------------------------------

TEST_F(ListViewCts, ScrollFromRotaryStretchesBottom) {
    /* Fixture-held (a3c33b6fd convention): an ASSERT abort mid-body returns
     * before hideStretch(), and a stack adapter is already dead when the
     * harness cleanup's detach unregisters it — the teardown SEGV that
     * masked this suite's load-induced reds as process crashes. */
    auto* colorAdapter = new ColorAdapter(&App::getInstance(), COLOR_LIST, COLOR_COUNT);
    mAdapter = colorAdapter;   // TearDown frees whichever is installed
    StretchListView* stretch = showOnlyStretch(colorAdapter);
    scrollToBottomOfStretch(stretch);
    CaptureOnReleaseEdgeEffect* edgeEffect =
            new CaptureOnReleaseEdgeEffect(&App::getInstance());
    stretch->installBottomGlow(edgeEffect);

    MotionEvent* event = createScrollEvent(-2.f, InputDevice::SOURCE_ROTARY_ENCODER);
    ASSERT_TRUE(stretch->dispatchGenericMotionEvent(*event));
    event->recycle();
    pumpFor(80);
    ASSERT_FALSE(edgeEffect->isFinished());
    ASSERT_GT(edgeEffect->getDistance(), 0.f);
    ASSERT_TRUE(edgeEffect->onReleaseCalled);

    hideStretch(stretch);
}

// --- scrollFromMouseDoesNotStretchBottom --------------------------------------

TEST_F(ListViewCts, ScrollFromMouseDoesNotStretchBottom) {
    /* Fixture-held (a3c33b6fd convention): an ASSERT abort mid-body returns
     * before hideStretch(), and a stack adapter is already dead when the
     * harness cleanup's detach unregisters it — the teardown SEGV that
     * masked this suite's load-induced reds as process crashes. */
    auto* colorAdapter = new ColorAdapter(&App::getInstance(), COLOR_LIST, COLOR_COUNT);
    mAdapter = colorAdapter;   // TearDown frees whichever is installed
    StretchListView* stretch = showOnlyStretch(colorAdapter);
    scrollToBottomOfStretch(stretch);
    CaptureOnReleaseEdgeEffect* edgeEffect =
            new CaptureOnReleaseEdgeEffect(&App::getInstance());
    stretch->installBottomGlow(edgeEffect);

    MotionEvent* event = createScrollEvent(-2.f, InputDevice::SOURCE_MOUSE);
    ASSERT_FALSE(stretch->dispatchGenericMotionEvent(*event));
    event->recycle();
    pumpFor(80);
    ASSERT_TRUE(edgeEffect->isFinished());
    ASSERT_FALSE(edgeEffect->onReleaseCalled);

    hideStretch(stretch);
}

// --- flingUpWhileStretchedAtTop -----------------------------------------------

TEST_F(ListViewCts, FlingUpWhileStretchedAtTop) {
    /* Fixture-held (a3c33b6fd convention): an ASSERT abort mid-body returns
     * before hideStretch(), and a stack adapter is already dead when the
     * harness cleanup's detach unregisters it — the teardown SEGV that
     * masked this suite's load-induced reds as process crashes. */
    auto* colorAdapter = new ColorAdapter(&App::getInstance(), COLOR_LIST, COLOR_COUNT);
    mAdapter = colorAdapter;   // TearDown frees whichever is installed
    StretchListView* stretch = showOnlyStretch(colorAdapter);
    CaptureOnReleaseEdgeEffect* edgeEffect =
            new CaptureOnReleaseEdgeEffect(&App::getInstance());
    stretch->installTopGlow(edgeEffect);

    AbsListView::OnScrollListener listener;
    listener.onScrollStateChanged = [this](AbsListView&, int scrollState) {
        mScrollState = scrollState;
    };
    stretch->setOnScrollListener(listener);

    executeWhileDragging(stretch, 1000, nullptr, [edgeEffect] {
        ASSERT_FALSE(edgeEffect->isFinished());
    });

    edgeEffect->onReleaseCalled = false;
    stretch->fling(10000);
    ASSERT_FALSE(edgeEffect->onReleaseCalled);
    ASSERT_FALSE(edgeEffect->isFinished());
    pumpFor(50);
    ASSERT_EQ(AbsListView::OnScrollListener::SCROLL_STATE_FLING, mScrollState);

    // No VSYNC: settle on the eventual-not-flinging predicate (AOSP waits
    // up to 4s frame-by-frame; bounded here per the port's 2s arm budget).
    pumpUntil([this] {
        return mScrollState != AbsListView::OnScrollListener::SCROLL_STATE_FLING;
    }, 2000);
    ASSERT_NE(AbsListView::OnScrollListener::SCROLL_STATE_FLING, mScrollState);
    pumpUntil([edgeEffect] { return edgeEffect->getDistance() == 0.f; }, 2000);
    ASSERT_FLOAT_EQ(0.f, edgeEffect->getDistance());
    ASSERT_NE(0, stretch->getFirstVisiblePosition());

    stretch->setOnScrollListener(AbsListView::OnScrollListener{});
    hideStretch(stretch);
}

// --- flingDownWhileStretchedAtBottom ------------------------------------------

TEST_F(ListViewCts, FlingDownWhileStretchedAtBottom) {
    /* Fixture-held (a3c33b6fd convention): an ASSERT abort mid-body returns
     * before hideStretch(), and a stack adapter is already dead when the
     * harness cleanup's detach unregisters it — the teardown SEGV that
     * masked this suite's load-induced reds as process crashes. */
    auto* colorAdapter = new ColorAdapter(&App::getInstance(), COLOR_LIST, COLOR_COUNT);
    mAdapter = colorAdapter;   // TearDown frees whichever is installed
    StretchListView* stretch = showOnlyStretch(colorAdapter);
    scrollToBottomOfStretch(stretch);
    const int bottomItem = stretch->getLastVisiblePosition();

    CaptureOnReleaseEdgeEffect* edgeEffect =
            new CaptureOnReleaseEdgeEffect(&App::getInstance());
    stretch->installBottomGlow(edgeEffect);

    AbsListView::OnScrollListener listener;
    listener.onScrollStateChanged = [this](AbsListView&, int scrollState) {
        mScrollState = scrollState;
    };
    stretch->setOnScrollListener(listener);

    executeWhileDragging(stretch, -1000, nullptr, [edgeEffect] {
        ASSERT_FALSE(edgeEffect->isFinished());
    });

    edgeEffect->onReleaseCalled = false;
    stretch->fling(-10000);
    ASSERT_FALSE(edgeEffect->onReleaseCalled);
    ASSERT_FALSE(edgeEffect->isFinished());
    pumpFor(50);
    ASSERT_EQ(AbsListView::OnScrollListener::SCROLL_STATE_FLING, mScrollState);

    pumpUntil([this] {
        return mScrollState != AbsListView::OnScrollListener::SCROLL_STATE_FLING;
    }, 2000);
    ASSERT_NE(AbsListView::OnScrollListener::SCROLL_STATE_FLING, mScrollState);
    pumpUntil([edgeEffect] { return edgeEffect->getDistance() == 0.f; }, 2000);
    ASSERT_FLOAT_EQ(0.f, edgeEffect->getDistance());
    ASSERT_NE(bottomItem, stretch->getLastVisiblePosition());

    stretch->setOnScrollListener(AbsListView::OnScrollListener{});
    hideStretch(stretch);
}

// --- testSmoothScrollByOffset -------------------------------------------------

TEST_F(ListViewCts, SmoothScrollByOffset) {
    const int itemCount = (int)LONG_COUNTRY_LIST.size();
    /* Fixture-held (the file's own convention): an ASSERT abort mid-body
     * returns before the in-body sever, and a stack adapter is already dead
     * when TearDown's detach unregisters it — the teardown UAF that turned
     * this case's first load-induced red into a process crash. */
    auto* adapter = new ArrayAdapter<std::string>(&App::getInstance(),
            cdroid::internal::R::layout::simple_list_item_1, 0);
    adapter->addAll(LONG_COUNTRY_LIST);
    mAdapter = adapter;
    mListView->setAdapter(mAdapter);
    pumpFor(150);

    ASSERT_EQ(0, mListView->getFirstVisiblePosition());

    // AOSP's giant-display guard: if the target is already visible the
    // listener below would never fire and the test would false-fail.
    const int positionToScrollTo = itemCount - 10;
    const int lastVisiblePosition = mListView->getLastVisiblePosition();
    if (positionToScrollTo <= lastVisiblePosition) {
        mListView->setAdapter(nullptr);
        return;
    }

    // AOSP latches through the OnScrollListener; the visible-range predicate
    // is the same completion signal (no-VSYNC mapping).
    const int offset = positionToScrollTo - lastVisiblePosition;
    mListView->smoothScrollByOffset(offset);
    /* AOSP latches 20 SECONDS; the 2000ms cut false-timed-out the ~1.7s
     * scroll under load (and the sibling GridViewCts port kept the 20s). */
    const bool reached = [&] {
        pumpUntil([this, positionToScrollTo] {
            const int first = mListView->getFirstVisiblePosition();
            const int visible = mListView->getLastVisiblePosition() - first + 1;
            return positionToScrollTo >= first
                    && positionToScrollTo <= first + visible;
        }, 20000);
        const int first = mListView->getFirstVisiblePosition();
        const int visible = mListView->getLastVisiblePosition() - first + 1;
        return positionToScrollTo >= first
                && positionToScrollTo <= first + visible;
    }();
    ASSERT_TRUE(reached) << "Timed out while waiting for the target view to be "
                           "scrolled into view";

    mListView->setAdapter(nullptr);
    pumpFor(50);
}

// --- testGetCheckItemIds ------------------------------------------------------

TEST_F(ListViewCts, GetCheckItemIds) {
    auto* adapter = new PositionArrayAdapter(&App::getInstance(), COUNTRY_LIST);
    mAdapter = adapter;
    mListView->setAdapter(mAdapter);
    pumpFor(150);

    mListView->setChoiceMode(ListView::CHOICE_MODE_MULTIPLE);
    {
        std::vector<long> ids;
        ASSERT_EQ(0, mListView->getCheckedItemIds(ids));
        ASSERT_TRUE(ids.empty());
    }

    mListView->setItemChecked(2, true);
    {
        std::vector<long> ids;
        mListView->getCheckedItemIds(ids);
        ASSERT_EQ((size_t)1, ids.size());
        ASSERT_EQ(2, ids[0]);
    }

    mListView->setItemChecked(4, true);
    {
        std::vector<long> ids;
        mListView->getCheckedItemIds(ids);
        ASSERT_EQ((size_t)2, ids.size());
        ASSERT_EQ(2, ids[0]);
        ASSERT_EQ(4, ids[1]);
    }

    mListView->setItemChecked(2, false);
    {
        std::vector<long> ids;
        mListView->getCheckedItemIds(ids);
        ASSERT_EQ((size_t)1, ids.size());
        ASSERT_EQ(4, ids[0]);
    }

    mListView->setItemChecked(4, false);
    {
        std::vector<long> ids;
        ASSERT_EQ(0, mListView->getCheckedItemIds(ids));
        ASSERT_TRUE(ids.empty());
    }

    mListView->setAdapter(nullptr);
    pumpFor(50);
}

// --- testAccessOverscrollHeader -----------------------------------------------

TEST_F(ListViewCts, AccessOverscrollHeader) {
    auto* adapter = new ArrayAdapter<std::string>(&App::getInstance(),
            cdroid::internal::R::layout::simple_list_item_1, 0);
    adapter->addAll(LONG_COUNTRY_LIST);
    mAdapter = adapter;
    CountingColorDrawable* overscrollHeaderDrawable =
            new CountingColorDrawable(0xFFFFFF00);   // Color.YELLOW
    mListView->setAdapter(mAdapter);
    mListView->setOverscrollHeader(overscrollHeaderDrawable);
    pumpFor(150);

    ASSERT_EQ(overscrollHeaderDrawable, mListView->getOverscrollHeader());
    ASSERT_EQ(0, overscrollHeaderDrawable->mDrawCount);   // never drawn yet

    // Scroll above the content: the overscroll header must draw.
    mListView->setScrollY(-(mListView->getHeight() / 2));
    pumpUntil([overscrollHeaderDrawable] {
        return overscrollHeaderDrawable->mDrawCount > 0;
    }, 2000);
    ASSERT_GT(overscrollHeaderDrawable->mDrawCount, 0);

    mListView->setAdapter(nullptr);
    pumpFor(50);
}

// --- testAccessOverscrollFooter -----------------------------------------------

TEST_F(ListViewCts, AccessOverscrollFooter) {
    auto* adapter = new ArrayAdapter<std::string>(&App::getInstance(),
            cdroid::internal::R::layout::simple_list_item_1, 0);
    adapter->addAll(LONG_COUNTRY_LIST);
    mAdapter = adapter;
    CountingColorDrawable* overscrollFooterDrawable =
            new CountingColorDrawable(0xFFFF00FF);   // Color.MAGENTA

    // Configure the list to sit at the bottom of the content.
    mListView->setStackFromBottom(true);
    mListView->setTranscriptMode(AbsListView::TRANSCRIPT_MODE_ALWAYS_SCROLL);
    mListView->setAdapter(mAdapter);
    mListView->setOverscrollFooter(overscrollFooterDrawable);
    mListView->setSelection(adapter->getCount() - 1);
    pumpFor(200);

    ASSERT_EQ(overscrollFooterDrawable, mListView->getOverscrollFooter());
    ASSERT_EQ(0, overscrollFooterDrawable->mDrawCount);   // never drawn yet

    // Scroll below the content: the overscroll footer must draw.
    mListView->setScrollY(mListView->getHeight() / 2);
    pumpUntil([overscrollFooterDrawable] {
        return overscrollFooterDrawable->mDrawCount > 0;
    }, 2000);
    ASSERT_GT(overscrollFooterDrawable->mDrawCount, 0);

    mListView->setAdapter(nullptr);
    pumpFor(50);
}

}  // namespace
