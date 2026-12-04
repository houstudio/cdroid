#!/usr/bin/env python3
"""Regenerate myicu's Unicode normalization data (unicode_casemap_nfd.cpp).

Emits the FULL canonical tables from the Unicode Character Database:
  - g_nfdMappings : every non-Hangul canonical decomposition (was a
    hand-curated 232-entry subset)
  - g_nfcCompose  : (starter, combining) -> composite triples for NFC
                    composition, minus Full_Composition_Exclusion
  - g_ccc         : (codepoint, canonical combining class) for ccc > 0

Sources (Unicode 14.0.0, the closest UCD to android-36's ICU that ships on
this host; canonical decompositions are stable across 14 -> 15 for every
script the CTS exercises):
  /usr/share/unicode/UnicodeData.txt
  /usr/share/unicode/DerivedNormalizationProps.txt   (Full_Composition_Exclusion)

Hangul syllables (AC00..D7A3) are deliberately NOT tabled - the NFC
algorithm composes them arithmetically (see unorm2.cpp).

Usage: gen_unicode_nfc.py > unicode_casemap_nfd.cpp
"""
import sys

UCD = "/usr/share/unicode/UnicodeData.txt"
DNP = "/usr/share/unicode/DerivedNormalizationProps.txt"

HANGUL_S_BASE = 0xAC00
HANGUL_S_COUNT = 11172


def is_hangul(cp):
    return HANGUL_S_BASE <= cp < HANGUL_S_BASE + HANGUL_S_COUNT


def parse_ucd():
    nfd = {}   # cp -> [units]
    ccc = {}   # cp -> class
    with open(UCD, encoding="utf-8") as f:
        for line in f:
            parts = line.split(";")
            if len(parts) < 6:
                continue
            cp = int(parts[0], 16)
            try:
                cls = int(parts[3])
            except ValueError:
                cls = 0
            if cls:
                ccc[cp] = cls
            d = parts[5].strip()
            if not d or d.startswith("<"):
                continue  # no decomposition, or compatibility-only
            nfd[cp] = [int(x, 16) for x in d.split()]
    return nfd, ccc


def parse_full_exclusions():
    excluded = set()
    try:
        with open(DNP, encoding="utf-8") as f:
            for line in f:
                if not line.startswith("#") and "Full_Composition_Exclusion" in line:
                    field = line.split(";")[0].strip()
                    if ".." in field:
                        a, b = field.split("..")
                        for cp in range(int(a, 16), int(b, 16) + 1):
                            excluded.add(cp)
                    else:
                        excluded.add(int(field, 16))
    except FileNotFoundError:
        sys.exit("DerivedNormalizationProps.txt not found (unicode-data package)")
    return excluded


TAIL = r"static UChar32 caseLookup(const CaseMapEntry* table, int count, UChar32 c) {
    int left = 0;
    int right = count - 1;
    while (left <= right) {
        int mid = left + (right - left) / 2;
        if (table[mid].key == c) {
            return table[mid].value;
        } else if (table[mid].key < c) {
            left = mid + 1;
        } else {
            right = mid - 1;
        }
    }
    return c;
}

const UnicodeRange* findUnicodeRange(UChar32 c) {
    // 处理无效码点
    if (c < 0 || c > 0x10FFFF) {
        static const UnicodeRange invalidRange = {
            0, 0, U_OTHER_NEUTRAL, U_UNASSIGNED, U_GCB_OTHER, U_LB_AMBIGUOUS, 0, USCRIPT_UNKNOWN, 0
        };
        return &invalidRange;
    }

    // Binary search the sorted, non-overlapping g_unicodeRanges. It is now
    // generated from UCD and covers basic Latin correctly, so no ASCII fast-path.

    // 二分查找
    int left = 0;
    int right = g_unicodeRangesCount - 1;
    
    while (left <= right) {
        int mid = left + (right - left) / 2;
        const auto& range = g_unicodeRanges[mid];
        
        if (c >= range.start && c <= range.end) {
            return &range;
        } else if (c < range.start) {
            right = mid - 1;
        } else {
            left = mid + 1;
        }
    }
    
    // 返回默认范围
    static const UnicodeRange defaultRange = {
        0, 0, U_LEFT_TO_RIGHT, U_OTHER_LETTER, U_GCB_OTHER, U_LB_ALPHABETIC, 0, USCRIPT_UNKNOWN, 0
    };
    return &defaultRange;
}

// Full lowercase mapping (UnicodeData.txt simple lowercase mappings, all of Unicode).
UChar32 toLowerFull(UChar32 c) {
    // ASCII fast path
    if (c >= 'A' && c <= 'Z') {
        return c | 0x20;
    }
    return caseLookup(g_caseToLower, g_caseToLowerCount, c);
}

