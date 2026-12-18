#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""Байт-матрица семейств 2001 г.: проход-2 vs эталон, tm_interp, проход-1.

Использование (из корня стенда):
  python3 bench/fam/matrix.py

Проход-2: бинари, собранные bench/refal2c/refal2c.py из reference_2001/*/r_*_2.ref
  (--entry Gmst1 --style content); входы — bench/fam/inputs/*.xml (восстановлены
  перебором, см. bench/fam/search.py).
Проход-1: собирается здесь из reference_2001/*/r_*.ref; перебираются комбинации
  (--entry Go|VT --style doc|content), фиксируется рабочая.
Эталон 2001: reference_2001/*/r_*.xml (хвостовой перевод строки отбрасывается).
"""
import os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
def _find_ref(base):
    """reference_2001: локально или в соседнем karliukou-legacy-archive."""
    for c in (os.path.join(base, "reference_2001"),
              os.path.join(os.path.dirname(base), "karliukou-legacy-archive", "reference_2001"),
              os.path.join(os.path.dirname(base), "pub", "karliukou-legacy-archive", "reference_2001")):
        if os.path.isdir(c):
            return c
    return os.path.join(base, "reference_2001")
REF = _find_ref(ROOT)
REFAL2C = os.path.join(ROOT, "bench", "refal2c", "refal2c.py")
TM_INTERP = os.path.join(ROOT, "bench", "tm_interp.py")
INP = os.path.join(HERE, "inputs")
TMP = tempfile.mkdtemp(prefix="fammatrix")

def run(binary, doc_path):
    r = subprocess.run([binary, doc_path], capture_output=True, text=True)
    return r.stdout.rstrip() if r.returncode == 0 else None

def run_interp(doc_path):
    r = subprocess.run([sys.executable, TM_INTERP, doc_path], capture_output=True, text=True)
    return r.stdout.rstrip() if r.returncode == 0 else None

def build(ref, entry, style, out):
    with open(out, "w") as f:
        r = subprocess.run([sys.executable, REFAL2C, ref, "--entry", entry,
                            "--style", style], stdout=f, stderr=subprocess.PIPE, text=True)
    if r.returncode != 0:
        return None
    binp = out[:-2]
    c = subprocess.run(["gcc", "-O2", "-o", binp, out, "-lpthread"], capture_output=True, text=True)
    return binp if c.returncode == 0 else None

def main():
    rows = []
    for fam in ("TMPQ", "TM", "TMNDoublePQ", "TMNPQ"):
        for size in (8, 16):
            suffix = "" if size == 8 else str(size)
            inp = os.path.join(INP, "%s_%d.xml" % (fam, size))
            gold = open(os.path.join(REF, fam, "r_%s%s.xml" % (fam, suffix))).read().rstrip()
            b2 = build(os.path.join(REF, fam, "r_%s_2.ref" % fam), "Gmst1", "content",
                       os.path.join(TMP, "%s_2.c" % fam))
            out2 = run(b2, inp) if b2 else None
            ok2 = out2 == gold
            # tm_interp — только семейства без N-маркера
            oki = "-"
            if fam in ("TMPQ", "TM"):
                oki = "OK" if run_interp(inp) == gold else "РАСХОЖДЕНИЕ"
            # проход-1: перебор (entry, style)
            ok1, combo1 = "НЕ НАЙДЕН", "-"
            for entry in ("VT", "Go"):
                for style in ("doc", "content"):
                    b = build(os.path.join(REF, fam, "r_%s.ref" % fam), entry, style,
                              os.path.join(TMP, "%s_%s_%s.c" % (fam, entry, style)))
                    if b and run(b, inp) == gold:
                        ok1, combo1 = "OK", "%s/%s" % (entry, style)
                        break
                if ok1 == "OK":
                    break
            rows.append((fam, size, "OK" if ok2 else "РАСХОЖДЕНИЕ", oki, ok1, combo1))
            print("%-12s n=%-3d проход-2:%-12s tm_interp:%-13s проход-1:%-11s (%s)" %
                  (fam, size, rows[-1][2], oki, ok1, combo1), flush=True)
    bad = [r for r in rows if r[2] != "OK" or (r[3] not in ("OK", "-")) or r[4] != "OK"]
    print("ИТОГ:", "ВСЁ СОШЛОСЬ" if not bad else "РАСХОЖДЕНИЯ: %d" % len(bad))

if __name__ == "__main__":
    main()
