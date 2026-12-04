#!/usr/bin/env python3
"""paktrim: trim an already-built pak's resources WITHOUT the build tree.

Takes cdroid.pak / widgetex.pak / <app>.pak (aapt2-produced) and drops
resource configs the deployment does not need, rewriting resources.arsc so
the runtime never sees them:

  --locales      zh-rCN,zh-rTW,en   two-level keep-list (exact tag, or a
                                    language-only entry covers its regions),
                                    same semantics as pakbuilder's filter.
                                    The DEFAULT config (no locale) always
                                    survives — it is the fallback.
  --densities    hdpi               config.density keep-list (0/unspecified
                                    always survives).
  --orientations port               drop the other orientation's config
                                    chunks of every type.
  --strip-orphans                   also delete res/ files the trimmed arsc
                                    no longer references (the file-size win;
                                    without it only the arsc shrinks).
  --dry-run                         report what would be dropped, write nothing.

Resource IDs are never renumbered: trimming removes whole ResTable TYPE
chunks (one config of one type) and compacts string pools by ORDER
PRESERVATION (kept strings keep their relative order, every reference is
remapped old->new). Framework ids (0x01/0x02/0x7f) stay pinned.

Usage: paktrim.py <in.pak> -o <out.pak> [--locales ...] [--densities ...]
                   [--orientations ...] [--strip-orphans] [--dry-run]
"""
import argparse
import io
import os
import struct
import sys
import zipfile

RES_STRING_POOL = 0x0001
RES_TABLE = 0x0002
RES_TABLE_PACKAGE = 0x0200
RES_TABLE_TYPE = 0x0201
RES_TABLE_TYPE_SPEC = 0x0202

SORTED_FLAG = 1 << 0
UTF8_FLAG = 1 << 8
COMPLEX_ENTRY = 0x0001
DATA_STRING = 0x03


def die(msg):
    sys.exit("paktrim: " + msg)


