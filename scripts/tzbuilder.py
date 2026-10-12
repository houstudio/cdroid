#!/usr/bin/env python3
"""tzbuilder.py -- one-shot tzdata generator for CDROID.

Data sources (both universal on Linux dev boxes):
  /usr/share/zoneinfo  (slim TZif, IANA release in tzdata.zi)
      Transitions, offsets, per-state abbreviations (CST/EDT/...), the
      raw offset, and the POSIX TZ footer that encodes the future yearly
      rule (parsed here into SimpleTimeZone-style fields).
  PyICU (pip install PyICU)
      Localized display names (TimeZoneNames metazone LONG forms and
      TimeZone.getDisplayName SHORT/LONG forms).  If PyICU's binding
      misbehaves for a zone the names silently degrade to ICU fallbacks.

Both byte orders are emitted -- tzdata.dat (LE) and tzdata.be.dat (BE) --
so the generator only has to run once per tzdata release; builds pick the
matching variant and never need ICU or zoneinfo again.

Output format ("CDTZ", 56-byte header, byte order marked by the BOM):
  header:  magic[4], u32 BOM (0x04030201 in file byte order),
           version[16] (IANA tzdata version, e.g. "2026c"), u32 flags=4,
           u32 zoneCount, quadCount, localeCount, poolCount, typeCount,
           strtabSize, ruleCount
  string table: NUL-terminated UTF-8, referenced by byte offset
  locale table: localeCount x u32 strIdx (first = display fallback)
  name quads: quadCount x localeCount x 6 u32 string indices, forms in
           order LONG_GENERIC, LONG_STANDARD, LONG_DAYLIGHT,
           SHORT_GENERIC, SHORT_STANDARD, SHORT_DAYLIGHT; empty = absent
           (runtime falls back).  Quads dedupe across zones, recreating
           the metazone grouping without storing metazone ids.
  zones: zoneCount x 32 B, ids sorted:
           u32 idStr, quadIdx, ruleIdx (NO_IDX = none), poolIdx,
           s32 rawOffsetSec, s32 dstSavingsSec, u32 transCount, reserved
  rules: ruleCount x 22 B, yearly (SimpleTimeZone-style) rule for
           instants past the zone's dumped transitions, translated from
           the TZif POSIX footer:
           s32 dstOffsetSec, stdOffsetSec (absolute UTC offsets),
           u8 dstMonth, dstWeek(0=last,1-5=nth), dstDow(1=Sun..7=Sat),
           s32 dstWallSec, u8 stdMonth, stdWeek, stdDow, s32 stdWallSec;
           wall seconds are in the offset in effect BEFORE the switch
           (POSIX TZ convention).  Footers that do not follow the
           common "M" day rule shape are dropped -- those zones hold
           their last dumped offset past the horizon.
  transition pool: poolCount x { s32 tSec, u16 typeIdx }
           tSec = INT32_MIN is the "before the first transition"
           sentinel; transitions before 1902-01-01 fold into it
  type pool: typeCount x { s32 offSec, u32 abbrStr }
           abbr = the TZif state's own abbreviation ("CST", "GMT+8"
           style never appears here; slim data uses real codes)

Usage:
  python3 scripts/tzbuilder.py --out-dir src/gui/core [--locales en,zh,zh-Hant,ja,ko]
"""

import argparse
import datetime
import os
import re
import struct
import sys

try:
    import icu
except ImportError:
    icu = None

INT32_MIN = -0x80000000
INT64_MIN = -0x7FFFFFFFFFFFFFFF
NO_STR = 0xFFFFFFFF
NO_IDX = 0xFFFFFFFF
BOM = 0x04030201

# Times before this cannot live in the s32 pool; the zone's initial state
# must therefore be the state IN EFFECT AT this instant (not the LMT
# before the first transition -- early switches like Tokyo's 1887 LMT
# drop-off would otherwise stick until the first dumped transition).
CUTOFF_SEC = -2145916800            # 1902-01-01T00:00Z
HORIZON_SEC = 2147483000

ZONEINFO_DIR = '/usr/share/zoneinfo'
SKIP_NAMES = {'posix', 'right', 'leapseconds', 'leap-seconds.list',
              'tzdata.zi', 'zone.tab', 'zone1970.tab', 'zonenow.tab',
              'iso3166.tab', 'AUTHENTICITY', 'CHECKSUMS', 'SRC'}


# ------------------------------------------------------------------- TZif

