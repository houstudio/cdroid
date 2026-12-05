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
#include <core/timezone.h>
#include <content/Locale.h>
#include <content/LocaleList.h>
#include <content/asset.h>
#include <core/context.h>
#include <porting/cdlog.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

namespace cdroid{

/* =======================================================================
 * tzdata blob ("CDTZ", see scripts/tzbuilder.py for the format contract):
 *   56-byte header, string table, locale table, name-quad table,
 *   32-byte zone records, 22-byte yearly rules, 6-byte pool entries,
 *   8-byte type entries.  Both byte orders are shipped; the BOM field
 *   says which one this buffer is.
 * ===================================================================== */
namespace {

constexpr uint32_t TZ_BOM_NATIVE = 0x04030201u;

#pragma pack(push, 1)
struct TzHeader {
    char     magic[4];        /* "CDTZ"                              */
    uint32_t bom;             /* 0x04030201 in the FILE byte order   */
    char     version[16];     /* IANA release, e.g. "2026c"          */
    uint32_t flags;
    uint32_t zoneCount, quadCount, localeCount;
    uint32_t poolCount, typeCount, strtabSize, ruleCount;
};
struct TzZoneRec {
    uint32_t idStr, quadIdx, ruleIdx, poolIdx;
    int32_t  rawOffsetSec, dstSavingsSec;
    uint32_t transCount, reserved;
};
struct TzRuleRec {
    int32_t  dstOffsetSec, stdOffsetSec;
    int32_t  dstWallSec, stdWallSec;
    uint8_t  dstMonth, dstWeek, dstDow;
    uint8_t  stdMonth, stdWeek, stdDow;
};
struct TzPoolEntry { int32_t tSec; uint16_t typeIdx; };
struct TzTypeRec   { int32_t offSec; uint32_t abbrStr; uint8_t isdst; };
#pragma pack(pop)

/* ---- days-from-civil (Howard Hinnant's algorithm; epoch 1970-01-01) -- */
int64_t daysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153u * (m + (m > 2 ? -3u : 9u)) + 2u) / 5u + d - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

void civilFromDays(int64_t z, int& y, unsigned& m, unsigned& d) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    const int64_t yy = static_cast<int64_t>(yoe) + era * 400;
    const unsigned doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    const unsigned mp = (5u * doy + 2u) / 153u;
    d = doy - (153u * mp + 2u) / 5u + 1u;
    m = mp + (mp < 10u ? 3u : -9u);
    y = static_cast<int>(yy + (m <= 2u));
}

