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
#ifndef __DAYPICKER_PAGERADAPTER_H__
#define __DAYPICKER_PAGERADAPTER_H__
#include <core/cdroidefs.h>
#include <widget/adapter.h>
#include <widget/simplemonthview.h>

namespace cdroid{

class CDROID_PUBLIC_API DayPickerPagerAdapter:public PagerAdapter{
public:
    DECLARE_UIEVENT(void,OnDaySelectedListener,DayPickerPagerAdapter& view,Calendar& day);
private:
    static constexpr int MONTHS_IN_YEAR=12;
    class CDROID_PUBLIC_API ViewHolder {
    public:
        int position;
        View* container;
        SimpleMonthView* calendar;
        ViewHolder(int position, View* container, SimpleMonthView* calendar);
    };
    Calendar mMinDate;
    Calendar mMaxDate;
    SparseArray<ViewHolder*>mItems;
    LayoutInflater* mInflater;
    int mLayoutResId = 0;
    int mCalendarViewId;
    
    // Stored by value: AOSP holds a reference, but the C++ click path passes a
    // stack-local Calendar (SimpleMonthView::onDayClicked). Snap-shotting the
    // millis avoids a dangling pointer (UAF on the next instantiateItem read).
    Calendar mSelectedDay;
    bool mSelectedDayValid = false;

    int mMonthTextAppearance = 0;
    int mDayOfWeekTextAppearance = 0;
    int mDayTextAppearance = 0;
    int mDayOfWeekNameLength = 0;  // 0 narrow (AOSP), 1 abbreviated, 2 wide

    cdroid::RefPtr<ColorStateList> mCalendarTextColor;
    cdroid::RefPtr<ColorStateList> mDaySelectorColor;
    cdroid::RefPtr<ColorStateList> mDayHighlightColor;

    SimpleMonthView::OnDayClickListener mOnDayClickListener;
    OnDaySelectedListener mOnDaySelectedListener;

    int mCount = 0;
    int mFirstDayOfWeek = Calendar::SUNDAY;
private:
    int getMonthForPosition(int position);
    int getYearForPosition(int position);
    int getPositionForDay(Calendar* day);
public:
    DayPickerPagerAdapter(Context* context,int layoutResId,int calendarViewId);
    ~DayPickerPagerAdapter();
    void setRange(Calendar& min,Calendar& max);
    void setFirstDayOfWeek(int weekStart);
    int getFirstDayOfWeek()const;
    bool getBoundsForDate(Calendar& day, Rect& outBounds);
    void setSelectedDay(Calendar* day);
    void setOnDaySelectedListener(const OnDaySelectedListener& listener);
    void setCalendarTextColor(const cdroid::RefPtr<ColorStateList>& calendarTextColor);
    void setDaySelectorColor(const cdroid::RefPtr<ColorStateList>& selectorColor);

    void setMonthTextAppearance(int resId);
    void setDayOfWeekTextAppearance(int resId);
    int getDayOfWeekTextAppearance();

    void setDayOfWeekNameLength(int length);

    /* CDROID runtime-locale extension: re-localize every instantiated page. */
    void onLocaleChanged();

    void setDayTextAppearance(int resId);
    int getDayTextAppearance();

    int getCount()override;
    bool isViewFromObject(View* view,void*object)override;
    void* instantiateItem(ViewGroup* container, int position)override;
    void destroyItem(ViewGroup* container, int position,void* object)override;
    int getItemPosition(void* object)override;
    std::string getPageTitle(int position)override;

    SimpleMonthView* getView(void* object);
};
}//namespace
#endif
