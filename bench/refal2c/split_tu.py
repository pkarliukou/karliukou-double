#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
split_tu.py — multi-TU сборка сшитого остатка (лекарство от OOM cc1 на одном TU).

Вход: <split.c> — выход split_runfn.py (sfn_-тела + маркеры разделов);
      <outdir> — каталог выхода (создаётся).
Выход: outdir/rt.h + outdir/core.c + outdir/pats.c + outdir/builds.c +
       outdir/sfn<N>.c (тела sfn_* группами до ~25K строк; порог —
       SPLIT_TU_MAXLINES). Собирается: gcc -O0 -o prog outdir/*.c -lpthread -lm

Раскладка: rt.h — типы/extern-прототипы рантайма шаблона refal2c (общие
символы одного шаблона C_RUNTIME; при смене шаблона список править здесь);
core.c — рантайм + диспетчер run_fn + обёртки fn_* + хвост (call_fn/loxrt/main);
pats.c / builds.c — таблицы PATS / BUILDS+CONST_SUB; sfn*.c — тела функций
остатка (de-static: прототипы в rt.h нестатические).

Если маркеров split_runfn нет, на выходе один all.c = вход как есть
(запасной путь: большой, но хотя бы собирается один TU).

Использование:
  python3 split_runfn.py < gen.c > gen.split.c
  python3 split_tu.py gen.split.c gen.tu/
  gcc -O0 -o gen gen.tu/*.c -lpthread -lm
"""
import os
import re
import sys

MAXLINES_DEFAULT = 25000

RT_TEMPLATE = r'''
/* rt.h — общий заголовок TU сшитого остатка (split_tu.py). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>

typedef struct T T;
struct T { T *sib, *sub, *fwd; const char *name; unsigned char kind; };
extern T *arena; extern size_t arena_i, arena_n;
#define UNBOUND ((T *)1)
typedef struct { T **p; int n; } REnt;
extern REnt RS[1 << 20];
extern int rt;
void rpush(T **p, int n);
void rpop(int k);
extern char *POOL; extern size_t pool_i;
const char *intern(const char *s, size_t n);
T *mk(unsigned char kind, const char *name, T *sub);

typedef struct { unsigned char typ; const char *name; short bind, sub; } PNode;
enum { P_END, P_ATOM, P_SVAR, P_EVAR, P_SEQ };
extern PNode PATS[];
extern const size_t PATS_N;
int teq(T *a, T *b);
int oeq(T *a, T *b);
int mlist(int i, T *v, T **bs, T **be);

typedef struct { unsigned char typ; const char *name; short bind, sub; } BNode;
enum { B_END, B_ATOM, B_SVAR, B_EVAR, B_SEQ, B_CALL, B_CONST };
extern BNode BUILDS[];
extern const size_t BUILDS_N;
extern T *CONSTS[];
extern const short CONST_SUB[];
T *bnode(int i, T **bs, T **be);
T *blist(int i, T **bs, T **be, T *tail);
void build_consts(void);
T *copy_chain(T *t);
T *gc(T *keep);
T *call_fn(const char *fname, T *args);
T *run_fn(int f, T *a);
T *parse_elem(const char **pp);
void ser_term(T *t);
void dump_term(T *t, int ind);
void dump_chain(T *t, int ind);
'''

# строки префикса шаблона, которые уезжают в rt.h (в core.c не нужны)
CORE_DROP = [
    "typedef struct T T;",
    "struct T { T *sib, *sub, *fwd; const char *name; unsigned char kind; };",
    "typedef struct { unsigned char typ; const char *name; short bind, sub; } PNode;",
    "enum { P_END, P_ATOM, P_SVAR, P_EVAR, P_SEQ };",
    "typedef struct { unsigned char typ; const char *name; short bind, sub; } BNode;",
    "enum { B_END, B_ATOM, B_SVAR, B_EVAR, B_SEQ, B_CALL, B_CONST };",
    "static struct { T **p; int n; } RS[1 << 20];",
]

PATS_RE = re.compile(r"static PNode PATS\[\] = \{.*?\n\};\n", re.S)
BUILDS_RE = re.compile(r"static BNode BUILDS\[\] = \{.*?\n\};\n", re.S)
CONSTS_RE = re.compile(r"static const short CONST_SUB\[.*?\n", re.S)
FNPROTO_RE = re.compile(r"^static T \*fn_(\w+)\(T \*a\);$", re.M)
SFNPROTO_RE = re.compile(r"^static T \*sfn_(\w+)\(int \*fp, T \*\*ap\);$", re.M)
ENUM_RE = re.compile(r"enum \{\n((?:    FN_\w+ = \d+,?\n)+)\};", re.M)


def destatic_prefix(text):
    # RS: определение через REnt из rt.h
    text = text.replace("static struct { T **p; int n; } RS[1 << 20];",
                        "REnt RS[1 << 20];")
    # убрать строки, живущие в rt.h
    for ln in CORE_DROP:
        text = text.replace(ln + "\n", "")
    # снять static с определений/глобалов рантайма (^static и "; static" на строке)
    text = re.sub(r"(?m)^static (?=(?:T|int|void|const|unsigned|char|size_t|long|double|float|REnt) )", "", text)
    text = re.sub(r"(?m)^static (?=(?:T|int|void|const|unsigned|char|size_t) \*)", "", text)
    text = re.sub(r"; static (?=(?:T|int|void|const|unsigned|char|size_t|long|double|float) )", "; ", text)
    text = re.sub(r"; static (?=(?:T|int|void|const|unsigned|char|size_t) \*)", "; ", text)
    return text


def split_tu(src, outdir, maxlines):
    os.makedirs(outdir, exist_ok=True)
    markers = ["/*@@SFN-PROTO@@*/", "/*@@DISPATCH@@*/", "/*@@SFN-BODIES@@*/", "/*@@WRAPPERS@@*/"]
    if any(m not in src for m in markers):
        sys.stderr.write("split_tu: маркеры split_runfn не найдены, один TU all.c\n")
        open(os.path.join(outdir, "all.c"), "w").write(src)
        return 0

    pre_end = src.find("/*@@SFN-PROTO@@*/")
    prefix = src[:pre_end]
    dispatch = src[src.find("/*@@DISPATCH@@*/") + len("/*@@DISPATCH@@*/"):
                   src.find("/*@@SFN-BODIES@@*/")]
    bodies = src[src.find("/*@@SFN-BODIES@@*/") + len("/*@@SFN-BODIES@@*/"):
                 src.find("/*@@WRAPPERS@@*/")]
    wrap_at = src.find("/*@@WRAPPERS@@*/") + len("/*@@WRAPPERS@@*/")
    # хвост: после строк обёрток fn_*
    tail = src[wrap_at:]
    tail = re.sub(r"^static T \*fn_\w+\(T \*a\) \{ return run_fn\(FN_\w+, a\); \}\n", "", tail, flags=re.M)
    wrappers = src[wrap_at:wrap_at + (len(src[wrap_at:]) - len(tail))]

    mp = PATS_RE.search(prefix)
    mb = BUILDS_RE.search(prefix)
    mc = CONSTS_RE.search(prefix)
    menum = ENUM_RE.search(prefix)
    if not (mp and mb and mc and menum):
        sys.stderr.write("split_tu: таблицы/enum не найдены, один TU all.c\n")
        open(os.path.join(outdir, "all.c"), "w").write(src)
        return 0
    pats = mp.group(0)
    builds = mb.group(0) + mc.group(0)
    enum_txt = menum.group(0)

    # --- rt.h ---
    rt = [RT_TEMPLATE.lstrip("\n")]
    rt.append("\n/* enum функций остатка */\n%s\n" % enum_txt)
    rt.append("\n/* обёртки fn_* остатка */\n")
    for m in FNPROTO_RE.finditer(prefix):
        rt.append("T *fn_%s(T *a);\n" % m.group(1))
    rt.append("\n/* тела sfn_* (split_runfn) */\n")
    for m in SFNPROTO_RE.finditer(src):
        rt.append("T *sfn_%s(int *fp, T **ap);\n" % m.group(1))
    open(os.path.join(outdir, "rt.h"), "w").write("".join(rt))

    # --- core.c: префикс (без таблиц) + диспетчер + обёртки + хвост ---
    core = prefix[:mp.start()] + prefix[mp.end():mb.start()] + prefix[mb.end():mc.start()] \
        + prefix[mc.end():]
    # в префиксе остались fn_-прототипы и enum — они теперь в rt.h
    core = FNPROTO_RE.sub("", core)
    core = core.replace(enum_txt + "\n", "")
    core = destatic_prefix(core)
    dispatch = re.sub(r"(?m)^static (?=T \*run_fn\()", "", dispatch)
    wrappers = re.sub(r"(?m)^static (?=T \*fn_)", "", wrappers)
    core = '#include "rt.h"\n' + core + dispatch + wrappers
    # call_fn в хвосте могла остаться static при нестатическом прототипе из rt.h
    tail = re.sub(r"(?m)^static (?=T \*call_fn\()", "", tail)
    core += tail
    # sizeof внешних таблиц в core-TU недоступен — явные счётчики из pats/builds.c
    core = core.replace("sizeof PATS / sizeof PATS[0]", "PATS_N")
    core = core.replace("sizeof BUILDS / sizeof BUILDS[0]", "BUILDS_N")
    open(os.path.join(outdir, "core.c"), "w").write(core)

    # --- pats.c / builds.c ---
    npats = len(re.findall(r"\{ P_", pats))
    open(os.path.join(outdir, "pats.c"), "w").write(
        '#include "rt.h"\n' + pats.replace("static PNode PATS[]", "PNode PATS[]", 1)
        + "\nconst size_t PATS_N = %d;\n" % npats)
    builds = builds.replace("static BNode BUILDS[]", "BNode BUILDS[]", 1)
    builds = builds.replace("static const short CONST_SUB[", "const short CONST_SUB[", 1)
    nbuilds = len(re.findall(r"\{ B_", builds))
    builds += "\nconst size_t BUILDS_N = %d;\n" % nbuilds
    open(os.path.join(outdir, "builds.c"), "w").write('#include "rt.h"\n' + builds)

    # --- sfn-чанки ---
    fns = re.split(r"(?=^static T \*sfn_\w+\(int \*fp, T \*\*ap\) \{)", bodies, flags=re.M)
    fns = [f for f in fns if f.strip()]
    chunk, nlines, idx = [], 0, 0
    outs = []
    for f in fns:
        fl = f.count("\n") + 1
        if chunk and nlines + fl > maxlines:
            outs.append(chunk)
            chunk, nlines = [], 0
        chunk.append(f)
        nlines += fl
    if chunk:
        outs.append(chunk)
    for k, ch in enumerate(outs):
        txt = "".join(ch)
        txt = re.sub(r"(?m)^static (?=T \*sfn_)", "", txt)
        open(os.path.join(outdir, "sfn%d.c" % k), "w").write('#include "rt.h"\n' + txt)
    return len(outs)


def main():
    if len(sys.argv) != 3:
        sys.stderr.write(__doc__)
        return 1
    src = open(sys.argv[1]).read()
    maxlines = int(os.environ.get("SPLIT_TU_MAXLINES", MAXLINES_DEFAULT))
    r = split_tu(src, sys.argv[2], maxlines)
    if isinstance(r, int) and r:
        print("split_tu: %d sfn-TU + core/pats/builds -> %s" % (r, sys.argv[2]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
