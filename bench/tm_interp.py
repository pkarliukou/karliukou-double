#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
tm_interp.py — универсальный интерпретатор машины Тьюринга (ОДИН слой интерпретации).
© Корлюков Павел Николаевич (Pavel Karliukou), 2026.

Аналог демо-стиля TMDoublePQ.xsl, но на Python: читает программу ТМ (таблицу
инструкций) и ленту из входного XML, выполняет пошагово, печатает финальную
конфигурацию в формате <tm> (байт-в-байт совместимо с остатком SCP4).

Использование: python3 tm_interp.py input.xml > output.xml
"""
import re
import sys
from xml.etree import ElementTree as ET


def serialize(tape, head):
    left = tape[:head][::-1]   # в файле — от головки наружу (зеркало)
    sym = tape[head] if 0 <= head < len(tape) else 'B'
    right = tape[head + 1:] if 0 <= head < len(tape) else []

    def chain(cs):
        out = []
        for c in cs:
            out.append('<Nod><Cell>%s</Cell>' % c)
        out.append('</Nod>' * len(cs))
        return ''.join(out)

    return ('<tm><LeftTape>%s</LeftTape><Symbol>%s</Symbol><RightTape>%s</RightTape></tm>'
            % (chain(left), sym, chain(right)))


def main():
    root = ET.parse(sys.argv[1]).getroot()

    # таблица инструкций: (CurrState, CurrSymb) -> (NextSymb, NextState, Movement)
    table = {}
    for ins in root.iter('Instruction'):
        table[(ins.get('CurrState'), ins.get('CurrSymb'))] = (
            ins.get('NextSymb'), ins.get('NextState'), ins.get('Movement'))

    # лента: секции хранятся ОТ ГОЛОВКИ наружу (ближайшая к головке — первая
    # в документе), поэтому левая секция зеркалится; головка на Symbol.
    lt, sym, rt = root.find('LeftTape'), root.find('Symbol'), root.find('RightTape')
    cells = lambda e: [c.text for c in e.iter('Cell')]
    lcells, rcells = cells(lt), cells(rt)
    tape = lcells[::-1] + [sym.text] + rcells
    head = len(lcells)

    state = 'start'
    while True:
        while head < 0:
            tape.insert(0, 'B'); head += 1
        while head >= len(tape):
            tape.append('B')
        act = table.get((state, tape[head]))
        if act is None:
            break
        nxt, state, mov = act
        tape[head] = nxt
        head += 1 if mov == 'right' else -1

    sys.stdout.write(serialize(tape, head))


if __name__ == '__main__':
    main()
