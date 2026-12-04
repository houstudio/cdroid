#!/usr/bin/env python3
"""gen_styleable.py — generate a C++ styleable header from an attrs.xml.

Parses <declare-styleable> blocks, resolves each attr's resource ID, and emits
the fw_attr::* (attr ID constants) + styleable::* (index enums + IDS[] arrays)
used by CDROID's obtainStyledAttributesTyped / TypedArray path.

ID resolution:
  * framework (android:) attrs   -> looked up in --fw-ids (framework_attrids.txt,
    itself generated from the SDK framework public.xml by gen_framework_attrids.sh)
  * widgetEx attrs              -> looked up in each component's res/values/
    public.xml (stable 0x02 ids, androidx per-component structure)

The fw_attr constants are SELF-CONTAINED per styleable: each styleable's
fw_attr namespace holds its own attrs (shared attrs like gravity are duplicated
across namespaces — harmless constexpr). Widget code references only the
styleable::* index enums (by name), never fw_attr:: directly, so this is safe.

A --name-map file maps attrs.xml declare-styleable names to output C++ names
(e.g. LinearLayout_Layout -> LinearLayoutLayout); absent entries are identity.
"""
import argparse
import os
import re
import sys
import xml.etree.ElementTree as ET

CUSTOM_ID_BASE = 0x02010000


def load_id_map(path):
    """Load a '0xID NAME' (or 'NAME 0xID') file -> {name: int_id}."""
    m = {}
    if not path or not os.path.exists(path):
        return m
    with open(path) as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            # accept "0xID NAME" or "NAME 0xID"
            tok = line.split()
            if len(tok) != 2:
                continue
            if tok[0].startswith('0x'):
                idv, name = tok[0], tok[1]
            else:
                name, idv = tok[0], tok[1]
            m[name] = int(idv, 16)
    return m


def load_public_xml_ids(path):
    """Load <public type="attr" name="X" id="0xID"/> entries from a res/values/
    public.xml -> {name: int_id}. Each widgetEx component owns such a file
    (src/gui/widgetEx/<comp>/res/values/public.xml); it is the source of truth
    for that component's stable 0x02 attr ids (androidx per-component structure)."""
    import re as _re
    m = {}
    if not path or not os.path.exists(path):
        return m
    try:
        txt = open(path, encoding="utf-8").read()
    except Exception:
        return m
    for name, idv in _re.findall(r'<public\s+[^>]*type="attr"[^>]*name="([^"]+)"[^>]*id="(0x[0-9a-fA-F]+)"', txt):
        m[name] = int(idv, 16)
    # also accept name/id in either order
    for name, idv in _re.findall(r'<public\s+[^>]*name="([^"]+)"[^>]*type="attr"[^>]*id="(0x[0-9a-fA-F]+)"', txt):
        m[name] = int(idv, 16)
    return m



def load_public_xml_typed_pins(path):
    """Load non-attr <public type="T" .../> pins (same sibling public.xml files;
    typed pins there are the constants widget code references by id, e.g.
    style/Widget.Design.TabLayout -> 0x02090007,
    layout/ws_overlay_confirmation -> 0x02080000).
    Returns {type: [(name, int_id), ...]}."""
    pins = {}
    if not os.path.isfile(path):
        return pins
    txt = open(path, encoding='utf-8').read()
    for m in re.finditer(r'<public\s+[^>]*/>', txt):
        tag = m.group(0)
        tp = re.search(r'type="([A-Za-z0-9_]+)"', tag)
        if not tp or tp.group(1) == 'attr':
            continue
        nm = re.search(r'name="([^"]+)"', tag)
        idv = re.search(r'id="(0x[0-9a-fA-F]+)"', tag)
        if nm and idv:
            pins.setdefault(tp.group(1), []).append((nm.group(1), int(idv.group(1), 16)))
    return pins