# --------------------------------------------------------------------------
# String pool: parse header, reassemble keeping a subset BY ORDER (no decode)
# --------------------------------------------------------------------------
class StringPool:
    def __init__(self, buf, off):
        (self.type, hsz, self.size, self.count, self.style_count, self.flags,
         self.strings_start, self.styles_start) = struct.unpack_from('<HHIIIIII', buf, off)
        if self.type != RES_STRING_POOL:
            die("not a string pool at %d (type 0x%x)" % (off, self.type))
        self.off = off
        self.data = buf
        self.hsz = hsz
        self.offsets = list(struct.unpack_from('<%dI' % self.count, buf, off + hsz))
        self.abs = off + self.strings_start
        # AOSP layout: [hdr][str offsets][STYLE offsets][str data][style data]
        # — the style-offsets array (one per styled string, styled ones sorted
        # to the front) sits right after the string-offsets array; its values
        # are relative to stylesStart, like string offsets to stringsStart.
        self.style_offsets = []
        if self.style_count:
            so = off + hsz + 4 * self.count
            self.style_offsets = list(struct.unpack_from('<%dI' % self.style_count,
                                                         buf, so))
            self.style_abs = off + self.styles_start

    def style_spans(self, i):
        """[(name_string_index, first, last), ...] for styled string i."""
        out = []
        p = self.style_abs + self.style_offsets[i]
        while True:
            name, first, last = struct.unpack_from('<III', self.data, p)
            if name == 0xFFFFFFFF:
                break
            out.append((name, first, last))
            p += 12
        return out

    def raw_bytes(self, index):
        """Raw stored bytes of string[index]: [utf16len][utf8len]data\\0 —
        the offsets array points AT the length prefix, so the slice starts
        there and runs through the terminator."""
        p0 = self.abs + self.offsets[index]
        p = p0
        b = self.data
        # u8 length: one byte, or two if the high bit is set (little-endian)
        n = b[p]
        if n & 0x80:
            n = ((n & 0x7F) << 8) | b[p + 1]
            p += 2
            # UTF-8 pools carry the BYTE length first, then the CHAR count
            m = b[p]
            if m & 0x80:
                m = ((m & 0x7F) << 8) | b[p + 1]
                p += 2
            else:
                p += 1
            n = m  # byte length follows; use it for the slice size
        else:
            p += 1
            if self.flags & UTF8_FLAG:
                m = b[p]
                if m & 0x80:
                    m = ((m & 0x7F) << 8) | b[p + 1]
                    p += 2
                else:
                    p += 1
                n = m
        # n = data byte count; +1 terminator (UTF-16: byte count incl. BOM
        # pairs; slices stay exact because we copy raw).
        end = p + n
        if self.flags & UTF8_FLAG:
            end += 1          # 0x00
        else:
            end += 2          # 0x0000
        return self.data[p0:end]

    def rebuild(self, keep):
        """Emit (new pool bytes, old->new index map) keeping strings in
        ORDER. Styles ride along: a kept styled string keeps its span list
        with span-name indexes remapped (the caller must have kept those
        names alive too — see collect_with_styles)."""
        mapping = {}
        out = bytearray()
        offsets = []
        style_out = bytearray()
        style_offsets = []
        for old in range(self.count):
            if old not in keep:
                continue
            raw = self.raw_bytes(old)
            offsets.append(len(out))
            out += raw
            new_idx = len(offsets) - 1
            mapping[old] = new_idx
            if old < self.style_count and self.style_offsets[old] != 0xFFFFFFFF:
                blob = bytearray()
                for name, first, last in self.style_spans(old):
                    blob += struct.pack('<III', mapping.get(name, 0), first, last)
                # AOSP ResStringPool_span::END: the FULL span (all three
                # fields 0xFFFFFFFF) — the original pools end with exactly
                # this 12-byte sentinel (verified on aapt2's own output).
                blob += struct.pack('<III', 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF)
                style_offsets.append(len(style_out))
                style_out += blob
            elif len(style_offsets) < self.style_count and False:
                pass
        # AOSP file order: [hdr][str offsets][style offsets][str data][style
        # data]; both offsets arrays lead their data, and both parsers (ours
        # and aapt2's) index them at headerSize and headerSize+4*stringCount.
        n_styles = len(style_offsets)
        str_pad = -len(out) % 4                 # AOSP pads string data to 4
        str_data_start = 28 + 4 * len(offsets) + 4 * n_styles
        styles_data_start = str_data_start + len(out) + str_pad if n_styles else 0
        header = struct.pack('<HHIIIIII', RES_STRING_POOL, 28,
                             0,  # size patched below
                             len(offsets), n_styles, self.flags,
                             str_data_start, styles_data_start)
        blob = bytearray(header)
        blob += struct.pack('<%dI' % len(offsets), *offsets) if offsets else b''
        if n_styles:
            blob += struct.pack('<%dI' % n_styles, *style_offsets)
        blob += out
        blob += b'\x00' * str_pad
        if n_styles:
            blob += style_out
        blob += b'\x00' * (-len(blob) % 4)     # and the whole pool to 4
        struct.pack_into('<I', blob, 4, len(blob))
        return bytes(blob), mapping

    def collect_with_styles(self, base_keep):
        """Expand a keep-set with span-name strings (and their spans'
        names, to a fixpoint) so a rebuilt pool never dangles a style."""
        keep = set(base_keep)
        while True:
            grew = False
            for old in list(keep):
                if old < self.style_count and self.style_offsets[old] != 0xFFFFFFFF:
                    for name, _, _ in self.style_spans(old):
                        if name != 0xFFFFFFFF and name not in keep:
                            keep.add(name)
                            grew = True
            if not grew:
                return keep


