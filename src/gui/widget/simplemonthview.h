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
#ifndef __SIMPLE_MONTHVIEW_H__
#define __SIMPLE_MONTHVIEW_H__
#include <core/cdroidefs.h>
#include <view/view.h>
#include <core/calendar.h>
#include <core/typeface.h>
#include <text/paint.h>
#include <widget/explorebytouchhelper.h>
namespace cdroid{

class NumberFormat;   // content/numberformat.h — the day formatter below

class CDROID_PUBLIC_API SimpleMonthView:public View{
public:
    DECLARE_UIEVENT(void,OnDayClickListener,SimpleMonthView& view, Calendar& day);
private:
    // AOSP mDayFormatter = NumberFormat.getIntegerInstance(mLocale): the day
    // numbers are localized digits (ar ٠١٢…), not ASCII.
    std::unique_ptr<NumberFormat> mDayFormatter;
    // Lazily-formatted day-number strings (index 1..31): the 42-cell draw
    // loop used to UTF-8->UTF-16 decode every visible day on every frame.
    // Cleared wherever mDayFormatter is rebuilt (locale change).
    std::u16string mDayCellText[32];
    static constexpr int DAYS_IN_WEEK =7;
    static constexpr int MAX_WEEKS_IN_MONTH = 6;
    static constexpr int DEFAULT_SELECTED_DAY=-1;
    static constexpr int DEFAULT_WEEK_START=Calendar::SUNDAY;
    static constexpr int SELECTED_HIGHLIGHT_ALPHA = 0xB0;
    class MonthViewTouchHelper;

    Calendar mCalendar;
    std::u16string mDayOfWeekLabels[7];   // u16: pool-native, per-flip zero transcode
    int mDayOfWeekNameLength = 0;  // 0 narrow (AOSP), 1 abbreviated, 2 wide
    std::shared_ptr<MonthViewTouchHelper> mTouchHelper;

    // Text paints: rendered via Paint::drawTextRun, which honors Paint::Align
    // and routes through minikin for font fallback (direct cairo font calls do
    // not fall back). Selector/highlight paints carry only a color; their filled
    // circles are drawn straight onto the cairo canvas.
    Paint mMonthPaint;
    Paint mDayOfWeekPaint;
    Paint mDayPaint;
    Paint mDaySelectorPaint;
    Paint mDayHighlightPaint;
    Paint mDayHighlightSelectorPaint;

    cdroid::RefPtr<ColorStateList> mDayTextColor;
    int mDesiredMonthHeight;
    int mDesiredDayOfWeekHeight;
    int mDesiredDayHeight;
    int mDesiredCellWidth;
    int mDesiredDaySelectorRadius;

    std::u16string mMonthYearLabel;   // u16: pool-native, per-flip zero transcode
    // Java int fields default to zero; the explicit = 0 keeps an a11y poll
    // between attach and first onLayout from computing garbage day bounds.
    int mMonth = 0;
    int mYear = 0;
    // Dimensions as laid out.
    int mMonthHeight = 0;
    int mDayOfWeekHeight = 0;
    int mDayHeight;
    int mCellWidth = 0;
    int mDaySelectorRadius = 0;
    int mPaddedWidth = 0;
    int mPaddedHeight = 0;
    /** The day of month for the selected day, or -1 if no day is selected. */
    int mActivatedDay = -1;

    /* The day of month for today, or -1 if the today is not in the current month.*/
    int mToday = DEFAULT_SELECTED_DAY;

    /** The first day of the week (ex. Calendar.SUNDAY) indexed from one. */
    int mWeekStart = DEFAULT_WEEK_START;

    /** The number of days (ex. 28) in the current month. */
    int mDaysInMonth = 0;

    /*The day of week (ex. Calendar.SUNDAY) for the first day of the current month. */
    int mDayOfWeekStart = 0;

    /** The day of month for the first (inclusive) enabled day. */
    int mEnabledDayStart = 1;

    /** The day of month for the last (inclusive) enabled day. */
    int mEnabledDayEnd = 31;

    /** Optional listener for handling day click actions. */
    OnDayClickListener mOnDayClickListener;

    int mHighlightedDay = -1;
    int mPreviouslyHighlightedDay = -1;
    bool mIsTouchHighlighted = false;
private:
    void initMonthView();
    void initPaints();
    void updateMonthYearLabel();
    void updateDayOfWeekLabels();
    const cdroid::RefPtr<ColorStateList> applyTextAppearance(Paint& p, int resId);
    bool moveOneDay(bool positive);
    int findClosestRow(const Rect* previouslyFocusedRect);
    int findClosestColumn(const Rect*previouslyFocusedRect);
    void ensureFocusedDay();
    bool isFirstDayOfWeek(int day)const;
    bool isLastDayOfWeek(int day)const;