def load_name_map(path):
    """Load a 'attrsname outname' file -> {attrsname: outname}."""
    m = {}
    if not path or not os.path.exists(path):
        return m
    with open(path) as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            tok = line.split()
            if len(tok) == 2:
                m[tok[0]] = tok[1]
    return m


def load_include_file(path):
    """Load an include file -> [styleable name, ...] (one per line; '#' lines
    and blank lines ignored)."""
    names = []
    if not path or not os.path.exists(path):
        return names
    with open(path) as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            names.append(line)
    return names



def parse_attrs_xml(path):
    """Return ({declare-styleable name: [attr names in order]}, [standalone attr names]).

    Attr names have any 'android:' namespace prefix stripped (framework ref).
    <enum>/<flag> children are skipped — only direct <attr> children count.

    Standalone attrs are top-level <attr> elements OUTSIDE any
    declare-styleable (androidx pattern for library style attrs, e.g.
    <attr name="recyclerViewStyle" format="reference"/>): unqualified AND
    carrying a format= (a declaration, not a framework reference). They get
    R::attr::* constants (style attrs are referenced individually, never
    through a styleable array).
    """
    out = {}
    standalone = []
    tree = ET.parse(path)
    root = tree.getroot()
    for a in root.findall('attr'):
        an = a.get('name')
        if an and ':' not in an and a.get('format'):
            standalone.append(an)
    for ds in root.findall('declare-styleable'):
        name = ds.get('name')
        if not name:
            continue
        attrs = []
        for a in ds.findall('attr'):
            an = a.get('name')
            # Keep 'android:'-qualified names qualified: an EXPLICIT framework
            # reference must resolve through the framework table even when a
            # same-named widgetEx attr exists (e.g. android:defaultValue is the
            # framework 0x010101ed, not the navigation lib's 0x0201012d). Local
            # (unqualified) names stay unqualified.
            if an:
                attrs.append(an)
        out[name] = attrs
    return out, standalone


def resolve_id(attr_name, fw_ids, custom_ids, custom_next, auto_custom):
    # Explicit 'android:' qualification pins the lookup to the framework table
    # (see parse_attrs_xml) — bypasses the widgetEx custom_ids precedence.
    fw_only = attr_name.startswith('android:')
    if fw_only:
        attr_name = attr_name.split(':', 1)[1]
        if attr_name in fw_ids:
            return fw_ids[attr_name], False, custom_next
        if auto_custom:
            cid = custom_next
            return cid, True, custom_next + 1
        return None, False, custom_next
    """Return (id_int|None, custom_assigned_bool, new_custom_next).

    None => skip this attr (e.g. framework placeholder '__removed*' attrs that
    have no resource id) — only happens when auto_custom is False (framework
    mode). When auto_custom is True (custom-ids given), unknown attrs are
    assigned a new custom id rather than skipped."""
    # widgetEx-declared attrs (in custom_ids, sourced from per-component public.xml)
    # take precedence over same-named framework attrs — e.g. targetId/duration/
    # layoutManager are declared by widgetEx and must resolve to the 0x02 id the
    # runtime widgetex.apk carries, not the framework id.
    if attr_name in custom_ids:
        return custom_ids[attr_name], False, custom_next
    if attr_name in fw_ids:
        return fw_ids[attr_name], False, custom_next
    if auto_custom:
        cid = custom_next
        return cid, True, custom_next + 1
    return None, False, custom_next  # framework placeholder/unknown — skip


def cident(name):
    """attr/styleable name -> C++ identifier (illegal chars -> _)."""
    return re.sub(r'[^0-9A-Za-z_]', '_', name)


