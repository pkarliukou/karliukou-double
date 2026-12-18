#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""Поиск входов 2001 г.: перебор параметров ленты до байт-совпадения с эталоном."""
import itertools, subprocess, sys, os

FAM = "/tmp/fam"
def _find_ref(base):
    """reference_2001: локально (стенд) или в соседнем karliukou-legacy-archive (публикация)."""
    for c in (os.path.join(base, "reference_2001"),
              os.path.join(os.path.dirname(base), "karliukou-legacy-archive", "reference_2001"),
              os.path.join(os.path.dirname(base), "pub", "karliukou-legacy-archive", "reference_2001")):
        if os.path.isdir(c):
            return c
    return os.path.join(base, "reference_2001")
REF = _find_ref(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

def chain(cells, marker=False):
    out = "".join("<Nod><Cell>%s</Cell>" % c for c in cells)
    if marker:
        out += "<Nod><N/>"
    n = len(cells) + (1 if marker else 0)
    return out + "</Nod>" * n

INSTR2 = ('<Instruction CurrState="start" CurrSymb="B" NextSymb="B" NextState="stop" Movement="right">\n'
          '<Instruction CurrState="start" CurrSymb="P" NextSymb="Q" NextState="start" Movement="right">\n'
          '</Instruction>\n</Instruction>\n')
INSTR5 = ('<Instruction CurrState="start" CurrSymb="B" NextSymb="B" NextState="stop" Movement="right">\n'
          '<Instruction CurrState="start" CurrSymb="Q" NextSymb="Q" NextState="start" Movement="right">\n'
          '<Instruction CurrState="start" CurrSymb="P" NextSymb="Q" NextState="moveleft" Movement="left">\n'
          '<Instruction CurrState="moveleft" CurrSymb="Q" NextSymb="Q" NextState="moveleft" Movement="left">\n'
          '<Instruction CurrState="moveleft" CurrSymb="B" NextSymb="Q" NextState="start" Movement="right">\n'
          '</Instruction>\n</Instruction>\n</Instruction>\n</Instruction>\n</Instruction>\n')

def full_xml(instr, left, sym, right, marker=False, lmark=False):
    return ('<?xml version="1.0"?>\n<!DOCTYPE Go SYSTEM "TM.dtd">\n<Go>\n'
            + instr
            + '<State>start</State>\n'
            + '<LeftTape>\n' + chain(left, lmark) + '\n</LeftTape>\n'
            + '<Symbol>%s</Symbol>\n' % sym
            + '<RightTape>\n' + chain(right, marker) + '\n</RightTape>\n</Go>')

def short_xml(sym, right, marker):
    return ('<?xml version="1.0"?>\n<Go>\n<Symbol>%s</Symbol>\n'
            '<RightTape>\n%s\n</RightTape>\n</Go>' % (sym, chain(right, marker)))

def run(binary, doc):
    with open("/tmp/fam/in.xml", "w") as f:
        f.write(doc)
    r = subprocess.run([binary, "/tmp/fam/in.xml"], capture_output=True, text=True)
    return r.stdout.rstrip() if r.returncode == 0 else None

def target(fam, name):
    return open("%s/%s/%s" % (REF, fam, name)).read().rstrip()

def search_full(binary, instr, gold, n, lmark=False, tag=""):
    # LeftTape = k B, Symbol ∈ {P,B}, RightTape = B^c P^a B^b
    a = n - 1
    for sym in ("P", "B"):
        for k in range(0, 36):
            for c in range(0, 36):
                for b in range(0, 36):
                    doc = full_xml(instr, ["B"] * k, sym, ["B"] * c + ["P"] * a + ["B"] * b,
                                   marker=False, lmark=lmark)
                    if run(binary, doc) == gold:
                        print("НАЙДЕНО %s: L=B^%d, S=%s, R=B^%d P^%d B^%d" % (tag, k, sym, c, a, b))
                        return (k, sym, c, b)
    return None

def search_short(binary, gold, n, tag=""):
    # Symbol ∈ {P,B} + RightTape = B^c P^(n-1) B^b [+N]
    a = n - 1
    for mark in (True, False):
        for sym in ("P", "B"):
            for c in range(0, 36):
                for b in range(0, 36):
                    doc = short_xml(sym, ["B"] * c + ["P"] * a + ["B"] * b, mark)
                    if run(binary, doc) == gold:
                        print("НАЙДЕНО %s: S=%s R=B^%d P^%d B^%d mark=%s" % (tag, sym, c, a, b, mark))
                        return (sym, c, a, b, mark)
    return None

def main():
    which = sys.argv[1]
    if which == "TMPQ":
        for nm, n in (("r_TMPQ.xml", 8), ("r_TMPQ16.xml", 16)):
            g = target("TMPQ", nm)
            search_full("/tmp/fam/r_TMPQ_2", INSTR2, g, n, tag="TMPQ " + nm)
    elif which == "TM":
        for nm, n in (("r_TM.xml", 8), ("r_TM16.xml", 16)):
            g = target("TM", nm)
            search_full("/tmp/fam/r_TM_2", INSTR5, g, n, tag="TM " + nm)
    elif which == "TMNDoublePQ":
        for nm, n in (("r_TMNDoublePQ.xml", 8), ("r_TMNDoublePQ16.xml", 16)):
            g = target("TMNDoublePQ", nm)
            search_short("/tmp/fam/r_TMNDoublePQ_2", g, n, tag="TMNDoublePQ " + nm)
    elif which == "TMNPQ":
        for nm, n in (("r_TMNPQ.xml", 8), ("r_TMNPQ16.xml", 16)):
            g = target("TMNPQ", nm)
            search_short("/tmp/fam/r_TMNPQ_2", g, n, tag="TMNPQ " + nm)

if __name__ == "__main__":
    main()