# --------------------------------------------------------------------------
# ResTable_config (locale/density/orientation read + keep rules)
# --------------------------------------------------------------------------
class Config:
    def __init__(self, buf, off):
        self.size = struct.unpack_from('<I', buf, off)[0]
        self.lang = buf[off + 8:off + 10].decode('ascii', 'replace')
        self.country = buf[off + 10:off + 12].decode('ascii', 'replace')
        # density: after imsi(4)+locale(4)+screenLayout(1)+colorMode(1 in v4.1
        # layout it sits in screenSize) — the fixed pre-v4 prefix is
        # 28 bytes: size4 imsi4 locale4 screenLayout1 inputFlags1
        # inputType1 version1 screenSize4 screenConfig: orientation1
        # touchscreen1 density2 ... so orientation @+13, density @+14.
        self.orientation = buf[off + 13] if self.size >= 14 else 0
        self.density = struct.unpack_from('<H', buf, off + 14)[0] if self.size >= 16 else 0

    def locale_tag(self):
        l = self.lang.strip('\x00')
        c = self.country.strip('\x00')
        return (l + ('-r' + c if c else '')) if l else ''

    def keep(self, rules):
        # default config (no qualifier on this axis) always survives
        tag = self.locale_tag()
        if tag:
            lang = tag.split('-')[0]
            ok = (tag in rules['locales_exact'] or lang in rules['locales_lang'])
            if not ok:
                return False
        if rules['densities'] and self.density:
            if self.density not in rules['densities']:
                return False
        if rules['orientations'] is not None and self.orientation:
            # 1=port 2=land (AOSP); the list keeps ONE of them
            if self.orientation not in rules['orientations']:
                return False
        return True


def norm_locale(tag):
    t = tag.strip().replace('_', '-')
    parts = t.split('-')
    if len(parts) == 2 and len(parts[1]) == 2:
        parts[1] = 'r' + parts[1].upper()
    return '-'.join(parts)


def parse_rules(args):
    rules = {'locales_exact': set(), 'locales_lang': set(),
             'densities': set(), 'orientations': None}
    if args.locales:
        for t in args.locales.split(','):
            n = norm_locale(t)
            if '-' in n:
                rules['locales_exact'].add(n)
            else:
                rules['locales_lang'].add(n)
    if args.densities:
        names = {'ldpi': 120, 'mdpi': 160, 'hdpi': 240, 'xhdpi': 320,
                 'xxhdpi': 480, 'xxxhdpi': 640}
        for t in args.densities.split(','):
            rules['densities'].add(names.get(t.strip().lower(), t.strip())
                                   if not t.strip().isdigit() else int(t))
    if args.orientations:
        o = args.orientations.strip().lower()
        rules['orientations'] = {1} if o == 'port' else (
            {2} if o == 'land' else die("orientations: port|land"))
    return rules


# --------------------------------------------------------------------------
# Entry walk: collect used global-pool indexes inside a TYPE chunk
# --------------------------------------------------------------------------
def entry_string_refs(buf, chunk_off, hdr, cfg=None):
    """Yield global string-pool indexes referenced by this chunk's values
    (Res_value dataType==STRING). Returns (refs set, entry key list)."""
    refs = set()
    _, hsz, _, _, _, _, ecnt, entries_start = hdr
    # offsets array sits AFTER the config (header(20) + ResTable_config)
    offs_pos = chunk_off + 20 + cfg.size
    base = chunk_off + entries_start
    offsets = struct.unpack_from('<%dI' % ecnt, buf, offs_pos)
    for i in range(ecnt):
        if offsets[i] == 0xFFFFFFFF:   # no entry in this config
            continue
        p = base + offsets[i]
        esize, eflags, _key = struct.unpack_from('<HHI', buf, p)
        p += 8
        if eflags & COMPLEX_ENTRY:
            # ResTable_map_entry: entry(8) + parent(4) + count(4) + maps[]
            count = struct.unpack_from('<I', buf, p + 4)[0]
            p += 8
            for _ in range(count):
                p += 4                        # name ResTable_ref (an id, not pool)
                dsize, res0, dtype, data = struct.unpack_from('<HBBI', buf, p)
                if dtype == DATA_STRING:
                    refs.add(data)
                p += 8
        else:
            dsize, res0, dtype, data = struct.unpack_from('<HBBI', buf, p)
            if dtype == DATA_STRING:
                refs.add(data)
    return refs


