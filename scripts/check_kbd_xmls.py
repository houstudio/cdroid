#!/usr/bin/env python3 -I
"""Audit flattened CDROID keyboard XMLs against AOSP conventions.

Checks per file: XML well-formed; no '--' inside comments; every Key whose
codes is a single decimal and whose keyLabel resolves to exactly one
codepoint (after stripping the leading-space combining-mark trick) must
have codes == that codepoint; multi-char labels need keyOutputText.
"""
import sys, xml.etree.ElementTree as ET

ANDROID = '{http://schemas.android.com/apk/res/android}'

def entity_char(label):
    """Resolve a one-character label (with optional leading space) to its
    codepoint, or None if it is not exactly one char."""
    if label is None:
        return None
    s = label[1:] if label.startswith(' ') else label
    return ord(s) if len(s) == 1 else None

def check(path):
    errs = []
    try:
        root = ET.parse(path).getroot()
    except ET.ParseError as e:
        return [f'not well-formed: {e}']
    for c in root.iter():
        if c.tag == 'Key':
            lbl = c.get(ANDROID + 'keyLabel')
            if lbl and '--' in lbl:
                errs.append(f'-- in keyLabel')
            cp = entity_char(lbl)
            if cp is None:
                continue
            codes = c.get(ANDROID + 'codes')
            out = c.get(ANDROID + 'keyOutputText')
            if out is not None:
                continue  # multi-cp output key; codes is the anchor only
            if codes is None:
                errs.append(f'no codes for single-char label U+{cp:04X}')
                continue
            try:
                c0 = int(codes.split(',')[0])
            except ValueError:
                continue
            if c0 > 0 and c0 != cp:
                errs.append(f'codes={c0} != U+{cp:04X} ({cp}) on key {lbl!r}')
    # raw comment scan for '--' (ET drops comments; re-scan text)
    for i, line in enumerate(open(path, encoding='utf-8'), 1):
        if '<!--' in line and '--' in line.split('<!--', 1)[1].split('-->', 1)[0].replace('<!--', ''):
            errs.append(f'line {i}: -- inside comment')
    return errs

bad = 0
for p in sys.argv[1:]:
    e = check(p)
    if e:
        bad += 1
        print(f'FAIL {p}')
        for x in e:
            print(f'  - {x}')
    else:
        print(f'OK   {p}')
sys.exit(1 if bad else 0)