def wrap_items(items, width=88):
    """Join `items` into comma-separated line strings, wrapping so each line's
    item text stays <= `width` chars. Yields ~2-3 short entries per line (1-2 for
    long qualified names) instead of one unreadable giant line. Returns a list of
    line strings (no trailing commas — the caller adds them)."""
    lines = []
    cur = ''
    for it in items:
        if not cur:
            cur = it
        elif len(cur) + 2 + len(it) <= width:   # +2 for ', '
            cur = cur + ', ' + it
        else:
            lines.append(cur)
            cur = it
    if cur:
        lines.append(cur)
    return lines


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--attrs', required=True)
    ap.add_argument('--fw-ids', required=True)
    ap.add_argument('--cdroid-ids', default=None,
                    help='CDROID-private attr IDs (separate from SDK fw-ids so '
                         'SDK replacement does not lose them)')
    ap.add_argument('--name-map', default=None)
    ap.add_argument('--auto-name', action='store_true',
                    help='derive output names automatically: X_Layout -> XLayout '
                         '(replaces the hand-maintained name-map file; entries from '
                         '--name-map, when given, take precedence)')
    ap.add_argument('--include', default=None,
                    help='comma list of OUTPUT styleable names to emit (default: all)')
    ap.add_argument('--include-file', default=None,
                    help='file with one OUTPUT styleable name per line '
                         '(# comments and blank lines ignored); merged with --include')
    ap.add_argument('--out-h', required=True)
    ap.add_argument('--out-cc', required=True)
    ap.add_argument('--guard', default='__GENERATED_STYLEABLE_H__')
    ap.add_argument('--header', default=None,
                    help='header filename for the .cc #include (default: basename of out-h)')
    ap.add_argument('--require-pins', action='store_true',
                    help='fail when any local attr gets an auto-assigned id '
                         '(not pinned in a component public.xml). widgetEx builds '
                         'pass this: the runtime widgetex.pak table comes from '
                         'aapt2 honoring the same public.xml pins, so an unpinned '
                         'attr would make this header and widgetex.pak assign the '
                         'id independently (watermark order vs aapt2 order) and '
                         'silently disagree. Pin every new attr in its '
                         'component res/values/public.xml at the watermark id.')
    args = ap.parse_args()

    fw_ids = load_id_map(args.fw_ids)
    if args.cdroid_ids:
        fw_ids.update(load_id_map(args.cdroid_ids))
    name_map = load_name_map(args.name_map)
    # --attrs accepts a comma-separated list (per-component attrs.xml files);
    # merge their declare-styleables. A styleable defined in two files is a
    # build misconfiguration — warn and keep the first.
    ds_attrs = {}
    standalone_attrs = []   # top-level <attr format=...> across all attrs files
    for attrs_path in [p.strip() for p in args.attrs.split(',') if p.strip()]:
        ds, sa = parse_attrs_xml(attrs_path)
        for k, v in ds.items():
            if k in ds_attrs:
                print(f"warning: declare-styleable '{k}' duplicated; {attrs_path} ignored",
                      file=sys.stderr)
                continue
            ds_attrs[k] = v
        for an in sa:
            if an not in standalone_attrs:
                standalone_attrs.append(an)

    # --auto-name: derive the rename rule instead of a hand-maintained file.
    # Styleable names with underscores (X_Layout) become their underscore-free
    # C++ form (XLayout); every other name is identity.
    if args.auto_name:
        for k in ds_attrs:
            if '_' in k:
                name_map.setdefault(k, k.replace('_', ''))
    # widgetEx attr ids come from each component's res/values/public.xml (sibling of
    # its attrs.xml — androidx per-component structure, the single source of truth for
    # the stable 0x02 ids the runtime widgetex.apk carries).
    custom_ids = {}
    typed_pins = {}   # resource type -> {name: pinned id} (non-attr public pins)
    for attrs_path in [p.strip() for p in args.attrs.split(',') if p.strip()]:
        pub = os.path.join(os.path.dirname(attrs_path), 'public.xml')
        custom_ids.update(load_public_xml_ids(pub))
        for ptype, plist in load_public_xml_typed_pins(pub).items():
            bucket = typed_pins.setdefault(ptype, {})
            for pname, pid in plist:
                if pname in bucket and bucket[pname] != pid:
                    print(f"error: {ptype} '{pname}' pinned twice with different ids "
                          f"(0x{bucket[pname]:08x} vs 0x{pid:08x})", file=sys.stderr)
                    sys.exit(1)
                bucket[pname] = pid
    custom_next = CUSTOM_ID_BASE
    if custom_ids:
        custom_next = max(custom_ids.values()) + 1
    auto_custom = bool(custom_ids)
    new_custom = {}  # name -> id, freshly assigned this run

    # Determine output styleables: map output-name -> attrs-xml declare-styleable name
    # name_map is {attrsname: outname}; build reverse.
    rev = {v: k for k, v in name_map.items()}
    # Merge --include-file (one per line) with --include (csv); file first.
    # When neither is given, emit all declare-styleables (applying name_map).
    inc_names = load_include_file(args.include_file)
    if args.include:
        inc_names += [s.strip() for s in args.include.split(',') if s.strip()]
    if inc_names:
        seen = set()
        out_names = [n for n in inc_names if not (n in seen or seen.add(n))]
    else:
        # all, applying name_map forward
        out_names = [name_map.get(k, k) for k in ds_attrs]

    # Build per-styleable resolved data
    styleables = []  # (out_name, [(attr_name, id_int), ...])
    for out_name in out_names:
        attrs_name = rev.get(out_name, out_name)
        if attrs_name not in ds_attrs:
            print(f"warning: '{attrs_name}' (for output '{out_name}') not in {args.attrs}; skipped",
                  file=sys.stderr)
            continue
        resolved = []
        for an in ds_attrs[attrs_name]:
            idv, assigned, custom_next = resolve_id(an, fw_ids, custom_ids, custom_next, auto_custom)
            if idv is None:
                print(f"skip: attr '{an}' (in {out_name}) has no id — placeholder/unknown",
                      file=sys.stderr)
                continue
            if assigned:
                custom_ids[an] = idv
                new_custom[an] = idv
            # Strip the namespace for the emitted identifier (android:defaultValue
            # -> defaultValue); the id was already resolved namespace-aware.
            resolved.append((an.split(':', 1)[1] if ':' in an else an, idv))
        # AAPT parity: styleable attr arrays are emitted SORTED BY ID (R.java
        # order). androidfw's RetrieveAttributes/ApplyStyle walk the requested
        # attrs and the XML attrs with two ascending-id cursors — a
        # declaration-order array makes every attr after the first
        # out-of-order id silently miss.
        resolved.sort(key=lambda t: t[1])
        styleables.append((out_name, resolved))

    # Persist newly-assigned custom ids (rewritten below, after .cc emit)
    header_basename = args.header or os.path.basename(args.out_h)

    # Standalone attr constants: only widgetEx-EXCLUSIVE names pinned in a
    # component public.xml (0x02 space) are emitted into the shared
    # cdroid::internal::R::attr namespace. Standalone attrs that also exist in
    # the framework id table are skipped — the framework R::attr constant
    # already exists and a second declaration (different id) would collide.
    # Never auto-assigned: a style attr referenced by id in widget code must
    # match what the runtime widgetex pak carries (public.xml is the source of
    # truth; warn+skip when missing).
    standalone_resolved = []
    for an in standalone_attrs:
        if an in fw_ids:
            continue   # framework name — constant already exists (internal_R/framework_styleable)
        if an in custom_ids:
            standalone_resolved.append((an, custom_ids[an]))
        else:
            print(f"skip: standalone attr '{an}' has no pinned id — add it to the "
                  f"component's res/values/public.xml", file=sys.stderr)

    # ---- emit .h ----
    L = []
    L.append('// GENERATED by gen_styleable.py — do not edit by hand.')
    attrs_src = ', '.join(os.path.basename(p.strip()) for p in args.attrs.split(',') if p.strip())
    L.append(f'// Source: {attrs_src}  (fw-ids: {os.path.basename(args.fw_ids)})')
    L.append(f'#ifndef {args.guard}')
    L.append(f'#define {args.guard}')
    L.append('#include <cstdint>')
    L.append('#include <cstddef>')
    L.append('namespace cdroid {')
    if standalone_resolved:
        L.append('namespace internal { namespace R CDROID_PUBLIC_API { namespace attr {')
        L.append('    // Standalone widgetEx-declared attrs (top-level <attr> in attrs.xml;')
        L.append('    // ids pinned in the component res/values/public.xml, 0x02 shared-lib)')
        for an, idv in standalone_resolved:
            L.append(f'    constexpr uint32_t {cident(an)} = 0x{idv:08x};')
        L.append('} } } // internal::R::attr')
    for ptype in sorted(typed_pins):
        L.append(f'namespace internal {{ namespace R CDROID_PUBLIC_API {{ namespace {ptype} {{')
        L.append('    // Resources pinned in the component res/values/public.xml')
        L.append('    // (0x02 shared-lib); the R constants widget code references by id.')
        for pname in sorted(typed_pins[ptype]):
            L.append(f'    constexpr uint32_t {cident(pname)} = 0x{typed_pins[ptype][pname]:08x};')
        L.append(f'}} }} }} // internal::R::{ptype}')
    L.append('namespace internal { namespace R CDROID_PUBLIC_API { namespace styleable {')
    for out_name, resolved in styleables:
        sn = cident(out_name)
        n_attrs = len(resolved) if resolved else 0
        L.append(f'    // {out_name} ({n_attrs} attrs)')
        L.append(f'    extern const uint32_t {sn}[];')
        if resolved:
            for idx, (an, _) in enumerate(resolved):
                L.append(f'    constexpr int {sn}_{cident(an)} = {idx};')
        else:
            L.append(f'    constexpr int {sn}___none = 0;')
        L.append('')  # blank line after each styleable (readability)
    L.append('} } } // internal::R::styleable')
    L.append('} // namespace cdroid')
    L.append(f'#endif // {args.guard}')
    with open(args.out_h, 'w') as f:
        f.write('\n'.join(L) + '\n')

    # ---- emit .cc ----
    C = []
    C.append('// GENERATED by gen_styleable.py — do not edit by hand.')
    C.append('#include <core/cdroidefs.h>   // CDROID_PUBLIC_API on the arrays below')
    C.append(f'#include "{header_basename}"')
    C.append('namespace cdroid {')
    C.append('namespace internal { namespace R { namespace styleable {')
    for out_name, resolved in styleables:
        sn = cident(out_name)
        entries = [f'0x{idv:08x}' for _, idv in resolved]
        entries.append('0')   # trailing sentinel
        wl = wrap_items(entries)
        if len(wl) == 1:
            C.append(f'    const uint32_t {sn}[] = {{ {wl[0]} }};')
        else:
            C.append(f'    const uint32_t {sn}[] = {{')
            for bl in wl[:-1]:
                C.append(f'        {bl},')
            C.append(f'        {wl[-1]} }};')
    C.append('} } } // internal::R::styleable')
    C.append('} // namespace cdroid')
    with open(args.out_cc, 'w') as f:
        f.write('\n'.join(C) + '\n')

    print(f"generated {args.out_h} + {args.out_cc}: {len(styleables)} styleables"
          + (f", {len(new_custom)} new custom ids" if new_custom else ""))

    if args.require_pins and new_custom:
        nxt = max(custom_ids.values()) + 1 if custom_ids else CUSTOM_ID_BASE
        names = ', '.join(sorted(new_custom))
        print(f"error: --require-pins: {len(new_custom)} local attr(s) not pinned in any "
              f"component public.xml: {names}\n"
              f"       pin each one (e.g. next free id {hex(nxt)}) in its component's "
              f"res/values/public.xml — gen_styleable and aapt2 (widgetex.pak) must read "
              f"the same pin or their ids silently diverge.",
              file=sys.stderr)
        sys.exit(1)


if __name__ == '__main__':
    main()