# --------------------------------------------------------------------------
# arsc rewrite
# --------------------------------------------------------------------------
def rewrite_arsc(arsc, rules, dry):
    t = struct.unpack_from('<HHII', arsc, 0)
    if t[0] != RES_TABLE:
        die("not a resources.arsc (type 0x%x)" % t[0])
    table_size = t[2]
    pool_off = t[1]
    pool = StringPool(arsc, pool_off)
    pkg_off = pool_off + pool.size
    ptype, phsz, psz, pid, res0, res1 = struct.unpack_from('<HHIBBH', arsc, pkg_off)
    if ptype != RES_TABLE_PACKAGE:
        die("expected package chunk, got 0x%x" % ptype)
    type_strings, last_pub_type, key_strings, last_pub_key = \
        struct.unpack_from('<IIII', arsc, pkg_off + 268)
    # package-local pools sit at fixed offsets — parse them (kept whole)
    tpool = StringPool(arsc, pkg_off + type_strings)
    kpool = StringPool(arsc, pkg_off + key_strings)

    # walk inner chunks
    ioff = pkg_off + phsz
    end = pkg_off + psz
    chunks = []
    dropped = {}
    while ioff < end:
        ct, chsz, csz = struct.unpack_from('<HHI', arsc, ioff)
        if csz == 0:
            die("zero-size inner chunk at %d" % ioff)
        if ct == RES_TABLE_TYPE:
            hdr = struct.unpack_from('<HHIBBHII', arsc, ioff)
            cfg = Config(arsc, ioff + 20)
            keepit = cfg.keep(rules)
            chunks.append(['type', ioff, csz, hdr, cfg, keepit])
            key = 'locale:' + (cfg.locale_tag() or 'default')
            dropped[key] = dropped.get(key, 0) + (0 if keepit else 1)
        else:
            chunks.append(['other', ioff, csz, None, None, True])
        ioff += csz

    # Last-variant protection (aapt2 --preferred-density's safety): a resource
    # whose ONLY configs all fail the density rule must not lose its last
    # entry — rescue one chunk containing each otherwise-doomed entry.
    if rules['densities']:
        entry_chunks = {}   # (typeid, entryIdx) -> [chunk indexes]
        for ci, c in enumerate(chunks):
            if c[0] != 'type':
                continue
            hdr, cfg = c[3], c[4]
            _, _, _, _, _, _, ecnt, _ = hdr
            offs_pos = c[1] + 20 + cfg.size
            offs = struct.unpack_from('<%dI' % ecnt, arsc, offs_pos)
            for i, o in enumerate(offs):
                if o != 0xFFFFFFFF:
                    entry_chunks.setdefault((hdr[3], i), []).append(ci)
        rescued = 0
        for ents in entry_chunks.values():
            if not any(chunks[ci][5] for ci in ents):
                chunks[ents[-1]][5] = True    # keep one variant (last wins)
                rescued += 1
        if rescued:
            print("density trim: rescued the last variant of %d resource(s)"
                  " (their only config was an unkept density)" % rescued)

    # used global-pool strings across KEPT chunks (+ type/key pool refs are
    # package-local, untouched)
    used = set()
    for kind, off, sz, hdr, cfg, keepit in chunks:
        if kind == 'type' and keepit:
            used |= entry_string_refs(arsc, off, hdr, cfg)

    if dry:
        kept_types = sum(1 for c in chunks if c[0] == 'type')
        drop_types = sum(1 for c in chunks if c[0] == 'type' and not c[5])
        print("type chunks: %d total, %d dropped" % (kept_types, drop_types))
        for k, v in sorted(dropped.items()):
            if v:
                print("  drop %-24s x%d" % (k, v))
        print("global pool: %d strings, %d referenced by kept data (%.0f%%)"
              % (pool.count, len(used), 100.0 * len(used) / max(1, pool.count)))
        return None, None

    # rebuild the global pool compacted to `used` (+ span names kept alive)
    new_pool, mapping = pool.rebuild(pool.collect_with_styles(used))

    # rewrite kept TYPE chunks: remap STRING value indexes
    out_chunks = []
    for kind, off, sz, hdr, cfg, keepit in chunks:
        if not keepit:
            continue
        if kind != 'type':
            out_chunks.append(arsc[off:off + sz])
            continue
        blob = bytearray(arsc[off:off + sz])
        _, hsz, _, _, _, _, ecnt, entries_start = hdr
        offs_pos = 20 + cfg.size       # relative to chunk start
        base = entries_start           # relative to chunk start
        offsets = struct.unpack_from('<%dI' % ecnt, blob, offs_pos)
        for i in range(ecnt):
            if offsets[i] == 0xFFFFFFFF:
                continue
            p = base + offsets[i]
            esize, eflags, _k = struct.unpack_from('<HHI', blob, p)
            p += 8
            if eflags & COMPLEX_ENTRY:
                count = struct.unpack_from('<I', blob, p + 4)[0]
                p += 8
                for _ in range(count):
                    p += 4
                    dsize, res0, dtype, data = struct.unpack_from('<HBBI', blob, p)
                    if dtype == DATA_STRING:
                        struct.pack_into('<I', blob, p + 4, mapping[data])
                    p += 8
            else:
                dsize, res0, dtype, data = struct.unpack_from('<HBBI', blob, p)
                if dtype == DATA_STRING:
                    struct.pack_into('<I', blob, p + 4, mapping[data])
        out_chunks.append(bytes(blob))

    # package header: sizes shift (pools + chunks follow the fixed header)
    body = bytearray()
    body += arsc[pkg_off + type_strings:pkg_off + type_strings + tpool.size]
    body += arsc[pkg_off + key_strings:pkg_off + key_strings + kpool.size]
    for c in out_chunks:   # 'other' chunks (type specs) + kept type chunks
        body += c
    pkgname = arsc[pkg_off + 12:pkg_off + 12 + 256]
    new_phdr = struct.pack('<HHIBBH', RES_TABLE_PACKAGE, phsz,
                           phsz + len(body), pid, 0, 0)
    new_phdr += pkgname
    new_phdr += struct.pack('<IIII', 0, last_pub_type, 0, last_pub_key)
    # typeStrings/keyStrings now sit right after the header
    tpos = phsz
    kpos = tpos + tpool.size
    new_phdr = new_phdr[:268] + struct.pack('<IIII', tpos, last_pub_type,
                                            kpos, last_pub_key)
    # the package header is a FIXED headerSize (288 here: 8 + name[256] +
    # 4*u32 + alignment) — pad to it so the pools land where the offsets say
    new_phdr += b'\x00' * (phsz - len(new_phdr))
    pkg = new_phdr + bytes(body)

    tbl = struct.pack('<HHII', RES_TABLE, 12, 12 + len(new_pool) + len(pkg), 1)
    return tbl + new_pool + pkg, mapping


