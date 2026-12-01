// Port of AOSP CTS ViewGroupTest
// (cts/tests/tests/view/src/android/view/cts/ViewGroupTest.java, android-16
//  CTS r4; 142 cases). Method names, expected values and assertion order
// follow the Java source verbatim; helper classes of the original file
// (MockViewGroup / MockTextView / MockView / MockViewGroupSubclass /
// TemporaryDetachingMockView / ScrollTestView / MockAnimation /
// TestClusterHier / EventUtils / ScrollBarUtils) are ported as local classes
// in the anonymous namespace below.
//
// Skipped cases fall into three buckets, each marked in place:
//  1. framework surface not ported to cdroid (GTEST_SKIP + android-36
//     signature for coordinator gap-fill);
//  2. instrumentation-only (Activity launch / Instrumentation#setInTouchMode);
//  3. ignored upstream itself (@Ignore "USE_NEW_INSETS", flag-gated
//     frame-rate API).
//
// C++ port conventions used throughout:
//  - View::layout() takes (x, y, w, h) in cdroid while AOSP takes
//    (l, t, r, b); calls keep the CTS argument numbers verbatim (which
//    preserves l/t) and Rect-based expectations are checked through
//    Rect::right()/bottom() (cdroid Rect stores width/height).
//  - Java-widened protected overrides become public overrides / using
//    declarations on the mock classes.
//  - Mockito spies/mocks are replaced by counting subclasses/listeners,
//    preserving the asserted call counts and ordering.
//  - setUp()'s three fixtures are heap members; TearDown detaches borrowed
//    views from whatever parent a test left them on (the GC counterpart).
#include <gtest/gtest.h>
#include <cdroid.h>
#include <guienvironment.h>
#include "R.h"

using namespace cdroid;

namespace {

// Pixel read on a cairo ARGB32 surface (the visibilityfamily idiom) — the
// MockCanvas recording override has no cdroid counterpart (Canvas is-a
// Cairo::Context), so the clip cases observe the clip's pixel effect.
static uint32_t pixelAt(const Cairo::RefPtr<Cairo::ImageSurface>& surface, int x, int y) {
    const auto* row = surface->get_data() + (size_t) y * surface->get_stride();
    return *(const uint32_t*) (row + (size_t) x * 4);
}

// --------------------------------------------------------------------------
// Ported CTS util: android.view.cts.util.EventUtils#generateMouseEvent
// --------------------------------------------------------------------------
MotionEvent* generateMouseEvent(int x, int y, int action, int buttonState) {
    // The port's PointerCoords/PointerProperties live at cdroid:: scope
    // (not nested in MotionEvent as in Java).
    PointerCoords coords;
    coords.setAxisValue(MotionEvent::AXIS_X, x);
    coords.setAxisValue(MotionEvent::AXIS_Y, y);

    PointerProperties props;
    props.id = 0;
    props.toolType = MotionEvent::TOOL_TYPE_MOUSE;

    return MotionEvent::obtain(0, SystemClock::uptimeMillis(), action, 1,
            &props, &coords, 0, buttonState, 0, 0, 0, 0,
            InputDevice::SOURCE_MOUSE, 0);
}

// Ported CTS util: android.view.cts.util.ScrollBarUtils#getThumbLength
// (copy of com.android.internal.widget.ScrollBarUtils).
int getThumbLength(int size, int thickness, int extent, int range) {
    // Avoid the tiny thumb.
    const int minLength = thickness * 2;
    int length = (int) std::round((float) size * extent / range);
    if (length < minLength) {
        length = minLength;
    }
    return length;
}

// Ported CTS util: android.view.cts.util.XmlUtils#beginDocument
// (tablerow_cts_tests idiom: walk to the first START_TAG).
int beginDocument(XmlPullParser& parser) {
    int type;
    do {
        type = parser.next();
    } while (type != XmlPullParser::START_TAG && type != XmlPullParser::END_DOCUMENT);
    return type;
}

// Borrowed-view hygiene: the Java tests lean on GC; here a fixture view that
// was attached to a test-local parent must be detached before either dies.
void detachFromParent(View* v) {
    ViewGroup* p = v->getParent();
    if (p) p->removeView(v);
}

// --------------------------------------------------------------------------
// CTS MockTextView (records the protected faces the tests poke at).
// --------------------------------------------------------------------------
class MockTextView : public TextView {
public:
    bool isClearFocusCalled = false;
    bool isDispatchRestoreInstanceStateCalled = false;
    int visibility = 0;
    bool mIsRefreshDrawableStateCalled = false;   // refreshDrawableState went virtual
    bool isDrawCalled = false;

    explicit MockTextView(Context* context) : TextView(context) {}

    void refreshDrawableState() override {
        mIsRefreshDrawableStateCalled = true;
        TextView::refreshDrawableState();
    }

    void draw(Canvas& canvas) override {
        TextView::draw(canvas);
        isDrawCalled = true;
    }

    void clearFocus() override {
        isClearFocusCalled = true;
        TextView::clearFocus();
    }

    bool dispatchKeyEvent(KeyEvent& event) override {
        (void) event;
        return true;
    }

    // CTS MockTextView (ViewGroupTest.java:3248-3254): the pre-IME and
    // shortcut stages report consumed — the group's focus-path delegation
    // asserts against these.
    bool dispatchKeyEventPreIme(KeyEvent& event) override {
        (void) event;
        return true;
    }

    void dispatchRestoreInstanceState(SparseArray<Parcelable*>& container) override {
        isDispatchRestoreInstanceStateCalled = true;
        TextView::dispatchRestoreInstanceState(container);
    }

    bool onTrackballEvent(MotionEvent& event) override {
        (void) event;
        return true;
    }

    bool dispatchUnhandledMove(View* /*focused*/, int /*direction*/) override {
        return true;
    }

    void onWindowVisibilityChanged(int v) override {
        this->visibility = v;
        TextView::onWindowVisibilityChanged(v);
    }

    bool dispatchTouchEvent(MotionEvent& event) override {
        TextView::dispatchTouchEvent(event);
        return true;
    }

    // dispatchKeyEventPreIme landed (View.java:16518, ca1742087) — the
    // pre-IME override above mirrors CTS MockTextView:3248.
    bool dispatchKeyShortcutEvent(KeyEvent& /*event*/) override {
        return true;
    }
};

// --------------------------------------------------------------------------
// CTS MockView — a ViewGroup recording the measure specs handed to onMeasure.
// --------------------------------------------------------------------------
class MockView : public ViewGroup {
public:
    int mWidthMeasureSpec = 0;
    int mHeightMeasureSpec = 0;

    // CTS drives this protected face through the mock.
    using ViewGroup::setFocusedInCluster;

    explicit MockView(Context* context) : ViewGroup(context) {}

    void onLayout(bool /*changed*/, int /*l*/, int /*t*/, int /*r*/, int /*b*/) override {}

    void onMeasure(int widthMeasureSpec, int heightMeasureSpec) override {
        mWidthMeasureSpec = widthMeasureSpec;
        mHeightMeasureSpec = heightMeasureSpec;
        ViewGroup::onMeasure(widthMeasureSpec, heightMeasureSpec);
    }
};

// --------------------------------------------------------------------------
// CTS MockAnimation — getTransformation always reports "animation ended".
// --------------------------------------------------------------------------
class MockAnimation : public Animation {
public:
    MockAnimation() = default;

    bool getTransformation(int64_t currentTime, Transformation& outTransformation) override {
        Animation::getTransformation(currentTime, outTransformation);
        return false;
    }
};

// --------------------------------------------------------------------------
// CTS MockViewGroup.
// --------------------------------------------------------------------------
// CTS's static resetRtlProperties-family counters (MockViewGroup/MockView2
// increments; testResetRtlProperties clears + reads them per block).
namespace {
int resetRtlPropertiesCount = 0;
int resetResolvedLayoutDirectionCount = 0;
int resetResolvedTextDirectionCount = 0;
int resetResolvedTextAlignmentCount = 0;
int resetResolvedPaddingCount = 0;
int resetResolvedDrawablesCount = 0;
void clearRtlCounters() {
    resetRtlPropertiesCount = 0;
    resetResolvedLayoutDirectionCount = 0;
    resetResolvedTextDirectionCount = 0;
    resetResolvedTextAlignmentCount = 0;
    resetResolvedPaddingCount = 0;
    resetResolvedDrawablesCount = 0;
}
}  // namespace

class MockViewGroup : public ViewGroup {
public:
    bool isRecomputeViewAttributesCalled = false;
    bool isShowContextMenuForChildCalled = false;
    bool isShowContextMenuForChildCalledWithXYCoords = false;
    bool isRefreshDrawableStateCalled = false;   // never set: non-virtual base
    bool isOnRestoreInstanceStateCalled = false;
    bool isOnCreateDrawableStateCalled = false;
    bool isOnInterceptTouchEventCalled = false;
    bool isOnRequestFocusInDescendantsCalled = false;
    bool isOnViewAddedCalled = false;
    bool isOnViewRemovedCalled = false;
    bool isFocusableViewAvailable = false;
    bool isDispatchDrawCalled = false;
    bool isRequestDisallowInterceptTouchEventCalled = false;
    bool isRequestTransparentRegionCalled = false;  // never set: not ported
    bool isGetChildStaticTransformationCalled = false;
    int measureChildCalledTime = 0;
    bool isOnAnimationEndCalled = false;            // never set: non-virtual base
    bool isOnAnimationStartCalled = false;          // never set: non-virtual base
    int debugDepth = 0;                             // never set: not ported
    int drawChildCalledTime = 0;
    Canvas* canvas = nullptr;
    bool isDrawableStateChangedCalled = false;
    bool isRequestLayoutCalled = false;
    bool isOnLayoutCalled = false;
    bool isOnDescendantInvalidatedCalled = false;
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
    bool returnActualFocusSearchResult = false;

    // Expose the protected faces the CTS drives directly through the mock
    // (the CTS MockViewGroup publicizes them via overrides; using-decls are
    // the C++ shape for that).
    using ViewGroup::attachLayoutAnimationParameters;
    using ViewGroup::attachViewToParent;
    using ViewGroup::cleanupLayoutState;
    using ViewGroup::detachAllViewsFromParent;
    using ViewGroup::detachViewFromParent;
    using ViewGroup::detachViewsFromParent;
    using ViewGroup::dispatchFreezeSelfOnly;
    using ViewGroup::dispatchThawSelfOnly;
    using ViewGroup::dispatchWindowVisibilityChanged;
    using ViewGroup::isAlwaysDrawnWithCacheEnabled;
    using ViewGroup::setAlwaysDrawnWithCacheEnabled;
    using ViewGroup::isChildrenDrawnWithCacheEnabled;
    using ViewGroup::setChildrenDrawnWithCacheEnabled;

    MockViewGroup(Context* context) : ViewGroup(context) {}
    MockViewGroup(Context* context, const AttributeSet* attrs) : ViewGroup(context, attrs) {}
    MockViewGroup(Context* context, const AttributeSet* attrs, int defStyle)
        : ViewGroup(context, attrs, defStyle) {}

    void onLayout(bool changed, int l, int t, int r, int b) override {
        isOnLayoutCalled = true;
        // cdroid onLayout receives (x, y, w, h); the recorded values keep the
        // CTS numbers verbatim.
        left = l;
        top = t;
        right = r;
        bottom = b;
    }

    // CTS MockViewGroup recording overrides (the bases went virtual).
    void refreshDrawableState() override {
        isRefreshDrawableStateCalled = true;
        ViewGroup::refreshDrawableState();
    }

    void onAnimationStart() override {
        isOnAnimationStartCalled = true;
        View::onAnimationStart();
    }

    void onAnimationEnd() override {
        isOnAnimationEndCalled = true;
        View::onAnimationEnd();
    }

    // addViewInLayout overloads are public on the cdroid base already.
    // (attachLayoutAnimationParameters / attachViewToParent /
    // cleanupLayoutState / detachAllViewsFromParent pass-throughs removed:
    // non-virtual on the cdroid base and recorded nothing.)

    bool canAnimate() const override {
        return ViewGroup::canAnimate();
    }

    bool checkLayoutParams(const LayoutParams* p) const override {
        return ViewGroup::checkLayoutParams(p);
    }

    // (detachViewFromParent x2 / detachViewsFromParent pass-throughs removed:
    // non-virtual on the cdroid base and recorded nothing.)

    void dispatchDraw(Canvas& c) override {
        isDispatchDrawCalled = true;
        ViewGroup::dispatchDraw(c);
        this->canvas = &c;
    }// (pass-through dispatchFreezeSelfOnly removed: non-virtual on the cdroid base)

    void dispatchRestoreInstanceState(SparseArray<Parcelable*>& container) override {
        ViewGroup::dispatchRestoreInstanceState(container);
    }

    void dispatchSaveInstanceState(SparseArray<Parcelable*>& container) override {
        ViewGroup::dispatchSaveInstanceState(container);
    }

    void dispatchSetPressed(bool pressed) override {
        ViewGroup::dispatchSetPressed(pressed);
    }// (pass-through dispatchThawSelfOnly removed: non-virtual on the cdroid base)

    void onRestoreInstanceState(Parcelable& state) override {
        isOnRestoreInstanceStateCalled = true;
        ViewGroup::onRestoreInstanceState(state);
    }

    void drawableStateChanged() override {
        isDrawableStateChangedCalled = true;
        ViewGroup::drawableStateChanged();
    }

    // CTS MockViewGroup.requestTransparentRegion: record + super.
    void requestTransparentRegion(View* child) override {
        isRequestTransparentRegionCalled = true;
        ViewGroup::requestTransparentRegion(child);
    }
    // CTS MockViewGroup.debug: record the depth + super (the recursion
    // contract — ViewGroup.debug walks children at depth + 1).
    void debug(int depth) override {
        debugDepth = depth;
        ViewGroup::debug(depth);
    }
    // CTS MockViewGroup's resetRtlProperties recording overrides (the six
    // file-scope counters; the RTL test clears + reads them around each
    // block).
    void resetRtlProperties() override {
        ViewGroup::resetRtlProperties();
        resetRtlPropertiesCount++;
    }
    void resetResolvedLayoutDirection() override {
        ViewGroup::resetResolvedLayoutDirection();
        resetResolvedLayoutDirectionCount++;
    }
    void resetResolvedTextDirection() override {
        ViewGroup::resetResolvedTextDirection();   // the GROUP override walks children
        resetResolvedTextDirectionCount++;
    }
    void resetResolvedTextAlignment() override {
        ViewGroup::resetResolvedTextAlignment();
        resetResolvedTextAlignmentCount++;
    }
    void resetResolvedPadding() override {
        ViewGroup::resetResolvedPadding();
        resetResolvedPaddingCount++;
    }
    void resetResolvedDrawables() override {
        ViewGroup::resetResolvedDrawables();
        resetResolvedDrawablesCount++;
    }
    bool drawChild(Canvas& c, View* child, int64_t drawingTime) override {
        drawChildCalledTime++;
        return ViewGroup::drawChild(c, child, drawingTime);
    }

    // fitSystemWindows is non-virtual in cdroid; the CTS override was a pure
    // super call, so it is simply dropped.

    LayoutParams* generateDefaultLayoutParams() const override {
        return ViewGroup::generateDefaultLayoutParams();
    }

    LayoutParams* generateLayoutParams(const LayoutParams* p) const override {
        return ViewGroup::generateLayoutParams(p);
    }

    int getChildDrawingOrder(int childCount, int i) override {
        return ViewGroup::getChildDrawingOrder(childCount, i);
    }

    bool getChildStaticTransformation(View* child, Transformation* t) override {
        isGetChildStaticTransformationCalled = true;
        return ViewGroup::getChildStaticTransformation(child, t);
    }

    void measureChild(View* child, int parentWidthMeasureSpec,
            int parentHeightMeasureSpec) override {
        measureChildCalledTime++;
        ViewGroup::measureChild(child, parentWidthMeasureSpec, parentHeightMeasureSpec);
    }

    void measureChildren(int widthMeasureSpec, int heightMeasureSpec) override {
        ViewGroup::measureChildren(widthMeasureSpec, heightMeasureSpec);
    }

    void measureChildWithMargins(View* child, int parentWidthMeasureSpec, int widthUsed,
            int parentHeightMeasureSpec, int heightUsed) override {
        ViewGroup::measureChildWithMargins(child, parentWidthMeasureSpec, widthUsed,
                parentHeightMeasureSpec, heightUsed);
    }

    std::vector<int> onCreateDrawableState(int extraSpace) override {
        isOnCreateDrawableStateCalled = true;
        return ViewGroup::onCreateDrawableState(extraSpace);
    }

    bool onInterceptTouchEvent(MotionEvent& ev) override {
        isOnInterceptTouchEventCalled = true;
        return ViewGroup::onInterceptTouchEvent(ev);
    }

    bool onRequestFocusInDescendants(int direction, Rect* previouslyFocusedRect) override {
        isOnRequestFocusInDescendantsCalled = true;
        return ViewGroup::onRequestFocusInDescendants(direction, previouslyFocusedRect);
    }

    void onViewAdded(View* child) override {
        isOnViewAddedCalled = true;
        ViewGroup::onViewAdded(child);
    }

    void onViewRemoved(View* child) override {
        isOnViewRemovedCalled = true;
        ViewGroup::onViewRemoved(child);
    }

    void recomputeViewAttributes(View* child) override {
        isRecomputeViewAttributesCalled = true;
        ViewGroup::recomputeViewAttributes(child);
    }

    void removeDetachedView(View* child, bool animate) override {
        ViewGroup::removeDetachedView(child, animate);
    }

    bool showContextMenuForChild(View* originalView) override {
        isShowContextMenuForChildCalled = true;
        return ViewGroup::showContextMenuForChild(originalView);
    }

    bool showContextMenuForChild(View* originalView, float x, float y) override {
        isShowContextMenuForChildCalledWithXYCoords = true;
        return ViewGroup::showContextMenuForChild(originalView, x, y);
    }

    bool isInTouchMode() const override {
        ViewGroup::isInTouchMode();
        return false;
    }

    // focusableViewAvailable went virtual (viewgroup.h:370) — the CTS mock
    // records the call again; the pass-through forwards up the chain.
    void focusableViewAvailable(View* v) override {
        isFocusableViewAvailable = true;
        ViewGroup::focusableViewAvailable(v);
    }

    View* focusSearch(View* focused, int direction) override {
        if (returnActualFocusSearchResult) {
            return ViewGroup::focusSearch(focused, direction);
        }
        ViewGroup::focusSearch(focused, direction);
        return focused;
    }

    void requestDisallowInterceptTouchEvent(bool disallowIntercept) override {
        isRequestDisallowInterceptTouchEventCalled = true;
        ViewGroup::requestDisallowInterceptTouchEvent(disallowIntercept);
    }

    // AOSP exposes these public through the ViewParent face; cdroid keeps
    // them protected on ViewGroup — widen for the CTS call sites.
    using View::addFocusables;  // the 2-arg (direction-only) overload
    using ViewGroup::requestChildRectangleOnScreen;
    // the AttributeSet overload is shadowed by the LayoutParams* override
    // above without this.
    using ViewGroup::generateLayoutParams;

    // requestTransparentRegion is not ported (ViewGroup.java:7340).

    // debug(int) is not ported (ViewGroup.java:6879).

    void requestLayout() override {
        isRequestLayoutCalled = true;
        ViewGroup::requestLayout();
    }

    using ViewGroup::setStaticTransformationsEnabled;

    void onDescendantInvalidated(View* child, View* target) override {
        isOnDescendantInvalidatedCalled = true;
        ViewGroup::onDescendantInvalidated(child, target);
    }// (pass-through setChildrenDrawnWithCacheEnabled removed: non-virtual on the cdroid base)

