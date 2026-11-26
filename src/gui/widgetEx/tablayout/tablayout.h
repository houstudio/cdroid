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
#ifndef __TABLAYOUT_H__
#define __TABLAYOUT_H__
#include <core/cdroidefs.h>
#include <widget/horizontalscrollview.h>
#include <widget/linearlayout.h>
#include <widget/textview.h>
#include <widget/imageview.h>
#include <widget/viewpager.h>
#include <animation/animator.h>
#include <core/pools.h>
namespace cdroid{

class CDROID_PUBLIC_API TabLayout:public HorizontalScrollView{
private:
    static constexpr int DEFAULT_HEIGHT_WITH_TEXT_ICON = 72;
    static constexpr int DEFAULT_GAP_TEXT_ICON = 8;
    static constexpr int DEFAULT_HEIGHT = 48;
    static constexpr int TAB_MIN_WIDTH_MARGIN = 56;
    static constexpr int INVALID_WIDTH = -1;
    static constexpr int ANIMATION_DURATION = 300;
public:
    /*@see setTabMode(int) getTabMode*/
    enum Mode{
        MODE_SCROLLABLE = 0,
        MODE_FIXED = 1,
        MODE_AUTO  = 2
    };
    /*@see Tab#setTabLabelVisibility(int) getTabLabelVisibility*/
    static constexpr int TAB_LABEL_VISIBILITY_UNLABELED =0;
    static constexpr int TAB_LABEL_VISIBILITY_LABELED = 1;
    /* @see #setTabGravity(int) getTabGravity*/
    enum TabGravity{
        GRAVITY_FILL = 0,
        GRAVITY_CENTER = 1,
        GRAVITY_START = 2,
    };
    /*#setSelectedTabIndicatorGravity(int) getTabIndicatorGravity*/
    enum TabIndicatorGravity{
        INDICATOR_GRAVITY_BOTTOM = 0,
        INDICATOR_GRAVITY_CENTER = 1,
        INDICATOR_GRAVITY_TOP = 2,
        INDICATOR_GRAVITY_STRETCH = 3,
    };
    enum TabIndicatorAnimationMode{
        INDICATOR_ANIMATION_MODE_LINEAR = 0,
        INDICATOR_ANIMATION_MODE_ELASTIC = 1,
        INDICATOR_ANIMATION_MODE_FADE = 2
    };
    class TabView;
    class CDROID_PUBLIC_API Tab{
    private:
        friend class TabView;
        friend class TabLayout;
        void* mTag;
        Drawable* mIcon;
        std::u16string mText;   // u16: pool-native
        std::string mContentDesc;
        int  mId = View::NO_ID;
        int  mPosition = INVALID_POSITION;
        int mLabelVisibilityMode =1;
        View* mCustomView;
    public:
        static constexpr int INVALID_POSITION = -1;
        TabLayout* mParent;
        TabView* mView;

        Tab();
        ~Tab();
        void*getTag()const;
        void setTag(void*tag);
        View* getCustomView()const;
        Tab& setCustomView(View*);
        Tab& setCustomView(int resid);
        Drawable* getIcon()const;
        Tab& setIcon(Drawable* icon);
        Tab& setIcon(int resId);
        int  getId()const;
        Tab& setId(int id);
        int  getPosition()const;
        void setPosition(int position);
        const std::u16string& getTextU16()const;   // internal UTF-16 face
        std::string getText()const;   // boundary conversion
        Tab& setText(const std::u16string&text);
        Tab& setText(const std::string&text);   // boundary conversion
        Tab& setText(int resId);
        void select();
        Tab& setTabLabelVisibility(int mode);
        int getTabLabelVisibility()const;
        bool isSelected()const;
        std::string getContentDescription()const;
        Tab& setContentDescription(const std::string&contentDesc);
        Tab& setContentDescription(int resId);
        void updateView();
        void reset();
    };

    class CDROID_PUBLIC_API TabView:public LinearLayout{
    private:
        static constexpr int CUSTOM_ID_TEXT =0;
        static constexpr int CUSTOM_ID_ICON =1;
        friend class TabLayout;
        TabLayout *mParent;
        Tab* mTab;
        TextView* mTextView;
        ImageView* mIconView;

