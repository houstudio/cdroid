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
/* tzdemo -- console proof for the TimeZone engine (no App/Gui needed;
 * data comes from the ./tzdata.dat sidecar next to the binary).
 *
 * usage: ./tzdemo            -- probes + libc cross-check
 *        ./tzdemo --libc     -- sweep every available id against libc
 */
#include <core/timezone.h>
#include <core/calendar.h>
#include <content/simpledateformat.h>
#include <content/Locale.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
using namespace cdroid;

using cdroid::TimeZone;
using cdroid::Locale;

static cdroid::TimeZone* ny0() { return TimeZone::getTimeZone("America/New_York"); }

static int64_t msOf(int y, int mo, int d, int h = 0, int mi = 0, int s = 0) {
    std::tm t{};
    t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = d;
    t.tm_hour = h; t.tm_min = mi; t.tm_sec = s;
    return static_cast<int64_t>(timegm(&t)) * 1000;
}

static void probe(TimeZone* z, int64_t ms, const char* tag) {
    const int off = z->getOffset(ms);
    std::printf("  %-26s %s  UTC%+7.2f  short=%-5s dst=%d\n",
                tag, z->getID().c_str(), off / 3600000.0,
                z->getShortName(ms).c_str(), z->inDaylightTime(ms) ? 1 : 0);
}

