#!/usr/bin/env python3
"""Recopie le crénage (kerning) des polices Barlow de la table GPOS vers une table « kern » simple.

Le moteur de polices de LVGL (stb_truetype) lit mal les tables GPOS par classes et plante sur MIPS ;
la table « kern » (format 0) est lue sans souci. Le dessin des lettres ne change pas.

    pip install fonttools
    python3 tools/kern_tables.py assets/barlow-500.ttf assets/barlow-700.ttf assets/barlow-condensed-600.ttf
"""
import sys

from fontTools.ttLib import TTFont, newTable
from fontTools.ttLib.tables._k_e_r_n import KernTable_format_0


def pairs_from_gpos(font):
    out = {}
    for lookup in font["GPOS"].table.LookupList.Lookup:
        if lookup.LookupType != 2:
            continue
        for st in lookup.SubTable:
            cov = st.Coverage.glyphs
            if st.Format == 1:
                for g1, ps in zip(cov, st.PairSet):
                    for r in ps.PairValueRecord:
                        v = getattr(r.Value1, "XAdvance", 0) if r.Value1 else 0
                        if v:
                            out.setdefault((g1, r.SecondGlyph), v)
            elif st.Format == 2:
                c1 = st.ClassDef1.classDefs if st.ClassDef1 else {}
                c2 = st.ClassDef2.classDefs if st.ClassDef2 else {}
                second = {}
                for g in font.getGlyphOrder():
                    second.setdefault(c2.get(g, 0), []).append(g)
                for g1 in cov:
                    row = st.Class1Record[c1.get(g1, 0)]
                    for k, rec in enumerate(row.Class2Record):
                        v = getattr(rec.Value1, "XAdvance", 0) if rec.Value1 else 0
                        if not v:
                            continue
                        for g2 in second.get(k, []):
                            out.setdefault((g1, g2), v)
    return out


for path in sys.argv[1:]:
    f = TTFont(path)
    if "GPOS" not in f:
        print(path, ": pas de GPOS")
        continue
    pairs = pairs_from_gpos(f)
    used = set(f.getBestCmap().values())
    pairs = {k: v for k, v in pairs.items() if k[0] in used and k[1] in used}
    if len(pairs) > 10920:                       # limite d'une sous-table : on garde les plus fortes
        pairs = dict(sorted(pairs.items(), key=lambda kv: -abs(kv[1]))[:10920])
    kern = newTable("kern")
    kern.version = 0
    sub = KernTable_format_0()
    sub.version, sub.length, sub.coverage, sub.format = 0, None, 1, 0
    sub.kernTable = pairs
    kern.kernTables = [sub]
    f["kern"] = kern
    del f["GPOS"]
    f.save(path)
    print(f"{path} : {len(pairs)} paires")