        View* mCustomView;
        TextView* mCustomTextView;
        ImageView* mCustomIconView;
        Drawable* mBaseBackgroundDrawable;
        int mDefaultMaxLines = 2;
        int getContentWidth()const;
        int getContentHeight()const;
        void updateOrientation();
        void updateTextAndIcon(TextView* textView,ImageView* iconView,bool);
        float approximateLineWidth(Layout* layout, int line, float textSize);
        void updateBackgroundDrawable(Context* context);
        void drawBackground(Canvas& canvas);
        void inflateAndAddDefaultIconView();
        void inflateAndAddDefaultTextView();
        void addOnLayoutChangeListener(View* view);
    public:
        TabView(Context* context,const AttributeSet*atts,TabLayout*parent);
        ~TabView()override;
        bool performClick()override;
        void setSelected(bool selected)override;
        void onMeasure(int origWidthMeasureSpec,int origHeightMeasureSpec)override;
        void drawableStateChanged()override;
        void setTab(Tab* tab);
        void reset();
        void updateTab();
        void update();
        Tab* getTab();
    };

    class CDROID_PUBLIC_API OnTabSelectedListener:public EventSet{
    public:
        std::function<void(Tab&)>onTabSelected;
        std::function<void(Tab&)>onTabUnselected;
        std::function<void(Tab&)>onTabReselected;
    };

    class CDROID_PUBLIC_API TabItem:public View{
    public:
       std::string mText;
       Drawable* mIcon;
       int mCustomLayout = 0;
       TabItem(Context* context,const AttributeSet* attrs);
       virtual ~TabItem();
    };

    class CDROID_PUBLIC_API TabLayoutOnPageChangeListener:public ViewPager::OnPageChangeListener{
    protected:
        friend class TabLayout;
        TabLayout*mTabLayout;
        int mPreviousScrollState;
        int mScrollState;
        void doPageScrollStateChanged(int);
        void doPageScrolled(int position,float positionOffset,int positionOffsetPixels);
        void doPageSelected(int position);
    public:
        TabLayoutOnPageChangeListener();
        void reset();
    };
private:
    friend class TabLayoutMediator;
    class TabIndicatorInterpolator;
    class FadeTabIndicatorInterpolator;
    class ElasticTabIndicatorInterpolator;
    class CDROID_PUBLIC_API AdapterChangeListener:public ViewPager::OnAdapterChangeListener{
    private:
        TabLayout* mTabLayout;
        bool mAutoRefresh;
    public:
        AdapterChangeListener(TabLayout* tabLayout);
        void setAutoRefresh(bool autoRefresh);
    };
    class CDROID_PUBLIC_API SlidingTabIndicator:public LinearLayout{
    private:
        friend TabLayout;
        int  mSelectedIndicatorHeight;
        int  mSelectedIndicatorColor;
        int  mSelectedPosition= -1;
        float mSelectionOffset;

        int  mLayoutDirection = -1;
        int  mIndicatorLeft  = -1;
        int  mIndicatorRight = -1;
        TabLayout*mParent;
        ValueAnimator* mIndicatorAnimator;
        void jumpIndicatorToPosition(int position);
        void jumpIndicatorToSelectedPosition();
        void jumpIndicatorToIndicatorPosition();
        void tweenIndicatorPosition(View* startTitle, View* endTitle, float fraction);
        void updateOrRecreateIndicatorAnimation(bool recreateAnimation, int position, int duration);
    protected:
        void calculateTabViewContentBounds(TabLayout::TabView* tabView, Rect& contentBounds);
        void onMeasure(int widthMeasureSpec,int heightMeasureSpec)override;
        void onLayout(bool changed, int l, int t, int w, int h)override;
    public:
        SlidingTabIndicator(Context* context,const AttributeSet*atts,TabLayout*parent);
        ~SlidingTabIndicator()override;
        void setSelectedIndicatorColor(int color);
        void setSelectedIndicatorHeight(int height);
        bool childrenNeedLayout()const;
        void setIndicatorPositionFromTabPosition(int position, float positionOffset);
        float getIndicatorPosition();
        void onRtlPropertiesChanged(int layoutDirection)override;
        void setIndicatorPosition(int left, int right);
        void animateIndicatorToPosition(int position, int duration);
        void draw(Canvas& canvas)override;
    };
    int  mRequestedTabMinWidth;
    int  mRequestedTabMaxWidth;
    int  mScrollableTabMinWidth;
    int  mContentInsetStart;
    int  mIndicatorPosition;
    Rect tabViewContentBounds;
    ValueAnimator* mScrollAnimator;
    Tab* mSelectedTab;
    SlidingTabIndicator* mSlidingTabIndicator;
    TabIndicatorInterpolator* mTabIndicatorInterpolator;
    const TimeInterpolator* mTabIndicatorTimeInterpolator;
    bool mSetupViewPagerImplicitly;
    int mViewPagerScrollState;