    // (isChildrenDrawnWithCacheEnabled pass-through removed: non-virtual.)
};

// --------------------------------------------------------------------------
// CTS MockViewGroupSubclass — intercepting startActionModeForChild mock.
// --------------------------------------------------------------------------
class NoOpActionMode : public ActionMode {
public:
    void setTitle(const std::string&) override {}
    void setSubtitle(const std::string&) override {}
    void setCustomView(View*) override {}
    void invalidate() override {}
    void finish() override {}
    Menu* getMenu() override { return nullptr; }
    std::string getTitle() override { return std::string(); }
    std::string getSubtitle() override { return std::string(); }
    View* getCustomView() override { return nullptr; }
    MenuInflater* getMenuInflater() override { return nullptr; }
};

ActionMode* noOpActionMode() {
    static NoOpActionMode instance;
    return &instance;
}

ActionMode::Callback noOpActionModeCallback() {
    ActionMode::Callback cb;
    cb.onCreateActionMode = [](ActionMode&, Menu&) { return false; };
    cb.onDestroyActionMode = [](ActionMode&) {};
    cb.onPrepareActionMode = [](ActionMode&, Menu&) { return false; };
    cb.onActionItemClicked = [](ActionMode&, MenuItem&) { return false; };
    return cb;
}

class MockViewGroupSubclass : public ViewGroup {
public:
    bool isStartActionModeForChildTypedCalled = false;
    bool isStartActionModeForChildTypelessCalled = false;
    bool shouldReturnOwnTypelessActionMode = false;

    explicit MockViewGroupSubclass(Context* context) : ViewGroup(context) {}

    ActionMode* startActionModeForChild(View* originalView,
            const ActionMode::Callback& callback) override {
        isStartActionModeForChildTypelessCalled = true;
        if (shouldReturnOwnTypelessActionMode) {
            return noOpActionMode();
        }
        return ViewGroup::startActionModeForChild(originalView, callback);
    }

    ActionMode* startActionModeForChild(View* originalView,
            const ActionMode::Callback& callback, int type) override {
        isStartActionModeForChildTypedCalled = true;
        return ViewGroup::startActionModeForChild(originalView, callback, type);
    }

protected:
    void onLayout(bool /*changed*/, int /*l*/, int /*t*/, int /*r*/, int /*b*/) override {
        // no-op
    }
};

// --------------------------------------------------------------------------
// CTS TemporaryDetachingMockView.
// --------------------------------------------------------------------------
class TemporaryDetachingMockView : public View {
private:
    int mDispatchStartTemporaryDetachCount = 0;
    int mDispatchFinishTemporaryDetachCount = 0;
    int mOnStartTemporaryDetachCount = 0;
    int mOnFinishTemporaryDetachCount = 0;

public:
    explicit TemporaryDetachingMockView(Context* context) : View(context) {}

    void dispatchStartTemporaryDetach() override {
        View::dispatchStartTemporaryDetach();
        mDispatchStartTemporaryDetachCount += 1;
    }

    void dispatchFinishTemporaryDetach() override {
        View::dispatchFinishTemporaryDetach();
        mDispatchFinishTemporaryDetachCount += 1;
    }

    void onStartTemporaryDetach() override {
        View::onStartTemporaryDetach();
        mOnStartTemporaryDetachCount += 1;
    }

    void onFinishTemporaryDetach() override {
        View::onFinishTemporaryDetach();
        mOnFinishTemporaryDetachCount += 1;
    }

    int getDispatchStartTemporaryDetachCount() const { return mDispatchStartTemporaryDetachCount; }
    int getDispatchFinishTemporaryDetachCount() const { return mDispatchFinishTemporaryDetachCount; }
    int getOnStartTemporaryDetachCount() const { return mOnStartTemporaryDetachCount; }
    int getOnFinishTemporaryDetachCount() const { return mOnFinishTemporaryDetachCount; }
};

// --------------------------------------------------------------------------
// CTS ScrollTestView — the spy stub surface becomes plain overrides.
// --------------------------------------------------------------------------
class ScrollTestView : public ViewGroup {
public:
    int verticalExtent = 0;
    int verticalRange = 0;
    int horizontalExtent = 0;
    int horizontalRange = 0;

    explicit ScrollTestView(Context* context) : ViewGroup(context) {}

protected:
    void onLayout(bool /*changed*/, int /*l*/, int /*t*/, int /*r*/, int /*b*/) override {}

public:
    // View::awakenScrollBars() is non-virtual in cdroid; the CTS widening
    // override degenerates to name visibility, which public inheritance of
    // View already provides.

    int computeHorizontalScrollRange() override {
        return horizontalRange;
    }

    int computeHorizontalScrollExtent() override {
        return horizontalExtent;
    }

    int computeVerticalScrollRange() override {
        return verticalRange;
    }

    int computeVerticalScrollExtent() override {
        return verticalExtent;
    }

protected:
    int getHorizontalScrollbarHeight() const override {
        return ViewGroup::getHorizontalScrollbarHeight();
    }
};

// --------------------------------------------------------------------------
// CTS MockView2: a plain View with the same recording overrides.
class MockView2 : public View {
public:
    explicit MockView2(Context* context) : View(context) {}
    void resetRtlProperties() override {
        View::resetRtlProperties();
        resetRtlPropertiesCount++;
    }
    void resetResolvedLayoutDirection() override {
        View::resetResolvedLayoutDirection();
        resetResolvedLayoutDirectionCount++;
    }
    void resetResolvedTextDirection() override {
        View::resetResolvedTextDirection();
        resetResolvedTextDirectionCount++;
    }
    void resetResolvedTextAlignment() override {
        View::resetResolvedTextAlignment();
        resetResolvedTextAlignmentCount++;
    }
    void resetResolvedPadding() override {
        View::resetResolvedPadding();
        resetResolvedPaddingCount++;
    }
    void resetResolvedDrawables() override {
        View::resetResolvedDrawables();
        resetResolvedDrawablesCount++;
    }
};

// CTS TestClusterHier.
// --------------------------------------------------------------------------
class TestClusterHier {
public:
    MockViewGroup* top;
    MockViewGroup* cluster1;
    Button* c1view1;
    Button* c1view2;
    MockViewGroup* cluster2;
    MockViewGroup* nestedGroup;
    Button* c2view1;
    Button* c2view2;

    explicit TestClusterHier(Context* ctx, bool inTouchMode = true) {
        top = new MockViewGroup(ctx);
        cluster1 = new MockViewGroup(ctx);
        c1view1 = new Button(ctx);
        c1view2 = new Button(ctx);
        cluster2 = new MockViewGroup(ctx);
        nestedGroup = new MockViewGroup(ctx);
        c2view1 = new Button(ctx);
        c2view2 = new Button(ctx);

        for (Button* bt : {c1view1, c1view2, c2view1, c2view2}) {
            // Otherwise this test won't work during suite-run.
            bt->setFocusableInTouchMode(inTouchMode);
        }
        for (MockViewGroup* mvg : {top, cluster1, cluster2, nestedGroup}) {
            mvg->returnActualFocusSearchResult = true;
        }
        top->setIsRootNamespace(true);
        cluster1->setKeyboardNavigationCluster(true);
        cluster2->setKeyboardNavigationCluster(true);
        cluster1->addView(c1view1);
        cluster1->addView(c1view2);
        cluster2->addView(c2view1);
        nestedGroup->addView(c2view2);
        cluster2->addView(nestedGroup);
        top->addView(cluster1);
        top->addView(cluster2);
    }

    ~TestClusterHier() {
        // Several CTS blocks orphan views on purpose (removeView /
        // removeAllViewsInLayout / removeDetachedView), so a plain cascading
        // delete would leak them while a per-pointer delete would double-free
        // the still-attached ones. Unlink every parent-child edge first, then
        // free each view exactly once.
        for (MockViewGroup* mvg : {top, cluster1, cluster2, nestedGroup}) {
            ViewGroup* p = mvg->getParent();
            if (p) static_cast<MockViewGroup*>(p)->detachViewFromParent(mvg);
            mvg->detachAllViewsFromParent();
        }
        delete top;
        delete cluster1;
        delete cluster2;
        delete nestedGroup;
        delete c1view1;
        delete c1view2;
        delete c2view1;
        delete c2view2;
    }
};

}  // namespace

// --------------------------------------------------------------------------
// Fixture — CTS setUp(): mContext / mMockViewGroup / mTextView / mMockTextView.
// --------------------------------------------------------------------------
class ViewGroupCts : public testing::Test {
protected:
    Context* mContext = &App::getInstance();
    MockViewGroup* mMockViewGroup = nullptr;
    TextView* mTextView = nullptr;
    MockTextView* mMockTextView = nullptr;

    void SetUp() override {
        mMockViewGroup = new MockViewGroup(mContext);
        mTextView = new TextView(mContext);
        mMockTextView = new MockTextView(mContext);
    }

    void TearDown() override {
        // GC counterpart: detach the borrowed fixture views from any parent a
        // test left them attached to (a parent deleting a borrowed view would
        // double-free), then free the trio. Test-local heap children that are
        // still attached to mMockViewGroup are deleted by its destructor.
        detachFromParent(mTextView);
        detachFromParent(mMockTextView);
        detachFromParent(mMockViewGroup);
        delete mMockViewGroup;
        delete mTextView;
        delete mMockTextView;
    }
};

// CTS testConstructor.
TEST_F(ViewGroupCts, testConstructor) {
    MockViewGroup* vg1 = new MockViewGroup(mContext);
    MockViewGroup* vg2 = new MockViewGroup(mContext, nullptr);
    MockViewGroup* vg3 = new MockViewGroup(mContext, nullptr, 0);
    delete vg1;
    delete vg2;
    delete vg3;
    SUCCEED();
}

// CTS testAddFocusables.
TEST_F(ViewGroupCts, testAddFocusables) {
    mMockViewGroup->setFocusable(true);

    // Child is focusable.
    std::vector<View*> list;
    list.push_back(mTextView);
    mMockViewGroup->addView(mTextView);
    mMockViewGroup->addFocusables(list, 0);

    EXPECT_EQ(2, (int) list.size());

    // Parent blocks descendants.
    list = std::vector<View*>();
    list.push_back(mTextView);
    mMockViewGroup->setDescendantFocusability(ViewGroup::FOCUS_BLOCK_DESCENDANTS);
    mMockViewGroup->setFocusable(false);
    mMockViewGroup->addFocusables(list, 0);
    EXPECT_EQ(1, (int) list.size());

    // Both parent and child are focusable.
    list.clear();
    mMockViewGroup->setDescendantFocusability(ViewGroup::FOCUS_BEFORE_DESCENDANTS);
    mTextView->setFocusable(true);
    mMockViewGroup->setFocusable(true);
    mMockViewGroup->addFocusables(list, 0);
    EXPECT_EQ(2, (int) list.size());
}

// CTS testAddKeyboardNavigationClusters.
TEST_F(ViewGroupCts, testAddKeyboardNavigationClusters) {
    MockView* v1 = new MockView(mContext);
    v1->setFocusableInTouchMode(true);
    MockView* v2 = new MockView(mContext);
    v2->setFocusableInTouchMode(true);
    mMockViewGroup->addView(v1);
    mMockViewGroup->addView(v2);

    // No clusters.
    std::vector<View*> list;
    mMockViewGroup->addKeyboardNavigationClusters(list, 0);
    EXPECT_EQ(0, (int) list.size());

    // A cluster and a non-cluster child.
    v1->setKeyboardNavigationCluster(true);
    mMockViewGroup->addKeyboardNavigationClusters(list, 0);
    EXPECT_EQ(1, (int) list.size());
    EXPECT_EQ(v1, list[0]);
    list.clear();

    // Blocking descendants from getting focus also blocks group search.
    mMockViewGroup->setDescendantFocusability(ViewGroup::FOCUS_BLOCK_DESCENDANTS);
    mMockViewGroup->addKeyboardNavigationClusters(list, 0);
    EXPECT_EQ(0, (int) list.size());
    mMockViewGroup->setDescendantFocusability(ViewGroup::FOCUS_BEFORE_DESCENDANTS);

    // Testing the results ordering.
    v2->setKeyboardNavigationCluster(true);
    mMockViewGroup->addKeyboardNavigationClusters(list, 0);
    EXPECT_EQ(2, (int) list.size());
    EXPECT_EQ(v1, list[0]);
    EXPECT_EQ(v2, list[1]);
    list.clear();

    // 3-level hierarchy.
    MockViewGroup* parent = new MockViewGroup(mContext);
    parent->addView(mMockViewGroup);
    mMockViewGroup->removeView(v2);
    parent->addKeyboardNavigationClusters(list, 0);
    EXPECT_EQ(1, (int) list.size());
    EXPECT_EQ(v1, list[0]);
    list.clear();

    // Cluster with no focusables gets ignored
    mMockViewGroup->addView(v2);
    v2->setFocusable(false);
    mMockViewGroup->addKeyboardNavigationClusters(list, 0);
    EXPECT_EQ(1, (int) list.size());
    list.clear();

    // Invisible children get ignored.
    mMockViewGroup->setVisibility(View::GONE);
    parent->addKeyboardNavigationClusters(list, 0);
    EXPECT_EQ(0, (int) list.size());
    list.clear();

    // Nested clusters are ignored
    TestClusterHier h(mContext);
    h.nestedGroup->setKeyboardNavigationCluster(true);
    h.cluster2->setKeyboardNavigationCluster(false);
    h.top->addKeyboardNavigationClusters(list, View::FOCUS_FORWARD);
    EXPECT_NE(std::find(list.begin(), list.end(), (View*) h.nestedGroup), list.end());
    list.clear();
    h.cluster2->setKeyboardNavigationCluster(true);
    h.top->addKeyboardNavigationClusters(list, View::FOCUS_FORWARD);
    EXPECT_EQ(std::find(list.begin(), list.end(), (View*) h.nestedGroup), list.end());
    list.clear();

    // teardown hygiene: unhook the borrowed fixture group from the local
    // parent (v1 and the re-attached v2 stay owned by the fixture group's
    // destructor)
    detachFromParent(mMockViewGroup);
    delete parent;
}

// CTS testAddStatesFromChildren.
TEST_F(ViewGroupCts, testAddStatesFromChildren) {
    mMockViewGroup->addView(mTextView);
    EXPECT_FALSE(mMockViewGroup->addStatesFromChildren());

    mMockViewGroup->setAddStatesFromChildren(true);
    mTextView->performClick();
    EXPECT_TRUE(mMockViewGroup->addStatesFromChildren());
    EXPECT_TRUE(mMockViewGroup->isDrawableStateChangedCalled);
}

// CTS testAddTouchables.
TEST_F(ViewGroupCts, testAddTouchables) {
    mMockViewGroup->setFocusable(true);

    std::vector<View*> list;
    mTextView->setVisibility(View::VISIBLE);
    mTextView->setClickable(true);
    mTextView->setEnabled(true);

    list.push_back(mTextView);
    mMockViewGroup->addView(mTextView);
    mMockViewGroup->addTouchables(list);

    EXPECT_EQ(2, (int) list.size());

    View* v = mMockViewGroup->getChildAt(0);
    EXPECT_EQ(mTextView, v);

    v = mMockViewGroup->getChildAt(-1);
    EXPECT_EQ(nullptr, v);

    v = mMockViewGroup->getChildAt(1);
    EXPECT_EQ(nullptr, v);

    v = mMockViewGroup->getChildAt(100);
    EXPECT_EQ(nullptr, v);

    v = mMockViewGroup->getChildAt(-100);
    EXPECT_EQ(nullptr, v);
}

// CTS testAddView.
TEST_F(ViewGroupCts, testAddView) {
    EXPECT_EQ(0, mMockViewGroup->getChildCount());

    mMockViewGroup->addView(mTextView);
    EXPECT_EQ(1, mMockViewGroup->getChildCount());
    EXPECT_TRUE(mMockViewGroup->isOnViewAddedCalled);
}

// CTS testAddViewWithParaViewInt.
TEST_F(ViewGroupCts, testAddViewWithParaViewInt) {
    EXPECT_EQ(0, mMockViewGroup->getChildCount());

    mMockViewGroup->addView(mTextView, -1);
    EXPECT_EQ(1, mMockViewGroup->getChildCount());
    EXPECT_TRUE(mMockViewGroup->isOnViewAddedCalled);
}

// CTS testAddViewWithParaViewLayoutPara.
TEST_F(ViewGroupCts, testAddViewWithParaViewLayoutPara) {
    EXPECT_EQ(0, mMockViewGroup->getChildCount());

    mMockViewGroup->addView(mTextView, new ViewGroup::LayoutParams(100, 200));

    EXPECT_EQ(1, mMockViewGroup->getChildCount());
    EXPECT_TRUE(mMockViewGroup->isOnViewAddedCalled);
}

// CTS testAddViewWithParaViewIntInt.
TEST_F(ViewGroupCts, testAddViewWithParaViewIntInt) {
    const int width = 100;
    const int height = 200;

    EXPECT_EQ(0, mMockViewGroup->getChildCount());

    mMockViewGroup->addView(mTextView, width, height);
    EXPECT_EQ(width, mTextView->getLayoutParams()->width);
    EXPECT_EQ(height, mTextView->getLayoutParams()->height);

    EXPECT_EQ(1, mMockViewGroup->getChildCount());
    EXPECT_TRUE(mMockViewGroup->isOnViewAddedCalled);
}

// CTS testAddViewWidthParaViewIntLayoutParam.
TEST_F(ViewGroupCts, testAddViewWidthParaViewIntLayoutParam) {
    EXPECT_EQ(0, mMockViewGroup->getChildCount());

    mMockViewGroup->addView(mTextView, -1, new ViewGroup::LayoutParams(100, 200));

    EXPECT_EQ(1, mMockViewGroup->getChildCount());
    EXPECT_TRUE(mMockViewGroup->isOnViewAddedCalled);
}

// CTS testAddViewInLayout.
TEST_F(ViewGroupCts, testAddViewInLayout) {
    EXPECT_EQ(0, mMockViewGroup->getChildCount());

    // Java-vs-C++ construction-dispatch seam: AOSP's constructor chain
    // (ViewGroup.initGroup -> setFlags(WILL_NOT_DRAW, DRAW_MASK) ->
    // requestLayout()) reaches MockViewGroup's override because Java dispatches
    // virtuals fully dynamically during construction. C++ construction-time
    // dispatch resolves to the constructing class (View), so the mock's flag
    // stays false. Reproduce the same observable side effect with one explicit
    // requestLayout(); the case's real contract (addViewInLayout must NOT
    // requestLayout) is unaffected.
    mMockViewGroup->requestLayout();
    EXPECT_TRUE(mMockViewGroup->isRequestLayoutCalled);
    mMockViewGroup->isRequestLayoutCalled = false;
    EXPECT_TRUE(mMockViewGroup->addViewInLayout(
            mTextView, -1, new ViewGroup::LayoutParams(100, 200)));
    EXPECT_EQ(1, mMockViewGroup->getChildCount());
    // check that calling addViewInLayout() does not trigger a
    // requestLayout() on this ViewGroup
    EXPECT_FALSE(mMockViewGroup->isRequestLayoutCalled);
    EXPECT_TRUE(mMockViewGroup->isOnViewAddedCalled);
}

// CTS testAttachLayoutAnimationParameters.
TEST_F(ViewGroupCts, testAttachLayoutAnimationParameters) {
    ViewGroup::LayoutParams* param = new ViewGroup::LayoutParams(10, 10);

    mMockViewGroup->attachLayoutAnimationParameters(nullptr, param, 1, 2);
    EXPECT_EQ(2, param->layoutAnimationParameters->count);
    EXPECT_EQ(1, param->layoutAnimationParameters->index);
    delete param;
}

