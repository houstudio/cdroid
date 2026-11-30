/*********************************************************************************
 * Copyright (C) [2019] [houzh@msn.com]
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *********************************************************************************/
#ifndef __APP_BAR_LAYOUT_H__
#define __APP_BAR_LAYOUT_H__
#include <core/cdroidefs.h>
// Port of com.google.android.material.appbar.AppBarLayout — the scrolling
// header bar. CDROID substrate: the lift-on-scroll/status-bar-foreground/
// interpolation machinery is not ported (stubbed per AGENTS.md); the scroll
// range/offset core and the CoordinatorLayout Behavior run on CDROID's
// Behavior base.
#include <widget/linearlayout.h>
#include <widgetEx/coordinatorlayout/coordinatorlayout.h>
#include <functional>

namespace cdroid{

class CDROID_PUBLIC_API AppBarLayout : public LinearLayout, public CoordinatorLayout::AttachedBehavior {
public:
    /** Callback on vertical offset change. */
    using OnOffsetChangedListener = CallbackBase<void, AppBarLayout&, int>;

    class LayoutParams : public LinearLayout::LayoutParams {
    public:
        static constexpr int SCROLL_FLAG_NO_SCROLL = 0;
        static constexpr int SCROLL_FLAG_SCROLL = 0x1;
        static constexpr int SCROLL_FLAG_EXIT_UNTIL_COLLAPSED = 0x2;
        static constexpr int SCROLL_FLAG_ENTER_ALWAYS = 0x4;
        static constexpr int SCROLL_FLAG_ENTER_ALWAYS_COLLAPSED = 0x8;
        static constexpr int SCROLL_FLAG_SNAP = 0x10;
        /** Material: SCROLL_FLAG_SCROLL | SCROLL_FLAG_ENTER_ALWAYS. */
        static constexpr int FLAG_QUICK_RETURN = SCROLL_FLAG_SCROLL | SCROLL_FLAG_ENTER_ALWAYS;

        int scrollFlags = 0;
        LayoutParams(Context* c, const AttributeSet& attrs);
        LayoutParams(int width, int height);
        LayoutParams(const ViewGroup::LayoutParams& source);
    };

    /** The scrolling Behavior (attached automatically per AttachedBehavior). */
    class Behavior : public CoordinatorLayout::Behavior {
    public:
        class SavedState;   // full class after AppBarLayout (material BaseBehavior.SavedState)
    protected:
        /* Material BaseBehavior.savedState: the pending restoration state
         * (GC upstream; here a deep copy the Behavior owns — see
         * onRestoreInstanceState — so the CoordinatorLayout SparseArray and
         * this member never alias one object). */
        SavedState* mSavedState = nullptr;
        int mOffsetDelta = 0;
        bool mSkipNestedPreScroll = false;
    private:
        // Material HeaderBehavior.addAccessibilityDelegateIfNeeded: a delegate on
        // the CoordinatorLayout presenting the bar as a ScrollView with collapse/
        // expand actions. material's helpers (getChildWithScrollingBehavior,
        // childrenHaveScrollFlags) live on the anonymous class here.
        class AccessibilityDelegate : public View::AccessibilityDelegate {
        private:
            Behavior* mBehavior;
            CoordinatorLayout* mParent;
            AppBarLayout* mAppBarLayout;
            View* getChildWithScrollingBehavior(CoordinatorLayout& coordinatorLayout);
            bool childrenHaveScrollFlags(AppBarLayout& appBarLayout);
        public:
            AccessibilityDelegate(Behavior* behavior, CoordinatorLayout* parent,
                    AppBarLayout* appBarLayout);
            void onInitializeAccessibilityNodeInfo(View& host, AccessibilityNodeInfo& info) override;
            bool performAccessibilityAction(View& host, int action, Bundle* args) override;
        };
        void addAccessibilityDelegateIfNeeded(CoordinatorLayout& coordinatorLayout,
                AppBarLayout& appBarLayout);
    public:
        // androidx ViewOffsetBehavior/HeaderBehavior ctors (XML Behavior inflation).
        Behavior() = default;
        Behavior(Context* context, const AttributeSet* attrs)
            : CoordinatorLayout::Behavior(context, attrs) {}
        ~Behavior() override;
        // Material BaseBehavior.onSave/RestoreInstanceState (AppBarLayout.java:
        // 2355/:2362) — the scroll state rides CoordinatorLayout's
        // behaviorStates.
        Parcelable* onSaveInstanceState(CoordinatorLayout& parent, View& child) override;
        void onRestoreInstanceState(CoordinatorLayout& parent, View& child, Parcelable& state) override;
        SavedState* saveScrollState(Parcelable* superState, AppBarLayout& abl);
        void restoreScrollState(SavedState* state, bool force);