class TzifZone(object):
    __slots__ = ('entries', 'posix', 'raw_offset', 'has_dst')

    def __init__(self, entries, posix, raw_offset, has_dst):
        self.entries = entries       # [(tSec, offSec, isDst, abbr)] sorted
        self.posix = posix           # POSIX TZ footer ('' if none)
        self.raw_offset = raw_offset # seconds, standard offset
        self.has_dst = has_dst       # DST observed in dumped history


def _tzif_header(blob, off):
    if blob[off:off + 4] != b'TZif':
        raise ValueError('bad TZif magic at %d' % off)
    counts = struct.unpack('>6I', blob[off + 20:off + 44])
    return counts, off + 44


def _tzif_block(blob, off, counts, tsize):
    isutcnt, isstdcnt, leapcnt, timecnt, typecnt, charcnt = counts
    tfmt = '>%d%s' % (timecnt, 'q' if tsize == 8 else 'i')
    times = struct.unpack_from(tfmt, blob, off)
    off += struct.calcsize(tfmt)
    idxs = struct.unpack_from('>%dB' % timecnt, blob, off)
    off += timecnt
    types = []
    for _ in range(typecnt):
        utoff, isdst, abbrind = struct.unpack_from('>iBB', blob, off)
        types.append((utoff, bool(isdst), abbrind))
        off += 6
    chars = blob[off:off + charcnt]
    off += charcnt
    off += leapcnt * (tsize + 4) + isstdcnt + isutcnt
    return times, idxs, types, chars, off


def parse_tzif(blob):
    """Parse a TZif blob -> TzifZone (v2 block + POSIX footer when present)."""
    ver = chr(blob[4])
    counts1, off = _tzif_header(blob, 0)
    if ver in ('2', '3', '4'):
        _t1, _i1, _types1, _c1, off = _tzif_block(blob, off, counts1, 4)
        counts2, off = _tzif_header(blob, off)
        times, idxs, types, chars, off = _tzif_block(blob, off, counts2, 8)
        posix = ''
        if off < len(blob) and blob[off:off + 1] == b'\n':
            end = blob.find(b'\n', off + 1)
            posix = blob[off + 1:end].decode('ascii') if end > 0 else ''
    else:
        times, idxs, types, chars, off = _tzif_block(blob, off, counts1, 4)
        posix = ''

    def abbr_at(i):
        a = types[i][2]
        e = chars.find(b'\0', a)
        return chars[a:e if e >= 0 else len(chars)].decode('ascii')

    # Initial state: whatever is in effect AT the s32 cutoff -- the LAST
    # transition strictly before CUTOFF_SEC (there can be several; keeping
    # only the first would stick an 1870s LMT state onto the 1900s).
    init_idx = None
    for t, i in zip(times, idxs):
        if t < CUTOFF_SEC:
            init_idx = i
    if init_idx is None:
        init_idx = next((i for i, t in enumerate(types) if not t[1]), 0)

    entries = [(INT32_MIN, types[init_idx][0], types[init_idx][1],
                abbr_at(init_idx) if types else '')]
    for t, i in zip(times, idxs):
        if t < CUTOFF_SEC or t > HORIZON_SEC:   # outside the s32 pool
            continue
        utoff, isdst, _a = types[i]
        entries.append((int(t), utoff, isdst, abbr_at(i)))
    deduped = [entries[0]]
    for e in entries[1:]:
        if e[1] == deduped[-1][1] and e[3] == deduped[-1][3]:
            continue
        deduped.append(e)

    # Modern standard offset: the newest non-DST type actually used by a
    # transition (the pre-history LMT value must NOT leak here).
    raw_offset = types[init_idx][0]
    for t, i in reversed(list(zip(times, idxs))):
        if types[i][1]:
            continue
        raw_offset = types[i][0]
        break

    # DST in the foreseeable future: footer carries a DST rule, or the
    # dumped tail is inside DST.
    has_dst = ',' in posix
    if not has_dst and deduped:
        has_dst = deduped[-1][2]
    return TzifZone(deduped, posix, raw_offset, has_dst)


# ------------------------------------------------------- POSIX TZ footer

def _posix_offset(tok):
    """POSIX '[+|-]hh[:mm[:ss]]' (positive = WEST of Greenwich) -> seconds
    east of UTC (the negation POSIX requires)."""
    neg = tok.startswith('-')
    if tok[0] in '+-':
        tok = tok[1:]
    parts = tok.split(':')
    h = int(parts[0]); m = int(parts[1]) if len(parts) > 1 else 0
    s = int(parts[2]) if len(parts) > 2 else 0
    west = h * 3600 + m * 60 + s
    return west if neg else -west


