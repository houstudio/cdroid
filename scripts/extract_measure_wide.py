#!/usr/bin/env python3
"""Fill/maintain the duration-unit rows of the i18n measure-format pool
(measure-format-patterns.json) from the HOST ICU through PyICU — never
hand-typed. Originally the WIDE ("long") backfill for the en/zh-Hans/fr/ru
rows (Chronometer's MeasureFormat WIDE path, AOSP :390-403); now also mints
complete rows for NEW locales (the product language set's zh-Hant/ja/ko).

Width mapping (the engine reads rows POSITIONALLY — every unit must carry
all four arrays or the whole row fails to parse):
  short  = ICU SHORT       ("3 sec" — DateUtils.formatDuration consumes this)
  medium = ICU NARROW      (no ICU MEDIUM exists; narrow is the compact form)
  long   = ICU WIDE        ("3 seconds" — Chronometer's content description)
  full   = copy of long    (no consumer in-tree; kept most-verbose)

Joiner policy: a plain ASCII-space join goes into the pool pattern
("%s %s", words bare — en/ru); any other join (fr U+00A0, zh none) lives
INSIDE the words with a "%s%s" pattern. The joiner is probed as the common
prefix of two units' digit-stripped tails.

Run (from the repo root):
  python3 scripts/extract_measure_wide.py
"""
import copy
import json

import icu

POOL = 'src/gui/content/i18n/resource/measure-format-patterns.json'
UNITS = ['day', 'hour', 'minute', 'second']
CATEGORIES = ['zero', 'one', 'two', 'few', 'many', 'other']
# Locales minted as COMPLETE rows (the product language set beyond the
# original four): zh-Hant serves the zh-TW/HK/MO family.
NEW_LOCALES = ['zh-Hant', 'ja', 'ko']
PROBE = [0, 1, 2, 3, 5, 11, 21, 100]

WIDTHS = [  # (pool key, ICU width, fallback-to)
    ('short', icu.UMeasureFormatWidth.SHORT, None),
    ('medium', icu.UMeasureFormatWidth.NARROW, 'short'),
    ('long', icu.UMeasureFormatWidth.WIDE, None),
    ('full', None, 'long'),   # no ICU counterpart; mirror long
]


def unit_factory(unit):
    return getattr(icu.MeasureUnit, 'create' + unit.capitalize())()


def mine_width(locale_tag, icu_width):
    """(pattern, {unit: [6 slots]}) for one ICU width, or None on gaps."""
    locale = icu.Locale(locale_tag)
    fmt = icu.MeasureFormat(locale, icu_width)
    rules = icu.PluralRules.forLocale(locale)

    def tail(t):
        j = 0
        while j < len(t) and t[j].isdigit():
            j += 1
        return t[j:]

    a = tail(fmt.formatMeasure(icu.Measure(1, unit_factory('hour'))))
    b = tail(fmt.formatMeasure(icu.Measure(1, unit_factory('minute'))))
    k = 0
    while k < min(len(a), len(b)) and a[k] == b[k]:
        k += 1
    pattern = '%s %s' if a[:k] == ' ' else '%s%s'

    words = {}
    for unit in UNITS:
        factory = unit_factory(unit)
        by_cat = {}
        for v in PROBE:
            cat = rules.select(v)
            t = fmt.formatMeasure(icu.Measure(v, factory))
            word = tail(t)
            if pattern == '%s %s' and word.startswith(' '):
                word = word[1:]
            by_cat[cat] = word
        words[unit] = [by_cat.get(c, '') for c in CATEGORIES]
    return pattern, words


def full_row(tag):
    """A complete pool row mined for every width (unit order fixed)."""
    row = {'unit_num': str(len(UNITS)), 'unit_set': '|'.join(UNITS),
           'pattern': '', 'order': '#', 'units': {}}
    for unit in UNITS:
        row['units'][unit] = {'short': [], 'medium': [], 'long': [], 'full': []}
    for key, width, fallback in WIDTHS:
        if width is None:
            for unit in UNITS:
                row['units'][unit][key] = list(row['units'][unit][fallback])
            continue
        pattern, words = mine_width(tag, width)
        row['pattern'] = pattern   # same number-word join across widths
        for unit in UNITS:
            row['units'][unit][key] = words[unit]
    return row


def main():
    with open(POOL, encoding='utf-8') as f:
        pool = json.load(f)

    # Mint complete rows for the new locales (idempotent: replaces).
    for tag in NEW_LOCALES:
        pool[tag] = full_row(tag)

    # Regional aliases for the Hant family: a script-less zh-TW query falls
    # back to the BARE zh mask (Hans data), so the Hant regions need exact
    # rows. The Hans side keeps its bare-zh alias below.
    for region in ['TW', 'HK', 'MO']:
        pool['zh-' + region] = copy.deepcopy(pool['zh-Hant'])

    # Data-level locale alias (engine fallback is pure mask math): mirror
    # every script-carrying key under its bare language tag — first writer
    # wins, so zh stays Hans (mined before zh-Hant).
    for tag in list(pool.keys()):
        parts = tag.split('-')
        if len(parts) == 2 and len(parts[1]) == 4:
            bare = parts[0]
            if bare not in pool:
                pool[bare] = copy.deepcopy(pool[tag])

    # Refresh the long rows of the ORIGINAL locales (the historical backfill
    # path; their short/medium/full stay the upstream OHOS mining).
    for tag in list(pool.keys()):
        if tag in NEW_LOCALES or tag.startswith('zh-') and len(tag) > 3:
            continue   # minted above, already complete
        pattern, words = mine_width(tag, icu.UMeasureFormatWidth.WIDE)
        pool[tag]['pattern'] = pattern
        for unit, slots in words.items():
            pool[tag].setdefault('units', {}).setdefault(unit, {})['long'] = slots

    with open(POOL, 'w', encoding='utf-8') as f:
        json.dump(pool, f, ensure_ascii=False, indent=2)
        f.write('\n')
    for tag in pool:
        u = pool[tag]['units']
        print(tag, pool[tag]['pattern'],
              {k: u[k]['long'][1] for k in UNITS if k in u})


if __name__ == '__main__':
    main()