// CTS testAttachViewToParent.
TEST_F(ViewGroupCts, testAttachViewToParent) {
    mMockViewGroup->setFocusable(true);
    EXPECT_EQ(0, mMockViewGroup->getChildCount());

    ViewGroup::LayoutParams* param = new ViewGroup::LayoutParams(10, 10);

    mTextView->setFocusable(true);
    mMockViewGroup->attachViewToParent(mTextView, -1, param);
    EXPECT_EQ(mMockViewGroup, mTextView->getParent());
    EXPECT_EQ(1, mMockViewGroup->getChildCount());
    EXPECT_EQ(mTextView, mMockViewGroup->getChildAt(0));
}

// CTS testAddViewInLayoutWithParamViewIntLayB.
TEST_F(ViewGroupCts, testAddViewInLayoutWithParamViewIntLayB) {
    EXPECT_EQ(0, mMockViewGroup->getChildCount());

    // Java-vs-C++ construction-dispatch seam: AOSP's constructor chain
    // (ViewGroup.initGroup -> setFlags(WILL_NOT_DRAW, DRAW_MASK) ->
    // requestLayout()) reaches MockViewGroup's override because Java dispatches
    // virtuals fully dynamically during construction. C++ construction-time
    // dispatch resolves to the constructing class (View), so the mock's flag
    // stays false. Reproduce the same observable side effect with one explicit
    // requestLayout(); the case's real contract (addViewInLayout must NOT
    // requestLayout) is unaffected.
    mMockViewGroup->requestLayout();
    EXPECT_TRUE(mMockViewGroup->isRequestLayoutCalled);
    mMockViewGroup->isRequestLayoutCalled = false;
    EXPECT_TRUE(mMockViewGroup->addViewInLayout(
            mTextView, -1, new ViewGroup::LayoutParams(100, 200), true));

    EXPECT_EQ(1, mMockViewGroup->getChildCount());
    // check that calling addViewInLayout() does not trigger a
    // requestLayout() on this ViewGroup
    EXPECT_FALSE(mMockViewGroup->isRequestLayoutCalled);
    EXPECT_TRUE(mMockViewGroup->isOnViewAddedCalled);
}

// CTS testBringChildToFront.
TEST_F(ViewGroupCts, testBringChildToFront) {
    TextView* textView1 = new TextView(mContext);
    TextView* textView2 = new TextView(mContext);

    EXPECT_EQ(0, mMockViewGroup->getChildCount());

    mMockViewGroup->addView(textView1);
    mMockViewGroup->addView(textView2);
    EXPECT_EQ(2, mMockViewGroup->getChildCount());

    mMockViewGroup->bringChildToFront(textView1);
    EXPECT_EQ(mMockViewGroup, textView1->getParent());
    EXPECT_EQ(2, mMockViewGroup->getChildCount());
    EXPECT_NE(nullptr, mMockViewGroup->getChildAt(0));
    EXPECT_EQ(textView2, mMockViewGroup->getChildAt(0));

    mMockViewGroup->bringChildToFront(textView2);
    EXPECT_EQ(mMockViewGroup, textView2->getParent());
    EXPECT_EQ(2, mMockViewGroup->getChildCount());
    EXPECT_NE(nullptr, mMockViewGroup->getChildAt(0));
    EXPECT_EQ(textView1, mMockViewGroup->getChildAt(0));
    // heap children stay attached: deleted with the fixture group
}

// CTS testCanAnimate.
TEST_F(ViewGroupCts, testCanAnimate) {
    EXPECT_FALSE(mMockViewGroup->canAnimate());

    RotateAnimation* animation = new RotateAnimation(0.1f, 0.1f);
    LayoutAnimationController* la = new LayoutAnimationController(animation);
    mMockViewGroup->setLayoutAnimation(la);
    EXPECT_TRUE(mMockViewGroup->canAnimate());
}

// CTS testCheckLayoutParams.
TEST_F(ViewGroupCts, testCheckLayoutParams) {
    EXPECT_FALSE(mMockViewGroup->checkLayoutParams(nullptr));

    ViewGroup::LayoutParams* p = new ViewGroup::LayoutParams(100, 200);
    EXPECT_TRUE(mMockViewGroup->checkLayoutParams(p));
    delete p;
}

// CTS testChildDrawableStateChanged — requires overriding the non-virtual
// cdroid View::refreshDrawableState() to observe the call.
// Opened: refreshDrawableState went virtual (Java default-virtual); the
// mock's recording override observes the child-state propagation.
TEST_F(ViewGroupCts, testChildDrawableStateChanged) {
    mMockViewGroup->setAddStatesFromChildren(true);

    mMockViewGroup->childDrawableStateChanged(nullptr);
    EXPECT_TRUE(mMockViewGroup->isRefreshDrawableStateCalled);
}

// CTS testCleanupLayoutState.
TEST_F(ViewGroupCts, testCleanupLayoutState) {
    EXPECT_TRUE(mTextView->isLayoutRequested());

    mMockViewGroup->cleanupLayoutState(mTextView);
    EXPECT_FALSE(mTextView->isLayoutRequested());
}

// CTS testClearChildFocus.
TEST_F(ViewGroupCts, testClearChildFocus) {
    mMockViewGroup->addView(mTextView);
    mMockViewGroup->requestChildFocus(mTextView, nullptr);

    View* focusedView = mMockViewGroup->getFocusedChild();
    EXPECT_EQ(mTextView, focusedView);

    mMockViewGroup->clearChildFocus(mTextView);
    EXPECT_EQ(nullptr, mMockViewGroup->getFocusedChild());
}

// CTS testClearDisappearingChildren.
TEST_F(ViewGroupCts, testClearDisappearingChildren) {
    Canvas canvas(100, 100);
    MockViewGroup* child = new MockViewGroup(mContext);
    child->setAnimation(new MockAnimation());
    mMockViewGroup->addView(child);
    EXPECT_EQ(1, mMockViewGroup->getChildCount());

    EXPECT_NE(nullptr, child->getAnimation());
    mMockViewGroup->dispatchDraw(canvas);
    EXPECT_EQ(1, mMockViewGroup->drawChildCalledTime);

    child->setAnimation(new MockAnimation());
    mMockViewGroup->removeAllViewsInLayout();

    mMockViewGroup->drawChildCalledTime = 0;
    mMockViewGroup->dispatchDraw(canvas);
    EXPECT_EQ(1, mMockViewGroup->drawChildCalledTime);

    child->setAnimation(new MockAnimation());
    mMockViewGroup->clearDisappearingChildren();

    mMockViewGroup->drawChildCalledTime = 0;
    mMockViewGroup->dispatchDraw(canvas);
    EXPECT_EQ(0, mMockViewGroup->drawChildCalledTime);

    delete child;  // detached by removeAllViewsInLayout
}

// CTS testClearFocus.
TEST_F(ViewGroupCts, testClearFocus) {
    mMockViewGroup->addView(mMockTextView);
    mMockViewGroup->requestChildFocus(mMockTextView, nullptr);
    mMockViewGroup->clearFocus();
    EXPECT_TRUE(mMockTextView->isClearFocusCalled);
}

// CTS testDetachAllViewsFromParent.
TEST_F(ViewGroupCts, testDetachAllViewsFromParent) {
    mMockViewGroup->addView(mTextView);
    EXPECT_EQ(1, mMockViewGroup->getChildCount());
    EXPECT_EQ(mMockViewGroup, mTextView->getParent());
    mMockViewGroup->detachAllViewsFromParent();
    EXPECT_EQ(0, mMockViewGroup->getChildCount());
    EXPECT_EQ(nullptr, mTextView->getParent());
}

// CTS testDetachViewFromParent.
TEST_F(ViewGroupCts, testDetachViewFromParent) {
    mMockViewGroup->addView(mTextView);
    EXPECT_EQ(1, mMockViewGroup->getChildCount());

    mMockViewGroup->detachViewFromParent(0);

    EXPECT_EQ(0, mMockViewGroup->getChildCount());
    EXPECT_EQ(nullptr, mTextView->getParent());
}

// CTS testDetachViewFromParentWithParamView.
TEST_F(ViewGroupCts, testDetachViewFromParentWithParamView) {
    mMockViewGroup->addView(mTextView);
    EXPECT_EQ(1, mMockViewGroup->getChildCount());
    EXPECT_EQ(mMockViewGroup, mTextView->getParent());

    mMockViewGroup->detachViewFromParent(mTextView);

    EXPECT_EQ(0, mMockViewGroup->getChildCount());
    // NOTE: CTS checks mMockViewGroup.getParent() here (kept verbatim).
    EXPECT_EQ(nullptr, mMockViewGroup->getParent());
}

// CTS testDetachViewsFromParent.
TEST_F(ViewGroupCts, testDetachViewsFromParent) {
    TextView* textView1 = new TextView(mContext);
    TextView* textView2 = new TextView(mContext);
    TextView* textView3 = new TextView(mContext);

    mMockViewGroup->addView(textView1);
    mMockViewGroup->addView(textView2);
    mMockViewGroup->addView(textView3);
    EXPECT_EQ(3, mMockViewGroup->getChildCount());

    mMockViewGroup->detachViewsFromParent(0, 2);

    EXPECT_EQ(1, mMockViewGroup->getChildCount());
    EXPECT_EQ(nullptr, textView1->getParent());
    EXPECT_EQ(nullptr, textView2->getParent());
    delete textView1;
    delete textView2;
    // textView3 stays attached: deleted with the fixture group
}

// CTS testDispatchDraw.
TEST_F(ViewGroupCts, testDispatchDraw) {
    Canvas canvas(100, 100);

    mMockViewGroup->draw(canvas);
    EXPECT_TRUE(mMockViewGroup->isDispatchDrawCalled);
    EXPECT_EQ(&canvas, mMockViewGroup->canvas);
}

// CTS testDispatchFreezeSelfOnly. setSaveEnabled is not ported to cdroid
// (saving is enabled by default), so those two calls are no-ops here.
TEST_F(ViewGroupCts, testDispatchFreezeSelfOnly) {
    mMockViewGroup->setId(1);

    SparseArray<Parcelable*> container;
    EXPECT_EQ(0, (int) container.size());
    mMockViewGroup->dispatchFreezeSelfOnly(container);
    EXPECT_EQ(1, (int) container.size());
}

// CTS testDispatchKeyEvent.
TEST_F(ViewGroupCts, testDispatchKeyEvent) {
    const nsecs_t now = SystemClock::uptimeMillis();
    KeyEvent* event = KeyEvent::obtain(now, now, KeyEvent::ACTION_DOWN,
            KeyEvent::KEYCODE_ENTER, 0, 0, 0, 0, 0, 0);
    EXPECT_FALSE(mMockViewGroup->dispatchKeyEvent(*event));

    mMockViewGroup->addView(mMockTextView);
    mMockViewGroup->requestChildFocus(mMockTextView, nullptr);
    mMockTextView->layout(1, 1, 100, 100);

    EXPECT_TRUE(mMockViewGroup->dispatchKeyEvent(*event));
    delete event;
}

// CTS testDispatchSaveInstanceState. setSaveEnabled is not ported (saving is
// enabled by default in cdroid).
TEST_F(ViewGroupCts, testDispatchSaveInstanceState) {
    mMockViewGroup->setId(2);
    mMockTextView->setId(1);
    mMockViewGroup->addView(mMockTextView);

    SparseArray<Parcelable*> array;
    mMockViewGroup->dispatchSaveInstanceState(array);

    EXPECT_TRUE(array.size() > 0);
    EXPECT_NE(nullptr, array.get(2));

    array = SparseArray<Parcelable*>();
    mMockViewGroup->dispatchRestoreInstanceState(array);
    EXPECT_TRUE(mMockTextView->isDispatchRestoreInstanceStateCalled);
}

// CTS testDispatchSetPressed.
TEST_F(ViewGroupCts, testDispatchSetPressed) {
    mMockViewGroup->addView(mMockTextView);

    mMockViewGroup->dispatchSetPressed(true);
    EXPECT_TRUE(mMockTextView->isPressed());

    mMockViewGroup->dispatchSetPressed(false);
    EXPECT_FALSE(mMockTextView->isPressed());
}

// CTS testDispatchSetSelected.
TEST_F(ViewGroupCts, testDispatchSetSelected) {
    mMockViewGroup->addView(mMockTextView);

    mMockViewGroup->dispatchSetSelected(true);
    EXPECT_TRUE(mMockTextView->isSelected());

    mMockViewGroup->dispatchSetSelected(false);
    EXPECT_FALSE(mMockTextView->isSelected());
}

// CTS testDispatchThawSelfOnly.
TEST_F(ViewGroupCts, testDispatchThawSelfOnly) {
    mMockViewGroup->setId(1);
    SparseArray<Parcelable*> array;
    array.put(1, &AbsSavedState::EMPTY_STATE);

    mMockViewGroup->dispatchThawSelfOnly(array);
    EXPECT_TRUE(mMockViewGroup->isOnRestoreInstanceStateCalled);
}

// CTS testDispatchTouchEvent (screen geometry from the display metrics, the
// WindowManager.getDefaultDisplay().getMetrics() counterpart).
TEST_F(ViewGroupCts, testDispatchTouchEvent) {
    const DisplayMetrics& metrics = mContext->getDisplayMetrics();
    const int screenWidth = metrics.widthPixels;
    const int screenHeight = metrics.heightPixels;
    mMockViewGroup->layout(0, 0, screenWidth, screenHeight);
    mMockViewGroup->setLayoutParams(new ViewGroup::LayoutParams(screenWidth, screenHeight));

    MotionEvent* mMotionEvent = nullptr;
    mMockTextView->setOnTouchListener([&mMotionEvent](View& /*v*/, MotionEvent& event) {
        mMotionEvent = &event;
        return true;
    });

    mMockTextView->setVisibility(View::VISIBLE);
    mMockTextView->setEnabled(true);

    mMockViewGroup->addView(mMockTextView, new LayoutParams(screenWidth, screenHeight));

    mMockViewGroup->requestDisallowInterceptTouchEvent(true);
    MotionEvent* me = MotionEvent::obtain(SystemClock::uptimeMillis(),
            SystemClock::uptimeMillis(), MotionEvent::ACTION_DOWN,
            screenWidth / 2, screenHeight / 2, 0);

    EXPECT_FALSE(mMockViewGroup->dispatchTouchEvent(*me));
    EXPECT_EQ(nullptr, mMotionEvent);

    mMockTextView->layout(0, 0, screenWidth, screenHeight);
    EXPECT_TRUE(mMockViewGroup->dispatchTouchEvent(*me));
    EXPECT_EQ(me, mMotionEvent);
    /* The consumed DOWN leaves mMockTextView as the group's touch target (no
     * UP ever comes). TearDown's removeViewInternal -> cancelTouchTarget then
     * synthesizes an ACTION_CANCEL into the child (gdb-proven: the dispatch
     * fires from TearDown, tests file :82 detachFromParent), and this listener
     * captures a BODY-LOCAL by reference - the stale write lands in the dead
     * TestBody frame, a layout-dependent stack smash on builds where the
     * recycled slot sits on an active frame's canary. Drop the listener
     * before the body dies: the teardown cancel then lands on the default
     * no-op. (AOSP's CTS needs no such hygiene - Java captures keep the
     * local alive; the port's capture-by-reference is the no-GC hazard.) */
    mMockTextView->setOnTouchListener(nullptr);
    delete me;
}

// CTS testDispatchTrackballEvent.
TEST_F(ViewGroupCts, testDispatchTrackballEvent) {
    MotionEvent* me = MotionEvent::obtain(SystemClock::uptimeMillis(),
            SystemClock::uptimeMillis(), MotionEvent::ACTION_DOWN, 100, 100,
            0);
    EXPECT_FALSE(mMockViewGroup->dispatchTrackballEvent(*me));

    mMockViewGroup->addView(mMockTextView);
    mMockTextView->layout(1, 1, 100, 100);
    mMockViewGroup->requestChildFocus(mMockTextView, nullptr);
    EXPECT_TRUE(mMockViewGroup->dispatchTrackballEvent(*me));
    delete me;
}

// CTS testDispatchUnhandledMove.
TEST_F(ViewGroupCts, testDispatchUnhandledMove) {
    EXPECT_FALSE(mMockViewGroup->dispatchUnhandledMove(mMockTextView, View::FOCUS_DOWN));

    mMockViewGroup->addView(mMockTextView);
    mMockTextView->layout(1, 1, 100, 100);
    mMockViewGroup->requestChildFocus(mMockTextView, nullptr);
    EXPECT_TRUE(mMockViewGroup->dispatchUnhandledMove(mMockTextView, View::FOCUS_DOWN));
}

// CTS testDispatchWindowFocusChanged.
TEST_F(ViewGroupCts, testDispatchWindowFocusChanged) {
    mMockViewGroup->addView(mMockTextView);
    mMockTextView->setPressed(true);
    EXPECT_TRUE(mMockTextView->isPressed());

    mMockViewGroup->dispatchWindowFocusChanged(false);
    EXPECT_FALSE(mMockTextView->isPressed());
}

// CTS testDispatchWindowVisibilityChanged.
TEST_F(ViewGroupCts, testDispatchWindowVisibilityChanged) {
    const int expected = 10;

    mMockViewGroup->addView(mMockTextView);
    mMockViewGroup->dispatchWindowVisibilityChanged(expected);
    EXPECT_EQ(expected, mMockTextView->visibility);
}

// CTS testDrawableStateChanged — opened: refreshDrawableState went virtual;
// the duplicate-parent-state child observes the group's refresh.
TEST_F(ViewGroupCts, testDrawableStateChanged) {
    mMockTextView->setDuplicateParentStateEnabled(true);

    mMockViewGroup->addView(mMockTextView);
    mMockViewGroup->setAddStatesFromChildren(false);
    mMockViewGroup->drawableStateChanged();
    EXPECT_TRUE(mMockTextView->mIsRefreshDrawableStateCalled);
}

// CTS testDrawChild. The CTS MockCanvas exists to defeat quickReject and
// record clipRect; cdroid's software Canvas has neither hook, and the child
// is laid out non-empty precisely so quickReject would not skip it anyway —
// a plain 100x100 canvas serves.
TEST_F(ViewGroupCts, testDrawChild) {
    mMockViewGroup->addView(mMockTextView);

    Canvas canvas(100, 100);
    mMockTextView->setBackground(new BitmapDrawable(
            Cairo::ImageSurface::create(Cairo::Surface::Format::A8, 100, 100)));
    // Configure the size of the view to be non-empty to ensure canvas
    // quickReject calls will not skip drawing the child
    mMockTextView->setLeftTopRightBottom(0, 0, 100, 100);
    EXPECT_FALSE(mMockViewGroup->drawChild(canvas, mMockTextView, 100));
    // test whether child's draw method is called.
    EXPECT_TRUE(mMockTextView->isDrawCalled);
}

// CTS testFindFocus.
TEST_F(ViewGroupCts, testFindFocus) {
    EXPECT_EQ(nullptr, mMockViewGroup->findFocus());
    mMockViewGroup->setDescendantFocusability(ViewGroup::FOCUS_BLOCK_DESCENDANTS);
    mMockViewGroup->setFocusable(true);
    mMockViewGroup->setVisibility(View::VISIBLE);
    mMockViewGroup->setFocusableInTouchMode(true);
    Rect rect;
    EXPECT_TRUE(mMockViewGroup->requestFocus(1, &rect));

    EXPECT_EQ(mMockViewGroup, mMockViewGroup->findFocus());
}