def _posix_day(tok):
    """'Mm.w.d' -> (month, week(0=last,1-5), dow(1=Sun..7=Sat)) or None."""
    m = re.match(r'^M(\d{1,2})\.(\d)\.(\d)$', tok)
    if not m:
        return None
    month, week, dow = int(m.group(1)), int(m.group(2)), int(m.group(3)) + 1
    if week >= 5:
        week = 0
    return month, week, dow


def parse_posix_rule(footer):
    """POSIX TZ footer -> (dstOff, stdOff, dstFields, stdFields) or None.

    Fields are (month, week, dow, wallSec); wall seconds are in the
    offset in effect before the switch (POSIX convention)."""
    if not footer or ',' not in footer:
        return None
    head, start, end = footer.rsplit(',', 2)
    names = re.findall(r'<[^>]+>|[A-Za-z]+', head)
    head_wo_names = re.sub(r'<[^>]+>', '', head)
    offs = re.findall(r'[+-]?\d{1,3}(?::\d{2})?(?::\d{2})?', head_wo_names)
    if len(names) < 2 or not offs:
        return None
    std_off = _posix_offset(offs[0])
    if len(offs) > 1:
        dst_off = _posix_offset(offs[1])
    else:
        dst_off = std_off + 3600

    def day_time(tok):
        if '/' in tok:
            d, t = tok.split('/', 1)
            sign = -1 if t.startswith('-') else 1
            t = t.lstrip('+-')
            tp = t.split(':')
            sec = int(tp[0]) * 3600
            if len(tp) > 1:
                sec += int(tp[1]) * 60
            if len(tp) > 2:
                sec += int(tp[2])
            sec *= sign
        else:
            d, sec = tok, 2 * 3600
        return d, sec

    try:
        ds, dst_sec = day_time(start)
        de, std_sec = day_time(end)
        dst_day = _posix_day(ds)
        std_day = _posix_day(de)
    except Exception:
        return None
    if dst_day is None or std_day is None:
        return None
    if not all(-172800 < sec < 2 * 86400 for sec in (dst_sec, std_sec)):
        return None              # exotic time-of-day: drop the rule
    return (dst_off, std_off,
            (dst_day[0], dst_day[1], dst_day[2], dst_sec),
            (std_day[0], std_day[1], std_day[2], std_sec))


# ------------------------------------------------------------- zoneinfo walk

def walk_zoneinfo(root):
    """{zone_id: tzif_bytes}; ids are relative paths, aliases resolved by
    the filesystem (symlinks point at the canonical file)."""
    zones = {}
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames
                       if d not in SKIP_NAMES and not d.startswith('.')]
        for fn in filenames:
            if fn in SKIP_NAMES or fn.startswith('.'):
                continue
            full = os.path.join(dirpath, fn)
            rel = os.path.relpath(full, root)
            if not os.path.isfile(full) or os.path.islink(full):
                if os.path.islink(full):
                    target = os.path.realpath(full)
                    if os.path.isfile(target):
                        with open(target, 'rb') as f:
                            zones[rel] = f.read()
                continue
            with open(full, 'rb') as f:
                head = f.read(4)
                if head != b'TZif':
                    continue
                f.seek(0)
                zones[rel] = f.read()
    return zones


def zoneinfo_version(root):
    try:
        with open(os.path.join(root, 'tzdata.zi'), 'r') as f:
            for line in f:
                if 'version' in line:
                    m = re.search(r'(\d{4}[a-z])', line)
                    if m:
                        return m.group(1)
    except OSError:
        pass
    return 'unknown'


# ------------------------------------------------------------- display names

MZ_GENERIC_LONG, MZ_STANDARD_LONG, MZ_DAYLIGHT_LONG = 1, 2, 4
NAME_SAMPLE_DATE = datetime.datetime(2025, 6, 1)


