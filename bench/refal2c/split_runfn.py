#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
split_runfn.py — расщепление трамплина run_fn сшитого остатка на sfn-функции.

Вход (stdin): самодостаточное .c от refal2c.py (по умолчанию сшитый режим):
один run_fn с switch-«трамплином» (case FN_X … goto next_fn).

Выход (stdout): тот же .c, но каждый case становится отдельной функцией
sfn_<X>(int *fp, T **ap); хвостовой переход в чужую функцию превращается в
"*fp = FN_Y; *ap = a; return (T*)1;" (сентинел), а run_fn — тонким
диспетчером. Смысл — подготовка multi-TU сборки split_tu.py (лекарство от
предела одного TU у cc1 на огромных остатках); для малых остатков выход
просто компилируется как обычный один TU.

Разделы выхода помечены /*@@SFN-PROTO@@*/ /*@@DISPATCH@@*/ /*@@SFN-BODIES@@*/
*@@WRAPPERS@@*/ — их читает split_tu.py. Если run_fn-switch не найден
(нестандартный вход), текст проходит без изменений.

Использование:
  python3 refal2c.py res.ref --entry Go --input none | \
  python3 split_runfn.py > res.split.c
  gcc -O0 -o res res.split.c -lpthread -lm
"""
import re
import sys

RUN_MARK = "static T *run_fn(int f, T *a) {"
WRAP_RE = re.compile(r"^static T \*fn_(\w+)\(T \*a\) \{ return run_fn\(FN_\w+, a\); \}$", re.M)
CASE_RE = re.compile(r"^    case (FN_\w+): \{ /\* .*? \*/$", re.M)
HOP_RE = re.compile(r"f = (FN_\w+); a = (\w+); goto next_fn;")


def split_runfn(src):
    i = src.find(RUN_MARK)
    if i < 0:
        return None
    wm = WRAP_RE.search(src, i)
    if not wm:
        return None
    run_start = i
    seg = src[run_start:wm.start()]
    cases = list(CASE_RE.finditer(seg))
    if not cases:
        return None
    # границы case-блоков: следующий case / default
    bodies = []          # (FN_name, suffix_name, inner_text)
    for k, cm in enumerate(cases):
        start = cm.start()
        end = cases[k + 1].start() if k + 1 < len(cases) else seg.find("    default:", cm.end())
        if end < 0:
            return None
        block = seg[start:end]
        name = cm.group(1)[3:]                      # FN_Go -> Go
        lines = block.splitlines(keepends=True)
        if len(lines) < 4 or "for (;;)" not in lines[1]:
            return None
        inner = "".join(lines[2:-2])                # без closings for/case
        inner = HOP_RE.sub(r"*fp = \1; *ap = \2; return (T *)1;", inner)
        # гард: внутри тела не должно остаться ссылок на next_fn / параметр f
        if "goto next_fn" in inner:
            return None
        bodies.append((name, inner))

    # обёртки fn_*: непрерывный блок строк от wm.start()
    wrap_lines = []
    pos = wm.start()
    while pos < len(src):
        nl = src.find("\n", pos)
        if nl < 0:
            nl = len(src)
        line = src[pos:nl]
        if not WRAP_RE.match(line):
            break
        wrap_lines.append(line + "\n")
        pos = nl + 1
    if len(wrap_lines) != len(bodies):
        return None
    wrappers = "".join(wrap_lines)
    tail = src[pos:]

    prefix = src[:run_start]
    out = [prefix]
    out.append("/*@@SFN-PROTO@@*/\n")
    for name, _ in bodies:
        out.append("static T *sfn_%s(int *fp, T **ap);\n" % name)
    out.append("/*@@DISPATCH@@*/\n")
    out.append("static T *run_fn(int f, T *a) {\n  for (;;) {\n    T *r;\n    switch (f) {\n")
    for name, _ in bodies:
        out.append("    case FN_%s: r = sfn_%s(&f, &a); break;\n" % (name, name))
    out.append('    default: fprintf(stderr, "run_fn: bad id %d\\n", f); exit(2);\n')
    out.append("    }\n    if (r != (T *)1) return r;\n  }\n}\n")
    out.append("/*@@SFN-BODIES@@*/\n")
    for name, inner in bodies:
        out.append("static T *sfn_%s(int *fp, T **ap) {\n  T *a = *ap;\n  for (;;) {\n" % name)
        out.append(inner)
        out.append("  }\n}\n")
    out.append("/*@@WRAPPERS@@*/\n")
    out.append(wrappers)
    out.append(tail)
    return "".join(out)


def main():
    src = sys.stdin.read()
    out = split_runfn(src)
    if out is None:
        sys.stderr.write("split_runfn: run_fn-switch не найден, вход без изменений\n")
        sys.stdout.write(src)
        return 0
    sys.stdout.write(out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