// CTS testFocusableViewAvailable (ViewGroupTest.java:818) — the base went
// virtual, the mock's recorder is restored.
TEST_F(ViewGroupCts, testFocusableViewAvailable) {
    MockView* child = new MockView(mContext);
    mMockViewGroup->addView(child);

    child->setDescendantFocusability(ViewGroup::FOCUS_BEFORE_DESCENDANTS);
    child->focusableViewAvailable(mMockViewGroup);

    EXPECT_TRUE(mMockViewGroup->isFocusableViewAvailable);
}

// CTS testFocusSearch.
TEST_F(ViewGroupCts, testFocusSearch) {
    MockView* child = new MockView(mContext);
    mMockViewGroup->addView(child);
    child->addView(mMockTextView);
    EXPECT_EQ(mMockTextView, child->focusSearch(mMockTextView, 1));
    // mMockTextView is borrowed: detach before the local parent dies.
    child->removeView(mMockTextView);
    delete child;
}

// CTS testGatherTransparentRegion.
TEST_F(ViewGroupCts, testGatherTransparentRegion) {
    auto region = Cairo::Region::create();
    mMockTextView->setAnimation(new AlphaAnimation(mContext, AttributeSet()));
    mMockTextView->setVisibility(100);
    mMockViewGroup->addView(mMockTextView);
    EXPECT_EQ(1, mMockViewGroup->getChildCount());

    EXPECT_TRUE(mMockViewGroup->gatherTransparentRegion(region));
    EXPECT_TRUE(mMockViewGroup->gatherTransparentRegion(nullptr));
}

// CTS testGenerateDefaultLayoutParams.
TEST_F(ViewGroupCts, testGenerateDefaultLayoutParams) {
    LayoutParams* lp = mMockViewGroup->generateDefaultLayoutParams();

    EXPECT_EQ(LayoutParams::WRAP_CONTENT, lp->width);
    EXPECT_EQ(LayoutParams::WRAP_CONTENT, lp->height);
    delete lp;
}

// CTS testGenerateLayoutParamsWithParaAttributeSet.
TEST_F(ViewGroupCts, testGenerateLayoutParamsWithParaAttributeSet) {
    auto parser = App::getInstance().getResources().getLayout(
            gui_test::R::layout::abslistview_layout);
    ASSERT_TRUE(parser != nullptr);
    ASSERT_EQ(XmlPullParser::START_TAG, beginDocument(*parser));
    LayoutParams* lp = mMockViewGroup->generateLayoutParams(*parser);
    if (lp) {
        EXPECT_EQ(25, lp->height);
        EXPECT_EQ(25, lp->width);
        // The base returns a COPY (36:6863 shape; accfa5ec1) - single
        // delete after the asserts. (An earlier blind edit added a second
        // delete BEFORE these reads: UAF + double-free + exit-time crash.)
        delete lp;
    } else {
        ADD_FAILURE() << "generateLayoutParams(parser) returned null";
    }
}

// CTS testGenerateLayoutParams. NB: the base returns a COPY (36-shaped,
// accfa5ec1) - the result must be deleted once; it is not the input.
TEST_F(ViewGroupCts, testGenerateLayoutParams) {
    LayoutParams p(LayoutParams::WRAP_CONTENT, LayoutParams::MATCH_PARENT);
    LayoutParams* generatedParams = mMockViewGroup->generateLayoutParams(&p);
    EXPECT_EQ(&typeid(p), &typeid(*generatedParams));
    EXPECT_EQ(p.width, generatedParams->width);
    EXPECT_EQ(p.height, generatedParams->height);
    delete generatedParams;  // the copy is caller-owned (36:6863 shape)
}

// CTS testGetChildDrawingOrder.
TEST_F(ViewGroupCts, testGetChildDrawingOrder) {
    EXPECT_EQ(1, mMockViewGroup->getChildDrawingOrder(0, 1));
    EXPECT_EQ(2, mMockViewGroup->getChildDrawingOrder(0, 2));
}

// CTS testGetChildMeasureSpec.
TEST_F(ViewGroupCts, testGetChildMeasureSpec) {
    int spec = 1;
    int padding = 1;
    int childDimension = 1;
    EXPECT_EQ(View::MeasureSpec::makeMeasureSpec(childDimension, View::MeasureSpec::EXACTLY),
            ViewGroup::getChildMeasureSpec(spec, padding, childDimension));
    spec = 4;
    padding = 6;
    childDimension = 9;
    EXPECT_EQ(View::MeasureSpec::makeMeasureSpec(childDimension, View::MeasureSpec::EXACTLY),
            ViewGroup::getChildMeasureSpec(spec, padding, childDimension));
}

// CTS testGetChildStaticTransformation.
TEST_F(ViewGroupCts, testGetChildStaticTransformation) {
    EXPECT_FALSE(mMockViewGroup->getChildStaticTransformation(nullptr, nullptr));
}

// CTS testGetChildVisibleRect.
TEST_F(ViewGroupCts, testGetChildVisibleRect) {
    mMockTextView->layout(1, 1, 100, 100);
    Rect rect = Rect::Make(1, 1, 50, 50);
    Point p = {0, 0};
    EXPECT_FALSE(mMockViewGroup->getChildVisibleRect(mMockTextView, rect, &p));

    mMockTextView->layout(0, 0, 0, 0);
    mMockViewGroup->layout(20, 20, 60, 60);
    rect = Rect::Make(10, 10, 40, 40);
    p = {0, 0};
    EXPECT_TRUE(mMockViewGroup->getChildVisibleRect(mMockTextView, rect, &p));
}

// CTS testGetDescendantFocusability.
TEST_F(ViewGroupCts, testGetDescendantFocusability) {
    const int FLAG_MASK_FOCUSABILITY = 0x60000;
    EXPECT_FALSE((mMockViewGroup->getDescendantFocusability() & FLAG_MASK_FOCUSABILITY) == 0);

    mMockViewGroup->setDescendantFocusability(ViewGroup::FOCUS_BLOCK_DESCENDANTS);
    EXPECT_FALSE((mMockViewGroup->getDescendantFocusability() & FLAG_MASK_FOCUSABILITY) == 0);
}

// CTS testGetLayoutAnimation.
TEST_F(ViewGroupCts, testGetLayoutAnimation) {
    EXPECT_EQ(nullptr, mMockViewGroup->getLayoutAnimation());
    RotateAnimation* animation = new RotateAnimation(0.1f, 0.1f);
    LayoutAnimationController* la = new LayoutAnimationController(animation);
    mMockViewGroup->setLayoutAnimation(la);
    EXPECT_TRUE(mMockViewGroup->canAnimate());
    EXPECT_EQ(la, mMockViewGroup->getLayoutAnimation());
}

// CTS testGetLayoutAnimationListener. assertSame() is not expressible with
// the std::function-member listener struct; the retrieved listener is
// invoked and observed to hit the installed callback instead.
TEST_F(ViewGroupCts, testGetLayoutAnimationListener) {
    EXPECT_FALSE(mMockViewGroup->getLayoutAnimationListener().onAnimationStart);

    int listenerStarts = 0;
    Animation::AnimationListener al;
    al.onAnimationStart = [&listenerStarts](Animation&) { listenerStarts++; };
    al.onAnimationEnd = [](Animation&) {};
    al.onAnimationRepeat = [](Animation&) {};
    mMockViewGroup->setLayoutAnimationListener(al);
    Animation::AnimationListener got = mMockViewGroup->getLayoutAnimationListener();
    ASSERT_TRUE(got.onAnimationStart);
    MockAnimation anim;
    got.onAnimationStart(anim);
    EXPECT_EQ(1, listenerStarts);
}

// CTS testHasFocus.
TEST_F(ViewGroupCts, testHasFocus) {
    EXPECT_FALSE(mMockViewGroup->hasFocus());

    mMockViewGroup->addView(mTextView);
    mMockViewGroup->requestChildFocus(mTextView, nullptr);

    EXPECT_TRUE(mMockViewGroup->hasFocus());
}

// CTS testHasFocusable.
TEST_F(ViewGroupCts, testHasFocusable) {
    EXPECT_FALSE(mMockViewGroup->hasFocusable());

    mMockViewGroup->setVisibility(View::VISIBLE);
    mMockViewGroup->setFocusable(true);
    EXPECT_TRUE(mMockViewGroup->hasFocusable());
}

// CTS testIndexOfChild.
TEST_F(ViewGroupCts, testIndexOfChild) {
    EXPECT_EQ(-1, mMockViewGroup->indexOfChild(mTextView));

    mMockViewGroup->addView(mTextView);
    EXPECT_EQ(0, mMockViewGroup->indexOfChild(mTextView));
}

// CTS testInvalidateChild — the CTS relays through
// ViewGroupInvalidateChildCtsActivity: the stub layout's MockLinearLayout
// records invalidateChildInParentCalled and the verdict rides a CTSResult
// callback. Adapted: the same recording override, the real entry (a child
// invalidate propagates through the damage chain into the parent's
// invalidateChildInParent), attached to the shared content pane — the
// stand-in for the CTS activity tree (testOnDescendantInvalidated's
// precedent).
TEST_F(ViewGroupCts, testInvalidateChild) {
    ViewGroup* content = GUIEnvironment::content();
    ASSERT_NE(nullptr, content);

    class RecordingParent : public MockViewGroup {
    public:
        bool invalidateChildInParentCalled = false;
        explicit RecordingParent(Context* c) : MockViewGroup(c) {}
        ViewGroup* invalidateChildInParent(int* location, Rect& dirty) override {
            invalidateChildInParentCalled = true;
            return MockViewGroup::invalidateChildInParent(location, dirty);
        }
    };
    auto* parent = new RecordingParent(mContext);
    View* child = new View(mContext);
    parent->addView(child);
    content->addView(parent);
    parent->layout(0, 0, 100, 100);
    child->layout(0, 0, 50, 50);

    // The deprecated invalidateChild is the CTS activity's exact producer:
    // its damage walk's first hop is THIS group's invalidateChildInParent
    // (the location transform loop starts at parent = this — ViewGroup.java
    // :6113's shape). Driving it directly avoids child->invalidate()'s
    // scheduleTraversals on the mid-startup stage window (the first
    // traversal then raced the harness's own construction sequence and
    // crashed the compositor's region intersect).
    Rect dirty = Rect::Make(0, 0, 50, 50);
    parent->invalidateChild(child, dirty);

    EXPECT_TRUE(parent->invalidateChildInParentCalled);
    content->removeView(parent);
    delete parent;
}

// CTS onInterceptHoverEvent_verticalCanScroll_intercepts and siblings: the
// Mockito spy over ScrollTestView becomes plain virtual overrides; the
// stubbed extent/range values are set directly.
static void onInterceptHoverEventScrollabilityAffectsResult(Context* mContext,
        bool vertical, bool canScroll, bool intercepts) {
    const int range = canScroll ? 101 : 100;

    ScrollTestView* viewGroup = new ScrollTestView(mContext);
    viewGroup->setVerticalScrollbarPosition(View::SCROLLBAR_POSITION_RIGHT);
    viewGroup->setHorizontalScrollBarEnabled(true);
    viewGroup->setVerticalScrollBarEnabled(true);
    viewGroup->setScrollBarSize(10);
    viewGroup->layout(0, 0, 100, 100);

    viewGroup->verticalExtent = 100;
    viewGroup->verticalRange = range;
    viewGroup->horizontalExtent = 100;
    viewGroup->horizontalRange = range;

    const int touchX = vertical ? 95 : 50;
    const int touchY = vertical ? 50 : 95;
    MotionEvent* event = generateMouseEvent(touchX, touchY,
            MotionEvent::ACTION_HOVER_ENTER, 0);

    const bool actualResult = viewGroup->onInterceptHoverEvent(*event);
    delete event;
    delete viewGroup;

    EXPECT_EQ(intercepts, actualResult);
}

TEST_F(ViewGroupCts, onInterceptHoverEvent_verticalCanScroll_intercepts) {
    onInterceptHoverEventScrollabilityAffectsResult(mContext, true, true, true);
}

TEST_F(ViewGroupCts, onInterceptHoverEvent_verticalCantScroll_doesntIntercept) {
    onInterceptHoverEventScrollabilityAffectsResult(mContext, true, false, false);
}

TEST_F(ViewGroupCts, onInterceptHoverEvent_horizontalCanScroll_intercepts) {
    onInterceptHoverEventScrollabilityAffectsResult(mContext, false, true, true);
}

TEST_F(ViewGroupCts, onInterceptHoverEvent_horizontalCantScroll_doesntIntercept) {
    onInterceptHoverEventScrollabilityAffectsResult(mContext, false, false, false);
}

static void onInterceptTouchEventScrollabilityAffectsResult(Context* mContext,
        bool vertical, bool canScroll, bool intercepts) {
    const int range = canScroll ? 101 : 100;
    const int thumbLength = getThumbLength(1, 10, 100, range);

    PointerIcon* expectedPointerIcon = PointerIcon::getSystemIcon(mContext,
            PointerIcon::TYPE_HAND);

    ScrollTestView* viewGroup = new ScrollTestView(mContext);
    viewGroup->setVerticalScrollbarPosition(View::SCROLLBAR_POSITION_RIGHT);
    viewGroup->setHorizontalScrollBarEnabled(true);
    viewGroup->setVerticalScrollBarEnabled(true);
    viewGroup->setScrollBarSize(10);
    viewGroup->setPointerIcon(expectedPointerIcon);
    viewGroup->layout(0, 0, 100, 100);

    viewGroup->verticalExtent = 100;
    viewGroup->verticalRange = range;
    viewGroup->horizontalExtent = 100;
    viewGroup->horizontalRange = range;

    const int touchX = vertical ? 95 : thumbLength / 2;
    const int touchY = vertical ? thumbLength / 2 : 95;
    MotionEvent* event = generateMouseEvent(touchX, touchY, MotionEvent::ACTION_DOWN,
            MotionEvent::BUTTON_PRIMARY);

    const bool actualResult = viewGroup->onInterceptTouchEvent(*event);
    delete event;
    delete viewGroup;

    EXPECT_EQ(intercepts, actualResult);
}

TEST_F(ViewGroupCts, onInterceptTouchEvent_verticalCanScroll_intercepts) {
    onInterceptTouchEventScrollabilityAffectsResult(mContext, true, true, true);
}

TEST_F(ViewGroupCts, onInterceptTouchEvent_verticalCantScroll_doesntIntercept) {
    onInterceptTouchEventScrollabilityAffectsResult(mContext, true, false, false);
}

TEST_F(ViewGroupCts, onInterceptTouchEvent_horizontalCanScroll_intercepts) {
    onInterceptTouchEventScrollabilityAffectsResult(mContext, false, true, true);
}

TEST_F(ViewGroupCts, onInterceptTouchEvent_horizontalCantScroll_doesntIntercept) {
    onInterceptTouchEventScrollabilityAffectsResult(mContext, false, false, false);
}

static void onResolvePointerIconScrollabilityAffectsPointerIcon(Context* mContext,
        bool vertical, bool canScroll, bool pointerIsArrayOrNull) {
    const int range = canScroll ? 101 : 100;
    const int thumbLength = getThumbLength(1, 10, 100, range);

    PointerIcon* expectedPointerIcon = PointerIcon::getSystemIcon(mContext,
            PointerIcon::TYPE_HAND);

    ScrollTestView* viewGroup = new ScrollTestView(mContext);
    viewGroup->setVerticalScrollbarPosition(View::SCROLLBAR_POSITION_RIGHT);
    viewGroup->setHorizontalScrollBarEnabled(true);
    viewGroup->setVerticalScrollBarEnabled(true);
    viewGroup->setScrollBarSize(10);
    viewGroup->setPointerIcon(expectedPointerIcon);
    viewGroup->layout(0, 0, 100, 100);

    viewGroup->verticalExtent = 100;
    viewGroup->verticalRange = range;
    viewGroup->horizontalExtent = 100;
    viewGroup->horizontalRange = range;

    const int touchX = vertical ? 95 : thumbLength / 2;
    const int touchY = vertical ? thumbLength / 2 : 95;
    MotionEvent* event = generateMouseEvent(touchX, touchY,
            MotionEvent::ACTION_HOVER_ENTER, 0);

    PointerIcon* actualResult = viewGroup->onResolvePointerIcon(*event, 0);
    delete event;
    delete viewGroup;

    if (pointerIsArrayOrNull) {
        // When the returned PointerIcon is null it will fallback to the
        // system default for the given source devices. For mouse devices,
        // the default is TYPE_ARROW. We also allow it to return TYPE_ARROW
        // so that we don't break CTS test compatibility.
        if (actualResult != nullptr) {
            PointerIcon* arrow = PointerIcon::getSystemIcon(mContext, PointerIcon::TYPE_ARROW);
            EXPECT_TRUE(actualResult->equals(arrow));
        }
    } else {
        ASSERT_NE(nullptr, actualResult);
        EXPECT_TRUE(actualResult->equals(expectedPointerIcon));
    }
}

TEST_F(ViewGroupCts, onResolvePointerIcon_verticalCanScroll_pointerIsArrow) {
    onResolvePointerIconScrollabilityAffectsPointerIcon(mContext, true, true, true);
}

TEST_F(ViewGroupCts, onResolvePointerIcon_verticalCantScroll_pointerIsProperty) {
    onResolvePointerIconScrollabilityAffectsPointerIcon(mContext, true, false, false);
}

TEST_F(ViewGroupCts, onResolvePointerIcon_horizontalCanScroll_pointerIsArrow) {
    onResolvePointerIconScrollabilityAffectsPointerIcon(mContext, false, true, true);
}

TEST_F(ViewGroupCts, onResolvePointerIcon_horizontalCantScroll_pointerIsProperty) {
    onResolvePointerIconScrollabilityAffectsPointerIcon(mContext, false, false, false);
}

// CTS testOnDescendantInvalidated — the ActivityScenario/setContentView leg
// becomes an attach to the shared GUIEnvironment content pane.
TEST_F(ViewGroupCts, testOnDescendantInvalidated) {
    ViewGroup* content = GUIEnvironment::content();
    ASSERT_NE(nullptr, content);

    MockViewGroup* parent = mMockViewGroup;
    MockViewGroup* grandParent = new MockViewGroup(mContext);
    parent->addView(mTextView);
    grandParent->addView(parent);
    content->addView(grandParent);

    parent->isOnDescendantInvalidatedCalled = false;
    grandParent->isOnDescendantInvalidatedCalled = false;

    Rect dirty = Rect::Make(0, 0, 1, 1);
    parent->invalidateChild(mTextView, dirty);

    EXPECT_TRUE(parent->isOnDescendantInvalidatedCalled);
    EXPECT_TRUE(grandParent->isOnDescendantInvalidatedCalled);

    parent->isOnDescendantInvalidatedCalled = false;
    grandParent->isOnDescendantInvalidatedCalled = false;

    Rect dirty2 = Rect::Make(0, 0, 1, 1);
    grandParent->invalidateChild(mTextView, dirty2);

    EXPECT_FALSE(parent->isOnDescendantInvalidatedCalled);
    EXPECT_TRUE(grandParent->isOnDescendantInvalidatedCalled);

    // teardown: unhook the tree from the long-lived content pane, then free
    // it without dragging the borrowed fixture views along.
    content->removeAllViews();
    grandParent->removeView(parent);
    delete grandParent;
}

// CTS testIsAlwaysDrawnWithCacheEnabled.
TEST_F(ViewGroupCts, testIsAlwaysDrawnWithCacheEnabled) {
    EXPECT_TRUE(mMockViewGroup->isAlwaysDrawnWithCacheEnabled());

    mMockViewGroup->setAlwaysDrawnWithCacheEnabled(false);
    EXPECT_FALSE(mMockViewGroup->isAlwaysDrawnWithCacheEnabled());
    mMockViewGroup->setAlwaysDrawnWithCacheEnabled(true);
    EXPECT_TRUE(mMockViewGroup->isAlwaysDrawnWithCacheEnabled());
}

