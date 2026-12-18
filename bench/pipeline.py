#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""Стенд специализации агентной цепочки П4/П5 под семейство задач (D-волна).

Одна команда = полный конвейер агентного контура (generate → build → verify →
bench), СПЕЦИАЛИЗИРОВАННЫЙ под семейство машин Тьюринга. Специализация —
реестр FAMILIES: программа во входе, форма входа (полный/короткий вид
XmlRef5/2001), набивка лент, список судей. Приёмка — контракт tier3:
кандидат (выход проход-2) принимается только при байт-совпадении со ВСЕМИ
судьями семейства (ACCEPTED), любой отказ = REJECTED.

Судьи:
  golden2001 — эталон 2001 г. (только n=8 и n=16: r_X.xml/r_X16.xml);
  проход-1   — бинарь первого прохода SCP4 (r_X.ref, --entry VT --style doc);
  tm_interp  — эталон-интерпретатор задачи (только TM/TMPQ; N-семейства вне
               модели oracle из-за маркера ((N))).

Использование (из корня стенда):
  python3 bench/pipeline.py --family TM --n 16
  python3 bench/pipeline.py --all                    # 4 семейства × n=8,16,32
  python3 bench/pipeline.py --family TMPQ --n 64 --bench-reps 50

© Корлюков Павел Николаевич (Pavel Karliukou), 2026.
"""
import argparse, os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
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
FAM_INP = os.path.join(ROOT, "bench", "fam", "inputs")

INSTR2 = ('<Instruction CurrState="start" CurrSymb="B" NextSymb="B" NextState="stop" Movement="right">\n'
          '<Instruction CurrState="start" CurrSymb="P" NextSymb="Q" NextState="start" Movement="right">\n'
          '</Instruction>\n</Instruction>\n')
INSTR5 = ('<Instruction CurrState="start" CurrSymb="B" NextSymb="B" NextState="stop" Movement="right">\n'
          '<Instruction CurrState="start" CurrSymb="Q" NextSymb="Q" NextState="start" Movement="right">\n'
          '<Instruction CurrState="start" CurrSymb="P" NextSymb="Q" NextState="moveleft" Movement="left">\n'
          '<Instruction CurrState="moveleft" CurrSymb="Q" NextSymb="Q" NextState="moveleft" Movement="left">\n'
          '<Instruction CurrState="moveleft" CurrSymb="B" NextSymb="Q" NextState="start" Movement="right">\n'
          '</Instruction>\n</Instruction>\n</Instruction>\n</Instruction>\n</Instruction>\n')

# ============ СПЕЦИАЛИЗАЦИЯ ПОД СЕМЕЙСТВО ============
FAMILIES = {
    "TM":            dict(instr=INSTR5, form="full",  pad=(6, 5),
                          judges=("golden2001", "проход-1", "tm_interp")),
    "TMPQ":          dict(instr=INSTR2, form="full",  pad=(6, 5),
                          judges=("golden2001", "проход-1", "tm_interp")),
    "TMNPQ":         dict(instr=None,   form="short", pad=None,
                          judges=("golden2001", "проход-1")),
    "TMNDoublePQ":   dict(instr=None,   form="short", pad=None,
                          judges=("golden2001", "проход-1")),
}

def chain(cells, marker=False):
    out = "".join("<Nod><Cell>%s</Cell>" % c for c in cells)
    if marker:
        out += "<Nod><N/>"
    n = len(cells) + (1 if marker else 0)
    return out + "</Nod>" * n

def make_input(fam, n):
    """Вход семейства: канонический 2001 для n∈{8,16}, иначе конвенция стенда."""
    cfg = FAMILIES[fam]
    canon = os.path.join(FAM_INP, "%s_%d.xml" % (fam, n))
    if os.path.exists(canon):
        return open(canon).read(), "канонический 2001 (bench/fam/inputs)"
    if cfg["form"] == "full":
        k, j = cfg["pad"]
        doc = ('<?xml version="1.0"?>\n<!DOCTYPE Go SYSTEM "TM.dtd">\n<Go>\n'
               + cfg["instr"]
               + '<State>start</State>\n'
               + '<LeftTape>\n' + chain(["B"] * (n + k)) + '\n</LeftTape>\n'
               + '<Symbol>P</Symbol>\n'
               + '<RightTape>\n' + chain(["P"] * (n - 1) + ["B"] * j) + '\n</RightTape>\n</Go>')
        return doc, "конвенция стенда: L=B^%d, S=P, R=P^%d B^%d" % (n + k, n - 1, j)
    doc = ('<?xml version="1.0"?>\n<Go>\n<Symbol>P</Symbol>\n'
           '<RightTape>\n%s\n</RightTape>\n</Go>' % chain(["P"] * (n - 1), marker=True))
    return doc, "конвенция стенда: S=P, R=P^%d + ((N))" % (n - 1)

def build(ref, entry, style, cpath):
    with open(cpath, "w") as f:
        r = subprocess.run([sys.executable, REFAL2C, ref, "--entry", entry,
                            "--style", style], stdout=f, stderr=subprocess.PIPE, text=True)
    if r.returncode != 0:
        return None
    binp = cpath[:-2]
    c = subprocess.run(["gcc", "-O2", "-o", binp, cpath, "-lpthread"], capture_output=True, text=True)
    return binp if c.returncode == 0 else None

def run_bin(binary, inp_path):
    r = subprocess.run([binary, inp_path], capture_output=True, text=True)
    return r.stdout.rstrip() if r.returncode == 0 else None

def run_interp(inp_path):
    r = subprocess.run([sys.executable, TM_INTERP, inp_path], capture_output=True, text=True)
    return r.stdout.rstrip() if r.returncode == 0 else None

def bench(binary, inp_path, reps):
    r = subprocess.run([binary, inp_path, "--bench", str(reps)], capture_output=True, text=True)
    txt = (r.stdout + r.stderr).strip().splitlines()
    return txt[-1] if txt else "—"

def pipeline(fam, n, tmp, reps):
    cfg = FAMILIES[fam]
    print("== %s n=%d ==" % (fam, n))
    doc, how = make_input(fam, n)
    print("вход: %s" % how)
    inp_path = os.path.join(tmp, "%s_%d.xml" % (fam, n))
    open(inp_path, "w").write(doc)

    b2 = build(os.path.join(REF, fam, "r_%s_2.ref" % fam), "Gmst1", "content",
               os.path.join(tmp, "%s_p2.c" % fam))
    if not b2:
        print("сборка проход-2: ПАДЕНИЕ → приёмка: REJECTED")
        return False
    out2 = run_bin(b2, inp_path)

    verdicts = []
    for judge in cfg["judges"]:
        if judge == "golden2001":
            suffix = "" if n == 8 else str(n)
            gpath = os.path.join(REF, fam, "r_%s%s.xml" % (fam, suffix))
            if not os.path.exists(gpath):
                verdicts.append((judge, "—", "нет эталона для n=%d" % n))
                continue
            gold = open(gpath).read().rstrip()
            ok = out2 == gold
            verdicts.append((judge, "ACCEPTED" if ok else "REJECTED",
                             "r_%s%s.xml, %d байт" % (fam, suffix, len(gold))))
        elif judge == "проход-1":
            b1 = build(os.path.join(REF, fam, "r_%s.ref" % fam), "VT", "doc",
                       os.path.join(tmp, "%s_p1.c" % fam))
            ok = b1 and run_bin(b1, inp_path) == out2
            verdicts.append((judge, "ACCEPTED" if ok else "REJECTED",
                             "бинарь r_%s.ref (VT/doc), байт-в-байт" % fam))
        elif judge == "tm_interp":
            ok = out2 is not None and run_interp(inp_path) == out2
            verdicts.append((judge, "ACCEPTED" if ok else "REJECTED",
                             "bench/tm_interp.py, байт-в-байт"))
    # Контракт tier3: строго по ВСЕМ применимым судьям; судья «—» (эталона для
    # данного n не существует) — не отказ, а отсутствие требования.
    applicable = [(name, v) for name, v, _ in verdicts if v != "—"]
    accepted = bool(applicable) and all(v == "ACCEPTED" for _, v in applicable)
    for name, v, note in verdicts:
        print("  %-11s %-9s (%s)" % (name, v, note))
    print("приёмка: %s" % ("ACCEPTED" if accepted else "REJECTED"))
    print("замер: %s" % bench(b2, inp_path, reps))
    return accepted

def main():
    ap = argparse.ArgumentParser(description="Стенд специализации пайплайна П4/П5 под семейство")
    ap.add_argument("--family", choices=list(FAMILIES), help="семейство задач")
    ap.add_argument("--n", default="8,16,32", help="размеры через запятую (по умолчанию 8,16,32)")
    ap.add_argument("--all", action="store_true", help="все семейства")
    ap.add_argument("--bench-reps", type=int, default=50, help="повторы --bench")
    a = ap.parse_args()
    fams = list(FAMILIES) if a.all or not a.family else [a.family]
    if not a.all and not a.family:
        ap.error("нужен --family или --all")
    sizes = [int(x) for x in a.n.split(",")]
    tmp = tempfile.mkdtemp(prefix="pipeline")
    total = ok = 0
    for fam in fams:
        for n in sizes:
            total += 1
            ok += 1 if pipeline(fam, n, tmp, a.bench_reps) else 0
            print()
    print("ИТОГ ПРИЁМКИ: %s (%d/%d)" % ("ACCEPTED" if ok == total else "REJECTED", ok, total))
    return 0 if ok == total else 1

if __name__ == "__main__":
    sys.exit(main())
