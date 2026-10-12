#!/usr/bin/env python3
"""Fill the WIDE ("long") duration-unit rows of the i18n measure-format
pool (measure-format-patterns.json) — the original extract_measure_units.cc
mining filled only SHORT for most units, so Chronometer's MeasureFormat WIDE
path (AOSP :390-403) had no data for en.

Words come from the HOST ICU through PyICU (MeasureFormat WIDE +
PluralRules for the category mapping), never hand-typed. The bare unit word
is the formatted measure minus its ASCII digit prefix (the probe range keeps
every mined locale on ASCII digits).

Run (from the repo root):
  python3 scripts/extract_measure_wide.py
"""
import json

import icu

POOL = 'src/gui/content/i18n/resource/measure-format-patterns.json'
UNITS = ['day', 'hour', 'minute', 'second']
CATEGORIES = ['zero', 'one', 'two', 'few', 'many', 'other']
# Probe values covering the CLDR categories (ru needs few=2..4, many=5..20,
# one revives at 21; en needs zero/one/other).
PROBE = [0, 1, 2, 3, 5, 11, 21, 100]


def unit_factory(unit):
    return getattr(icu.MeasureUnit, 'create' + unit.capitalize())()


def wide_words(locale_tag):
    """The six CLDR plural slots of each duration unit's WIDE word."""
    locale = icu.Locale(locale_tag)
    fmt = icu.MeasureFormat(locale, icu.UMeasureFormatWidth.WIDE)
    rules = icu.PluralRules.forLocale(locale)
    words = {}
    for unit in UNITS:
        factory = unit_factory(unit)
        # value -> category -> word (last probe wins per category)
        by_cat = {}
        for v in PROBE:
            cat = rules.select(v)
            text = fmt.formatMeasure(icu.Measure(v, factory))
            # Strip the ASCII digit prefix AND the joiner right behind it —
            # the pool's per-locale pattern ("%s %s" / "%s%s") supplies the
            # join, so the word must be bare (the SHORT rows are bare too).
            i = 0
            while i < len(text) and text[i].isdigit():
                i += 1
            while i < len(text) and text[i] in (' ', '\xa0', ' ', ' '):
                i += 1
            by_cat[cat] = text[i:]
        words[unit] = [by_cat.get(c, '') for c in CATEGORIES]
    return words


def main():
    with open(POOL, encoding='utf-8') as f:
        pool = json.load(f)
    for tag in pool:
        words = wide_words(tag)
        for unit, slots in words.items():
            units = pool[tag].setdefault('units', {})
            if unit not in units:
                # keep the unit_set list honest if we introduce a unit
                unit_set = pool[tag].get('unit_set', '')
                names = unit_set.split('|') if unit_set else []
                if unit not in names:
                    names.append(unit)
                    pool[tag]['unit_set'] = '|'.join(names)
                    pool[tag]['unit_num'] = str(len(names))
                units[unit] = {}
            units[unit]['long'] = slots
    with open(POOL, 'w', encoding='utf-8') as f:
        json.dump(pool, f, ensure_ascii=False, indent=2)
        f.write('\n')
    for tag in pool:
        print(tag, {u: pool[tag]['units'][u]['long'] for u in UNITS})


if __name__ == '__main__':
    main()