// CTS testIsChildrenDrawnWithCacheEnabled.
TEST_F(ViewGroupCts, testIsChildrenDrawnWithCacheEnabled) {
    EXPECT_FALSE(mMockViewGroup->isChildrenDrawnWithCacheEnabled());

    mMockViewGroup->setChildrenDrawnWithCacheEnabled(true);
    EXPECT_TRUE(mMockViewGroup->isChildrenDrawnWithCacheEnabled());
}

// CTS testMeasureChild.
TEST_F(ViewGroupCts, testMeasureChild) {
    const int width = 100;
    const int height = 200;
    MockView* child = new MockView(mContext);
    child->setLayoutParams(new LayoutParams(width, height));
    child->forceLayout();
    mMockViewGroup->addView(child);

    const int parentWidthMeasureSpec = 1;
    const int parentHeightMeasureSpec = 2;
    mMockViewGroup->measureChild(child, parentWidthMeasureSpec, parentHeightMeasureSpec);
    EXPECT_EQ(ViewGroup::getChildMeasureSpec(parentWidthMeasureSpec, 0, width),
            child->mWidthMeasureSpec);
    EXPECT_EQ(ViewGroup::getChildMeasureSpec(parentHeightMeasureSpec, 0, height),
            child->mHeightMeasureSpec);
}

// CTS testMeasureChildren.
TEST_F(ViewGroupCts, testMeasureChildren) {
    const int widthMeasureSpec = 100;
    const int heightMeasureSpec = 200;
    MockTextView* textView1 = new MockTextView(mContext);

    mMockViewGroup->addView(textView1);
    mMockViewGroup->measureChildCalledTime = 0;
    mMockViewGroup->measureChildren(widthMeasureSpec, heightMeasureSpec);
    EXPECT_EQ(1, mMockViewGroup->measureChildCalledTime);

    MockTextView* textView2 = new MockTextView(mContext);
    textView2->setVisibility(View::GONE);
    mMockViewGroup->addView(textView2);

    mMockViewGroup->measureChildCalledTime = 0;
    mMockViewGroup->measureChildren(widthMeasureSpec, heightMeasureSpec);
    EXPECT_EQ(1, mMockViewGroup->measureChildCalledTime);
}

// CTS testMeasureChildWithMargins.
TEST_F(ViewGroupCts, testMeasureChildWithMargins) {
    const int width = 10;
    const int height = 20;
    const int parentWidthMeasureSpec = 1;
    const int widthUsed = 2;
    const int parentHeightMeasureSpec = 3;
    const int heightUsed = 4;
    MockView* child = new MockView(mContext);

    mMockViewGroup->addView(child);
    child->setLayoutParams(new ViewGroup::LayoutParams(width, height));
    try {
        mMockViewGroup->measureChildWithMargins(child, parentWidthMeasureSpec, widthUsed,
                parentHeightMeasureSpec, heightUsed);
        FAIL() << "measureChildWithMargins should throw out class cast exception";
    } catch (const std::exception&) {
    }
    child->setLayoutParams(new ViewGroup::MarginLayoutParams(width, height));

    mMockViewGroup->measureChildWithMargins(child, parentWidthMeasureSpec, widthUsed,
            parentHeightMeasureSpec, heightUsed);
    EXPECT_EQ(ViewGroup::getChildMeasureSpec(parentWidthMeasureSpec, parentHeightMeasureSpec,
            width), child->mWidthMeasureSpec);
    EXPECT_EQ(ViewGroup::getChildMeasureSpec(widthUsed, heightUsed, height),
            child->mHeightMeasureSpec);
}

// CTS testOffsetDescendantRectToMyCoords.
TEST_F(ViewGroupCts, testOffsetDescendantRectToMyCoords) {
    try {
        Rect rect;
        mMockViewGroup->offsetDescendantRectToMyCoords(mMockTextView, rect);
        FAIL() << "offsetDescendantRectToMyCoords should throw out "
                  "IllegalArgumentException";
    } catch (const std::exception&) {
        // expected
    }
    mMockViewGroup->addView(mMockTextView);
    mMockTextView->layout(1, 2, 3, 4);
    Rect rect;
    mMockViewGroup->offsetDescendantRectToMyCoords(mMockTextView, rect);
    EXPECT_EQ(2, rect.bottom());
    EXPECT_EQ(2, rect.top);
    EXPECT_EQ(1, rect.left);
    EXPECT_EQ(1, rect.right());
}

// CTS testOffsetRectIntoDescendantCoords. cdroid Rect is (x, y, w, h): the
// CTS Rect(5, 6, 7, 8) is (l, t, r, b) i.e. 2x2 at (5, 6).
TEST_F(ViewGroupCts, testOffsetRectIntoDescendantCoords) {
    mMockViewGroup->layout(10, 20, 30, 40);

    try {
        Rect rect;
        mMockViewGroup->offsetRectIntoDescendantCoords(mMockTextView, rect);
        FAIL() << "offsetRectIntoDescendantCoords should throw out "
                  "IllegalArgumentException";
    } catch (const std::exception&) {
        // expected
    }
    mMockTextView->layout(1, 2, 3, 4);
    mMockViewGroup->addView(mMockTextView);

    Rect rect = Rect::Make(5, 6, 7 - 5, 8 - 6);
    mMockViewGroup->offsetRectIntoDescendantCoords(mMockTextView, rect);
    EXPECT_EQ(6, rect.bottom());
    EXPECT_EQ(4, rect.top);
    EXPECT_EQ(4, rect.left);
    EXPECT_EQ(6, rect.right());
}

// CTS testOnAnimationEnd — opened: onAnimationEnd went virtual; drawChild's
// finish path fires it on a started-but-expired animation (a real Canvas
// stands in for MockCanvas — the asserts read the callback, not the canvas).
TEST_F(ViewGroupCts, testOnAnimationEnd) {
    class GapAnimProbeGroup : public MockViewGroup {
    public:
        using MockViewGroup::MockViewGroup;
        using View::onAnimationStart;   // CTS calls the protected face on the child
    };
    GapAnimProbeGroup parent(&App::getInstance());
    GapAnimProbeGroup child(&App::getInstance());
    child.setAnimation(new MockAnimation());
    child.onAnimationStart();
    parent.addView(&child);

    Canvas canvas(100, 100);
    EXPECT_FALSE(parent.drawChild(canvas, &child, 100));
    EXPECT_TRUE(child.isOnAnimationEndCalled);

    parent.removeView(&child);   // stack children detach before the parents die
}

// CTS testOnAnimationStart — opened with the virtual pair.
TEST_F(ViewGroupCts, testOnAnimationStart) {
    MockViewGroup parent(&App::getInstance());
    MockViewGroup child(&App::getInstance());
    parent.addView(&child);

    Canvas canvas(100, 100);
    EXPECT_FALSE(parent.drawChild(canvas, &child, 100));
    EXPECT_FALSE(child.isOnAnimationStartCalled);

    parent.removeView(&child);
}

// CTS testOnCreateDrawableState.
TEST_F(ViewGroupCts, testOnCreateDrawableState) {
    // Call back function. Called in View#getDrawableState()
    const std::vector<int> data = mMockViewGroup->getDrawableState();
    EXPECT_TRUE(mMockViewGroup->isOnCreateDrawableStateCalled);
    EXPECT_EQ(1, (int) data.size());
}

// CTS testOnInterceptTouchEvent.
TEST_F(ViewGroupCts, testOnInterceptTouchEvent) {
    MotionEvent* me = MotionEvent::obtain(SystemClock::uptimeMillis(),
            SystemClock::uptimeMillis(), MotionEvent::ACTION_DOWN, 100, 100, 0);

    EXPECT_FALSE(mMockViewGroup->dispatchTouchEvent(*me));
    EXPECT_TRUE(mMockViewGroup->isOnInterceptTouchEventCalled);
    delete me;
}

// CTS testOnLayout.
TEST_F(ViewGroupCts, testOnLayout) {
    const int left = 1;
    const int top = 2;
    const int right = 100;
    const int bottom = 200;
    mMockViewGroup->layout(left, top, right, bottom);
    EXPECT_EQ(left, mMockViewGroup->left);
    EXPECT_EQ(top, mMockViewGroup->top);
    EXPECT_EQ(right, mMockViewGroup->right);
    EXPECT_EQ(bottom, mMockViewGroup->bottom);
}

// CTS testOnRequestFocusInDescendants.
TEST_F(ViewGroupCts, testOnRequestFocusInDescendants) {
    Rect rect;
    mMockViewGroup->requestFocus(View::FOCUS_DOWN, &rect);
    EXPECT_TRUE(mMockViewGroup->isOnRequestFocusInDescendantsCalled);
}

// CTS testRemoveAllViews.
TEST_F(ViewGroupCts, testRemoveAllViews) {
    EXPECT_EQ(0, mMockViewGroup->getChildCount());

    mMockViewGroup->addView(mMockTextView);
    EXPECT_EQ(1, mMockViewGroup->getChildCount());

    mMockViewGroup->removeAllViews();
    EXPECT_EQ(0, mMockViewGroup->getChildCount());
    EXPECT_EQ(nullptr, mMockTextView->getParent());
}

// CTS testRemoveAllViewsInLayout.
TEST_F(ViewGroupCts, testRemoveAllViewsInLayout) {
    MockViewGroup* parent = new MockViewGroup(mContext);
    MockViewGroup* child = new MockViewGroup(mContext);

    EXPECT_EQ(0, parent->getChildCount());

    child->addView(mMockTextView);
    parent->addView(child);
    EXPECT_EQ(1, parent->getChildCount());

    parent->removeAllViewsInLayout();
    EXPECT_EQ(0, parent->getChildCount());
    EXPECT_EQ(1, child->getChildCount());
    EXPECT_EQ(nullptr, child->getParent());
    EXPECT_EQ(child, mMockTextView->getParent());
    delete parent;
    // child is detached and holds the borrowed fixture view: free it without
    // dragging the fixture view along.
    detachFromParent(mMockTextView);
    delete child;
}

// CTS testRemoveDetachedView — Mockito InOrder verification becomes an
// ordered event log on a counting OnHierarchyChangeListener.
TEST_F(ViewGroupCts, testRemoveDetachedView) {
    MockViewGroup* parent = new MockViewGroup(mContext);
    MockViewGroup* child1 = new MockViewGroup(mContext);
    MockViewGroup* child2 = new MockViewGroup(mContext);

    std::vector<std::pair<View*, View*>> added;
    std::vector<std::pair<View*, View*>> removed;
    ViewGroup::OnHierarchyChangeListener listener;
    listener.onChildViewAdded = [&added](View& p, View* c) {
        added.emplace_back(&p, c);
    };
    listener.onChildViewRemoved = [&removed](View& p, View* c) {
        removed.emplace_back(&p, c);
    };
    parent->setOnHierarchyChangeListener(listener);
    parent->addView(child1);
    parent->addView(child2);

    parent->removeDetachedView(child1, false);

    // inOrder.verify(listener, times(1)).onChildViewAdded(parent, child1);
    // inOrder.verify(listener, times(1)).onChildViewAdded(parent, child2);
    // inOrder.verify(listener, times(1)).onChildViewRemoved(parent, child1);
    ASSERT_EQ(2u, added.size());
    EXPECT_EQ(parent, added[0].first);
    EXPECT_EQ(child1, added[0].second);
    EXPECT_EQ(parent, added[1].first);
    EXPECT_EQ(child2, added[1].second);
    ASSERT_EQ(1u, removed.size());
    EXPECT_EQ(parent, removed[0].first);
    EXPECT_EQ(child1, removed[0].second);
    delete parent;
}

// CTS testRemoveView.
TEST_F(ViewGroupCts, testRemoveView) {
    MockViewGroup* parent = new MockViewGroup(mContext);
    MockViewGroup* child = new MockViewGroup(mContext);

    EXPECT_EQ(0, parent->getChildCount());

    parent->addView(child);
    EXPECT_EQ(1, parent->getChildCount());

    parent->removeView(child);
    EXPECT_EQ(0, parent->getChildCount());
    EXPECT_EQ(nullptr, child->getParent());
    EXPECT_TRUE(parent->isOnViewRemovedCalled);
    delete parent;
    delete child;
}

// CTS testRemoveViewAt.
TEST_F(ViewGroupCts, testRemoveViewAt) {
    MockViewGroup* parent = new MockViewGroup(mContext);
    MockViewGroup* child = new MockViewGroup(mContext);

    EXPECT_EQ(0, parent->getChildCount());

    parent->addView(child);
    EXPECT_EQ(1, parent->getChildCount());

    try {
        parent->removeViewAt(2);
        FAIL() << "should throw out null pointer exception";
    } catch (const std::exception&) {
        // expected
    }
    EXPECT_EQ(1, parent->getChildCount());

    parent->removeViewAt(0);
    EXPECT_EQ(0, parent->getChildCount());
    EXPECT_EQ(nullptr, child->getParent());
    EXPECT_TRUE(parent->isOnViewRemovedCalled);
    delete parent;
    delete child;
}

// CTS testRemoveViewInLayout.
TEST_F(ViewGroupCts, testRemoveViewInLayout) {
    MockViewGroup* parent = new MockViewGroup(mContext);
    MockViewGroup* child = new MockViewGroup(mContext);

    EXPECT_EQ(0, parent->getChildCount());

    parent->addView(child);
    EXPECT_EQ(1, parent->getChildCount());

    parent->removeViewInLayout(child);
    EXPECT_EQ(0, parent->getChildCount());
    EXPECT_EQ(nullptr, child->getParent());
    EXPECT_TRUE(parent->isOnViewRemovedCalled);
    delete parent;
    delete child;
}

// CTS testRemoveViews. IndexOutOfBoundsException surfaces as
// std::runtime_error in cdroid (removeViewsInternal).
TEST_F(ViewGroupCts, testRemoveViews) {
    MockViewGroup* parent = new MockViewGroup(mContext);
    MockViewGroup* child1 = new MockViewGroup(mContext);
    MockViewGroup* child2 = new MockViewGroup(mContext);

    EXPECT_EQ(0, parent->getChildCount());
    parent->addView(child1);
    parent->addView(child2);
    EXPECT_EQ(2, parent->getChildCount());

    EXPECT_THROW(parent->removeViews(-1, 1), std::runtime_error); // negative begin
    EXPECT_THROW(parent->removeViews(0, -1), std::runtime_error); // negative count
    EXPECT_THROW(parent->removeViews(1, 2), std::runtime_error);  // past end
    EXPECT_EQ(2, parent->getChildCount()); // child list unmodified

    parent->removeViews(0, 1);
    EXPECT_EQ(1, parent->getChildCount());
    EXPECT_EQ(nullptr, child1->getParent());

    parent->removeViews(0, 1);
    EXPECT_EQ(0, parent->getChildCount());
    EXPECT_EQ(nullptr, child2->getParent());
    EXPECT_TRUE(parent->isOnViewRemovedCalled);
    delete parent;
    delete child1;
    delete child2;
}

// CTS testRemoveViewsInLayout.
TEST_F(ViewGroupCts, testRemoveViewsInLayout) {
    MockViewGroup* parent = new MockViewGroup(mContext);
    MockViewGroup* child1 = new MockViewGroup(mContext);
    MockViewGroup* child2 = new MockViewGroup(mContext);

    EXPECT_EQ(0, parent->getChildCount());
    parent->addView(child1);
    parent->addView(child2);
    EXPECT_EQ(2, parent->getChildCount());

    EXPECT_THROW(parent->removeViewsInLayout(-1, 1), std::runtime_error); // negative begin
    EXPECT_THROW(parent->removeViewsInLayout(0, -1), std::runtime_error); // negative count
    EXPECT_THROW(parent->removeViewsInLayout(1, 2), std::runtime_error);  // past end
    EXPECT_EQ(2, parent->getChildCount()); // child list unmodified

    parent->removeViewsInLayout(0, 1);
    EXPECT_EQ(1, parent->getChildCount());
    EXPECT_EQ(nullptr, child1->getParent());

    parent->removeViewsInLayout(0, 1);
    EXPECT_EQ(0, parent->getChildCount());
    EXPECT_EQ(nullptr, child2->getParent());
    EXPECT_TRUE(parent->isOnViewRemovedCalled);
    delete parent;
    delete child1;
    delete child2;
}

// CTS testRequestChildFocus.
TEST_F(ViewGroupCts, testRequestChildFocus) {
    mMockViewGroup->addView(mTextView);
    mMockViewGroup->requestChildFocus(mTextView, nullptr);

    EXPECT_NE(nullptr, mMockViewGroup->getFocusedChild());

    mMockViewGroup->clearChildFocus(mTextView);
    EXPECT_EQ(nullptr, mMockViewGroup->getFocusedChild());
}

// CTS testRequestChildRectangleOnScreen — the cdroid signature has no null
// Rect& form; an empty Rect stands in (base returns false either way).
TEST_F(ViewGroupCts, testRequestChildRectangleOnScreen) {
    Rect rectangle;
    EXPECT_FALSE(mMockViewGroup->requestChildRectangleOnScreen(nullptr, rectangle, false));
}

// CTS testRequestDisallowInterceptTouchEvent.
TEST_F(ViewGroupCts, testRequestDisallowInterceptTouchEvent) {
    MockView* child = new MockView(mContext);

    mMockViewGroup->addView(child);
    child->requestDisallowInterceptTouchEvent(true);
    child->requestDisallowInterceptTouchEvent(false);
    EXPECT_TRUE(mMockViewGroup->isRequestDisallowInterceptTouchEventCalled);
}

// CTS testRequestFocus.
TEST_F(ViewGroupCts, testRequestFocus) {
    Rect rect;
    mMockViewGroup->requestFocus(View::FOCUS_DOWN, &rect);
    EXPECT_TRUE(mMockViewGroup->isOnRequestFocusInDescendantsCalled);
}

// CTS testRestoreFocusInCluster.
TEST_F(ViewGroupCts, testRestoreFocusInCluster) {
    TestClusterHier h(mContext);
    h.cluster1->restoreFocusInCluster(View::FOCUS_DOWN);
    EXPECT_EQ(h.c1view1, h.top->findFocus());

    h.cluster2->restoreFocusInCluster(View::FOCUS_DOWN);
    EXPECT_EQ(h.c2view1, h.top->findFocus());

    h.c2view2->setFocusedInCluster(h.cluster2);
    h.cluster2->restoreFocusInCluster(View::FOCUS_DOWN);
    EXPECT_EQ(h.c2view2, h.top->findFocus());
    h.c2view1->setFocusedInCluster(h.cluster2);
    h.cluster2->restoreFocusInCluster(View::FOCUS_DOWN);
    EXPECT_EQ(h.c2view1, h.top->findFocus());

    h.c1view2->setFocusedInCluster(h.cluster1);
    h.cluster1->restoreFocusInCluster(View::FOCUS_DOWN);
    EXPECT_EQ(h.c1view2, h.top->findFocus());

    TestClusterHier h2(mContext);
    h2.cluster1->setDescendantFocusability(ViewGroup::FOCUS_BLOCK_DESCENDANTS);
    h2.cluster1->restoreFocusInCluster(View::FOCUS_DOWN);
    EXPECT_EQ(nullptr, h2.top->findFocus());

    h2.c2view1->setVisibility(View::INVISIBLE);
    h2.cluster2->restoreFocusInCluster(View::FOCUS_DOWN);
    EXPECT_EQ(h2.c2view2, h2.top->findFocus());

    // Nested clusters should be ignored.
    TestClusterHier h3(mContext);
    h3.c1view1->setFocusedInCluster(h3.cluster1);
    h3.nestedGroup->setKeyboardNavigationCluster(true);
    h3.c2view2->setFocusedInCluster(h3.cluster2);
    h3.cluster2->restoreFocusInCluster(View::FOCUS_DOWN);
    EXPECT_EQ(h3.c2view2, h3.top->findFocus());
}

