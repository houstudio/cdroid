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
#ifndef __SIMPLETIMEZONE_H__
#define __SIMPLETIMEZONE_H__
#include <core/cdroidefs.h>
#include <core/timezone.h>
namespace cdroid{

/* java.util.SimpleTimeZone port (ojluni): a TimeZone defined by two annual
 * DST rules, the pre-1996 US/EU style. NOT backed by tzdata — instances are
 * constructed directly and OWNED BY THE CALLER (registry zones from
 * getTimeZone() stay the IANA set; these never enter it).
 *
 * Rule modes (decodeStartRule/decodeEndRule, ojluni SimpleTimeZone:1372/1419):
 *   dayOfWeek == 0               DOM            "Mar 1"
 *   dayOfWeek > 0                DOW_IN_MONTH   "2ndSun" (day>0), "lastSun" (day<0)
 *   dayOfWeek < 0 && day > 0     DOW_GE_DOM     "Sun>=15"
 *   dayOfWeek < 0 && day < 0     DOW_LE_DOM     "Sun<=21"   (day negated on decode)
 * Time bases: WALL_TIME (default) / STANDARD_TIME / UTC_TIME. */
class CDROID_PUBLIC_API SimpleTimeZone : public TimeZone{
public:
    /* ojluni SimpleTimeZone:1221-1234. */
    enum { WALL_TIME = 0, STANDARD_TIME = 1, UTC_TIME = 2 };

    SimpleTimeZone(int rawOffset, const std::string& id);
    SimpleTimeZone(int rawOffset, const std::string& id,
            int startMonth, int startDay, int startDayOfWeek, int startTime,
            int endMonth, int endDay, int endDayOfWeek, int endTime);
    SimpleTimeZone(int rawOffset, const std::string& id,
            int startMonth, int startDay, int startDayOfWeek, int startTime, int startTimeMode,
            int endMonth, int endDay, int endDayOfWeek, int endTime, int endTimeMode,
            int dstSavings);

    /* ojluni:386-540. The boolean setStartRule/setEndRule overloads
     * (java:436/:519) map after=true to DOW_GE_DOM ("Sun>=15") and
     * after=false to DOW_LE_DOM ("Sun<=21"). The ...,timeMode variants are
     * CDROID extensions (AOSP carries time modes in constructors only). */
    void setStartRule(int startMonth, int startDay, int startDayOfWeek, int startTime);
    void setStartRule(int startMonth, int startDay, int startTime);
    void setStartRule(int startMonth, int startDay, int startDayOfWeek, int startTime,
                      bool after);
    void setStartRule(int startMonth, int startDay, int startDayOfWeek, int startTime,
                      int timeMode);   // CDROID extension
    void setEndRule(int endMonth, int endDay, int endDayOfWeek, int endTime);
    void setEndRule(int endMonth, int endDay, int endTime);
    void setEndRule(int endMonth, int endDay, int endDayOfWeek, int endTime, bool after);
    void setEndRule(int endMonth, int endDay, int endDayOfWeek, int endTime, int timeMode);

    void setDSTSavings(int millis);
    int getDSTSavings() const override;
    void setRawOffset(int offsetMillis) override;
    int getRawOffset() const override;
    bool useDaylightTime() const override;
    bool observesDaylightTime() override { return useDaylight; }
    int getOffset(int64_t millis) const override;
    /* Rule-level comparison (the base hasSameRules only sees raw+DST). */
    bool hasSameRules(const SimpleTimeZone& other) const;

private:
    /* ojluni:1210-1213. */
    enum { DOM_MODE = 1, DOW_IN_MONTH_MODE = 2, DOW_GE_DOM_MODE = 3, DOW_LE_DOM_MODE = 4 };

    void decodeStartRule();
    void decodeEndRule();
    int64_t getStart(int year) const;
    int64_t getEnd(int year) const;
    static int64_t getTransition(int mode, int year, int month, int dayOfMonth,
            int dayOfWeek, int timeOfDay);

    int rawOffsetMillis;
    int startMonth, startDay, startDayOfWeek, startTime, startTimeMode, startMode;
    int endMonth, endDay, endDayOfWeek, endTime, endTimeMode, endMode;
    int dstSavingsMillis;
    bool useDaylight;
    /* ojluni Cache(year, start, end) — one-year memo of the DST window. */
    mutable int cacheYear = 0;
    mutable int64_t cacheStart = 0, cacheEnd = 0;
    mutable bool cacheValid = false;
};

}//namespace
#endif