/* days in month (m is 1-12) */
unsigned daysInMonth(int y, unsigned m) {
    static const unsigned t[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return t[m - 1];
}

/* weekday (1=Sunday..7=Saturday, java.util.Calendar.DAY_OF_WEEK) of a
 * days-from-civil value; 1970-01-01 was a Thursday (=5). */
int weekdayOf(int64_t days) {
    int64_t w = (days + 4) % 7;      /* 0=Sunday */
    return static_cast<int>(w < 0 ? w + 7 : w) + 1;
}

/* UTC instant of a SimpleTimeZone-style rule occurrence:
 * month 1-12, week 0=last else 1-5, dow 1=Sun..7=Sat, wallSec is seconds
 * of day in the "offsetBefore" local wall clock. */
int64_t ruleInstant(int year, unsigned month, unsigned week, int dow,
                    int32_t wallSec, int32_t offsetBeforeSec) {
    const int64_t first = daysFromCivil(year, month, 1);
    const int dowFirst = weekdayOf(first);
    unsigned dom;
    if (week == 0) {                              /* last <dow> of month */
        const unsigned lastDom = daysInMonth(year, month);
        const int dowLast = static_cast<int>((dowFirst + lastDom - 2) % 7) + 1;
        dom = lastDom - static_cast<unsigned>((dowLast - dow + 7) % 7);
    } else {
        dom = 1u + static_cast<unsigned>((dow - dowFirst + 7) % 7)
                 + (week - 1u) * 7u;
    }
    return (first + dom - 1) * 86400 + wallSec - offsetBeforeSec;
}

/* =========================================================================
 * Registry
 * ======================================================================= */
struct ZoneRec {
    uint32_t quadIdx;                 /* NO-quad = 0xFFFFFFFF */
    uint32_t ruleIdx;                 /* NO-rule = 0xFFFFFFFF */
    uint32_t poolIdx, transCount;
    int32_t  rawSec, dstSaveSec;
    const TzPoolEntry* trans;
};

class Registry {
public:
    bool loaded = false;              /* parsed something usable          */
    char version[17] = {0};
    std::vector<char> owned;          /* sidecar file copy, if any        */
    const uint8_t* data = nullptr;
    size_t size = 0;
    std::unordered_map<std::string, size_t> byId;
    std::vector<ZoneRec> zones;       /* parallel to sorted ids           */
    std::vector<std::string> ids;
    std::vector<TzRuleRec> rules;
    std::vector<TzTypeRec> types;
    std::vector<uint32_t> quadTable;  /* quadCount*localeCount*6 str idx  */
    uint32_t strtabSize = 0;          /* bound for str() lookups          */
    std::vector<uint32_t> quadRefStr; /* flags>=5: reference-zone str idx */
    std::vector<size_t> quadRefZone;  /* resolved reference zone index    */
    std::vector<std::string> locales;
    size_t strtabOff = 0;
    const char* strtab = nullptr;

    const char* str(uint32_t idx) const {
        if (idx == 0xFFFFFFFFu || !strtab || idx >= strtabSize) return nullptr;
        return strtab + idx;          /* NUL-terminated by construction   */
    }

    int32_t typeOffset(uint16_t typeIdx) const { return types[typeIdx].offSec; }
    const char* typeAbbr(uint16_t typeIdx) const { return str(types[typeIdx].abbrStr); }
    bool typeIsDst(uint16_t typeIdx) const { return types[typeIdx].isdst != 0; }

    /* quad form indices, see tzbuilder.py */
    enum QuadForm { Q_LONG_GENERIC = 0, Q_LONG_STANDARD, Q_LONG_DAYLIGHT,
                    Q_SHORT_GENERIC, Q_SHORT_STANDARD, Q_SHORT_DAYLIGHT };
    const char* quadName(uint32_t quadIdx, size_t localeIdx, QuadForm form) const {
        if (quadIdx == 0xFFFFFFFFu) return nullptr;
        return str(quadTable[(quadIdx * locales.size() + localeIdx) * 6 + form]);
    }
    size_t localeIndex(const Locale& locale) const {
        /* language+script column first ("zh-Hant"; the spelling tzbuilder's
         * --locales emits): the locale's own script when it carries one,
         * else the likely script by region (zh-TW/zh-HK/zh-MO -> Hant,
         * rest of zh -> Hans). zh-CN resolves "zh-Hans", misses, and takes
         * the plain "zh" (Hans) column below — the pre-script behavior. */
        const std::string lang = locale.getLanguage();
        const std::string script = LocaleList::getLikelyScript(locale);
        if (!lang.empty() && !script.empty()) {
            const std::string langScript = lang + "-" + script;
            for (size_t i = 0; i < locales.size(); ++i)
                if (locales[i] == langScript) return i;
        }
        for (size_t i = 0; i < locales.size(); ++i)
            if (locales[i] == lang) return i;
        return 0;                     /* first locale is the fallback */
    }
};

/* sidecar / buffer loading ---------------------------------------------- */
/* setDataBuffer copies into this owned storage, so the caller's buffer
 * lifetime never matters (unlike i18n's borrowed-pointer SetData). */
std::vector<char> gPending;


void parseBlob(Registry& r, const uint8_t* p, size_t n) {
    auto rd32 = [&p](size_t off) {
        uint32_t v; memcpy(&v, p + off, 4); return v;
    };
    if (n < sizeof(TzHeader) || memcmp(p, "CDTZ", 4) != 0) {
        LOGW("tzdata: bad magic/size (%zu B)", n);
        return;
    }
    const uint32_t bom = rd32(4);
    const bool be = (bom == 0x01020304u);
#if defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && \
    (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
    const bool hostBE = true;
#else
    const bool hostBE = false;
#endif
    if (!be && bom != TZ_BOM_NATIVE) {
        LOGW("tzdata: bad BOM 0x%08x", bom);
        return;
    }
    /* The pool/type sections are consumed through packed structs, which
     * only reads correctly when the file's byte order matches the host
     * (the u16/u32 readers handle swapping; the struct pointers do not). */
    if (be != hostBE) {
        LOGW("tzdata: blob byte order %s does not match host -- refusing",
             be ? "big" : "little");
        return;
    }
    auto u32 = [p, be](size_t off) {
        uint32_t v; memcpy(&v, p + off, 4);
        return be ? __builtin_bswap32(v) : v;
    };
    auto i32 = [u32](size_t off) { return static_cast<int32_t>(u32(off)); };
    auto u16 = [p, be](size_t off) {
        uint16_t v; memcpy(&v, p + off, 2);
        return be ? __builtin_bswap16(v) : v;
    };

    /* header fields at fixed offsets (bypass struct padding concerns) */
    const uint32_t zoneCount  = u32(28), quadCount  = u32(32);
    const uint32_t localeCount= u32(36), poolCount  = u32(40);
    const uint32_t typeCount  = u32(44), strtabSize = u32(48);
    const uint32_t ruleCount  = u32(52);
    /* Reject truncated/corrupt blobs up front: every section must fit in
     * the buffer (56 + strtab + locales + quads*locale*6 + zones*32 +
     * rules*22 + pool*6 + types*8 [+ quadRef*4 when flags >= 5]). */
    const uint64_t need =
        56ull + strtabSize
        + 4ull * localeCount
        + 4ull * quadCount * localeCount * 6
        + 32ull * zoneCount
        + 22ull * ruleCount
        + 6ull * poolCount
        + (u32(24) >= 6 ? 12ull : 8ull) * typeCount;
    if (need > n) {
        LOGW("tzdata: sections (%llu B) exceed buffer (%zu B) -- corrupt blob",
             (unsigned long long)need, n);
        return;
    }
    memcpy(r.version, p + 8, 16);
    r.version[16] = 0;

    size_t off = 56;
    r.strtabOff = off;  r.strtab = reinterpret_cast<const char*>(p + off);
    r.strtabSize = strtabSize;
    off += strtabSize;
    /* locales */
    for (uint32_t i = 0; i < localeCount; ++i, off += 4)
        r.locales.push_back(r.str(u32(off)) ? r.str(u32(off)) : "");
    /* quads */
    r.quadTable.resize(static_cast<size_t>(quadCount) * localeCount * 6);
    for (auto& v : r.quadTable) { v = u32(off); off += 4; }
    /* zones (kept sorted by id as generated) */
    r.zones.resize(zoneCount); r.ids.reserve(zoneCount);
    for (uint32_t i = 0; i < zoneCount; ++i) {
        ZoneRec& z = r.zones[i];
        const uint32_t idStr = u32(off);
        const uint32_t poolIdx = u32(off + 12);
        const int32_t rawSec = i32(off + 16);
        const int32_t dstSave = i32(off + 20);
        const uint32_t transCount = u32(off + 24);
        z.quadIdx = u32(off + 4);
        z.ruleIdx = u32(off + 8);
        z.poolIdx = poolIdx; z.transCount = transCount;
        z.rawSec = rawSec; z.dstSaveSec = dstSave;
        r.ids.emplace_back(r.str(idStr) ? r.str(idStr) : "");
        off += 32;
    }
    /* rules (iii3Bi3B, 22 B: dstOff stdOff dstWall dstM/W/D stdWall stdM/W/D) */
    r.rules.reserve(ruleCount);
    for (uint32_t i = 0; i < ruleCount; ++i, off += 22) {
        TzRuleRec q;
        q.dstOffsetSec = i32(off);  q.stdOffsetSec = i32(off + 4);
        q.dstWallSec   = i32(off + 8);  q.stdWallSec = i32(off + 15);
        q.dstMonth = p[off + 12]; q.dstWeek = p[off + 13]; q.dstDow = p[off + 14];
        q.stdMonth = p[off + 19]; q.stdWeek = p[off + 20]; q.stdDow = p[off + 21];
        r.rules.push_back(q);
    }
    /* pool */
    struct RawEntry { int32_t t; uint16_t type; };
    const size_t poolOff = off;
    off += static_cast<size_t>(poolCount) * 6;
    /* types (flags >= 6: 12 B each, carrying the TZif isdst flag) */
    const uint32_t flagsV = u32(24);
    r.types.reserve(typeCount);
    const size_t typeStride = (flagsV >= 6) ? 12 : 8;
    for (uint32_t i = 0; i < typeCount; ++i, off += typeStride) {
        TzTypeRec t{ i32(off), u32(off + 4),
                     static_cast<uint8_t>(typeStride == 12 ? p[off + 8] : 0) };
        r.types.push_back(t);
    }
    /* flags >= 5: per-quad reference zone (AOSP getReferenceZoneID "001")
     * as string indices, after the type section; resolved below once the
     * id table exists */
    if (flagsV >= 5 && off + static_cast<size_t>(quadCount) * 4 <= n) {
        r.quadRefStr.resize(quadCount);
        for (uint32_t i = 0; i < quadCount; ++i, off += 4)
            r.quadRefStr[i] = u32(off);
    }
    /* stitch zone transition pointers now that sections are known-good;
     * every cross-section index is bounds-checked (corrupt blob guard) */
    for (uint32_t i = 0; i < poolCount; ++i) {
        const uint16_t ti = u16(poolOff + static_cast<size_t>(i) * 6 + 4);
        if (ti >= typeCount) {
            LOGW("tzdata: pool type index out of range -- corrupt blob");
            return;
        }
    }
    for (auto& z : r.zones) {
        const bool ruleOk = (z.ruleIdx == 0xFFFFFFFFu) || (z.ruleIdx < ruleCount);
        const bool poolOk = (z.transCount == 0) ||
                (z.poolIdx < poolCount &&
                 static_cast<uint64_t>(z.poolIdx) + z.transCount <= poolCount);
        const bool quadOk = (z.quadIdx == 0xFFFFFFFFu) || (z.quadIdx < quadCount);
        if (!ruleOk || !poolOk || !quadOk) {
            LOGW("tzdata: zone record out of range -- corrupt blob");
            r.zones.clear(); r.ids.clear(); r.byId.clear();
            return;
        }
        z.trans = reinterpret_cast<const TzPoolEntry*>(
                p + poolOff + static_cast<size_t>(z.poolIdx) * 6);
    }
    for (size_t i = 0; i < r.ids.size(); ++i)
        if (!r.ids[i].empty()) r.byId[r.ids[i]] = i;
    /* resolve the per-quad reference zones (index or byId miss -> none) */
    r.quadRefZone.assign(r.quadRefStr.size(), static_cast<size_t>(-1));
    for (size_t q = 0; q < r.quadRefStr.size(); ++q) {
        const char* rid = r.str(r.quadRefStr[q]);
        if (rid && *rid) {
            auto it = r.byId.find(rid);
            if (it != r.byId.end()) r.quadRefZone[q] = it->second;
        }
    }

    r.data = p; r.size = n; r.loaded = true;
    LOGD("tzdata: %s loaded (%u zones, %u locales, %u rules)",
         r.version, zoneCount, localeCount, ruleCount);
}

void loadInto(Registry& r) {
    if (!gPending.empty()) {
        parseBlob(r, reinterpret_cast<const uint8_t*>(gPending.data()),
                  gPending.size());
        if (r.loaded) return;
    }
    /* sidecar fallback: ./tzdata.dat (mirror of the i18n DataResource path) */
    const int fd = open("./tzdata.dat", O_RDONLY | O_CLOEXEC);
    if (fd >= 0) {
        struct stat st{};
        if (fstat(fd, &st) == 0 && st.st_size > 0) {
            r.owned.resize(static_cast<size_t>(st.st_size));
            ssize_t got = read(fd, r.owned.data(), r.owned.size());
            if (got == static_cast<ssize_t>(r.owned.size()))
                parseBlob(r, reinterpret_cast<const uint8_t*>(r.owned.data()),
                          r.owned.size());
        }
        close(fd);
        if (r.loaded) return;
    }
    LOGW("tzdata: no blob -- only custom GMT zones will resolve");
}

Registry* registry() {
    static Registry* g = [] {
        auto* r = new Registry();
        loadInto(*r);
        return r;
    }();
    return g;
}

/* Lazily-built (name, zoneIdx) list for 'z' parsing, longest name first.
 * One entry per display-name form per locale per distinct quad. */
std::vector<std::pair<std::string, size_t>>& nameIndex() {
    static std::vector<std::pair<std::string, size_t>> g = [] {
        std::vector<std::pair<std::string, size_t>> out;
        Registry* r = registry();
        if (!r->loaded) return out;
        std::unordered_map<std::string, size_t> seen;   /* name -> zone */
        for (size_t zi = 0; zi < r->zones.size(); ++zi) {
            const uint32_t q = r->zones[zi].quadIdx;
            if (q == 0xFFFFFFFFu) continue;
            /* name-sharing zones defer to the quad's reference zone, so
             * e.g. "Eastern Daylight Time" lands on America/New_York, not
             * the DST-less America/Cancun that sorts earlier (AOSP:
             * TimeZoneNames.getReferenceZoneID). */
            size_t owner = zi;
            if (q < r->quadRefZone.size() &&
                r->quadRefZone[q] != static_cast<size_t>(-1))
                owner = r->quadRefZone[q];
            for (size_t li = 0; li < r->locales.size(); ++li) {
                for (int form = 0; form < 6; ++form) {
                    const char* name = r->quadName(
                            q, li, static_cast<Registry::QuadForm>(form));
                    if (!name || !*name) continue;
                    if (seen.emplace(name, owner).second)
                        out.emplace_back(name, owner);
                }
            }
        }
        std::sort(out.begin(), out.end(),
                  [](const auto& a, const auto& b) {
                      return a.first.size() > b.first.size();
                  });
        return out;
    }();
    return g;
}

/* =========================================================================
 * Zone implementations
 * ======================================================================= */
class FixedZone : public TimeZone {
public:
    explicit FixedZone(const std::string& id, int32_t offsetSec)
        : TimeZone(id), mOffsetSec(offsetSec) {}
    int getRawOffset() const override { return mOffsetSec * 1000; }
    bool useDaylightTime() const override { return false; }
    int getOffset(int64_t) const override { return mOffsetSec * 1000; }
    std::string getShortName(int64_t) const override { return std::string(); }
private:
    int32_t mOffsetSec;
};

class ZoneInfo : public TimeZone {
public:
    ZoneInfo(const std::string& id, const ZoneRec& rec, Registry* reg)
        : TimeZone(id), mRec(&rec), mReg(reg) {
        mRule = (rec.ruleIdx != 0xFFFFFFFFu) ? &reg->rules[rec.ruleIdx] : nullptr;
    }

    int getRawOffset() const override { return mRec->rawSec * 1000; }
    int getDSTSavings() const override { return mRec->dstSaveSec * 1000; }
    bool useDaylightTime() const override { return mRec->dstSaveSec != 0; }

    int getOffset(int64_t millis) const override {
        bool dst = false;
        return offsetSecAt(floorDiv(millis, 1000), &dst) * 1000;
    }
    bool inDaylightTime(int64_t millis) const override {
        bool dst = false;
        offsetSecAt(floorDiv(millis, 1000), &dst);
        return dst;
    }
    std::string getShortName(int64_t millis) const override {
        const int64_t sec = floorDiv(millis, 1000);
        /* past the dumped horizon the rule decides DST-ness; abbreviations
         * come from the zone's own dumped states of the matching kind */
        if (mRule && mRec->transCount) {
            const TzPoolEntry* last = mRec->trans + mRec->transCount - 1;
            if (sec >= last->tSec) {
                bool dst = false;
                ruleOffsetSecAt(sec, &dst);
                for (int64_t k = static_cast<int64_t>(mRec->transCount) - 1; k >= 0; --k) {
                    const uint16_t ti = mRec->trans[k].typeIdx;
                    if (mReg->typeIsDst(ti) == dst) {
                        if (const char* a = mReg->typeAbbr(ti)) return a;
                    }
                }
            }
        }
        const TzPoolEntry* e = entryAt(sec);
        const char* a = e ? mReg->typeAbbr(e->typeIdx) : nullptr;
        return a ? std::string(a) : std::string();
    }

    /* offset of the state in effect at `sec` (seconds, UTC); when `isDst`
     * is non-null it receives the state's DST guess (offset differs from
     * the zone's standard offset -- good enough for display decisions). */
    int32_t offsetSecAt(int64_t sec, bool* isDst) const {
        /* past the dumped horizon the yearly rule takes over */
        if (mRule && mRec->transCount) {
            const TzPoolEntry* last = mRec->trans + mRec->transCount - 1;
            if (sec >= last->tSec)
                return ruleOffsetSecAt(sec, isDst);
        }
        const TzPoolEntry* e = entryAt(sec);
        if (isDst) *isDst = mReg->typeIsDst(e->typeIdx);
        return mReg->typeOffset(e->typeIdx);
    }

    uint32_t quadIdx() const { return mRec->quadIdx; }
    Registry* registry() const { return mReg; }

private:
    static int64_t floorDiv(int64_t a, int64_t b) {
        int64_t q = a / b, r = a % b;
        return (r != 0 && ((r < 0) != (b < 0))) ? q - 1 : q;
    }

    /* last pool entry with t <= sec; nullptr means "past the dumped
     * horizon" (rule territory) -- entry[0] is the INT32_MIN sentinel, so
     * pre-history never misses. */
    const TzPoolEntry* entryAt(int64_t sec) const {
        const TzPoolEntry* lo = mRec->trans;
        const TzPoolEntry* hi = mRec->trans + mRec->transCount;
        if (lo == hi || sec < lo->tSec) return lo;    /* defensive */
        while (hi - lo > 1) {
            const TzPoolEntry* mid = lo + (hi - lo) / 2;
            if (mid->tSec <= sec) lo = mid; else hi = mid;
        }
        return (lo->tSec <= sec) ? lo : nullptr;
    }

    /* yearly-rule evaluation for instants past the last dumped transition */
    int32_t ruleOffsetSecAt(int64_t sec, bool* isDst) const {
        if (!mRule) {
            if (isDst) *isDst = false;
            const TzPoolEntry* last = mRec->trans + mRec->transCount - 1;
            return mReg->typeOffset(last->typeIdx);   /* hold the last */
        }
        int y, unusedY; unsigned m, d;
        civilFromDays(floorDiv(sec + mRule->stdOffsetSec, 86400), y, m, d);
        (void)unusedY;
        bool dst = false;
        for (int yy = y - 1; yy <= y + 1; ++yy) {
            const int64_t dstStart = ruleInstant(yy, mRule->dstMonth,
                                                 mRule->dstWeek, mRule->dstDow,
                                                 mRule->dstWallSec,
                                                 mRule->stdOffsetSec);
            const int64_t stdStart = ruleInstant(yy, mRule->stdMonth,
                                                 mRule->stdWeek, mRule->stdDow,
                                                 mRule->stdWallSec,
                                                 mRule->dstOffsetSec);
            if (dstStart < stdStart) {        /* northern-style year */
                if (sec >= dstStart && sec < stdStart) { dst = true; break; }
            } else {                          /* southern-style year */
                if (sec < stdStart || sec >= dstStart) { dst = true; break; }
            }
        }
        if (isDst) *isDst = dst;
        return dst ? mRule->dstOffsetSec : mRule->stdOffsetSec;
    }

    const ZoneRec* mRec;
    Registry* mReg;
    const TzRuleRec* mRule = nullptr;
};

/* custom "GMT+08:00"-style fixed zones, created on demand */
std::unordered_map<std::string, std::unique_ptr<ZoneInfo>>& zoneCache() {
    static std::unordered_map<std::string, std::unique_ptr<ZoneInfo>> g;
    return g;
}
std::unordered_map<int, std::unique_ptr<FixedZone>>& customCache() {
    static std::unordered_map<int, std::unique_ptr<FixedZone>> g;
    return g;
}

TimeZone* gDefault = nullptr;

/* Custom GMT ids: "GMT+8", "GMT-8", "GMT+08:00", "GMT+0530" (libcore
 * accepts the colon-less 4-digit form too) -> seconds east, INT32_MIN on
 * anything else. */
int32_t parseGmtId(const std::string& id) {
    if (id.compare(0, 3, "GMT") != 0) return INT32_MIN;
    const std::string rest = id.substr(3);
    if (rest.size() < 2 || (rest[0] != '+' && rest[0] != '-')) return INT32_MIN;
    const std::string digits = rest.substr(1);
    int h = 0, m = 0;
    if (digits.find(':') != std::string::npos) {
        if (sscanf(rest.c_str(), "%*c%d:%d", &h, &m) < 1) return INT32_MIN;
    } else {
        if (digits.empty() || digits.size() == 3 || digits.size() > 4)
            return INT32_MIN;              /* 1, 2 or 4 digits only */
        h = atoi(digits.substr(0, 2).c_str());
        if (digits.size() == 4) m = atoi(digits.substr(2).c_str());
    }
    const int32_t sec = h * 3600 + m * 60;
    return rest[0] == '+' ? sec : -sec;
}

} // anonymous namespace

/* =========================================================================
 * TimeZone public API
 * ======================================================================= */
TimeZone::TimeZone(const std::string& id) : mID(id) {}
TimeZone::~TimeZone() = default;

std::string TimeZone::getID() const { return mID; }
void TimeZone::setID(const std::string& id) { mID = id; }

int TimeZone::getDSTSavings() const { return useDaylightTime() ? 3600000 : 0; }

void TimeZone::setRawOffset(int offsetMillis) { (void)offsetMillis; }

int TimeZone::getOffset(int era, int year, int month, int day,
                        int dayOfWeek, int millis) const {
    /* AOSP field-form getOffset. wallMs is the wall clock placed on the
     * UTC axis; the candidate instant is wall - offset (libcore ZoneInfo
     * probes civilMillis - rawOffset), NOT wall + offset -- probing with
     * the wrong sign stalls on the stale offset through the DST-morning
     * window of every western zone. */
    (void)era; (void)dayOfWeek;
    const int64_t wallMs = daysFromCivil(year, month + 1, day) * 86400000LL + millis;
    int guess = getRawOffset();
    for (int i = 0; i < 2; ++i) {
        const int off = getOffset(wallMs - guess);
        if (off == guess) break;
        guess = off;
    }
    return guess;
}

bool TimeZone::hasSameRules(const TimeZone& other) const {
    return getRawOffset() == other.getRawOffset() &&
           useDaylightTime() == other.useDaylightTime();
}

std::string TimeZone::getDisplayName(bool daylight, int style,
                                     const Locale& locale) const {
    const ZoneInfo* zi = dynamic_cast<const ZoneInfo*>(this);
    if (zi && zi->quadIdx() != 0xFFFFFFFFu) {
        Registry* reg = zi->registry();
        const size_t li = reg->localeIndex(locale);
        const Registry::QuadForm form = daylight
            ? (style == LONG ? Registry::Q_LONG_DAYLIGHT : Registry::Q_SHORT_DAYLIGHT)
            : (style == LONG ? Registry::Q_LONG_STANDARD : Registry::Q_SHORT_STANDARD);
        if (const char* name = reg->quadName(zi->quadIdx(), li, form))
            if (*name) return name;
        /* generic long makes a decent standard fallback (CLDR has it
         * whenever the specific form is missing) */
        if (!daylight && style == LONG) {
            if (const char* g = reg->quadName(zi->quadIdx(), li, Registry::Q_LONG_GENERIC))
                if (*g) return g;
        }
    }
    /* libcore fallback: the custom GMT offset ID spelling */
    const int off = daylight ? getRawOffset() + getDSTSavings() : getRawOffset();
    return createGmtOffsetString(true, style == LONG, off);
}

std::string TimeZone::getDisplayName(bool daylight, int style) const {
    return getDisplayName(daylight, style, Locale::getDefault());
}

std::string TimeZone::getDisplayName() const {
    return getDisplayName(false, LONG, Locale::getDefault());
}

std::string TimeZone::createGmtOffsetString(bool includeGmt,
                                            bool includeMinuteSeparator,
                                            int offsetMillis) {
    int offsetMinutes = offsetMillis / 60000;
    char sign = '+';
    if (offsetMinutes < 0) { sign = '-'; offsetMinutes = -offsetMinutes; }
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%c%02d", sign, offsetMinutes / 60);
    std::string out;
    if (includeGmt) out += "GMT";
    out += buf;
    if (includeMinuteSeparator) out += ':';
    std::snprintf(buf, sizeof(buf), "%02d", offsetMinutes % 60);
    out += buf;
    return out;
}

TimeZone* TimeZone::getTimeZone(const std::string& id) {
    Registry* reg = registry();
    if (reg->loaded) {
        auto it = reg->byId.find(id);
        if (it != reg->byId.end()) {
            auto& cache = zoneCache();
            auto zit = cache.find(id);
            if (zit == cache.end())
                zit = cache.emplace(id, std::make_unique<ZoneInfo>(
                        id, reg->zones[it->second], reg)).first;
            return zit->second.get();
        }
        const int32_t gmt = parseGmtId(id);          /* "GMT+08:00" */
        if (gmt != INT32_MIN) {
            auto& cc = customCache();
            auto cit = cc.find(gmt);
            if (cit == cc.end())
                cit = cc.emplace(gmt, std::make_unique<FixedZone>(id, gmt)).first;
            return cit->second.get();
        }
    }
    /* AOSP: unknown ids give GMT (never null). */
    return getTimeZone(0);
}

TimeZone* TimeZone::getTimeZone(int gmtOffsetMillis) {
    auto& cc = customCache();
    const int key = gmtOffsetMillis / 1000;
    auto cit = cc.find(key);
    if (cit == cc.end())
        cit = cc.emplace(key, std::make_unique<FixedZone>(
                createGmtOffsetString(true, true, gmtOffsetMillis), key)).first;
    return cit->second.get();
}

TimeZone* TimeZone::matchZoneName(const std::string& text, size_t start,
                                  const Locale& locale, size_t* consumed) {
    auto& idx = nameIndex();
    for (const auto& e : idx) {
        const std::string& name = e.first;
        if (name.size() <= text.size() - start &&
            text.compare(start, name.size(), name) == 0) {
            if (consumed) *consumed = name.size();
            Registry* reg = registry();
            return getTimeZone(reg->ids[e.second]);
        }
    }
    return nullptr;
}

TimeZone* TimeZone::getDefault() {
    if (gDefault) return gDefault;
    /* TZ env ("Asia/Shanghai" or ":/usr/share/zoneinfo/...") then
     * /etc/localtime, mirroring libc and AOSP's resolve order. */
    std::string id;
    if (const char* tz = getenv("TZ")) {
        std::string v = tz;
        if (!v.empty() && v[0] == ':') v.erase(0, 1);
        const size_t zi = v.find("zoneinfo/");
        if (zi != std::string::npos) v = v.substr(zi + 9);
        if (!v.empty()) id = v;
    }
    if (id.empty()) {
        char buf[512];
        const ssize_t n = readlink("/etc/localtime", buf, sizeof(buf) - 1);
        if (n > 0) {
            buf[n] = 0;
            const std::string v(buf);
            const size_t zi = v.find("zoneinfo/");
            if (zi != std::string::npos) id = v.substr(zi + 9);
        }
    }
    if (!id.empty() && registry()->byId.count(id)) {
        gDefault = getTimeZone(id);
        return gDefault;
    }
    gDefault = getTimeZone(0);      /* GMT */
    return gDefault;
}

void TimeZone::setDefault(TimeZone* zone) { gDefault = zone; }

bool TimeZone::setDefault(const std::string& id) {
    Registry* reg = registry();
    if (!reg->byId.count(id)) return false;
    gDefault = getTimeZone(id);
    return true;
}

std::vector<std::string> TimeZone::getAvailableIDs() {
    Registry* reg = registry();
    return reg->loaded ? reg->ids : std::vector<std::string>{};
}

std::vector<std::string> TimeZone::getAvailableIDs(int rawOffsetMillis) {
    std::vector<std::string> out;
    Registry* reg = registry();
    const int32_t want = rawOffsetMillis / 1000;
    for (size_t i = 0; i < reg->zones.size(); ++i)
        if (reg->zones[i].rawSec == want) out.push_back(reg->ids[i]);
    return out;
}

int TimeZone::countAvailableIDs() {
    return static_cast<int>(registry()->zones.size());
}

int TimeZone::gFedResId = 0;
bool TimeZone::gFed = false;

void TimeZone::setDataBuffer(const char* data, size_t size) {
    /* own copy: the registry borrows OUR storage, so the caller may free
     * its buffer (e.g. the Asset) the moment this returns.  The engine
     * decides by itself whether the feed means anything:
     *  - first feed: install + parse;
     *  - same blob again (Android-host activity recreate re-running App
     *    bootstrap in-process): no-op;
     *  - a DIFFERENT blob while zones are live: NOT re-parsed.  Re-parsing
     *    would drop the zone caches and the registry under every
     *    outstanding TimeZone*; AOSP instead applies tzdata updates after
     *    process restart, so the current zones stay for this process. */
    if (!data || !size) return;
    if (gFed) {
        LOGW("tzdata: data after first use — keeping the current zone "
             "registry and all outstanding TimeZone* (AOSP applies tzdata "
             "updates after restart)");
        return;
    }
    gPending.assign(data, data + size);
    gFed = true;
    Registry* r = registry();
    /* A pre-App TimeZone touch may have created the (empty) registry
     * singleton before any data existed; now that data is pending, parse. */
    if (!r->loaded) loadInto(*r);
}

void TimeZone::setDataResource(Context* context, int resId) {
    if (context == nullptr) return;
    if (resId != 0 && gFedResId == resId) return;   // same resource: no-op
    Asset* asset = context->openRawResource(resId);
    if (asset == nullptr) {
        LOGW("tzdata raw resource 0x%08x not found — falling back to the "
             "./tzdata.dat sidecar", resId);
        return;
    }
    LOGD("tzdata raw resource 0x%08x: %lld bytes", resId,
         (long long)asset->getLength());
    setDataBuffer(static_cast<const char*>(asset->getBuffer(false)),
                  static_cast<size_t>(asset->getLength()));
    delete asset;   // caller-owned; setDataBuffer took its own copy
    gFedResId = resId;
}

bool TimeZone::inDaylightTime(int64_t millis) const {
    return getOffset(millis) != getRawOffset();
}

std::string TimeZone::getShortName(int64_t millis) const {
    (void)millis;
    return std::string();
}

}/*endof namespace*/
