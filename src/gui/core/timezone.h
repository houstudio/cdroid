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
#ifndef __TIMEZONE_H__
#define __TIMEZONE_H__
#include <core/cdroidefs.h>
#include <stdint.h>
#include <string>
#include <vector>

namespace cdroid{

class Locale;

/** Port of java.util.TimeZone (libcore semantics; ICU-backed on Android,
 * here backed by the compiled CDTZ tzdata blob).
 *
 * Data: src/gui/core/tzdata.dat (+ tzdata.be.dat for big-endian targets),
 * generated once by scripts/tzbuilder.py from /usr/share/zoneinfo (rules,
 * transitions, POSIX-derived future rules, TZif abbreviations) plus PyICU
 * (localized display names).  The blob rides the pak as res/raw/tzdata.dat
 * and is loaded by App at bootstrap (setDataResource) with a ./tzdata.dat
 * sidecar fallback; without data only custom GMT zones resolve.
 *
 * Ownership: getTimeZone()/getDefault() return pointers into the process-
 * lifetime registry -- treat them as borrowed, never delete.  setDefault()
 * keeps the pointer (AOSP also just stores a reference). */
class CDROID_PUBLIC_API TimeZone{
public:
    /** java.util.TimeZone constants. */
    enum { SHORT = 0, LONG = 1 };

    virtual ~TimeZone();

    /* ---- queries ------------------------------------------------------- */
    /** Time zone offset from GMT in milliseconds, ignoring DST. */
    virtual int getRawOffset() const = 0;
    /** Amount of DST savings in milliseconds (0 when no DST). */
    virtual int getDSTSavings() const;
    /** True if the instant is in DST (historical states are judged against
     *  the current standard offset; only modern DST has display names). */
    virtual bool inDaylightTime(int64_t millis) const;
    /** True if this zone uses DST "in the future-ish" (AOSP: currently+). */
    virtual bool useDaylightTime() const = 0;
    /** Total offset (raw + DST) at an instant, in milliseconds. */
    virtual int getOffset(int64_t millis) const = 0;
    /** AOSP field-form getOffset: era/year/month(0-11)/day/dayOfWeek/millis.
     *  Implemented with the standard two-pass wall-clock convergence. */
    virtual int getOffset(int era, int year, int month, int day,
                          int dayOfWeek, int millis) const;
    virtual void setRawOffset(int offsetMillis);
    bool hasSameRules(const TimeZone& other) const;

    /* ---- identity ------------------------------------------------------ */
    std::string getID() const;
    void setID(const std::string& id);

    /* ---- display ------------------------------------------------------- */
    std::string getDisplayName(bool daylight, int style, const Locale& locale) const;
    std::string getDisplayName(bool daylight, int style) const;
    std::string getDisplayName() const;               /* LONG, default zone */
    std::string getDisplayName(const Locale& locale) const   /* AOSP: LONG, standard time */
            { return getDisplayName(false, LONG, locale); }
    /* Java 7: the zone observes DST now or in the near future — the base
       contract rides useDaylightTime (java.util.TimeZone's default). */
    virtual bool observesDaylightTime() { return useDaylightTime(); }
    /** Short zone code of the CURRENT state ("CST", "EST") from the TZif
     *  abbreviation pool; empty for custom zones. */
    virtual std::string getShortName(int64_t millis) const;

    /* ---- registry ------------------------------------------------------ */
    /** Never null: unknown ids resolve to the GMT fixed zone (AOSP). */
    static TimeZone* getTimeZone(const std::string& id);
    /** Longest display-name match for `text` at `start`, for 'z' parsing
     *  (AOSP walks TimeZoneNames; this is the data-light equivalent over
     *  the quad table).  Returns null when nothing matches; `consumed`
     *  receives the matched length otherwise. */
    static TimeZone* matchZoneName(const std::string& text, size_t start,
                                   const Locale& locale, size_t* consumed);
    /** Custom fixed zone with id "GMT+08:00" style (AOSP behavior). */
    static TimeZone* getTimeZone(int gmtOffsetMillis);
    static TimeZone* getDefault();
    static void setDefault(TimeZone* zone);
    static bool setDefault(const std::string& id);    /* false if unknown  */
    static std::vector<std::string> getAvailableIDs();
    static std::vector<std::string> getAvailableIDs(int rawOffsetMillis);
    /** Number of zones in the loaded data (0 when no blob). */
    static int countAvailableIDs();

    /* libcore java.util.TimeZone.createGmtOffsetString: "GMT+08:00"/"+0800". */
    static std::string createGmtOffsetString(bool includeGmt,
                                             bool includeMinuteSeparator,
                                             int offsetMillis);

    /** App bootstrap hook: load tzdata from the raw resource (e.g.
     *  internal::R::raw::tzdata) through the Context and install it
     *  (resource layer — delegates to setDataBuffer). */
    static void setDataResource(class Context* context, int resId);

    /** Data layer: install the tzdata blob. The engine decides for itself:
     *  the first feed parses; any later feed keeps the current registry —
     *  re-parsing would drop it under every outstanding TimeZone*, and AOSP
     *  applies tzdata updates after restart anyway. No call-order
     *  assumptions, no dangling borrowers. */
    static void setDataBuffer(const char* data, size_t size);

protected:
    explicit TimeZone(const std::string& id);
    std::string mID;

private:
    /* Feed-state for the resource/data layers' self-determination (see
     * setDataResource/setDataBuffer): the raw resource id already fed, and
     * whether the data layer ever installed a blob. */
    static int gFedResId;
    static bool gFed;
};

}/*endof namespace*/
#endif/*__TIMEZONE_H__*/