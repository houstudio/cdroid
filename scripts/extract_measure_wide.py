#!/usr/bin/env python3
"""Fill the WIDE ("long") duration-unit rows of the i18n measure-format
pool (measure-format-patterns.json) — the original extract_measure_units.cc
mining filled only SHORT for most units, so Chronometer's MeasureFormat WIDE
path (AOSP :390-403) had no data for en.

Words come from the HOST ICU through PyICU (MeasureFormat WIDE +
PluralRules for the category mapping), never hand-typed. The joiner policy
follows the locale's pool pattern, which this script also normalizes against
ICU: a plain ASCII-space join goes into the pattern ("%s %s", words bare —
en/ru); any other join (fr U+00A0, zh none) keeps the joiner INSIDE the
words with a "%s%s" pattern (the fr SHORT convention).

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
    """(pattern, words): the six CLDR plural slots of each duration unit's
    WIDE word plus the number-unit join pattern the joiner policy above
    derives from ICU's own rendering."""
    locale = icu.Locale(locale_tag)
    fmt = icu.MeasureFormat(locale, icu.UMeasureFormatWidth.WIDE)
    rules = icu.PluralRules.forLocale(locale)

    def render(v, factory):
        return fmt.formatMeasure(icu.Measure(v, factory))

    # Joiner probe: the common prefix of two units' digit-stripped tails is
    # the number-unit joiner (word shapes never share leading characters
    # across units — ' hour'/' minute', '小时'/'分钟', '\xa0heure'/'
    # \xa0minute').
    def tail(t):
        j = 0
        while j < len(t) and t[j].isdigit():
            j += 1
        return t[j:]
    a = tail(render(1, unit_factory('hour')))
    b = tail(render(1, unit_factory('minute')))
    k = 0
    while k < min(len(a), len(b)) and a[k] == b[k]:
        k += 1
    joiner = a[:k]
    if joiner == ' ':
        pattern = '%s %s'   # the pattern supplies the plain-space join
    else:
        pattern = '%s%s'    # nbsp/no-space joins live inside the words

    words = {}
    for unit in UNITS:
        factory = unit_factory(unit)
        by_cat = {}
        for v in PROBE:
            cat = rules.select(v)
            t = render(v, factory)
            j = 0
            while j < len(t) and t[j].isdigit():
                j += 1
            word = t[j:]
            if pattern == '%s %s':
                # strip the pattern-supplied plain-space join, if any
                word = word[1:] if word.startswith(' ') else word
            # else: keep the joiner (nbsp or nothing) inside the word
            by_cat[cat] = word
        words[unit] = [by_cat.get(c, '') for c in CATEGORIES]
    return pattern, words


def main():
    with open(POOL, encoding='utf-8') as f:
        pool = json.load(f)
    # Data-level locale alias: the engine's fallback is pure mask math (no
    # alias concept), and a script-less zh-CN query falls back to the BARE
    # language mask — which misses a pool keyed only as "zh-Hans". Mirror
    # every script-carrying key under its bare language tag so the engine
    # resolves natively (a few bytes; the string pool dedups the words).
    for tag in list(pool.keys()):
        parts = tag.split('-')
        if len(parts) == 2 and len(parts[1]) == 4:
            bare = parts[0]
            if bare not in pool:
                import copy
                pool[bare] = copy.deepcopy(pool[tag])
    for tag in pool:
        pattern, words = wide_words(tag)
        pool[tag]['pattern'] = pattern
        for unit, slots in words.items():
            units = pool[tag].setdefault('units', {})
            if unit not in units:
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
        print(tag, pool[tag]['pattern'],
              {u: pool[tag]['units'][u]['long'] for u in UNITS})


if __name__ == '__main__':
    main()