        bool onStartNestedScroll(CoordinatorLayout& parent, View& child, View& directTargetChild,
                View& target, int axes) override;
        void onNestedPreScroll(CoordinatorLayout& parent, View& child, View& target,
                int dx, int dy, int* consumed, int type) override;
        void onNestedScroll(CoordinatorLayout& parent, View& child, View& target,
                int dxConsumed, int dyConsumed, int dxUnconsumed, int dyUnconsumed,
                int type, int* consumed) override;
        void onStopNestedScroll(CoordinatorLayout& parent, View& child, View& target, int type) override;
        bool onMeasureChild(CoordinatorLayout& parent, View& child,
                int parentWidthMeasureSpec, int widthUsed,
                int parentHeightMeasureSpec, int heightUsed) override;
        bool onLayoutChild(CoordinatorLayout& parent, View& child, int layoutDirection) override;
    };

    /** Pin a sibling below the header (material ScrollingViewBehavior). */
    class ScrollingViewBehavior : public CoordinatorLayout::Behavior {
    protected:
        int mOverlayTop = 0;
    public:
        // androidx HeaderScrollingViewBehavior ctors (XML Behavior inflation).
        ScrollingViewBehavior() = default;
        ScrollingViewBehavior(Context* context, const AttributeSet* attrs)
            : CoordinatorLayout::Behavior(context, attrs) {}

        bool layoutDependsOn(CoordinatorLayout& parent, View& child, View& dependency) override;
        bool onDependentViewChanged(CoordinatorLayout& parent, View& child, View& dependency) override;
        bool onMeasureChild(CoordinatorLayout& parent, View& child,
                int parentWidthMeasureSpec, int widthUsed,
                int parentHeightMeasureSpec, int heightUsed) override;
        bool onLayoutChild(CoordinatorLayout& parent, View& child, int layoutDirection) override;
    };
private:
    static constexpr int INVALID_SCROLL_RANGE = -1;
    int mCurrentOffset = 0;
    int mTotalScrollRange = INVALID_SCROLL_RANGE;
    int mDownPreScrollRange = INVALID_SCROLL_RANGE;
    std::vector<OnOffsetChangedListener> mListeners;
    Behavior* mBehavior = nullptr;
protected:
    LinearLayout::LayoutParams* generateDefaultLayoutParams() const override;
public:
    AppBarLayout(Context* context, const AttributeSet* attrs);
    AppBarLayout(Context* context, const AttributeSet* attrs, int defStyleAttr);
    ~AppBarLayout() override;

    void addOnOffsetChangedListener(const OnOffsetChangedListener& listener);
    void removeOnOffsetChangedListener(const OnOffsetChangedListener& listener);
    // androidx AppBarLayout.generateLayoutParams(AttributeSet): children of the
    // bar inflate with AppBarLayout.LayoutParams so scrollFlags live where the
    // (LayoutParams*) casts in getTotalScrollRange() expect them (base-class
    // params made those casts read out of bounds).
    LayoutParams* generateLayoutParams(const AttributeSet& attrs) const override {
        return new LayoutParams(getContext(), attrs);
    }
    int getTotalScrollRange();
    /** Material getDownNestedPreScrollRange: the range the bar re-enters for
        a downward nested scroll (enter-always/quick-return children). */
    int getDownNestedPreScrollRange();
    bool hasScrollableChildren();
    int getCurrentOffset() const { return mCurrentOffset; }
    // Header offset control: negative offsets scroll the bar up (AOSP setExpanded
    // drives the same path).
    void setExpanded(bool expanded);
    void setOffset(int offset);

    void onOffsetChanged(int offset);
};

/* Material AppBarLayout.BaseBehavior.SavedState (AppBarLayout.java:2404):
 * the bar's scroll posture that survives save/restore (riding
 * CoordinatorLayout's behaviorStates). */
class CDROID_PUBLIC_API AppBarLayout::Behavior::SavedState:public AbsSavedState {
public:
    bool fullyScrolled = false;
    bool fullyExpanded = false;
    int firstVisibleChildIndex = 0;
    float firstVisibleChildPercentageShown = 0.f;
    bool firstVisibleChildAtMinimumHeight = false;
    explicit SavedState(Parcelable* superState) : AbsSavedState(superState) {}
    explicit SavedState(Parcel& source) : AbsSavedState(source) {
        fullyScrolled = source.readByte() != 0;
        fullyExpanded = source.readByte() != 0;
        firstVisibleChildIndex = source.readInt();
        firstVisibleChildPercentageShown = source.readFloat();
        firstVisibleChildAtMinimumHeight = source.readByte() != 0;
    }
    void writeToParcel(Parcel& dest, int flags) override {
        AbsSavedState::writeToParcel(dest, flags);
        dest.writeByte(fullyScrolled ? 1 : 0);
        dest.writeByte(fullyExpanded ? 1 : 0);
        dest.writeInt(firstVisibleChildIndex);
        dest.writeFloat(firstVisibleChildPercentageShown);
        dest.writeByte(firstVisibleChildAtMinimumHeight ? 1 : 0);
    }
};

}//namespace cdroid
#endif/*__APP_BAR_LAYOUT_H__*/