// CTS testDefaultCluster.
TEST_F(ViewGroupCts, testDefaultCluster) {
    TestClusterHier h(mContext);
    h.cluster2->setKeyboardNavigationCluster(false);
    EXPECT_TRUE(h.top->restoreFocusNotInCluster());
    EXPECT_EQ(h.c2view1, h.top->findFocus());

    // Check saves state within non-cluster
    TestClusterHier h2(mContext);
    h2.cluster2->setKeyboardNavigationCluster(false);
    h2.c2view2->setFocusedInCluster(h2.cluster2);
    EXPECT_TRUE(h2.top->restoreFocusNotInCluster());
    EXPECT_EQ(h2.c2view2, h2.top->findFocus());

    // Check that focusable view groups have descendantFocusability honored.
    TestClusterHier h3(mContext);
    h3.cluster2->setKeyboardNavigationCluster(false);
    h3.cluster2->setFocusableInTouchMode(true);
    h3.cluster2->setDescendantFocusability(ViewGroup::FOCUS_AFTER_DESCENDANTS);
    EXPECT_TRUE(h3.top->restoreFocusNotInCluster());
    EXPECT_EQ(h3.c2view1, h3.top->findFocus());
    TestClusterHier h4(mContext);
    h4.cluster2->setKeyboardNavigationCluster(false);
    h4.cluster2->setFocusableInTouchMode(true);
    h4.cluster2->setDescendantFocusability(ViewGroup::FOCUS_BEFORE_DESCENDANTS);
    EXPECT_TRUE(h4.top->restoreFocusNotInCluster());
    EXPECT_EQ(h4.cluster2, h4.top->findFocus());

    // Check that we return false if nothing out-of-cluster is focusable
    // (also tests FOCUS_BLOCK_DESCENDANTS)
    TestClusterHier h5(mContext);
    h5.cluster2->setKeyboardNavigationCluster(false);
    h5.cluster2->setDescendantFocusability(ViewGroup::FOCUS_BLOCK_DESCENDANTS);
    EXPECT_FALSE(h5.top->restoreFocusNotInCluster());
    EXPECT_EQ(nullptr, h5.top->findFocus());
}

// CTS testFocusInClusterRemovals.
TEST_F(ViewGroupCts, testFocusInClusterRemovals) {
    // Removing focused-in-cluster view from its parent in various ways.
    TestClusterHier h(mContext);
    h.c1view1->setFocusedInCluster(h.cluster1);
    h.cluster1->removeView(h.c1view1);
    h.cluster1->restoreFocusInCluster(View::FOCUS_DOWN);
    EXPECT_EQ(h.c1view2, h.cluster1->findFocus());

    TestClusterHier h2(mContext);
    h2.c1view1->setFocusedInCluster(h2.cluster1);
    h2.cluster1->removeViews(0, 1);
    h2.cluster1->restoreFocusInCluster(View::FOCUS_DOWN);
    EXPECT_EQ(h2.c1view2, h2.cluster1->findFocus());

    TestClusterHier h3(mContext);
    h3.c2view1->setFocusedInCluster(h3.cluster2);
    h3.cluster2->removeAllViewsInLayout();
    h3.cluster2->restoreFocusInCluster(View::FOCUS_DOWN);
    EXPECT_EQ(nullptr, h3.cluster2->findFocus());

    TestClusterHier h4(mContext);
    h4.c1view1->setFocusedInCluster(h4.cluster1);
    h4.cluster1->detachViewFromParent(h4.c1view1);
    h4.cluster1->attachViewToParent(h4.c1view1, 1, nullptr);
    h4.cluster1->restoreFocusInCluster(View::FOCUS_DOWN);
    EXPECT_EQ(h4.c1view1, h4.cluster1->findFocus());

    TestClusterHier h5(mContext);
    h5.c1view1->setFocusedInCluster(h5.cluster1);
    h5.cluster1->detachViewFromParent(h5.c1view1);
    h5.cluster1->removeDetachedView(h5.c1view1, false);
    h5.cluster1->restoreFocusInCluster(View::FOCUS_DOWN);
    EXPECT_EQ(h5.c1view2, h5.cluster1->findFocus());
}

// CTS testFocusInClusterFocusableChanges.
TEST_F(ViewGroupCts, testFocusInClusterFocusableChanges) {
    TestClusterHier h(mContext);
    h.cluster1->setKeyboardNavigationCluster(false);
    h.c1view2->setFocusedInCluster(h.cluster1);
    h.c2view1->requestFocus();
    EXPECT_EQ(h.c2view1, h.top->findFocus());
    EXPECT_TRUE(h.top->restoreFocusNotInCluster());
    EXPECT_EQ(h.c1view2, h.top->findFocus());
    h.c1view1->setFocusable(false);
    // making it invisible should clear focusNotInCluster chain
    h.c1view2->setVisibility(View::INVISIBLE);
    EXPECT_FALSE(h.top->restoreFocusNotInCluster());
    h.c1view2->setVisibility(View::VISIBLE);
    h.c1view2->requestFocus();
    h.c1view2->setFocusedInCluster(h.cluster1);
    h.c2view1->setFocusable(false);
    h.c2view2->setFocusable(false);
    EXPECT_FALSE(h.cluster2->restoreFocusInCluster(View::FOCUS_DOWN));
}

// CTS testRestoreDefaultFocus.
TEST_F(ViewGroupCts, testRestoreDefaultFocus) {
    TestClusterHier h(mContext);
    h.c1view2->setFocusedByDefault(true);
    h.top->restoreDefaultFocus();
    EXPECT_EQ(h.c1view2, h.top->findFocus());

    h.c1view2->setFocusedByDefault(false);
    h.top->restoreDefaultFocus();
    EXPECT_EQ(h.c1view1, h.top->findFocus());

    // default focus favors higher-up views
    h.c1view2->setFocusedByDefault(true);
    h.cluster1->setFocusedByDefault(true);
    h.top->restoreDefaultFocus();
    EXPECT_EQ(h.c1view2, h.top->findFocus());
    h.c2view1->setFocusedByDefault(true);
    h.top->restoreDefaultFocus();
    EXPECT_EQ(h.c1view2, h.top->findFocus());
    h.cluster2->setFocusedByDefault(true);
    h.cluster1->setFocusedByDefault(false);
    h.top->restoreDefaultFocus();
    EXPECT_EQ(h.c2view1, h.top->findFocus());

    // removing default receivers should resolve to an existing default
    TestClusterHier h2(mContext);
    h2.c1view2->setFocusedByDefault(true);
    h2.cluster1->setFocusedByDefault(true);
    h2.c2view2->setFocusedByDefault(true);
    h2.top->restoreDefaultFocus();
    EXPECT_EQ(h2.c1view2, h2.top->findFocus());
    h2.c1view2->setFocusedByDefault(false);
    h2.cluster1->setFocusedByDefault(false);
    // only 1 focused-by-default view left, but its in a different branch.
    // Should still pull default focus.
    h2.top->restoreDefaultFocus();
    EXPECT_EQ(h2.c2view2, h2.top->findFocus());
}

// CTS testDefaultFocusViewRemoved.
TEST_F(ViewGroupCts, testDefaultFocusViewRemoved) {
    // Removing default-focus view from its parent in various ways.
    TestClusterHier h(mContext);
    h.c1view1->setFocusedByDefault(true);
    h.cluster1->removeView(h.c1view1);
    h.cluster1->restoreDefaultFocus();
    EXPECT_EQ(h.c1view2, h.cluster1->findFocus());

    TestClusterHier h2(mContext);
    h2.c1view1->setFocusedByDefault(true);
    h2.cluster1->removeViews(0, 1);
    h2.cluster1->restoreDefaultFocus();
    EXPECT_EQ(h2.c1view2, h2.cluster1->findFocus());

    TestClusterHier h3(mContext);
    h3.c1view1->setFocusedByDefault(true);
    h3.cluster1->removeAllViewsInLayout();
    h3.cluster1->restoreDefaultFocus();
    EXPECT_EQ(nullptr, h3.cluster1->findFocus());

    TestClusterHier h4(mContext);
    h4.c1view1->setFocusedByDefault(true);
    h4.cluster1->detachViewFromParent(h4.c1view1);
    h4.cluster1->attachViewToParent(h4.c1view1, 1, nullptr);
    h4.cluster1->restoreDefaultFocus();
    EXPECT_EQ(h4.c1view1, h4.cluster1->findFocus());

    TestClusterHier h5(mContext);
    h5.c1view1->setFocusedByDefault(true);
    h5.cluster1->detachViewFromParent(h5.c1view1);
    h5.cluster1->removeDetachedView(h5.c1view1, false);
    h5.cluster1->restoreDefaultFocus();
    EXPECT_EQ(h5.c1view2, h5.cluster1->findFocus());
}

// CTS testAddViewWithDefaultFocus (CTS reassigns the fixtures).
TEST_F(ViewGroupCts, testAddViewWithDefaultFocus) {
    delete mMockViewGroup;
    delete mMockTextView;
    delete mTextView;
    // Adding a view that has default focus propagates the default focus
    // chain to the root.
    mMockViewGroup = new MockViewGroup(mContext);
    mMockTextView = new MockTextView(mContext);
    mMockTextView->setFocusable(true);
    mTextView = new TextView(mContext);
    mTextView->setFocusable(true);
    mTextView->setFocusableInTouchMode(true);
    mTextView->setFocusedByDefault(true);
    mMockViewGroup->addView(mMockTextView);
    mMockViewGroup->addView(mTextView);
    mMockViewGroup->restoreDefaultFocus();
    EXPECT_TRUE(mTextView->isFocused());
}

// CTS testDefaultFocusWorksForClusters.
TEST_F(ViewGroupCts, testDefaultFocusWorksForClusters) {
    TestClusterHier h(mContext);
    h.c2view2->setFocusedByDefault(true);
    h.cluster1->setFocusedByDefault(true);
    h.top->restoreDefaultFocus();
    EXPECT_EQ(h.c1view1, h.top->findFocus());
    h.cluster2->restoreFocusInCluster(View::FOCUS_DOWN);
    EXPECT_EQ(h.c2view2, h.top->findFocus());

    // make sure focused in cluster takes priority in cluster-focus
    h.c1view2->setFocusedByDefault(true);
    h.c1view1->setFocusedInCluster(h.cluster1);
    h.cluster1->restoreFocusInCluster(View::FOCUS_DOWN);
    EXPECT_EQ(h.c1view1, h.top->findFocus());
}

// CTS testTouchscreenBlocksFocus — the CTS drives touch mode through
// InstrumentationRegistry.setInTouchMode(false) + PollingCheck over an
// ActivityScenario-attached tree. The port needs no seam here: an
// unattached tree already reads non-touch (View::isInTouchMode: no
// AttachInfo -> false — the config_defaultInTouchMode=false default), which
// is exactly the precondition the CTS polls for, so the cluster body runs
// verbatim on the unattached TestClusterHier (testRestoreFocusInCluster's
// precedent).
TEST_F(ViewGroupCts, testTouchscreenBlocksFocus) {
    {
        std::vector<View*> views;
        TestClusterHier h(mContext, false);

        // Can't focus/default-focus an element in touchscreenBlocksFocus
        h.cluster1->setTouchscreenBlocksFocus(true);
        h.c1view2->setFocusedByDefault(true);
        h.top->restoreDefaultFocus();
        EXPECT_EQ(h.c2view1, h.top->findFocus());
        h.top->addFocusables(views, View::FOCUS_DOWN);
        for (View* v : views) {
            EXPECT_NE((View*)h.cluster1, v->getParent());
        }
        views.clear();

        // Can cluster navigate into it though
        h.top->addKeyboardNavigationClusters(views, View::FOCUS_DOWN);
        EXPECT_NE(std::find(views.begin(), views.end(), (View*)h.cluster1), views.end());
        views.clear();
        h.cluster1->restoreFocusInCluster(View::FOCUS_DOWN);
        EXPECT_EQ(h.c1view2, h.top->findFocus());
        // can normal-navigate around once inside
        h.top->addFocusables(views, View::FOCUS_DOWN);
        EXPECT_NE(std::find(views.begin(), views.end(), (View*)h.c1view1), views.end());
        views.clear();
        h.c1view1->requestFocus();
        EXPECT_EQ(h.c1view1, h.top->findFocus());
        // focus loops within cluster (doesn't leave)
        h.c1view2->requestFocus();
        View* next = h.top->focusSearch(h.c1view2, View::FOCUS_FORWARD);
        EXPECT_EQ(h.c1view1, next);
        // but once outside, can no-longer navigate in.
        h.c2view2->requestFocus();
        h.c1view1->requestFocus();
        EXPECT_EQ(h.c2view2, h.top->findFocus());
    }
    {
        std::vector<View*> views;
        TestClusterHier h2(mContext, false);

        h2.c1view1->requestFocus();
        h2.nestedGroup->setKeyboardNavigationCluster(true);
        h2.nestedGroup->setTouchscreenBlocksFocus(true);
        // since cluster is nested, it should ignore its touchscreenBlocksFocus behavior.
        h2.c2view2->requestFocus();
        EXPECT_EQ(h2.c2view2, h2.top->findFocus());
        h2.top->addFocusables(views, View::FOCUS_DOWN);
        EXPECT_NE(std::find(views.begin(), views.end(), (View*)h2.c2view2), views.end());
        views.clear();
    }
}

// CTS testRequestTransparentRegion — ViewGroup.requestTransparentRegion(View)
// is now ported (the AOSP parent-chain propagation; the chain ends at the
// Window root — the port compositor has no hw-surface translucency).
TEST_F(ViewGroupCts, testRequestTransparentRegion) {
    MockViewGroup* parent = new MockViewGroup(mContext);
    MockViewGroup* child1 = new MockViewGroup(mContext);
    View* child2 = new View(mContext);
    child1->addView(child2);
    parent->addView(child1);
    child1->requestTransparentRegion(child2);
    EXPECT_TRUE(parent->isRequestTransparentRegionCalled);
    delete parent;
}

// CTS testScheduleLayoutAnimation — the Mockito spy verify(start(), times(1))
// becomes a probe Animation counting the setStartTime(-1) issued by
// LayoutAnimationController#start().
namespace {
class StartProbeAnimation : public AlphaAnimation {
public:
    int starts = 0;
    explicit StartProbeAnimation(Context* c) : AlphaAnimation(c, AttributeSet()) {}
    void setStartTime(int64_t startTimeMillis) override {
        if (startTimeMillis == -1) starts++;
        AlphaAnimation::setStartTime(startTimeMillis);
    }
};
}  // namespace

TEST_F(ViewGroupCts, testScheduleLayoutAnimation) {
    StartProbeAnimation* animation = new StartProbeAnimation(mContext);

    LayoutAnimationController* al = new LayoutAnimationController(animation);
    mMockViewGroup->setLayoutAnimation(al);
    mMockViewGroup->scheduleLayoutAnimation();
    Canvas canvas(100, 100);
    mMockViewGroup->dispatchDraw(canvas);
    EXPECT_EQ(1, animation->starts);  // verify(al, times(1)).start()
}

// CTS testSetAddStatesFromChildren.
TEST_F(ViewGroupCts, testSetAddStatesFromChildren) {
    mMockViewGroup->setAddStatesFromChildren(true);
    EXPECT_TRUE(mMockViewGroup->addStatesFromChildren());

    mMockViewGroup->setAddStatesFromChildren(false);
    EXPECT_FALSE(mMockViewGroup->addStatesFromChildren());
}

// CTS testSetChildrenDrawnWithCacheEnabled.
TEST_F(ViewGroupCts, testSetChildrenDrawnWithCacheEnabled) {
    EXPECT_FALSE(mMockViewGroup->isChildrenDrawnWithCacheEnabled());

    mMockViewGroup->setChildrenDrawnWithCacheEnabled(true);
    EXPECT_TRUE(mMockViewGroup->isChildrenDrawnWithCacheEnabled());

    mMockViewGroup->setChildrenDrawnWithCacheEnabled(false);
    EXPECT_FALSE(mMockViewGroup->isChildrenDrawnWithCacheEnabled());
}

// CTS testSetClipChildren — the CTS observes the child clip through a
// MockCanvas clipRect(0,0,100,100) recording override during drawChild; the
// port's Canvas is-a Cairo::Context (no virtual clipRect hook — the argument
// recording is structurally unavailable), so the adaptation observes the
// clip's PIXEL effect instead: a solid child drawn past the group's right
// edge is cut at the bounds with clipChildren=true and bleeds out with
// false. (The clip itself is the drawChild clipChildren arm — AOSP's
// RenderNode setClipToBounds translation.)
TEST_F(ViewGroupCts, testSetClipChildren) {
    auto surface = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 200, 100);

    // clipChildren=true: the child is cut at the group's right edge (100).
    {
        auto* group = new MockViewGroup(mContext);
        group->setClipChildren(true);
        View* child = new View(mContext);
        child->setBackgroundColor(0xFF00FF00);
        group->addView(child);
        group->layout(0, 0, 100, 100);
        child->layout(0, 0, 150, 100);
        { Canvas canvas(surface); group->dispatchDraw(canvas); }
        EXPECT_TRUE(pixelAt(surface, 50, 50) != 0);    // inside the group: painted
        EXPECT_TRUE(pixelAt(surface, 125, 50) == 0);   // past the edge: clipped
        delete group;
    }

    // clipChildren=false: the child bleeds past the group bounds.
    {
        auto* group = new MockViewGroup(mContext);
        group->setClipChildren(false);
        View* child = new View(mContext);
        child->setBackgroundColor(0xFF00FF00);
        group->addView(child);
        group->layout(0, 0, 100, 100);
        child->layout(0, 0, 150, 100);
        { Canvas canvas(surface); group->dispatchDraw(canvas); }
        EXPECT_TRUE(pixelAt(surface, 50, 50) != 0);
        EXPECT_TRUE(pixelAt(surface, 125, 50) != 0);   // bleeds out
        delete group;
    }
}

// CTS testSetClipToPadding — same MockCanvas clipRect recording as
// testSetClipChildren, which the port's Cairo-backed Canvas cannot host; the
// pixel adaptation instead checks dispatchDraw's padding clip effect: with
// clipToPadding=true the child is cut out of the padding area (the
// canvas.rectangle(scrollX+paddingLeft, ...) + clip arm in dispatchDraw),
// with false it paints to the frame edge.
TEST_F(ViewGroupCts, testSetClipToPadding) {
    auto surface = Cairo::ImageSurface::create(Cairo::Surface::Format::ARGB32, 100, 100);

    // clipToPadding=true: the padding area stays empty.
    {
        auto* group = new MockViewGroup(mContext);
        group->setClipToPadding(true);
        group->setPadding(10, 20, 0, 0);
        View* child = new View(mContext);
        child->setBackgroundColor(0xFF00FF00);
        group->addView(child);
        group->layout(0, 0, 100, 100);
        child->layout(0, 0, 100, 100);
        { Canvas canvas(surface); group->dispatchDraw(canvas); }
        EXPECT_TRUE(pixelAt(surface, 50, 50) != 0);    // content area: painted
        EXPECT_TRUE(pixelAt(surface, 5, 50) == 0);     // left padding: clipped
        EXPECT_TRUE(pixelAt(surface, 50, 5) == 0);     // top padding: clipped
        delete group;
    }

    // clipToPadding=false: the child paints into the padding.
    {
        auto* group = new MockViewGroup(mContext);
        group->setClipToPadding(false);
        group->setPadding(10, 20, 0, 0);
        View* child = new View(mContext);
        child->setBackgroundColor(0xFF00FF00);
        group->addView(child);
        group->layout(0, 0, 100, 100);
        child->layout(0, 0, 100, 100);
        { Canvas canvas(surface); group->dispatchDraw(canvas); }
        EXPECT_TRUE(pixelAt(surface, 50, 50) != 0);
        EXPECT_TRUE(pixelAt(surface, 5, 50) != 0);     // padding painted too
        EXPECT_TRUE(pixelAt(surface, 50, 5) != 0);
        delete group;
    }
}