    void drawMonth(Canvas& canvas);
    void drawDaysOfWeek(Canvas& canvas);
    void drawDays(Canvas& canvas);

    bool isDayEnabled(int day)const;
    bool isValidDayOfMonth(int day)const;
    static bool isValidDayOfWeek(int day);
    static bool isValidMonth(int month);
    static int getDaysInMonth(int month, int year);

    bool sameDay(int day, Calendar& today);
    int findDayOffset()const;
    int getDayAtLocation(int x, int y);
    bool onDayClicked(int day);
protected:
    void onFocusChanged(bool gainFocus,int direction,Rect* previouslyFocusedRect)override;
    void onFocusLost()override;
    void onMeasure(int widthMeasureSpec, int heightMeasureSpec)override;
    void onLayout(bool changed, int left, int top, int width, int height)override;
    void onDraw(Canvas& canvas)override;
public:
    SimpleMonthView(Context*ctx);   // AOSP SimpleMonthView(Context)
    SimpleMonthView(Context*,const AttributeSet*atts);
    SimpleMonthView(Context*,const AttributeSet* attrs,int defStyleAttr);
    ~SimpleMonthView()override;
    int getMonthHeight()const;
    int getCellWidth()const;
     
    void setMonthTextAppearance(int resId);
    void setDayOfWeekTextAppearance(int resId);
    void setDayTextAppearance(int resId);

    /* CDROID extension (AOSP hardcodes narrow weekday labels): 0 = narrow
       (AOSP default), 1 = abbreviated, 2 = wide weekday names. */
    void setDayOfWeekNameLength(int length);

    /* CDROID runtime-locale extension: rebuild the month-year title and the
       weekday header from the current locale's symbols. */
    void onLocaleChanged();

    void setMonthTextColor(const cdroid::RefPtr<ColorStateList>& monthTextColor);
    void setDayOfWeekTextColor(const cdroid::RefPtr<ColorStateList>& dayOfWeekTextColor);
    void setDayTextColor(const cdroid::RefPtr<ColorStateList>& dayTextColor);
    void setDaySelectorColor(const cdroid::RefPtr<ColorStateList>& dayBackgroundColor);
    void setDayHighlightColor(const cdroid::RefPtr<ColorStateList>& dayHighlightColor);
    void setOnDayClickListener(const OnDayClickListener& listener);
    bool onTouchEvent(MotionEvent& event)override;
    bool onKeyDown(int keyCode, KeyEvent& event)override;
    void getFocusedRect(Rect& r)override;
    const std::string getMonthYearLabel();
    void setSelectedDay(int dayOfMonth);
    void setFirstDayOfWeek(int weekStart);
    void setMonthParams(int selectedDay,int month,int year,int weekStart,int enabledDayStart, int enabledDayEnd);
    bool getBoundsForDay(int id,Rect&outBounds);
    PointerIcon*onResolvePointerIcon(MotionEvent& event, int pointerIndex)override;
};

 /**
  * Provides a virtual view hierarchy for interfacing with an accessibility
  * service.
  */
class CDROID_PUBLIC_API SimpleMonthView::MonthViewTouchHelper:public ExploreByTouchHelper {
private:
    static const std::string DATE_FORMAT;
    SimpleMonthView*mSMV;
    Rect mTempRect;
    //final Calendar mTempCalendar = Calendar.getInstance();

    /**
     * Generates a description for a given virtual view.
     *
     * @param id the day to generate a description for
     * @return a description of the virtual view
     */
    std::string getDayDescription(int id);

    /**
     * Generates displayed text for a given virtual view.
     *
     * @param id the day to generate text for
     * @return the visible text of the virtual view
     */
    std::string getDayText(int id);
protected:
    int getVirtualViewAt(float x, float y)override;
    void getVisibleVirtualViews(std::vector<int>& virtualViewIds)override;
    void onPopulateEventForVirtualView(int virtualViewId, AccessibilityEvent& event)override;
    void onPopulateNodeForVirtualView(int virtualViewId, AccessibilityNodeInfo& node)override;
    bool onPerformActionForVirtualView(int virtualViewId, int action, Bundle* arguments)override;
public:
    MonthViewTouchHelper(View* host);
};
}//namespace
#endif