def quad_for(tn, loc, tzid, has_dst_now):
    """6 display-name forms for one zone+locale ('' = absent)."""
    if icu is None:
        return ('',) * 6
    tz = icu.TimeZone.createTimeZone(tzid)
    lg = ls_ = ld = sd = ''
    mz = tn.getMetaZoneID(tzid, NAME_SAMPLE_DATE)
    if mz:
        lg = tn.getMetaZoneDisplayName(mz, MZ_GENERIC_LONG) or ''
        ls_ = tn.getMetaZoneDisplayName(mz, MZ_STANDARD_LONG) or ''
        ld = tn.getMetaZoneDisplayName(mz, MZ_DAYLIGHT_LONG) or ''
    if not ls_:
        ls_ = tz.getDisplayName(False, icu.TimeZone.LONG, loc)
    ss = tz.getDisplayName(False, icu.TimeZone.SHORT, loc)
    if has_dst_now:
        if not ld:
            ld = tz.getDisplayName(True, icu.TimeZone.LONG, loc)
        sd = tz.getDisplayName(True, icu.TimeZone.SHORT, loc)
    return (lg, ls_, ld, '', ss, sd)


# ------------------------------------------------------------------ writer

class Dat(object):
    def __init__(self):
        self.strings = {}
        self.blob = bytearray()

    def str_idx(self, s):
        if s == '':
            return NO_STR
        if s not in self.strings:
            self.strings[s] = len(self.blob)
            self.blob += s.encode('utf-8') + b'\0'
        return self.strings[s]


def build(out_dir, locales, zoneinfo):
    version = zoneinfo_version(zoneinfo)[:16]
    zones = walk_zoneinfo(zoneinfo)
    if not zones:
        sys.exit('no TZif files under %s' % zoneinfo)

    tn_cache = {}
    if icu is not None:
        for l in locales:
            tn_cache[l] = (icu.TimeZoneNames.createInstance(icu.Locale(l)),
                           icu.Locale(l))
    else:
        print('warning: PyICU missing -- display names degrade to GMT',
              file=sys.stderr)

    ids = sorted(zones.keys())
    dat = Dat()
    pool, pool_index = [], {}
    types, type_index = [], {}
    quads, quad_index = [], {}
    quad_ref = []                     # per quad: reference zone id ('' none)
    rules, rule_index = [], {}
    zone_records = []

    for zid in ids:
        try:
            z = parse_tzif(zones[zid])
        except (ValueError, struct.error):
            continue
        entries = []
        for t, off, isdst, abbr in z.entries:
            key = (off, isdst, abbr)   # isdst rides along for exact
                                       # inDaylightTime at runtime
            if key not in type_index:
                type_index[key] = len(types)
                types.append(key)
            entries.append((t, type_index[key]))
        entries = tuple(entries)
        if entries not in pool_index:
            pool_index[entries] = len(pool)
            pool.extend(entries)

        # modern DST comes from TzifZone (footer rule / dumped tail)
        rule = parse_posix_rule(z.posix)
        has_dst_now = z.has_dst

        qkey = tuple(quad_for(tn_cache[l][0], tn_cache[l][1], zid, has_dst_now)
                     for l in locales) if icu is not None else (('',) * 6,) * len(locales)
        if qkey not in quad_index:
            quad_index[qkey] = len(quads)
            quads.append(qkey)
            # AOSP parses zone names against the metazone's REFERENCE zone
            # (TimeZoneNames.getReferenceZoneID mz "001"): name-sharing
            # zones like America/Cancun (Eastern names, no DST) must not
            # win reverse lookups over America/New_York.
            ref = ''
            if icu is not None:
                mz = tn_cache[locales[0]][0].getMetaZoneID(zid, NAME_SAMPLE_DATE)
                if mz:
                    try:
                        ref = tn_cache[locales[0]][0].getReferenceZoneID(mz, '001') or ''
                    except Exception:
                        ref = ''
            quad_ref.append(ref)

        ridx = NO_IDX
        if rule is not None:
            if rule not in rule_index:
                rule_index[rule] = len(rules)
                rules.append(rule)
            ridx = rule_index[rule]

        if rule is not None and rule[0] != rule[1]:
            dst_save = rule[0] - rule[1]          # Lord Howe: 1800 etc.
        else:
            dst_save = 3600 if has_dst_now else 0
        zone_records.append((dat.str_idx(zid), quad_index[qkey], ridx,
                             pool_index[entries], z.raw_offset,
                             dst_save, len(entries)))

    # per-quad reference zone (AOSP getReferenceZoneID "001"): stored as a
    # string index, NO_STR when the id is not one of our zones
    zone_id_set = set(ids)
    quad_ref_idx = [dat.str_idx(r) if r in zone_id_set else NO_STR
                    for r in quad_ref]
    quad_flat = [dat.str_idx(s) for q in quads for forms in q for s in forms]
    locale_idx = [dat.str_idx(l) for l in locales]
    type_recs = [(off, isdst, dat.str_idx(a)) for off, isdst, a in types]
    strtab = bytes(dat.blob)

    def emit(byte_order, path):
        e = '<' if byte_order == 'little' else '>'
        out = bytearray(struct.pack(
            e + '4sI16sIIIIIIII', b'CDTZ', BOM,
            version.encode("ascii")[:16].ljust(16, b"\0"), 6,
            len(zone_records), len(quads), len(locales), len(pool),
            len(type_recs), len(strtab), len(rules)))
        out += strtab
        out += struct.pack(e + '%dI' % len(locale_idx), *locale_idx)
        out += struct.pack(e + '%dI' % len(quad_flat), *quad_flat)
        for rec in zone_records:
            out += struct.pack(e + 'IIIIiiII', rec[0], rec[1], rec[2],
                               rec[3], rec[4], rec[5], rec[6], 0)
        for dst_off, std_off, dst_f, std_f in rules:
            # iii3Bi3B = 22 B: offsets, signed wall secs, month/week/dow
            out += struct.pack(e + 'iii3Bi3B',
                               dst_off, std_off,
                               dst_f[3], dst_f[0], dst_f[1], dst_f[2],
                               std_f[3], std_f[0], std_f[1], std_f[2])
        for t, ti in pool:
            out += struct.pack(e + 'iH', t, ti)
        for off, isdst, a in type_recs:
            # 12 B: offset, abbreviation, DST flag (+ padding)
            out += struct.pack(e + 'iI4B', off, a, 1 if isdst else 0, 0, 0, 0)
        # flags >= 5: per-quad reference zone (AOSP getReferenceZoneID
        # "001"), as a string index; NO_STR when absent/unknown.
        out += struct.pack(e + '%dI' % len(quad_ref_idx), *quad_ref_idx)
        with open(path, 'wb') as f:
            f.write(out)
        return len(out)

    le = emit('little', os.path.join(out_dir, 'tzdata.dat'))
    be = emit('big', os.path.join(out_dir, 'tzdata.be.dat'))
    print('tzbuilder: IANA %s (%s), locales %s'
          % (version, zoneinfo, locales))
    print('  zones %d (%d unique transition lists), quads %d, rules %d, '
          'pool %d, types %d, strings %d B'
          % (len(zone_records), len(pool_index), len(quads), len(rules),
             len(pool), len(type_recs), len(strtab)))
    print('  %s (LE) %d B' % (os.path.join(out_dir, 'tzdata.dat'), le))
    print('  %s (BE) %d B' % (os.path.join(out_dir, 'tzdata.be.dat'), be))