// CTS testSetDescendantFocusability.
TEST_F(ViewGroupCts, testSetDescendantFocusability) {
    const int FLAG_MASK_FOCUSABILITY = 0x60000;
    EXPECT_FALSE((mMockViewGroup->getDescendantFocusability() & FLAG_MASK_FOCUSABILITY) == 0);

    mMockViewGroup->setDescendantFocusability(ViewGroup::FOCUS_BLOCK_DESCENDANTS);
    EXPECT_FALSE((mMockViewGroup->getDescendantFocusability() & FLAG_MASK_FOCUSABILITY) == 0);

    mMockViewGroup->setDescendantFocusability(ViewGroup::FOCUS_BEFORE_DESCENDANTS);
    EXPECT_FALSE((mMockViewGroup->getDescendantFocusability() & FLAG_MASK_FOCUSABILITY) == 0);
    EXPECT_FALSE((mMockViewGroup->getDescendantFocusability() &
            ViewGroup::FOCUS_BEFORE_DESCENDANTS) == 0);
}

// CTS testSetOnHierarchyChangeListener — counting listener again.
TEST_F(ViewGroupCts, testSetOnHierarchyChangeListener) {
    MockViewGroup* parent = new MockViewGroup(mContext);
    MockViewGroup* child = new MockViewGroup(mContext);

    std::vector<std::pair<View*, View*>> added;
    std::vector<std::pair<View*, View*>> removed;
    ViewGroup::OnHierarchyChangeListener listener;
    listener.onChildViewAdded = [&added](View& p, View* c) {
        added.emplace_back(&p, c);
    };
    listener.onChildViewRemoved = [&removed](View& p, View* c) {
        removed.emplace_back(&p, c);
    };
    parent->setOnHierarchyChangeListener(listener);
    parent->addView(child);

    parent->removeDetachedView(child, false);
    // inOrder.verify(listener, times(1)).onChildViewAdded(parent, child);
    // inOrder.verify(listener, times(1)).onChildViewRemoved(parent, child);
    ASSERT_EQ(1u, added.size());
    EXPECT_EQ(parent, added[0].first);
    EXPECT_EQ(child, added[0].second);
    ASSERT_EQ(1u, removed.size());
    EXPECT_EQ(parent, removed[0].first);
    EXPECT_EQ(child, removed[0].second);
    delete parent;
}

// CTS testSetPadding.
TEST_F(ViewGroupCts, testSetPadding) {
    const int left = 1;
    const int top = 2;
    const int right = 3;
    const int bottom = 4;

    EXPECT_EQ(0, mMockViewGroup->getPaddingBottom());
    EXPECT_EQ(0, mMockViewGroup->getPaddingTop());
    EXPECT_EQ(0, mMockViewGroup->getPaddingLeft());
    EXPECT_EQ(0, mMockViewGroup->getPaddingRight());
    EXPECT_EQ(0, mMockViewGroup->getPaddingStart());
    EXPECT_EQ(0, mMockViewGroup->getPaddingEnd());

    mMockViewGroup->setPadding(left, top, right, bottom);

    EXPECT_EQ(bottom, mMockViewGroup->getPaddingBottom());
    EXPECT_EQ(top, mMockViewGroup->getPaddingTop());
    EXPECT_EQ(left, mMockViewGroup->getPaddingLeft());
    EXPECT_EQ(right, mMockViewGroup->getPaddingRight());

    EXPECT_EQ(left, mMockViewGroup->getPaddingStart());
    EXPECT_EQ(right, mMockViewGroup->getPaddingEnd());
    EXPECT_FALSE(mMockViewGroup->isPaddingRelative());

    // force RTL direction
    mMockViewGroup->setLayoutDirection(View::LAYOUT_DIRECTION_RTL);

    EXPECT_EQ(bottom, mMockViewGroup->getPaddingBottom());
    EXPECT_EQ(top, mMockViewGroup->getPaddingTop());
    EXPECT_EQ(left, mMockViewGroup->getPaddingLeft());
    EXPECT_EQ(right, mMockViewGroup->getPaddingRight());

    EXPECT_EQ(right, mMockViewGroup->getPaddingStart());
    EXPECT_EQ(left, mMockViewGroup->getPaddingEnd());
    EXPECT_FALSE(mMockViewGroup->isPaddingRelative());
}

// CTS testSetPaddingRelative (CTS reassigns mMockViewGroup in the last leg).
TEST_F(ViewGroupCts, testSetPaddingRelative) {
    const int start = 1;
    const int top = 2;
    const int end = 3;
    const int bottom = 4;

    EXPECT_EQ(0, mMockViewGroup->getPaddingBottom());
    EXPECT_EQ(0, mMockViewGroup->getPaddingTop());
    EXPECT_EQ(0, mMockViewGroup->getPaddingLeft());
    EXPECT_EQ(0, mMockViewGroup->getPaddingRight());
    EXPECT_EQ(0, mMockViewGroup->getPaddingStart());
    EXPECT_EQ(0, mMockViewGroup->getPaddingEnd());

    mMockViewGroup->setPaddingRelative(start, top, end, bottom);

    EXPECT_EQ(bottom, mMockViewGroup->getPaddingBottom());
    EXPECT_EQ(top, mMockViewGroup->getPaddingTop());
    EXPECT_EQ(start, mMockViewGroup->getPaddingLeft());
    EXPECT_EQ(end, mMockViewGroup->getPaddingRight());

    EXPECT_EQ(start, mMockViewGroup->getPaddingStart());
    EXPECT_EQ(end, mMockViewGroup->getPaddingEnd());
    EXPECT_TRUE(mMockViewGroup->isPaddingRelative());

    // force RTL direction after setting relative padding
    mMockViewGroup->setLayoutDirection(View::LAYOUT_DIRECTION_RTL);

    EXPECT_EQ(bottom, mMockViewGroup->getPaddingBottom());
    EXPECT_EQ(top, mMockViewGroup->getPaddingTop());
    EXPECT_EQ(end, mMockViewGroup->getPaddingLeft());
    EXPECT_EQ(start, mMockViewGroup->getPaddingRight());

    EXPECT_EQ(start, mMockViewGroup->getPaddingStart());
    EXPECT_EQ(end, mMockViewGroup->getPaddingEnd());
    EXPECT_TRUE(mMockViewGroup->isPaddingRelative());

    // force RTL direction before setting relative padding
    delete mMockViewGroup;
    mMockViewGroup = new MockViewGroup(mContext);
    mMockViewGroup->setLayoutDirection(View::LAYOUT_DIRECTION_RTL);

    EXPECT_EQ(0, mMockViewGroup->getPaddingBottom());
    EXPECT_EQ(0, mMockViewGroup->getPaddingTop());
    EXPECT_EQ(0, mMockViewGroup->getPaddingLeft());
    EXPECT_EQ(0, mMockViewGroup->getPaddingRight());
    EXPECT_EQ(0, mMockViewGroup->getPaddingStart());
    EXPECT_EQ(0, mMockViewGroup->getPaddingEnd());

    mMockViewGroup->setPaddingRelative(start, top, end, bottom);

    EXPECT_EQ(bottom, mMockViewGroup->getPaddingBottom());
    EXPECT_EQ(top, mMockViewGroup->getPaddingTop());
    EXPECT_EQ(end, mMockViewGroup->getPaddingLeft());
    EXPECT_EQ(start, mMockViewGroup->getPaddingRight());

    EXPECT_EQ(start, mMockViewGroup->getPaddingStart());
    EXPECT_EQ(end, mMockViewGroup->getPaddingEnd());
    EXPECT_TRUE(mMockViewGroup->isPaddingRelative());
}

// CTS testShowContextMenuForChild.
TEST_F(ViewGroupCts, testShowContextMenuForChild) {
    MockViewGroup* parent = new MockViewGroup(mContext);
    MockViewGroup* child = new MockViewGroup(mContext);
    parent->addView(child);

    child->showContextMenuForChild(nullptr);
    EXPECT_TRUE(parent->isShowContextMenuForChildCalled);
    delete parent;
}

// CTS testShowContextMenuForChild_WithXYCoords.
TEST_F(ViewGroupCts, testShowContextMenuForChild_WithXYCoords) {
    MockViewGroup* parent = new MockViewGroup(mContext);
    MockViewGroup* child = new MockViewGroup(mContext);
    parent->addView(child);

    child->showContextMenuForChild(nullptr, 48, 48);
    EXPECT_TRUE(parent->isShowContextMenuForChildCalledWithXYCoords);
    delete parent;
}

// CTS testStartLayoutAnimation.
TEST_F(ViewGroupCts, testStartLayoutAnimation) {
    RotateAnimation* animation = new RotateAnimation(0.1f, 0.1f);
    LayoutAnimationController* la = new LayoutAnimationController(animation);
    mMockViewGroup->setLayoutAnimation(la);

    mMockViewGroup->layout(1, 1, 100, 100);
    EXPECT_FALSE(mMockViewGroup->isLayoutRequested());
    mMockViewGroup->startLayoutAnimation();
    EXPECT_TRUE(mMockViewGroup->isLayoutRequested());
}

// CTS testUpdateViewLayout.
TEST_F(ViewGroupCts, testUpdateViewLayout) {
    MockViewGroup* parent = new MockViewGroup(mContext);
    MockViewGroup* child = new MockViewGroup(mContext);

    parent->addView(child);
    LayoutParams* param = new LayoutParams(100, 200);
    parent->updateViewLayout(child, param);
    EXPECT_EQ(param->width, child->getLayoutParams()->width);
    EXPECT_EQ(param->height, child->getLayoutParams()->height);
    // child stays attached: freed by parent's destructor (no double delete).
    delete parent;
}

// CTS testDebug — ViewGroup.debug(int)/View.debug(int) are ported (the
// hierarchy dump logger); the CTS contract is the recursion: a group at
// depth 100 reaches its child at 101.
TEST_F(ViewGroupCts, testDebug) {
    const int EXPECTED = 100;
    MockViewGroup* parent = new MockViewGroup(mContext);
    MockViewGroup* child = new MockViewGroup(mContext);
    parent->addView(child);

    parent->debug(EXPECTED);
    EXPECT_EQ(EXPECTED + 1, child->debugDepth);

    delete parent;
}

// CTS testDispatchKeyEventPreIme (ViewGroupTest.java:2400) — the pre-IME stage
// landed ca1742087; the ride-along dispatchKeyShortcutEvent virtual exists.
TEST_F(ViewGroupCts, testDispatchKeyEventPreIme) {
    KeyEvent* event = KeyEvent::obtain(SystemClock::uptimeMillis(), SystemClock::uptimeMillis(),
            KeyEvent::ACTION_DOWN, KeyEvent::KEYCODE_ENTER, 0, 0, 0, 0, 0, 0);
    EXPECT_FALSE(mMockViewGroup->dispatchKeyEventPreIme(*event));
    EXPECT_FALSE(mMockViewGroup->dispatchKeyShortcutEvent(*event));

    mMockViewGroup->addView(mMockTextView);
    mMockViewGroup->requestChildFocus(mMockTextView, nullptr);
    mMockViewGroup->layout(0, 0, 100, 200);
    EXPECT_FALSE(mMockViewGroup->dispatchKeyEventPreIme(*event));
    EXPECT_FALSE(mMockViewGroup->dispatchKeyShortcutEvent(*event));

    mMockViewGroup->requestChildFocus(mMockTextView, nullptr);
    mMockTextView->layout(0, 0, 50, 50);
    EXPECT_TRUE(mMockViewGroup->dispatchKeyEventPreIme(*event));
    EXPECT_TRUE(mMockViewGroup->dispatchKeyShortcutEvent(*event));

    mMockViewGroup->setStaticTransformationsEnabled(true);
    Canvas canvas(100, 100);
    mMockViewGroup->drawChild(canvas, mMockTextView, 100);
    EXPECT_TRUE(mMockViewGroup->isGetChildStaticTransformationCalled);
    mMockViewGroup->isGetChildStaticTransformationCalled = false;
    mMockViewGroup->setStaticTransformationsEnabled(false);
    mMockViewGroup->drawChild(canvas, mMockTextView, 100);
    EXPECT_FALSE(mMockViewGroup->isGetChildStaticTransformationCalled);
}

// CTS testStartActionModeForChildRespectsSubclassModeOnPrimary.
TEST_F(ViewGroupCts, testStartActionModeForChildRespectsSubclassModeOnPrimary) {
    MockViewGroupSubclass* vgParent = new MockViewGroupSubclass(mContext);
    MockViewGroupSubclass* vg = new MockViewGroupSubclass(mContext);
    vg->shouldReturnOwnTypelessActionMode = true;
    vgParent->addView(vg);
    vg->addView(mMockTextView);

    mMockTextView->startActionMode(noOpActionModeCallback(), ActionMode::TYPE_PRIMARY);

    EXPECT_TRUE(vg->isStartActionModeForChildTypedCalled);
    EXPECT_TRUE(vg->isStartActionModeForChildTypelessCalled);
    // Call should not bubble up as we have an intercepting implementation.
    EXPECT_FALSE(vgParent->isStartActionModeForChildTypedCalled);

    detachFromParent(mMockTextView);  // borrowed view in a local tree
    delete vgParent;
}

// CTS testStartActionModeForChildIgnoresSubclassModeOnFloating.
TEST_F(ViewGroupCts, testStartActionModeForChildIgnoresSubclassModeOnFloating) {
    MockViewGroupSubclass* vgParent = new MockViewGroupSubclass(mContext);
    MockViewGroupSubclass* vg = new MockViewGroupSubclass(mContext);
    vg->shouldReturnOwnTypelessActionMode = true;
    vgParent->addView(vg);
    vg->addView(mMockTextView);

    mMockTextView->startActionMode(noOpActionModeCallback(), ActionMode::TYPE_FLOATING);

    EXPECT_TRUE(vg->isStartActionModeForChildTypedCalled);
    EXPECT_FALSE(vg->isStartActionModeForChildTypelessCalled);
    // Call should bubble up as we have a floating type.
    EXPECT_TRUE(vgParent->isStartActionModeForChildTypedCalled);

    detachFromParent(mMockTextView);
    delete vgParent;
}

// CTS testStartActionModeForChildTypedBubblesUpToParent.
TEST_F(ViewGroupCts, testStartActionModeForChildTypedBubblesUpToParent) {
    MockViewGroupSubclass* vgParent = new MockViewGroupSubclass(mContext);
    MockViewGroupSubclass* vg = new MockViewGroupSubclass(mContext);
    vgParent->addView(vg);
    vg->addView(mMockTextView);

    mMockTextView->startActionMode(noOpActionModeCallback(), ActionMode::TYPE_FLOATING);

    EXPECT_TRUE(vg->isStartActionModeForChildTypedCalled);
    EXPECT_TRUE(vgParent->isStartActionModeForChildTypedCalled);

    detachFromParent(mMockTextView);
    delete vgParent;
}

// CTS testStartActionModeForChildTypelessBubblesUpToParent.
TEST_F(ViewGroupCts, testStartActionModeForChildTypelessBubblesUpToParent) {
    MockViewGroupSubclass* vgParent = new MockViewGroupSubclass(mContext);
    MockViewGroupSubclass* vg = new MockViewGroupSubclass(mContext);
    vgParent->addView(vg);
    vg->addView(mMockTextView);

    mMockTextView->startActionMode(noOpActionModeCallback());

    EXPECT_TRUE(vg->isStartActionModeForChildTypedCalled);
    EXPECT_TRUE(vg->isStartActionModeForChildTypelessCalled);
    EXPECT_TRUE(vgParent->isStartActionModeForChildTypedCalled);

    detachFromParent(mMockTextView);
    delete vgParent;
}