// Full uppercase mapping (keyed by source code point, so lowercase input hits
// directly — the old hand table was keyed by UPPERCASE code points, so
// toUpperFull('à') never found 0x00E0 and returned it unchanged: every
// non-ASCII uppercase conversion was a no-op).
UChar32 toUpperFull(UChar32 c) {
    // ASCII fast path
    if (c >= 'a' && c <= 'z') {
        return c & ~0x20;
    }
    return caseLookup(g_caseToUpper, g_caseToUpperCount, c);
}

// Full titlecase mapping (UAX#21 simple title mapping; equals uppercase for
// Latin except digraphs — 01C6 ǆ titlecases to 01C5 ǅ, not uppercase 01C4 Ǆ).
UChar32 toTitleFull(UChar32 c) {
    // ASCII fast path
    if (c >= 'a' && c <= 'z') {
        return c & ~0x20;
    }
    return caseLookup(g_caseToTitle, g_caseToTitleCount, c);
}
"


def main():
    nfd, ccc = parse_ucd()
    excluded = parse_full_exclusions()

    # Compose pairs: len-2 canonical decompositions whose composite is not
    # composition-excluded (singletons and non-starter decompositions are
    # never length-2, so the set difference covers every exclusion class).
    compose = []
    for cp, units in nfd.items():
        if len(units) == 2 and cp not in excluded:
            compose.append((units[0], units[1], cp))
    compose.sort()

    out = sys.stdout
    w = out.write
    w("// GENERATED by scripts/gen_unicode_nfc.py - DO NOT EDIT BY HAND.\n")
    w("// Source: Unicode 14.0.0 UCD (UnicodeData.txt + DerivedNormalizationProps.txt).\n")
    w("// Full canonical decomposition table (non-Hangul; Hangul composes\n")
    w("// arithmetically) + NFC composition pairs + combining classes.\n")
    w("#include \"unicode_range_data.h\"\n\n")

    w("#include <algorithm>\n\n")

    w("const NfdMapping g_nfdMappings[] = {\n")
    for cp in sorted(nfd):
        units = nfd[cp]
        body = ",".join("0x%06X" % u for u in units)
        w("    {0x%06X, {%s}, %d},\n" % (cp, body, len(units)))
    w("};\n")
    w("const int g_nfdMappingsCount = (int)(sizeof(g_nfdMappings) / sizeof(g_nfdMappings[0]));\n\n")

    w("// (starter, combining) -> composite, sorted by (starter, combining);\n")
    w("// binary-searched by nfcComposePair(). Hangul excluded (algorithmic).\n")
    w("const NfcComposePair g_nfcComposePairs[] = {\n")
    for starter, combining, composite in compose:
        w("    {0x%06X, 0x%06X, 0x%06X},\n" % (starter, combining, composite))
    w("};\n")
    w("const int g_nfcComposePairsCount = (int)(sizeof(g_nfcComposePairs) / sizeof(g_nfcComposePairs[0]));\n\n")

    w("// Canonical combining class (ccc > 0 only), sorted by codepoint.\n")
    w("const CccMapping g_cccMappings[] = {\n")
    for cp in sorted(ccc):
        w("    {0x%06X, %d},\n" % (cp, ccc[cp]))
    w("};\n")
    w("const int g_cccMappingsCount = (int)(sizeof(g_cccMappings) / sizeof(g_cccMappings[0]));\n\n")

    w(TAIL)
    w("const CccMapping* findCccMapping(UChar32 c) {\n")
    w("    int lo = 0, hi = g_cccMappingsCount - 1;\n")
    w("    while (lo <= hi) {\n")
    w("        const int mid = (lo + hi) / 2;\n")
    w("        if (g_cccMappings[mid].cp == (uint32_t)c) return &g_cccMappings[mid];\n")
    w("        if (g_cccMappings[mid].cp < (uint32_t)c) lo = mid + 1; else hi = mid - 1;\n")
    w("    }\n")
    w("    return nullptr;\n")
    w("}\n\n")
    w("const NfdMapping* findNfdMapping(UChar32 c) {\n")
    w("    int lo = 0, hi = g_nfdMappingsCount - 1;\n")
    w("    while (lo <= hi) {\n")
    w("        const int mid = (lo + hi) / 2;\n")
    w("        if (g_nfdMappings[mid].cp == c) return &g_nfdMappings[mid];\n")
    w("        if (g_nfdMappings[mid].cp < c) lo = mid + 1; else hi = mid - 1;\n")
    w("    }\n")
    w("    return nullptr;\n")
    w("}\n")

    sys.stderr.write(
        "nfd=%d compose=%d (excluded=%d) ccc=%d\n"
        % (len(nfd), len(compose), len(excluded), len(ccc)))


if __name__ == "__main__":
    main()