# ------------------------------------------------------------------ trimmer
# Locale-column trim of an EXISTING blob (pakbuilder's res-filter hook and
# paktrim's offline --locales): the mother tzdata.dat carries the union of
# columns the tree needs; a pak built under a res filter with a locales
# keep-list ships only those columns -- the SAME control parameter that
# trims values-*/ dirs. Pure restructuring: no ICU, no zoneinfo (the
# generator's "builds never need ICU again" contract holds). Endian-
# symmetric: the blob's BOM picks the byte order, so either checked-in
# twin (LE tzdata.dat / BE tzdata.be.dat) trims in place.

def trim_bytes(blob, keep):
    """Rewrite a CDTZ blob (either byte order) keeping only the named
    locale columns (plus column 0, the fallback). The string table and
    every section past the quad table are copied verbatim: all str
    indices outside the locale/quad tables stay valid, and dropped
    columns' strings just go dead in place (a few KB) instead of
    re-indexing every section.
    Returns (new_blob, kept_names, missing) -- missing = requested names
    the blob does not carry (runtime falls back to column 0 for them)."""
    d = bytearray(blob)
    if d[:4] != b'CDTZ':
        sys.exit('trim: not a CDTZ blob')
    bom = struct.unpack_from('<I', d, 4)[0]
    if bom == BOM:
        e = '<'                     # little-endian file
    elif bom == 0x01020304:
        e = '>'                     # big-endian file
    else:
        sys.exit('trim: bad BOM 0x%08x' % bom)
    rd = lambda fmt, off: struct.unpack_from(e + fmt, d, off)
    quad_count, = rd('I', 32)
    locale_count, = rd('I', 36)
    strtab_len, = rd('I', 48)
    strtab = bytes(d[56:56 + strtab_len])

    def str_(idx):
        return strtab[idx:strtab.index(b'\0', idx)].decode('utf-8')

    names = [str_(i) for i in rd('%dI' % locale_count, 56 + strtab_len)]
    keep_set = set(keep)
    kept_idx = [i for i, n in enumerate(names) if i == 0 or n in keep_set]
    missing = [k for k in keep if k not in set(names)]

    quad_off = 56 + strtab_len + 4 * locale_count
    tail_off = quad_off + 4 * quad_count * locale_count * 6
    locale_idx = rd('%dI' % locale_count, 56 + strtab_len)
    quads = rd('%dI' % (quad_count * locale_count * 6), quad_off)

    new_locale_idx = [locale_idx[i] for i in kept_idx]
    new_quads, stride = [], locale_count * 6
    for q in range(quad_count):
        base = q * stride
        for i in kept_idx:
            new_quads.extend(quads[base + i * 6:base + i * 6 + 6])

    out = bytearray(d[:56])
    struct.pack_into(e + 'I', out, 36, len(kept_idx))  # localeCount
    out += strtab
    out += struct.pack(e + '%dI' % len(new_locale_idx), *new_locale_idx)
    out += struct.pack(e + '%dI' % len(new_quads), *new_quads)
    out += bytes(d[tail_off:])
    return bytes(out), [names[i] for i in kept_idx], missing