int main(int argc, char** argv) {
    /* ---- Calendar integration (W2: zone-aware field math) ------------ */
    {
        auto cal = cdroid::Calendar::getInstance();
        std::printf("Calendar default: zone=%s\n", cal->getTimeZone().getID().c_str());

        auto nyCal = cdroid::Calendar::getInstance(*ny0());
        nyCal->setTimeInMillis(msOf(2020, 7, 15, 16, 0, 0));  // 12:00 EDT
        std::printf("NY 2020-07-15T16Z: wall %02d:%02d dstOff=%dms (want 12:00 3600000)\n",
                    nyCal->get(cdroid::Calendar::HOUR_OF_DAY),
                    nyCal->get(cdroid::Calendar::MINUTE),
                    nyCal->get(cdroid::Calendar::DST_OFFSET));

        nyCal->setTimeInMillis(msOf(2020, 1, 15, 17, 0, 0));  // 12:00 EST
        std::printf("NY 2020-01-15T17Z: wall %02d:%02d dstOff=%dms (want 12:00 0)\n",
                    nyCal->get(cdroid::Calendar::HOUR_OF_DAY),
                    nyCal->get(cdroid::Calendar::MINUTE),
                    nyCal->get(cdroid::Calendar::DST_OFFSET));

        /* fields -> time round trip across a DST boundary */
        nyCal->clear();
        nyCal->set(2020, 6, 15, 12, 30, 0);                   // wall 12:30 EDT
        const int64_t rt = nyCal->getTimeInMillis();
        nyCal->setTimeInMillis(rt);
        std::printf("NY round trip: %lld == %lld wall %02d:%02d\n",
                    (long long)rt, (long long)msOf(2020, 7, 15, 16, 30, 0),
                    nyCal->get(cdroid::Calendar::HOUR_OF_DAY),
                    nyCal->get(cdroid::Calendar::MINUTE));
    }

    /* ---- 'z' formatting + parse round trip (W3) ------------------------ */
    {
        using cdroid::SimpleDateFormat;
        SimpleDateFormat z1("z", Locale::US);
        SimpleDateFormat z4("zzzz", Locale::US);
        z1.setTimeZone(*ny0()); z4.setTimeZone(*ny0());
        std::printf("z  NY Jul (want EDT):   %s\n", z1.format(msOf(2020, 7, 15, 16)).c_str());
        std::printf("zzzz NY Jul:            %s\n", z4.format(msOf(2020, 7, 15, 16)).c_str());
        std::printf("z  NY Jan (want EST):   %s\n", z1.format(msOf(2020, 1, 15, 17)).c_str());
        std::printf("zzzz NY Jan:            %s\n", z4.format(msOf(2020, 1, 15, 17)).c_str());
        SimpleDateFormat z4zh("zzzz", Locale::CHINESE);
        z4zh.setTimeZone(*cdroid::TimeZone::getTimeZone("Asia/Shanghai"));
        std::printf("zzzz SH zh (want 中国标准时间): %s\n",
                    z4zh.format(msOf(2026, 1, 1)).c_str());

        SimpleDateFormat pf("yyyy-MM-dd HH:mm:ss zzzz", Locale::US);
        const int64_t got = pf.parse("2020-07-15 12:30:00 Eastern Daylight Time");
        std::printf("parse zzzz EDT: %lld (want %lld)\n",
                    (long long)got, (long long)msOf(2020, 7, 15, 16, 30, 0));
    }

    if (TimeZone::countAvailableIDs() == 0)
        std::printf("WARNING: no tzdata loaded (no pak, no ./tzdata.dat sidecar)\n");
    TimeZone* def = TimeZone::getDefault();
    std::printf("default zone: %s  (raw %+.2fh)\n",
                def->getID().c_str(), def->getRawOffset() / 3600000.0);
    std::printf("available ids: %d\n", TimeZone::countAvailableIDs());

    TimeZone* ny = TimeZone::getTimeZone("America/New_York");
    TimeZone* sh = TimeZone::getTimeZone("Asia/Shanghai");
    TimeZone* gmt = TimeZone::getTimeZone("GMT+08:00");
    TimeZone* bogus = TimeZone::getTimeZone("Mars/Olympus_Mons");

    std::printf("America/New_York:\n");
    probe(ny, msOf(2020, 1, 15), "2020-01-15 (EST)");
    probe(ny, msOf(2020, 7, 15), "2020-07-15 (EDT)");
    probe(ny, msOf(1944, 7, 1),  "1944-07-01 (war EWT)");
    probe(ny, msOf(2045, 7, 1),  "2045-07-01 (rule EDT)");
    probe(ny, msOf(2045, 1, 15), "2045-01-15 (rule EST)");
    std::printf("Asia/Shanghai (1986-1991 DST history):\n");
    probe(sh, msOf(1985, 7, 1), "1985-07-01 (+8)");
    probe(sh, msOf(1988, 7, 1), "1988-07-01 (+9 DST)");
    probe(sh, msOf(1992, 7, 1), "1992-07-01 (+8)");
    probe(sh, msOf(2026, 1, 1), "2026-01-01 (+8)");
    std::printf("custom/fallback:\n");
    probe(gmt, 0, "GMT+08:00 custom");
    probe(bogus, 0, "unknown -> GMT");

    /* field-form getOffset (Calendar's entry point), NY July fields */
    const int foff = ny->getOffset(1, 2020, 6, 15, 4, 12 * 3600000 + 30 * 60000);
    std::printf("field getOffset(NY 2020-07-15 12:30 wall) = %+d ms (want -14400000)\n", foff);

    /* display names */
    std::printf("display names:\n");
    std::printf("  NY  en LONG std : %s\n", ny->getDisplayName(false, TimeZone::LONG, Locale::US).c_str());
    std::printf("  NY  en LONG dst : %s\n", ny->getDisplayName(true, TimeZone::LONG, Locale::US).c_str());
    std::printf("  NY  zh LONG std : %s\n", ny->getDisplayName(false, TimeZone::LONG, Locale::CHINESE).c_str());
    std::printf("  SH  zh LONG std : %s\n", sh->getDisplayName(false, TimeZone::LONG, Locale::CHINESE).c_str());
    /* the mother blob's script/region columns (tzbuilder --locales default):
     * zh-TW resolves Hant, zh-CN falls back to the plain zh (Hans) column */
    std::printf("  SH  zh-Hant std : %s\n", sh->getDisplayName(false, TimeZone::LONG, Locale::TRADITIONAL_CHINESE).c_str());
    std::printf("  SH  zh-Hans std : %s\n", sh->getDisplayName(false, TimeZone::LONG, Locale::SIMPLIFIED_CHINESE).c_str());
    std::printf("  SH  ja LONG std : %s\n", sh->getDisplayName(false, TimeZone::LONG, Locale::JAPANESE).c_str());
    std::printf("  SH  ko LONG std : %s\n", sh->getDisplayName(false, TimeZone::LONG, Locale::KOREAN).c_str());
    std::printf("  SH  en SHORT std: %s\n", sh->getDisplayName(false, TimeZone::SHORT, Locale::US).c_str());
    std::printf("  GMT SHORT       : %s\n", gmt->getDisplayName(false, TimeZone::SHORT, Locale::US).c_str());

    /* cross-check against libc: same zone, same instants */
    int checked = 0, mismatched = 0;
    const std::vector<std::string> ids =
        (argc > 1 && !strcmp(argv[1], "--libc")) ? TimeZone::getAvailableIDs()
        : std::vector<std::string>{"America/New_York", "Asia/Shanghai",
                                   "Europe/London", "Europe/Berlin",
                                   "Australia/Sydney", "America/Sao_Paulo",
                                   "Pacific/Auckland", "Africa/Cairo",
                                   "Asia/Tokyo", "Europe/Lisbon"};
    for (const auto& id : ids) {
        TimeZone* z = TimeZone::getTimeZone(id);
        setenv("TZ", id.c_str(), 1);
        tzset();
        for (int year = 1902; year <= 2037; year += 5) {
            for (int day = 15; day <= 360; day += 47) {
                const int64_t t = msOf(year, 1, 1) / 1000 + day * 86400LL + 3600 * 11;
                time_t tt = static_cast<time_t>(t);
                struct tm lt{};
                localtime_r(&tt, &lt);
                const int libcOff = static_cast<int>(lt.tm_gmtoff);
                const int ourOff = z->getOffset(t * 1000) / 1000;
                ++checked;
                if (libcOff != ourOff) {
                    ++mismatched;
                    std::printf("  MISMATCH %s @%lld: ours %+d libc %+d\n",
                                id.c_str(), static_cast<long long>(t),
                                ourOff, libcOff);
                }
            }
        }
    }
    std::printf("libc cross-check: %d probes, %d mismatches\n", checked, mismatched);
    return mismatched == 0 ? 0 : 1;
}
