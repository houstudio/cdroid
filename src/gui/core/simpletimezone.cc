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
#include <core/simpletimezone.h>
#include <core/calendar.h>
#include <core/gregoriancalendar.h>
#include <stdexcept>

namespace cdroid{

static constexpr int MILLIS_PER_HOUR = 60 * 60 * 1000;
static constexpr int MILLIS_PER_DAY  = 24 * MILLIS_PER_HOUR;
/* ojluni staticMonthLength — days per month, non-leap February. */
static const int STATIC_MONTH_LENGTH[12] = {31,28,31,30,31,30,31,31,30,31,30,31};

SimpleTimeZone::SimpleTimeZone(int rawOffset, const std::string& id)
    : TimeZone(id), rawOffsetMillis(rawOffset),
      startMonth(0), startDay(0), startDayOfWeek(0), startTime(0),
      startTimeMode(WALL_TIME), startMode(DOM_MODE),
      endMonth(0), endDay(0), endDayOfWeek(0), endTime(0),
      endTimeMode(WALL_TIME), endMode(DOM_MODE),
      dstSavingsMillis(MILLIS_PER_HOUR), useDaylight(false)
{
    // ojluni: the 2-arg constructor defaults the DST savings to one hour
    // ("Constructs a SimpleTimeZone ... daylight saving time of one hour").
}

SimpleTimeZone::SimpleTimeZone(int rawOffset, const std::string& id,
        int startMonth, int startDay, int startDayOfWeek, int startTime,
        int endMonth, int endDay, int endDayOfWeek, int endTime)
    : SimpleTimeZone(rawOffset, id, startMonth, startDay, startDayOfWeek, startTime,
            WALL_TIME, endMonth, endDay, endDayOfWeek, endTime, WALL_TIME,
            MILLIS_PER_HOUR)
{
}

SimpleTimeZone::SimpleTimeZone(int rawOffset, const std::string& id,
        int startMonth, int startDay, int startDayOfWeek, int startTime, int startTimeMode,
        int endMonth, int endDay, int endDayOfWeek, int endTime, int endTimeMode,
        int dstSavings)
    : TimeZone(id), rawOffsetMillis(rawOffset),
      startMonth(startMonth), startDay(startDay), startDayOfWeek(startDayOfWeek),
      startTime(startTime), startTimeMode(startTimeMode), startMode(DOM_MODE),
      endMonth(endMonth), endDay(endDay), endDayOfWeek(endDayOfWeek),
      endTime(endTime), endTimeMode(endTimeMode), endMode(DOM_MODE),
      dstSavingsMillis(dstSavings), useDaylight(false)
{
    decodeStartRule();
    decodeEndRule();
}

/* ---- rules (ojluni:386-540) ----------------------------------------------- */

void SimpleTimeZone::setStartRule(int startMonth, int startDay, int startDayOfWeek, int startTime) {
    this->startMonth = startMonth;
    this->startDay = startDay;
    this->startDayOfWeek = startDayOfWeek;
    this->startTime = startTime;
    startTimeMode = WALL_TIME;
    decodeStartRule();
    cacheValid = false;
}

void SimpleTimeZone::setStartRule(int startMonth, int startDay, int startTime) {
    setStartRule(startMonth, startDay, 0, startTime);
}

void SimpleTimeZone::setStartRule(int startMonth, int startDay, int startDayOfWeek,
        int startTime, bool after) {
    /* ojluni:436 — after=true is DOW_GE_DOM ("Sun>=15"), after=false is
     * DOW_LE_DOM ("Sun<=21"), through the negative-day/dayOfWeek encoding
     * decodeStartRule understands (mirrors setEndRule's boolean variant). */
    setStartRule(startMonth, after ? startDay : -startDay, -startDayOfWeek, startTime);
}

void SimpleTimeZone::setStartRule(int startMonth, int startDay, int startDayOfWeek,
        int startTime, int timeMode) {
    this->startMonth = startMonth;
    this->startDay = startDay;
    this->startDayOfWeek = startDayOfWeek;
    this->startTime = startTime;
    startTimeMode = timeMode;
    decodeStartRule();
    cacheValid = false;
}

void SimpleTimeZone::setEndRule(int endMonth, int endDay, int endDayOfWeek, int endTime) {
    this->endMonth = endMonth;
    this->endDay = endDay;
    this->endDayOfWeek = endDayOfWeek;
    this->endTime = endTime;
    endTimeMode = WALL_TIME;
    decodeEndRule();
    cacheValid = false;
}

void SimpleTimeZone::setEndRule(int endMonth, int endDay, int endTime) {
    setEndRule(endMonth, endDay, 0, endTime);
}

void SimpleTimeZone::setEndRule(int endMonth, int endDay, int endDayOfWeek, int endTime, bool after) {
    /* ojluni:519 — the boolean variant: after=true is DOW_GE_DOM ("Sun>=15"),
     * after=false is DOW_LE_DOM ("Sun<=21"), both expressed through the
     * negative-dayOfWeek encoding decodeEndRule understands. */
    setEndRule(endMonth, after ? endDay : -endDay, after ? -endDayOfWeek : -endDayOfWeek, endTime);
}

void SimpleTimeZone::setEndRule(int endMonth, int endDay, int endDayOfWeek, int endTime, int timeMode) {
    this->endMonth = endMonth;
    this->endDay = endDay;
    this->endDayOfWeek = endDayOfWeek;
    this->endTime = endTime;
    endTimeMode = timeMode;
    decodeEndRule();
    cacheValid = false;
}

void SimpleTimeZone::decodeStartRule() {
    useDaylight = (startDay != 0) && (endDay != 0);
    if (startDay == 0) return;
    if (startMonth < 0 || startMonth > 11) {
        throw std::invalid_argument("Illegal start month " + std::to_string(startMonth));
    }
    if (startTime < 0 || startTime > MILLIS_PER_DAY) {
        throw std::invalid_argument("Illegal start time " + std::to_string(startTime));
    }
    if (startDayOfWeek == 0) {
        startMode = DOM_MODE;
    } else {
        if (startDayOfWeek > 0) {
            startMode = DOW_IN_MONTH_MODE;
        } else {
            startDayOfWeek = -startDayOfWeek;
            if (startDay > 0) {
                startMode = DOW_GE_DOM_MODE;
            } else {
                startDay = -startDay;
                startMode = DOW_LE_DOM_MODE;
            }
        }
        if (startDayOfWeek > 7) {
            throw std::invalid_argument("Illegal start day of week " + std::to_string(startDayOfWeek));
        }
    }
    if (startMode == DOW_IN_MONTH_MODE) {
        if (startDay < -5 || startDay > 5) {
            throw std::invalid_argument("Illegal start day of week in month " + std::to_string(startDay));
        }
    } else if (startDay < 1 || startDay > STATIC_MONTH_LENGTH[startMonth]) {
        throw std::invalid_argument("Illegal start day " + std::to_string(startDay));
    }
}

void SimpleTimeZone::decodeEndRule() {
    useDaylight = (startDay != 0) && (endDay != 0);
    if (endDay == 0) return;
    if (endMonth < 0 || endMonth > 11) {
        throw std::invalid_argument("Illegal end month " + std::to_string(endMonth));
    }
    if (endTime < 0 || endTime > MILLIS_PER_DAY) {
        throw std::invalid_argument("Illegal end time " + std::to_string(endTime));
    }
    if (endDayOfWeek == 0) {
        endMode = DOM_MODE;
    } else {
        if (endDayOfWeek > 0) {
            endMode = DOW_IN_MONTH_MODE;
        } else {
            endDayOfWeek = -endDayOfWeek;
            if (endDay > 0) {
                endMode = DOW_GE_DOM_MODE;
            } else {
                endDay = -endDay;
                endMode = DOW_LE_DOM_MODE;
            }
        }
        if (endDayOfWeek > 7) {
            throw std::invalid_argument("Illegal end day of week " + std::to_string(endDayOfWeek));
        }
    }
    if (endMode == DOW_IN_MONTH_MODE) {
        if (endDay < -5 || endDay > 5) {
            throw std::invalid_argument("Illegal end day of week in month " + std::to_string(endDay));
        }
    } else if (endDay < 1 || endDay > STATIC_MONTH_LENGTH[endMonth]) {
        throw std::invalid_argument("Illegal end day " + std::to_string(endDay));
    }
}

/* ---- transitions (ojluni getTransition:703) -------------------------------- */

int64_t SimpleTimeZone::getTransition(int mode, int year, int month, int dayOfMonth,
        int dayOfWeek, int timeOfDay) {
    /* Date math through the Calendar engine in UTC: resolve the rule's
     * calendar day, then add the (already zone-adjusted) time of day. The
     * 6-arg set zeroes the clock fields — the instance carries "now"'s
     * time-of-day otherwise, shifting the transition. */
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->set(year, month, 1, 0, 0, 0);
    switch (mode) {
        case DOM_MODE:
            cal->set(Calendar::DAY_OF_MONTH, dayOfMonth);
            break;
        case DOW_IN_MONTH_MODE: {
            if (dayOfMonth < 0) {
                /* "lastSun": end of month, back off to the day of week. */
                cal->set(Calendar::DAY_OF_MONTH, cal->getActualMaximum(Calendar::DAY_OF_MONTH));
                while (cal->get(Calendar::DAY_OF_WEEK) != dayOfWeek) {
                    cal->add(Calendar::DAY_OF_MONTH, -1);
                }
                cal->add(Calendar::DAY_OF_MONTH, 7 * (dayOfMonth + 1));
            } else {
                /* "2ndSun": first occurrence, then n-1 weeks. */
                while (cal->get(Calendar::DAY_OF_WEEK) != dayOfWeek) {
                    cal->add(Calendar::DAY_OF_MONTH, 1);
                }
                cal->add(Calendar::DAY_OF_MONTH, 7 * (dayOfMonth - 1));
            }
            break;
        }
        case DOW_GE_DOM_MODE:
            cal->set(Calendar::DAY_OF_MONTH, dayOfMonth);
            while (cal->get(Calendar::DAY_OF_WEEK) != dayOfWeek) {
                cal->add(Calendar::DAY_OF_MONTH, 1);
            }
            break;
        case DOW_LE_DOM_MODE:
            cal->set(Calendar::DAY_OF_MONTH, dayOfMonth);
            while (cal->get(Calendar::DAY_OF_WEEK) != dayOfWeek) {
                cal->add(Calendar::DAY_OF_MONTH, -1);
            }
            break;
    }
    return cal->getTimeInMillis() + timeOfDay;
}

int64_t SimpleTimeZone::getStart(int year) const{
    int time = startTime;
    if (startTimeMode != UTC_TIME) time -= rawOffsetMillis;
    return getTransition(startMode, year, startMonth, startDay, startDayOfWeek, time);
}

int64_t SimpleTimeZone::getEnd(int year) const{
    int time = endTime;
    if (endTimeMode != UTC_TIME) time -= rawOffsetMillis;
    if (endTimeMode == WALL_TIME) time -= dstSavingsMillis;
    return getTransition(endMode, year, endMonth, endDay, endDayOfWeek, time);
}

/* ---- offsets (ojluni getOffset core:672) ----------------------------------- */

int SimpleTimeZone::getOffset(int64_t time) const{
    if (!useDaylight) return rawOffsetMillis;

    /* The rule year comes from local STANDARD time (ojluni getOffsets:562 —
     * cal.getCalendarDate(date + rawOffset)): between UTC-new-year and
     * local-new-year the two pick different years. */
    auto cal = Calendar::getInstance(*TimeZone::getTimeZone("UTC"));
    cal->setTimeInMillis(time + rawOffsetMillis);
    const int year = cal->get(Calendar::YEAR);

    int64_t start = getStart(year);
    int64_t end = getEnd(year);
    int offset = rawOffsetMillis;
    if (start <= end) {
        if (time >= start && time < end) offset += dstSavingsMillis;
        cacheYear = year; cacheStart = start; cacheEnd = end; cacheValid = true;
    } else {
        /* Southern-hemisphere wrap: the DST window crosses the year boundary. */
        if (time < end) {
            start = getStart(year - 1);
            if (time >= start) offset += dstSavingsMillis;
        } else if (time >= start) {
            end = getEnd(year + 1);
            if (time < end) offset += dstSavingsMillis;
        }
    }
    return offset;
}

/* ---- the rest -------------------------------------------------------------- */

void SimpleTimeZone::setDSTSavings(int millis) {
    dstSavingsMillis = millis;
}

int SimpleTimeZone::getDSTSavings() const {
    return dstSavingsMillis;
}

void SimpleTimeZone::setRawOffset(int offsetMillis) {
    rawOffsetMillis = offsetMillis;
    cacheValid = false;
}

int SimpleTimeZone::getRawOffset() const {
    return rawOffsetMillis;
}

bool SimpleTimeZone::useDaylightTime() const {
    return useDaylight;
}

bool SimpleTimeZone::hasSameRules(const SimpleTimeZone& other) const {
    return rawOffsetMillis == other.rawOffsetMillis
            && useDaylight == other.useDaylight
            && dstSavingsMillis == other.dstSavingsMillis
            && startMonth == other.startMonth && startDay == other.startDay
            && startDayOfWeek == other.startDayOfWeek && startTime == other.startTime
            && startTimeMode == other.startTimeMode
            && endMonth == other.endMonth && endDay == other.endDay
            && endDayOfWeek == other.endDayOfWeek && endTime == other.endTime
            && endTimeMode == other.endTimeMode;
}

}//namespace