    void initTabLayout();
    void addTabFromItemView(TabItem* item);
    bool isScrollingEnabled()const;
    void setupWithViewPager(ViewPager* viewPager, bool autoRefresh, bool implicitSetup);
    int getTabScrollRange();
    void updateAllTabs();
    TabView*createTabView(Tab* tab);
    void configureTab(Tab* tab, int position);
    void addTabView(Tab* tab);
    void removeTabViewAt(int position);
    void animateToTab(int newPosition);
    void ensureScrollAnimator();
    void setScrollAnimatorListener(const Animator::AnimatorListener& listener);
    void setSelectedTabView(int position);
    void dispatchTabSelected(Tab* tab);
    void dispatchTabUnselected(Tab* tab);
    void dispatchTabReselected(Tab* tab);
    int  calculateScrollXForTab(int position, float positionOffset);
    void applyModeAndGravity();
    void applyGravityForModeScrollable(int tabGravity);
    static cdroid::RefPtr<ColorStateList> createColorStateList(int defaultColor, int selectedColor);
    cdroid::RefPtr<ColorStateList> createDefaultColorStateList(int baseColorThemeAttr);
    int getDefaultHeight()const;
    int getTabMinWidth()const;
protected:
    // Upstream pool doors (TabLayout.java:1018/:1027).
    Tab* createTabFromPool();
    bool releaseFromTabPool(Tab* tab);
    static constexpr int FIXED_WRAP_GUTTER_MIN = 16; //dps
    static constexpr int MOTION_NON_ADJACENT_OFFSET = 24;
    int  mTabPaddingStart;
    int  mTabPaddingTop;
    int  mTabPaddingEnd;
    int  mTabPaddingBottom;
    int mTabSelectedIndicatorColor;
    cdroid::RefPtr<ColorStateList> mTabTextColors;
    cdroid::RefPtr<ColorStateList> mTabIconTint;
    int mTabIconTintMode; /* PorterDuff::Mode; NOOP = unset (Java null) */
    cdroid::RefPtr<ColorStateList> mTabRippleColorStateList;
    Drawable* mTabSelectedIndicator;
    float mTabTextSize;
    float mSelectedTabTextSize;
    float mTabTextMultiLineSize;
    int mTabBackgroundResId = 0;
    int mTabTextAppearance = 0;
    int mSelectedTabTextAppearance = -1;
    int mDefaultTabTextAppearance = 0;
    int  mTabMaxWidth;

    int  mTabGravity;
    int  mTabIndicatorAnimationDuration;
    int  mTabIndicatorGravity;
    int  mTabIndicatorAnimationMode;
    int  mMode;
    int  mTabIndicatorHeight;
    bool mSmoothScroll;/*used for viewpage item switch*/
    bool mInlineLabel;
    bool unboundedRipple;
    bool mTabIndicatorFullWidth;
    std::vector<OnTabSelectedListener> mSelectedListeners;
    OnTabSelectedListener mCurrentVpSelectedListener;
    ViewPager* mViewPager;
    std::vector<Tab*>mTabs;
    // Restored upstream pools (TabLayout.java:204 static Tab pool = 16,
    // :509 instance TabView pool = 12): reset() precedes every release and
    // every acquire site re-binds, upstream's recycle contract.
    static Pools::SynchronizedPool<Tab> sTabPool;
    Pools::SimplePool<TabView> mTabViewPool{12};
    PagerAdapter* mPagerAdapter;
    DataSetObserver mPagerAdapterObserver;   // value; onChanged set = registered
    AdapterChangeListener* mAdapterChangeListener;
    TabLayoutOnPageChangeListener mPageChangeListener;

    void setScrollPosition(int position, float positionOffset, bool updateSelectedText, bool updateIndicatorPosition,bool alwaysScroll);

    void setPagerAdapter(PagerAdapter* adapter,bool addObserver);
    void populateFromPagerAdapter();
    void addViewInternal(View* child,ViewGroup::LayoutParams*);
    LinearLayout::LayoutParams* createLayoutParamsForTabs();
    void updateTabViewLayoutParams(LinearLayout::LayoutParams* lp);
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    void onDraw(Canvas& canvas)override;
    void updateTabViews(bool requestLayout);
    int  getTabMaxWidth()const;
    void updateViewPagerScrollState(int scrollState);
    void onAttachedToWindow()override;
    void onDetachedFromWindow()override;
public:
    TabLayout(Context*ctx);   // AOSP TabLayout(Context)
    TabLayout(Context*context,const AttributeSet*atts);
    TabLayout(Context*context,const AttributeSet* attrs,int defStyleAttr);
    ~TabLayout()override;
    void setSelectedTabIndicatorColor( int color);
    void setSelectedTabIndicatorHeight(int height);
    void setScrollPosition(int position, float positionOffset, bool updateSelectedText);
    void setScrollPosition(int position, float positionOffset, bool updateSelectedTabView, bool updateIndicatorPosition);
    float getScrollPosition()const;
    void addTab(Tab* tab);
    void addTab(Tab* tab, int position);
    void addTab(Tab* tab, bool setSelected);
    void addTab(Tab* tab, int position, bool setSelected);

