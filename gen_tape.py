#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
gen_tape.py — генератор входов TM<n>.xml для масштабирования TMDoublePQ.

Воспроизводит структуру examples/TM16.xml (16 P на ленте):
  Symbol = P, RightTape = (n-1) P + 5 B, LeftTape = (n+6) B.
Для n=16 генерируемый файл идентичен examples/TM16.xml (без комментариев).

Использование: python3 gen_tape.py <n> [output.xml]
"""
import re
import sys
import os

BASE = os.path.dirname(os.path.abspath(__file__))
TEMPLATE = os.path.join(BASE, "examples", "TM16.xml")

INSTR = """<Go>

<Instruction CurrState="start"    CurrSymb="B" NextSymb="B" NextState="stop"     Movement="right">
<Instruction CurrState="start"    CurrSymb="Q" NextSymb="Q" NextState="start"    Movement="right">
<Instruction CurrState="start"    CurrSymb="P" NextSymb="Q" NextState="moveleft" Movement="left" >
<Instruction CurrState="moveleft" CurrSymb="Q" NextSymb="Q" NextState="moveleft" Movement="left" >
<Instruction CurrState="moveleft" CurrSymb="B" NextSymb="Q" NextState="start"    Movement="right">
</Instruction>
</Instruction>
</Instruction>
</Instruction>
</Instruction>

<State>start</State>
"""


def tape_cells(cells):
    """Right-leaning дерево Nod/Cell, как в TM16.xml (3 ячейки в строке, 11 закрытий)."""
    parts = []
    row = []
    for c in cells:
        row.append(f"<Nod><Cell>{c}</Cell>")
        if len(row) == 3:
            parts.append("".join(row))
            row = []
    if row:
        parts.append("".join(row))
    closes = []
    row = []
    for _ in range(len(cells)):
        row.append("</Nod>")
        if len(row) == 11:
            closes.append("".join(row))
            row = []
    if row:
        closes.append("".join(row))
    return "\n".join(parts) + "\n" + "\n".join(closes)


def gen(n):
    left = ["B"] * (n + 6)
    right = ["P"] * (n - 1) + ["B"] * 5
    body = INSTR
    body += "\n<LeftTape>\n" + tape_cells(left) + "\n</LeftTape>\n\n"
    body += "<Symbol>P</Symbol>\n\n"
    body += "<RightTape>\n" + tape_cells(right) + "\n</RightTape>\n\n</Go>"
    return ('<!--=======================================================================-->\n'
            f'<!--  TMg{n}.xml (generated: {n} Ps on the tape)              -->\n'
            '<!--  Input for TM.xsl / TMDoublePQ.xsl (see Karliukou&Nemytykh). -->\n'
            '<!--=======================================================================-->\n\n\n'
            '<!DOCTYPE Go SYSTEM "TM.dtd">\n\n' + body)


def gen_from_template(n):
    """Для n=16 — точная копия TM16.xml; для других n — тот же формат."""
    t = open(TEMPLATE).read()
    if n == 16:
        return t
    return gen(n)


if __name__ == "__main__":
    n = int(sys.argv[1])
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(BASE, "examples", f"TMg{n}.xml")
    open(out, "w").write(gen_from_template(n))
    print(f"written {out}")