// CTS testTemporaryDetach.
TEST_F(ViewGroupCts, testTemporaryDetach) {
    // [vgParent]
    //   - [viewParent1]
    //   - [viewParent1]
    //   - [mMockViewGroup]
    //     - [view1]
    //     - [view2]
    MockViewGroupSubclass* vgParent = new MockViewGroupSubclass(mContext);
    TemporaryDetachingMockView* viewParent1 = new TemporaryDetachingMockView(mContext);
    TemporaryDetachingMockView* viewParent2 = new TemporaryDetachingMockView(mContext);
    vgParent->addView(viewParent1);
    vgParent->addView(viewParent2);
    MockViewGroupSubclass* vg = new MockViewGroupSubclass(mContext);
    vgParent->addView(vg);
    TemporaryDetachingMockView* view1 = new TemporaryDetachingMockView(mContext);
    TemporaryDetachingMockView* view2 = new TemporaryDetachingMockView(mContext);
    vg->addView(view1);
    vg->addView(view2);

    // Make sure that no View is temporarity detached in the initial state.
    EXPECT_FALSE(viewParent1->isTemporarilyDetached());
    EXPECT_EQ(0, viewParent1->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent1->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(0, viewParent1->getOnStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent1->getOnFinishTemporaryDetachCount());
    EXPECT_FALSE(viewParent2->isTemporarilyDetached());
    EXPECT_EQ(0, viewParent2->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent2->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(0, viewParent2->getOnStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent2->getOnFinishTemporaryDetachCount());
    EXPECT_FALSE(view1->isTemporarilyDetached());
    EXPECT_EQ(0, view1->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(0, view1->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(0, view1->getOnStartTemporaryDetachCount());
    EXPECT_EQ(0, view1->getOnFinishTemporaryDetachCount());
    EXPECT_FALSE(view2->isTemporarilyDetached());
    EXPECT_EQ(0, view2->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(0, view2->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(0, view2->getOnStartTemporaryDetachCount());
    EXPECT_EQ(0, view2->getOnFinishTemporaryDetachCount());

    // [vgParent]
    //   - [viewParent1]
    //   - [viewParent1]
    //   - [mMockViewGroup]           <- dispatchStartTemporaryDetach()
    //     - [view1]
    //     - [view2]
    vg->dispatchStartTemporaryDetach();

    EXPECT_FALSE(viewParent1->isTemporarilyDetached());
    EXPECT_EQ(0, viewParent1->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent1->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(0, viewParent1->getOnStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent1->getOnFinishTemporaryDetachCount());
    EXPECT_FALSE(viewParent2->isTemporarilyDetached());
    EXPECT_EQ(0, viewParent2->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent2->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(0, viewParent2->getOnStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent2->getOnFinishTemporaryDetachCount());
    EXPECT_TRUE(view1->isTemporarilyDetached());
    EXPECT_EQ(1, view1->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(0, view1->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(1, view1->getOnStartTemporaryDetachCount());
    EXPECT_EQ(0, view1->getOnFinishTemporaryDetachCount());
    EXPECT_TRUE(view2->isTemporarilyDetached());
    EXPECT_EQ(1, view2->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(0, view2->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(1, view2->getOnStartTemporaryDetachCount());
    EXPECT_EQ(0, view2->getOnFinishTemporaryDetachCount());

    // [vgParent]
    //   - [viewParent1]
    //   - [viewParent1]
    //   - [mMockViewGroup]           <- dispatchFinishTemporaryDetach()
    //     - [view1]
    //     - [view2]
    vg->dispatchFinishTemporaryDetach();

    EXPECT_FALSE(viewParent1->isTemporarilyDetached());
    EXPECT_EQ(0, viewParent1->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent1->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(0, viewParent1->getOnStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent1->getOnFinishTemporaryDetachCount());
    EXPECT_FALSE(viewParent2->isTemporarilyDetached());
    EXPECT_EQ(0, viewParent2->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent2->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(0, viewParent2->getOnStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent2->getOnFinishTemporaryDetachCount());
    EXPECT_FALSE(view1->isTemporarilyDetached());
    EXPECT_EQ(1, view1->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(1, view1->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(1, view1->getOnStartTemporaryDetachCount());
    EXPECT_EQ(1, view1->getOnFinishTemporaryDetachCount());
    EXPECT_FALSE(view2->isTemporarilyDetached());
    EXPECT_EQ(1, view2->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(1, view2->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(1, view2->getOnStartTemporaryDetachCount());
    EXPECT_EQ(1, view2->getOnFinishTemporaryDetachCount());

    // [vgParent]         <- dispatchStartTemporaryDetach()
    //   - [viewParent1]
    //   - [viewParent1]
    //   - [mMockViewGroup]
    //     - [view1]
    //     - [view2]
    vgParent->dispatchStartTemporaryDetach();

    EXPECT_TRUE(viewParent1->isTemporarilyDetached());
    EXPECT_EQ(1, viewParent1->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent1->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(1, viewParent1->getOnStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent1->getOnFinishTemporaryDetachCount());
    EXPECT_TRUE(viewParent2->isTemporarilyDetached());
    EXPECT_EQ(1, viewParent2->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent2->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(1, viewParent2->getOnStartTemporaryDetachCount());
    EXPECT_EQ(0, viewParent2->getOnFinishTemporaryDetachCount());
    EXPECT_TRUE(view1->isTemporarilyDetached());
    EXPECT_EQ(2, view1->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(1, view1->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(2, view1->getOnStartTemporaryDetachCount());
    EXPECT_EQ(1, view1->getOnFinishTemporaryDetachCount());
    EXPECT_TRUE(view2->isTemporarilyDetached());
    EXPECT_EQ(2, view2->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(1, view2->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(2, view2->getOnStartTemporaryDetachCount());
    EXPECT_EQ(1, view2->getOnFinishTemporaryDetachCount());

    // [vgParent]         <- dispatchFinishTemporaryDetach()
    //   - [viewParent1]
    //   - [viewParent1]
    //   - [mMockViewGroup]
    //     - [view1]
    //     - [view2]
    vgParent->dispatchFinishTemporaryDetach();

    EXPECT_FALSE(viewParent1->isTemporarilyDetached());
    EXPECT_EQ(1, viewParent1->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(1, viewParent1->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(1, viewParent1->getOnStartTemporaryDetachCount());
    EXPECT_EQ(1, viewParent1->getOnFinishTemporaryDetachCount());
    EXPECT_FALSE(viewParent2->isTemporarilyDetached());
    EXPECT_EQ(1, viewParent2->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(1, viewParent2->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(1, viewParent2->getOnStartTemporaryDetachCount());
    EXPECT_EQ(1, viewParent2->getOnFinishTemporaryDetachCount());
    EXPECT_FALSE(view1->isTemporarilyDetached());
    EXPECT_EQ(2, view1->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(2, view1->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(2, view1->getOnStartTemporaryDetachCount());
    EXPECT_EQ(2, view1->getOnFinishTemporaryDetachCount());
    EXPECT_FALSE(view2->isTemporarilyDetached());
    EXPECT_EQ(2, view2->getDispatchStartTemporaryDetachCount());
    EXPECT_EQ(2, view2->getDispatchFinishTemporaryDetachCount());
    EXPECT_EQ(2, view2->getOnStartTemporaryDetachCount());
    EXPECT_EQ(2, view2->getOnFinishTemporaryDetachCount());

    delete vgParent;
}

// CTS testResetRtlProperties — the propagation-count census over the
// resetRtlProperties family. The old skip claimed an eager-resolve
// divergence, but the port's addViewInner guard is now verbatim android-36
// (viewgroup.cc:2081 == ViewGroup.java:5339-5341) and the INHERIT/LOCALE
// root-resolution work landed since — re-armed against the current tree.
TEST_F(ViewGroupCts, testResetRtlProperties) {
    clearRtlCounters();

    auto* v1 = new MockView2(mContext);
    auto* v2 = new MockView2(mContext);
    auto* v3 = new MockViewGroup(mContext);
    auto* v4 = new MockView2(mContext);

    v3->addView(v4);
    EXPECT_EQ(1, resetRtlPropertiesCount);
    EXPECT_EQ(1, resetResolvedLayoutDirectionCount);
    EXPECT_EQ(1, resetResolvedTextDirectionCount);
    EXPECT_EQ(1, resetResolvedTextAlignmentCount);
    EXPECT_EQ(1, resetResolvedPaddingCount);
    EXPECT_EQ(1, resetResolvedDrawablesCount);

    clearRtlCounters();
    mMockViewGroup->addView(v1);
    mMockViewGroup->addView(v2);
    mMockViewGroup->addView(v3);

    EXPECT_EQ(3, resetRtlPropertiesCount); // for v1 / v2 / v3 only
    EXPECT_EQ(4, resetResolvedLayoutDirectionCount); // for v1 / v2 / v3 / v4
    EXPECT_EQ(4, resetResolvedTextDirectionCount);
    EXPECT_EQ(3, resetResolvedTextAlignmentCount); // for v1 / v2 / v3 only
    EXPECT_EQ(4, resetResolvedPaddingCount);
    EXPECT_EQ(4, resetResolvedDrawablesCount);

    clearRtlCounters();
    mMockViewGroup->resetRtlProperties();
    EXPECT_EQ(1, resetRtlPropertiesCount); // for mMockViewGroup only
    EXPECT_EQ(5, resetResolvedLayoutDirectionCount); // for all
    EXPECT_EQ(5, resetResolvedTextDirectionCount);
    // for mMockViewGroup only as TextAlignment is not inherited (default is Gravity)
    EXPECT_EQ(1, resetResolvedTextAlignmentCount);
    EXPECT_EQ(5, resetResolvedPaddingCount);
    EXPECT_EQ(5, resetResolvedDrawablesCount);

    // Teardown: detach the borrowed heap views from the fixture group (its
    // destructor would free attached children), then free each exactly once.
    mMockViewGroup->removeView(v1);
    mMockViewGroup->removeView(v2);
    mMockViewGroup->removeView(v3);
    delete v1;
    delete v2;
    delete v3;   // cascades v4 (still attached)
}

// CTS testLayoutNotCalledWithSuppressLayoutTrue.
TEST_F(ViewGroupCts, testLayoutNotCalledWithSuppressLayoutTrue) {
    mMockViewGroup->isRequestLayoutCalled = false;
    mMockViewGroup->suppressLayout(true);
    mMockViewGroup->layout(0, 0, 100, 100);

    EXPECT_TRUE(mMockViewGroup->isLayoutSuppressed());
    EXPECT_FALSE(mMockViewGroup->isOnLayoutCalled);
    EXPECT_FALSE(mMockViewGroup->isRequestLayoutCalled);
}

// CTS testLayoutCalledAfterSettingBackSuppressLayoutToFalseTrue.
TEST_F(ViewGroupCts, testLayoutCalledAfterSettingBackSuppressLayoutToFalseTrue) {
    mMockViewGroup->suppressLayout(true);
    mMockViewGroup->suppressLayout(false);
    mMockViewGroup->layout(0, 0, 100, 100);

    EXPECT_FALSE(mMockViewGroup->isLayoutSuppressed());
    EXPECT_TRUE(mMockViewGroup->isOnLayoutCalled);
}

// CTS testRequestLayoutCalledAfterSettingSuppressToFalseWhenItWasCalledWithTrue.
TEST_F(ViewGroupCts, testRequestLayoutCalledAfterSettingSuppressToFalseWhenItWasCalledWithTrue) {
    mMockViewGroup->isRequestLayoutCalled = false;
    mMockViewGroup->suppressLayout(true);
    // now we call layout while in suppressed state
    mMockViewGroup->layout(0, 0, 100, 100);
    // then we undo suppressing. it should call requestLayout as we swallowed
    // one layout call
    mMockViewGroup->suppressLayout(false);

    EXPECT_TRUE(mMockViewGroup->isRequestLayoutCalled);
}

// CTS testDispatchInsets_affectsChildren — @Ignore upstream.
TEST_F(ViewGroupCts, testDispatchInsets_affectsChildren) {
    GTEST_SKIP() << "Ignored upstream (@Ignore \"Turn on once ViewRootImpl.USE_NEW_INSETS "
                    "is switched to true\")";
}

// CTS testDispatchInsets_doesntAffectSiblings — @Ignore upstream.
TEST_F(ViewGroupCts, testDispatchInsets_doesntAffectSiblings) {
    GTEST_SKIP() << "Ignored upstream (@Ignore \"Turn on once ViewRootImpl.USE_NEW_INSETS "
                    "is switched to true\")";
}

// CTS testDispatchInsets_doesntAffectParentSiblings — @Ignore upstream.
TEST_F(ViewGroupCts, testDispatchInsets_doesntAffectParentSiblings) {
    GTEST_SKIP() << "Ignored upstream (@Ignore \"Turn on once ViewRootImpl.USE_NEW_INSETS "
                    "is switched to true\")";
}

// CTS testDispatchInsets_consumeStopsDispatch — the Mockito
// verify(never()) becomes a counting listener that must stay at zero.
TEST_F(ViewGroupCts, testDispatchInsets_consumeStopsDispatch) {
    View* v1 = new View(mContext);
    mMockViewGroup->addView(v1);

    mMockViewGroup->setOnApplyWindowInsetsListener(
            [](View&, const WindowInsets& insets) {
                return insets.consumeSystemWindowInsets();
            });

    int childInsetsCalls = 0;
    v1->setOnApplyWindowInsetsListener(
            [&childInsetsCalls](View&, const WindowInsets&) {
                childInsetsCalls++;
                return WindowInsets(Rect::Make(0, 0, 0, 0));
            });

    WindowInsets insets(Rect::Make(10, 10, 10, 10));
    mMockViewGroup->dispatchApplyWindowInsets(insets);
    EXPECT_EQ(0, childInsetsCalls);  // verify(listenerMock, never())...
}

// CTS testFindViewById_shouldBeDFS.
TEST_F(ViewGroupCts, testFindViewById_shouldBeDFS) {
    View* v1 = new View(mContext);
    View* v2 = new View(mContext);
    View* w1 = new View(mContext);
    View* w2 = new View(mContext);
    v1->setId(2);
    v2->setId(2);
    w1->setId(3);
    w2->setId(3);
    MockViewGroup* vg1 = new MockViewGroup(mContext);
    mMockViewGroup->addView(vg1);
    vg1->addView(v1);
    mMockViewGroup->addView(v2);
    vg1->addView(w1);
    vg1->addView(w2);

    EXPECT_EQ(v1, mMockViewGroup->findViewById(2));
    EXPECT_EQ(w1, mMockViewGroup->findViewById(3));
}

// CTS testRequestedFrameRateApi (@RequiresFlagsEnabled upstream — the port's
// static aconfig folds default flag-on). Opened: the accessor pair landed on
// View (static flag gates, works detached) plus the ViewGroup propagation
// surface (propagateRequestedFrameRate / overrideFrameRate fan-out).
TEST_F(ViewGroupCts, testRequestedFrameRateApi) {
    ViewGroup* vg = new MockViewGroup(mContext);
    vg->setRequestedFrameRate(30.f);
    EXPECT_NEAR(30.f, vg->getRequestedFrameRate(), 0);
    vg->setRequestedFrameRate(60.f);
    EXPECT_NEAR(60.f, vg->getRequestedFrameRate(), 0);
    vg->setRequestedFrameRate(120.f);
    EXPECT_NEAR(120.f, vg->getRequestedFrameRate(), 0);
    vg->setRequestedFrameRate(-1.f);
    EXPECT_NEAR(-1.f, vg->getRequestedFrameRate(), 0);
    delete vg;
}

// CTS testPropagateRequestedFrameRate_shouldNotOverride — children that set
// their own rate keep it; others inherit the propagated subtree rate.
TEST_F(ViewGroupCts, testPropagateRequestedFrameRate_shouldNotOverride) {
    View* a1 = new View(mContext);
    mMockViewGroup->addView(a1);

    MockViewGroup* vg1 = new MockViewGroup(mContext);
    View* b1 = new View(mContext);
    View* b2 = new View(mContext);
    View* b3 = new View(mContext);
    b1->setRequestedFrameRate(30.f);
    vg1->addView(b1);
    vg1->addView(b2);
    vg1->addView(b3);
    mMockViewGroup->addView(vg1);

    MockViewGroup* vg2 = new MockViewGroup(mContext);
    View* c1 = new View(mContext);
    View* c2 = new View(mContext);
    View* c3 = new View(mContext);
    vg2->addView(c1);
    vg2->addView(c2);
    vg2->propagateRequestedFrameRate(120.f, false);
    vg2->addView(c3);

    vg1->addView(vg2);
    vg1->propagateRequestedFrameRate(60.f, false);

    MockViewGroup* vg3 = new MockViewGroup(mContext);
    vg3->setRequestedFrameRate(80.f);
    View* d1 = new View(mContext);
    View* d2 = new View(mContext);
    vg3->addView(d1);
    vg3->addView(d2);

    vg1->addView(vg3);

    MockViewGroup* vg4 = new MockViewGroup(mContext);
    View* e1 = new View(mContext);
    View* e2 = new View(mContext);

    vg4->addView(e1);
    vg2->addView(vg4);
    vg4->addView(e2);

    MockViewGroup* vg5 = new MockViewGroup(mContext);
    View* f1 = new View(mContext);
    View* f2 = new View(mContext);
    vg5->addView(f1);
    vg5->addView(f2);

    vg3->addView(vg5);
    vg5->propagateRequestedFrameRate(std::numeric_limits<float>::quiet_NaN(), false);

    EXPECT_TRUE(std::isnan(a1->getRequestedFrameRate())); // should be default value

    EXPECT_NEAR(60.f, vg1->getRequestedFrameRate(), 0);   // PropagateRequestedFrameRate 60
    EXPECT_NEAR(30.f, b1->getRequestedFrameRate(), 0);    // explicitly request 30
    EXPECT_NEAR(60.f, b2->getRequestedFrameRate(), 0);    // should inherit from vg1
    EXPECT_NEAR(60.f, b3->getRequestedFrameRate(), 0);

    EXPECT_NEAR(120.f, vg2->getRequestedFrameRate(), 0);  // PropagateRequestedFrameRate 120
    EXPECT_NEAR(120.f, c1->getRequestedFrameRate(), 0);   // should inherit from vg2
    EXPECT_NEAR(120.f, c2->getRequestedFrameRate(), 0);
    EXPECT_NEAR(120.f, c3->getRequestedFrameRate(), 0);

    EXPECT_NEAR(80.f, vg3->getRequestedFrameRate(), 0);   // explicitly request 80
    EXPECT_TRUE(std::isnan(d1->getRequestedFrameRate())); // no inherit from vg1 or vg3
    EXPECT_TRUE(std::isnan(d2->getRequestedFrameRate()));

    EXPECT_NEAR(120.f, vg4->getRequestedFrameRate(), 0);  // should inherit from vg2
    EXPECT_NEAR(120.f, e1->getRequestedFrameRate(), 0);   // should inherit from vg4
    EXPECT_NEAR(120.f, e2->getRequestedFrameRate(), 0);

    EXPECT_TRUE(std::isnan(vg5->getRequestedFrameRate())); // frame rate should be reset
    EXPECT_TRUE(std::isnan(f1->getRequestedFrameRate()));
    EXPECT_TRUE(std::isnan(f2->getRequestedFrameRate()));
}

// CTS testPropagateRequestedFrameRate_shouldOverride — forceOverride trumps
// every child's own rate; NaN resets the subtree to default.
TEST_F(ViewGroupCts, testPropagateRequestedFrameRate_shouldOverride) {
    View* a1 = new View(mContext);
    mMockViewGroup->addView(a1);

    MockViewGroup* vg1 = new MockViewGroup(mContext);
    View* b1 = new View(mContext);
    View* b2 = new View(mContext);
    View* b3 = new View(mContext);
    b1->setRequestedFrameRate(30.f);
    vg1->addView(b1);
    vg1->addView(b2);
    vg1->addView(b3);
    mMockViewGroup->addView(vg1);

    MockViewGroup* vg2 = new MockViewGroup(mContext);
    View* c1 = new View(mContext);
    View* c2 = new View(mContext);
    View* c3 = new View(mContext);
    vg2->addView(c1);
    vg2->addView(c2);
    vg2->propagateRequestedFrameRate(120.f, false);
    vg2->addView(c3);

    vg1->addView(vg2);
    vg1->propagateRequestedFrameRate(60.f, true);

    MockViewGroup* vg3 = new MockViewGroup(mContext);
    vg3->setRequestedFrameRate(80.f);
    View* d1 = new View(mContext);
    View* d2 = new View(mContext);
    vg3->addView(d1);
    vg3->addView(d2);

    vg1->addView(vg3);

    MockViewGroup* vg4 = new MockViewGroup(mContext);
    View* e1 = new View(mContext);
    View* e2 = new View(mContext);

    vg4->addView(e1);
    vg2->addView(vg4);
    vg4->addView(e2);
    vg4->propagateRequestedFrameRate(120.f, false);
    e1->setRequestedFrameRate(30.f);

    MockViewGroup* vg5 = new MockViewGroup(mContext);
    View* f1 = new View(mContext);
    View* f2 = new View(mContext);
    vg5->addView(f1);
    vg5->addView(f2);

    vg3->addView(vg5);
    vg5->propagateRequestedFrameRate(std::numeric_limits<float>::quiet_NaN(), false);

    EXPECT_TRUE(std::isnan(a1->getRequestedFrameRate())); // should be default value

    EXPECT_NEAR(60.f, vg1->getRequestedFrameRate(), 0);   // should inherit from vg1
    // the frame rate should be overridden to 60.
    EXPECT_NEAR(60.f, b1->getRequestedFrameRate(), 0);
    EXPECT_NEAR(60.f, b2->getRequestedFrameRate(), 0);    // should inherit from vg1
    EXPECT_NEAR(60.f, b3->getRequestedFrameRate(), 0);
    // the frame rate should be overridden to 60.
    EXPECT_NEAR(60.f, vg2->getRequestedFrameRate(), 0);
    EXPECT_NEAR(60.f, c1->getRequestedFrameRate(), 0);    // should inherit from vg2
    EXPECT_NEAR(60.f, c2->getRequestedFrameRate(), 0);
    EXPECT_NEAR(60.f, c3->getRequestedFrameRate(), 0);
    EXPECT_NEAR(60.f, vg3->getRequestedFrameRate(), 0);   // should inherit from vg1
    EXPECT_NEAR(60.f, d1->getRequestedFrameRate(), 0);
    EXPECT_NEAR(60.f, d2->getRequestedFrameRate(), 0);
    // the frame rate should be overridden to 60.
    EXPECT_NEAR(60.f, vg4->getRequestedFrameRate(), 0);
    EXPECT_NEAR(60.f, e1->getRequestedFrameRate(), 0);
    EXPECT_NEAR(60.f, e2->getRequestedFrameRate(), 0);
}
