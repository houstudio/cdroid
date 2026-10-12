#!/usr/bin/env python3
"""Extract CLDR relative-day words (before-yesterday/yesterday/today/tomorrow/day-after-tomorrow; ±2 may be empty) and currency
data (ISO code / symbol / CLDR currency pattern) for the i18n.dat pools
relative-days.json and currency.json, over the engine's locale set.

Values are produced by the HOST ICU through PyICU (the same library family
AOSP's libcore mines CLDR through) — never hand-typed. Bare-language tags
carry no currency of their own; those are mined at their likely-subtagged
locale (en -> en-US -> USD), matching CLDR locale resolution.

Run (from the repo root):
  python3 scripts/extract_relative_days_currency.py \
      src/gui/content/i18n/resource/locales.json > /tmp/mined.txt

Output: two JSON object bodies on stdout separated by a line with only
"---" — relative-days first, currency second.
"""
import json
import sys

import icu

DAY = icu.UDateAbsoluteUnit.DAY


def relative_days(tag):
    """CLDR field-day relative words, LONG width ("" when ICU has none)."""
    try:
        fmt = icu.RelativeDateTimeFormatter(icu.Locale(tag))
        # Five slots when the locale has them; empty ±2 (English and other
        # numeric-only locales) still yields a row with empty tail slots —
        # callers keep their "in 2 days" numeric form for those.
        two_ago = fmt.format(icu.UDateDirection.LAST_2, DAY)
        two_ahead = fmt.format(icu.UDateDirection.NEXT_2, DAY)
        words = [
            fmt.format(icu.UDateDirection.LAST, DAY),
            fmt.format(icu.UDateDirection.THIS, DAY),
            fmt.format(icu.UDateDirection.NEXT, DAY),
            two_ago,
            two_ahead,
        ]
        return words if all(words[:3]) else None
    except Exception:
        return None


def currency(tag):
    """(iso code, symbol, positive currency pattern); None when unavailable."""
    # Bare-language tags have no currency: resolve to the likely region.
    loc = icu.Locale(tag)
    loc.addLikelySubtags()
    try:
        nf = icu.NumberFormat.createCurrencyInstance(loc)
        symbols = nf.getDecimalFormatSymbols()
        out = [
            symbols.getSymbol(icu.DecimalFormatSymbols.kIntlCurrencySymbol),
            symbols.getSymbol(icu.DecimalFormatSymbols.kCurrencySymbol),
            nf.toPattern().split(';')[0],
        ]
        return out if all(out) else None
    except Exception:
        return None


def collapse_regional_duplicates(rows, order):
    """Drop regional rows identical to their bare-language row (ar-BH == ar):
    the engine's language fallback resolves them to the same values anyway.
    en-US is ALWAYS kept — the engine treats it as the default locale
    (DataResource: IsDefaultLocale -> fallbackMask 0, no default column), so
    it must carry every pool itself."""
    # Kept unconditionally: bare-language rows, script-carrying bare rows
    # (zh-Hans — the engine's script-mask fallback targets them by key), and
    # en-US (the default locale takes no fallback). en-US is documented in
    # the DataResource ctor.
    def keep_always(t):
        parts = t.split('-')
        return len(parts) == 1 or len(parts[1]) == 4 or t == 'en-US'
    base = {t: rows[t] for t in order if '-' not in t and t in rows}
    out = {}
    for tag in order:
        if tag not in rows:
            continue
        lang = tag.split('-')[0]
        if not keep_always(tag) and lang in base and rows[tag] == base[lang]:
            continue
        out[tag] = rows[tag]
    return out


def main():
    with open(sys.argv[1], encoding='utf-8') as f:
        order = json.load(f)['locales']

    rel, cur = {}, {}
    for tag in order:
        words = relative_days(tag)
        if words:
            rel[tag] = words
        money = currency(tag)
        if money:
            cur[tag] = money

    rel = collapse_regional_duplicates(rel, order)
    cur = collapse_regional_duplicates(cur, order)

    print(json.dumps(rel, ensure_ascii=False, indent=2))
    print('---')
    print(json.dumps(cur, ensure_ascii=False, indent=2))
    print('mined (after regional collapse): %d relative-day rows, %d currency rows'
          % (len(rel), len(cur)), file=sys.stderr)


if __name__ == '__main__':
    main()