def main():
    ap = argparse.ArgumentParser(add_help=True, description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('pak')
    ap.add_argument('-o', '--out')
    ap.add_argument('--locales')
    ap.add_argument('--densities')
    ap.add_argument('--orientations')
    ap.add_argument('--strip-orphans', action='store_true')
    ap.add_argument('--dry-run', action='store_true')
    args = ap.parse_args()
    if not args.dry_run and not args.out:
        die("need -o <out.pak> (or --dry-run)")
    if not (args.locales or args.densities or args.orientations):
        die("nothing to trim: give --locales/--densities/--orientations")
    rules = parse_rules(args)

    zin = zipfile.ZipFile(args.pak)
    arsc = zin.read('resources.arsc')
    before = len(arsc)
    new_arsc, _ = rewrite_arsc(arsc, rules, args.dry_run)
    if args.dry_run:
        return
    after = len(new_arsc)
    print("resources.arsc: %d -> %d bytes (%.0f%%)"
          % (before, after, 100.0 * after / before))

    # referenced-file set for --strip-orphans (paths live in the global pool)
    refs = set()
    if args.strip_orphans:
        # re-walk the NEW arsc: every kept STRING is a candidate path; the
        # file-valued types reference pool strings like "res/drawable/x.png"
        # (values that don't look like res paths simply don't match files).
        # Cheap and exact: list the zip, keep entries whose name is a kept
        # pool string OR is not referenced-format at all (manifest etc.).
        # rebuild keep-set by re-referencing (mapping already applied): walk
        # entries again on the new blob via the same rewrite pass internals
        used = set()
        t = struct.unpack_from('<HHII', new_arsc, 0)
        pool_off = t[1]
        pool2 = StringPool(new_arsc, pool_off)
        pkg_off = pool_off + pool2.size
        _, phsz, psz, _, _, _ = struct.unpack_from('<HHIBBH', new_arsc, pkg_off)
        ioff = pkg_off + phsz
        while ioff < pkg_off + psz:
            ct, chsz, csz = struct.unpack_from('<HHI', new_arsc, ioff)
            if ct == RES_TABLE_TYPE:
                hdr = struct.unpack_from('<HHIBBHII', new_arsc, ioff)
                used |= entry_string_refs(new_arsc, ioff, hdr,
                                          Config(new_arsc, ioff + 20))
            ioff += csz
        def decode(idx):
            raw = pool2.raw_bytes(idx)
            if pool2.flags & UTF8_FLAG:
                # skip [utf16len][utf8len] varint prefixes (1 or 2 bytes each)
                q = 0
                for _ in range(2):
                    if raw[q] & 0x80:
                        q += 2
                    else:
                        q += 1
                return raw[q:].rstrip(b'\x00').decode('utf-8', 'replace')
            q = 0
            for _ in range(2):
                v = raw[q] | (raw[q + 1] << 8)
                q += 2 if v >= 0x8000 else 2
            return raw[q:].rstrip(b'\x00\x00').decode('utf-16-le', 'replace')
        refs = {decode(i) for i in used}

    zbuf = io.BytesIO()
    zout = zipfile.ZipFile(zbuf, 'w', zipfile.ZIP_DEFLATED)
    # --locales also trims the tzdata locale columns — the SAME control
    # parameter the build-time res filter uses (shared mapping + trimmer
    # from tzbuilder), so offline and build-time answer identically.
    import tzbuilder
    tz_cols = tzbuilder.columns_for_locales(args.locales.split(',')) \
        if args.locales else None
    for item in zin.infolist():
        data = zin.read(item.filename)
        if item.filename == 'resources.arsc':
            data = new_arsc
        elif tz_cols is not None \
                and item.filename in ('res/raw/tzdata.dat', 'raw/tzdata.dat'):
            data, kept, missing = tzbuilder.trim_bytes(data, tz_cols)
            if missing:
                print("tzdata: no column for %s (runtime falls back to %s)"
                      % (','.join(missing), kept[0]))
            print("tzdata: locale columns -> %s" % ','.join(kept))
        elif args.strip_orphans and item.filename.startswith('res/'):
            if item.filename not in refs:
                continue
        zout.writestr(item, data)
    zout.close()
    with open(args.out, 'wb') as f:
        f.write(zbuf.getvalue())
    print("pak: %s -> %s (%d -> %d bytes)"
          % (args.pak, args.out, os.path.getsize(args.pak), os.path.getsize(args.out)))


if __name__ == '__main__':
    main()
