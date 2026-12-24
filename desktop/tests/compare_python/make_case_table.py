"""Writes core/case_table.h: str.lower() for every character and the two properties of Python's final-sigma rule,
read from the Python that runs this (use 3.13 so the table matches the reference)."""
import sys, unicodedata
lower = []; ign = []; cased = []; fold = []; alnum = []
for cp in range(0x110000):
    if 0xD800 <= cp <= 0xDFFF: continue
    c = chr(cp)
    l = c.lower()
    if len(l) == 1 and l != c: lower.append((cp, ord(l)))
    elif len(l) != 1 and cp != 0x130: raise SystemExit("unexpected multi-character lower: %x" % cp)
    if c.isalnum(): alnum.append(cp)
    f = c.casefold()
    if f != c:
        if len(f) > 3: raise SystemExit('casefold too long %x' % cp)
        fold.append((cp, [ord(x) for x in f]))
    if cp == 0x3A3: continue
    t1 = ("A" + c + "\u03a3").lower()[-1] == "\u03c2"
    t2 = ("A\u03a3" + c).lower()[1] == "\u03c2"
    if t1 and t2: ign.append(cp)
    elif t1 and not t2: cased.append(cp)
def ranges(v):
    out = []; s = p = None
    for x in v:
        if s is None: s = p = x
        elif x == p + 1: p = x
        else: out.append((s, p)); s = p = x
    if s is not None: out.append((s, p))
    return out
ri, rc, ra = ranges(ign), ranges(cased), ranges(alnum)
out = sys.argv[1] if len(sys.argv) > 1 else "core/case_table.h"
with open(out, "w") as f:
    f.write("// Generated from Python (Unicode %s): str.lower() for every character, and the two properties the final-sigma rule reads.\n// Do not edit; regenerate with tests/compare_python/make_case_table.py.\n#pragma once\n#include <cstdint>\nnamespace arm {\n" % unicodedata.unidata_version)
    f.write("struct CaseMap { uint32_t from, to; };\ninline const CaseMap LOWER_MAP[] = {\n")
    for i in range(0, len(lower), 6): f.write("    " + " ".join("{0x%X,0x%X}," % p for p in lower[i:i + 6]) + "\n")
    f.write("};\nstruct CpRange { uint32_t lo, hi; };\ninline const CpRange CASE_IGNORABLE[] = {\n")
    for i in range(0, len(ri), 6): f.write("    " + " ".join("{0x%X,0x%X}," % p for p in ri[i:i + 6]) + "\n")
    f.write("};\ninline const CpRange CASED[] = {\n")
    for i in range(0, len(rc), 6): f.write("    " + " ".join("{0x%X,0x%X}," % p for p in rc[i:i + 6]) + "\n")
    f.write("};\ninline const CpRange ALNUM[] = {\n")
    for i in range(0, len(ra), 6): f.write("    " + " ".join("{0x%X,0x%X}," % p for p in ra[i:i + 6]) + "\n")
    f.write("};\nstruct FoldMap { uint32_t from, to[3]; };\ninline const FoldMap FOLD_MAP[] = {\n")
    for i in range(0, len(fold), 4): f.write("    " + " ".join("{0x%X,{%s}}," % (p, ",".join("0x%X" % x for x in (q + [0, 0, 0])[:3])) for p, q in fold[i:i + 4]) + "\n")
    f.write("};\n}  // namespace arm\n")
print(len(lower), len(ri), len(rc), len(fold))