def trim(src_path, dst_path, keep):
    """Path form of trim_bytes (rewrites dst in place when src == dst)."""
    blob, kept, missing = trim_bytes(open(src_path, 'rb').read(), keep)
    with open(dst_path, 'wb') as f:
        f.write(blob)
    return kept, missing


def columns_for_locales(locales):
    """res-filter locale tags -> tzdata locale-column tags. ONE mapping,
    shared by pakbuilder's build-time trim and paktrim's offline trim
    (one control parameter for values-*/ and tzdata columns alike).
    Mirrors core/timezone.cc localeIndex: it probes 'lang-Script' first,
    then the bare language column. zh's split: Hant for TW/HK/MO or an
    explicit Hant script subtag; every other zh maps to the bare 'zh'
    (Hans) column. Script subtags are honored for any language
    ('zh-Hant' / 'b+zh+Hant' / 'sr-Latn' -> lang-Script); a column the
    mother blob does not carry warns at trim time and the runtime falls
    back."""
    cols = []
    for tag in locales:
        parts = str(tag).replace('_', '-').split('-')
        if parts[0].startswith('b+'):
            parts = parts[0][2:].split('+')
        lang = parts[0].lower()
        if not lang.isalpha() or not 2 <= len(lang) <= 3:
            continue
        script, region = '', ''
        for p in parts[1:]:
            if len(p) == 4 and p[:1].isupper() and p[1:].islower():
                script = p                # Hant / Hans / Latn ...
            else:
                r = p[1:] if p[:1] == 'r' and len(p) == 3 else p
                if len(r) == 2 and r.isalpha() and not region:
                    region = r.upper()
        if lang == 'zh':
            col = 'zh-Hant' if (script == 'Hant'
                                or (not script
                                    and region in ('TW', 'HK', 'MO'))) else 'zh'
        elif script:
            col = lang + '-' + script
        else:
            col = lang
        if col not in cols:
            cols.append(col)
    return cols


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out-dir', default='src/gui/core')
    ap.add_argument('--locales', default='en,zh,zh-Hant,ja,ko',
                    help='comma list of PyICU locales for display names '
                         '(first = runtime fallback). The default is the '
                         'full mother column set -- regenerating with it '
                         'reproduces the checked-in blobs.')
    ap.add_argument('--zoneinfo', default=ZONEINFO_DIR,
                    help='zoneinfo directory with slim TZif files')
    ap.add_argument('--trim', nargs=3, metavar=('IN', 'OUT', 'COLS'),
                    help='trim an existing blob (either byte order) to a '
                         'comma list of locale columns (no ICU needed)')
    args = ap.parse_args()
    if args.trim:
        src, dst, cols = args.trim
        kept, missing = trim(src, dst, [c for c in cols.split(',') if c])
        print('tzbuilder: trimmed to %s%s'
              % (','.join(kept),
                 (' (missing: %s)' % ','.join(missing)) if missing else ''))
        return
    build(args.out_dir, [l for l in args.locales.split(',') if l],
          args.zoneinfo)


if __name__ == '__main__':
    main()