    bool onInterceptTouchEvent(MotionEvent& event)override;
    bool onTouchEvent(MotionEvent& event)override;
    void addOnTabSelectedListener(const OnTabSelectedListener& listener);
    void removeOnTabSelectedListener(const OnTabSelectedListener& listener);
    void clearOnTabSelectedListeners();
    Tab* newTab();
    int  getTabCount()const;
    Tab* getTabAt(int index);
    int  getSelectedTabPosition()const;
    void removeTab(Tab* tab);
    void removeTabAt(int position);
    void removeAllTabs();
    void setTabMode(int mode);
    int  getTabMode()const;
    void setTabGravity(int gravity);
    int  getTabGravity()const;
    int  getTabIndicatorGravity()const;
    void setSelectedTabIndicatorGravity(int);
    void setTabIndicatorAnimationMode(int tabIndicatorAnimationMode);
    int getTabIndicatorAnimationMode()const;
    Drawable* getTabSelectedIndicator()const;
    void setSelectedTabIndicator(Drawable*d);
    void setSelectedTabIndicator(int res);
    bool isTabIndicatorFullWidth()const;
    void setTabIndicatorFullWidth(bool tabIndicatorFullWidth);
    bool isInlineLabel()const;
    void setInlineLabel(bool);
    void setInlineLabelResource(int inlineResourceId);
    bool hasUnboundedRipple()const;
    void setUnboundedRipple(bool unboundedRipple);
    void setUnboundedRippleResource(int unboundedRippleResourceId);
    void setTabIconTint(const cdroid::RefPtr<ColorStateList>& iconTint);
    void setTabIconTintResource(int iconTintResourceId);
    cdroid::RefPtr<ColorStateList> getTabIconTint()const;
    cdroid::RefPtr<ColorStateList> getTabRippleColor()const;
    void setTabRippleColor(const cdroid::RefPtr<ColorStateList>& color);
    void setTabRippleColorResource(int tabRippleColorResourceId);
    void setTabTextColors(const cdroid::RefPtr<ColorStateList>& textColor);
    const cdroid::RefPtr<ColorStateList> getTabTextColors()const;
    void setTabTextColors(int normalColor, int selectedColor);
    void setupWithViewPager(ViewPager* viewPager);
    void setupWithViewPager(ViewPager* viewPager, bool autoRefresh);
    bool shouldDelayChildPressedState()override;

    void addView(View* child) override;
    void addView(View* child, int index)override;
    void addView(View* child, ViewGroup::LayoutParams* params)override;
    void addView(View* child, int index, ViewGroup::LayoutParams* params)override;

    void selectTab(Tab* tab,bool updateIndicator);
    void selectTab(Tab* tab);
    FrameLayout::LayoutParams* generateLayoutParams(const AttributeSet& attrs)const override;
};

class CDROID_PUBLIC_API TabLayout::TabIndicatorInterpolator{
private:
    static constexpr int MIN_INDICATOR_WIDTH = 24;
public:
    static RectF calculateTabViewContentBounds(TabLayout::TabView* tabView,int minWidth);

    static RectF calculateIndicatorWidthForTab(TabLayout* tabLayout, View* tab);
    virtual void setIndicatorBoundsForTab(TabLayout* tabLayout, View* tab,Drawable* indicator);
    virtual void updateIndicatorForOffset(TabLayout* tabLayout, View* startTitle, View* endTitle,float offset, Drawable* indicator);
};

class CDROID_PUBLIC_API TabLayout::FadeTabIndicatorInterpolator:public TabIndicatorInterpolator {
private:
    static constexpr float FADE_THRESHOLD = 0.5F;
public:
    void updateIndicatorForOffset(TabLayout* tabLayout, View* startTitle, View* endTitle, float offset,Drawable* indicator) override;
};

class CDROID_PUBLIC_API TabLayout::ElasticTabIndicatorInterpolator:public TabIndicatorInterpolator {
private:
    static float decInterp(float fraction/*0.0->1.0*/) {
        return (float)std::sin((double)fraction * M_PI / (double)2.0F);
    }

    static float accInterp(float fraction/*0.0->1.0*/) {
        return (float)((double)1.0F - std::cos((double)fraction * M_PI / (double)2.0F));
    }
public:
    void updateIndicatorForOffset(TabLayout* tabLayout, View* startTitle, View* endTitle, float offset,Drawable* indicator);
};
}/*endof namespace*/
#endif/*__TABLAYOUT_H__*/
