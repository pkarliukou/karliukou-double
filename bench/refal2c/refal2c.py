#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
refal2c.py — мини-кодогенератор: остаток SCP4 (Refal-5, формат cgr54) -> C.
© Корлюков Павел Николаевич (Pavel Karliukou), 2026.

Вход:  .ref-файл остатка (например result/TMDoublePQ/r_TMDoublePQ_2.ref).
Выход: самодостаточный .c (stdout): рантайм + функции остатка + харнесс.

Семантика (единая для паттернов, данных и сериализации):
  - ( ... )  = скобочный терм = последовательность элементов;
  - (X )     = скобка с одним атомом X — маркер тега элемента;
  - элемент XML <T a="v">…</T> = ((T (a v)… )контент…), атрибуты — ВНУТРИ
    маркера (формат XmlRef5/2001), текст — атомы (по пробелам);
  - e.X — срез последовательности (шарится при сплайсе хвоста), s.X — один
    символ; повторные переменные обязаны совпадать (проверяется);
  - <F args...> в хвосту rhs -> цикл (без роста стека); встроенный GC
    компактифицирует арену в хвостовых точках.

Использование:
  python3 refal2c.py residual.ref [--entry NAME] [--style doc|content] [--generic]
                                  [--input xml|none|term] [--target c|cpp|go] > gen.c
  gcc -O2 -o gen gen.c
  ./gen input.xml [--bench [reps]]        # выход — байт-в-байт XML

Режимы входа (--input): xml (по умолчанию, вход — XML-документ), none
(entry вызывается с пустым аргументом; шитые остатки sew_lox.py), term
(вход — Refal-терм из файла; lox_eval.ref). В term|none s-переменная —
любой один объект (атом или скобка), а не только атом, и доступны
встроенные Case C (Ferr/Ftick/Fclock/Fput/Fcat/Fnl/Fj2s/Fadd/Fsub/Fmul/
Fdiv/Fgt/Fge/Fjeq/Fdeep/Fiset).

«Сшитый» режим (по умолчанию): сопоставление и сборка каждого слога
генерируются прямым C-кодом (без интерпретации дескрипторов); --generic —
прежний дескрипторный путь (для A/B и отладки).
"""
import re
import sys

TOK = re.compile(r"\(|\)|\{|\}|<|>|;|=|,|:|\$[A-Za-z_]+|[es]\.[A-Za-z0-9_]+|"
                 r"#[-+A-Za-z0-9_.]+|"
                 r"[A-Za-z_][A-Za-z0-9_.]*|\"(?:\\.|[^\"\\])*\"|'[^']*'")

_ESCAPES = {"n": "\n", "t": "\t", "r": "\r", "\\": "\\", '"': '"', "'": "'"}


def cstr(s):
    """C-литерал для атома/имени из остатка (атомы могут содержать \\n, \", \\)."""
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') \
        .replace("\n", "\\n").replace("\r", "\\r").replace("\t", "\\t") + '"'


def _unquote(tok):
    """Строковый атом Refal-источника: '...' — как есть, "..." — с экранированием."""
    body = tok[1:-1]
    if tok.startswith("'"):
        return body
    return re.sub(r"\\(.)", lambda m: _ESCAPES.get(m.group(1), m.group(1)),
                  body, flags=re.S)


def strip_comments(src):
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    return "\n".join(ln for ln in src.splitlines() if not ln.lstrip().startswith("*"))


class Parser:
    def __init__(self, src):
        self.t = [m.group(0) for m in TOK.finditer(strip_comments(src))]
        self.i = 0

    def peek(self):
        return self.t[self.i] if self.i < len(self.t) else None

    def next(self):
        tok = self.peek()
        self.i += 1
        return tok

    def item(self):
        tok = self.peek()
        if tok == "(":
            self.next()
            items = []
            while self.peek() != ")":
                items.append(self.item())
            self.next()
            return ("seq", items)
        if tok == "<":
            self.next()
            name = self.next()
            args = []
            while self.peek() != ">":
                args.append(self.item())
            self.next()
            return ("call", name, args)
        if tok is None:
            raise SyntaxError("неожиданный конец файла")
        self.next()
        if tok.startswith("$"):
            raise SyntaxError(f"директива в выражении: {tok}")
        if re.match(r"^[es]\.", tok):
            return ("var", tok[0], tok)
        return ("atom", _unquote(tok) if tok[0] in "'\"" else tok)


def parse_file(src):
    p = Parser(src)
    funcs, entry = [], None
    next_entry = False
    while p.peek() is not None:
        tok = p.next()
        if tok == "$EXTRN":
            while p.peek() != ";":
                p.next()
            p.next()
            continue
        if tok == "$ENTRY":
            next_entry = True      # помечает СЛЕДУЮЩЕЕ определение функции
            continue
        name = tok
        assert p.next() == "{", f"ожидалась {{ после {name}"
        clauses = []
        while p.peek() != "}":
            pat = []
            guards = []           # вычислительные условия: , <Вызов…>:паттерн
            while p.peek() != "=":
                if p.peek() == ",":
                    p.next()
                    gcall = p.item()
                    if gcall[0] != "call":
                        raise SyntaxError("после , ожидается <Вызов…>")
                    if p.next() != ":":
                        raise SyntaxError("после условия ожидается :")
                    gpat = []
                    while p.peek() not in ("=", ","):
                        gpat.append(p.item())
                    guards.append((gcall, ("seq", gpat)))
                    continue
                pat.append(p.item())
            p.next()
            rhs = []
            while p.peek() != ";":
                rhs.append(p.item())
            p.next()
            clauses.append((("seq", pat), guards, ("seq", rhs)))
        p.next()
        is_ent = next_entry
        next_entry = False
        if is_ent:
            entry = name
        funcs.append((name, is_ent, clauses))
    return funcs, entry


class Gen:
    def __init__(self):
        self.pats, self.builds = [], []
        self.elem = False
        self.fuse = False
        self.fu_ctr = 0
        self.constants = []          # индексы поддеревьев в builds, построенных один раз

    @staticmethod
    def is_const(item):
        """константа = ни переменных, ни вызовов — строится один раз и шарится"""
        if item[0] == "atom":
            return True
        if item[0] == "seq":
            return all(Gen.is_const(x) for x in item[1])
        return False

    @staticmethod
    def _elem_shape(it):
        """Элемент ((Tag attrs…) kids…): маркер — скобка с атомом-тегом первой."""
        if it[0] != "seq" or not it[1]:
            return None
        m = it[1][0]
        if m[0] != "seq" or not m[1] or m[1][0][0] != "atom":
            return None
        return m[1][0][1], m[1][1:], it[1][1:]

    # ---- паттерны: P_ATOM/P_SVAR/P_EVAR/P_SEQ/P_END ----
    def plist(self, items, binds):
        """каждый список — непрерывный блок [узлы..., P_END];
        подсписки размещаются ПОСЛЕ (резерв + дозаполнение)."""
        start = len(self.pats)
        self.pats.extend([None] * (len(items) + 1))
        k = start
        for it in items:
            if it[0] == "atom":
                self.pats[k] = ("ATOM", it[1], -1, -1)
            elif it[0] == "var":
                b = binds.setdefault(it[2], len(binds))
                self.pats[k] = ("SVAR" if it[1] == "s" else "EVAR", "", b, -1)
            elif self.elem and self._elem_shape(it) is not None:
                tag, attr_items, kid_items = self._elem_shape(it)
                asub = self.plist(attr_items, binds)
                ksub = self.plist(kid_items, binds)
                self.pats[k] = ("ELEM", tag, asub, ksub)   # bind := атрибуты, sub := дети
            elif it[0] == "seq":
                sub = self.plist(it[1], binds)
                self.pats[k] = ("SEQ", "", -1, sub)
            else:
                raise ValueError(f"в паттерне недопустим {it[0]}")
            k += 1
        self.pats[k] = ("END", "", -1, -1)
        return start

    # ---- конструкции: B_ATOM/B_SVAR/B_EVAR/B_SEQ/B_CALL/B_CONST/B_END ----
    def blist(self, items, binds):
        start = len(self.builds)
        self.builds.extend([None] * (len(items) + 1))
        k = start
        for it in items:
            if self.is_const(it) and not __import__("os").environ.get("REFAL2C_NOCONST"):
                if it[0] == "seq":
                    children = self.blist(it[1], binds)
                    sub = len(self.builds)
                    self.builds.append(("SEQ", "", -1, children))   # терм-обёртка
                    self.builds.append(("END", "", -1, -1))
                else:
                    sub = len(self.builds)
                    self.builds.append(("ATOM", it[1], -1, -1))
                    self.builds.append(("END", "", -1, -1))
                self.constants.append(sub)
                self.builds[k] = ("CONST", "", len(self.constants) - 1, -1)
            elif it[0] == "atom":
                self.builds[k] = ("ATOM", it[1], -1, -1)
            elif it[0] == "var":
                self.builds[k] = ("SVAR" if it[1] == "s" else "EVAR", "", binds[it[2]], -1)
            elif self.elem and self._elem_shape(it) is not None:
                tag, attr_items, kid_items = self._elem_shape(it)
                asub = self.blist(attr_items, binds)
                ksub = self.blist(kid_items, binds)
                self.builds[k] = ("ELEM", tag, asub, ksub)   # bind := атрибуты, sub := дети
            elif it[0] == "seq":
                sub = self.blist(it[1], binds)
                self.builds[k] = ("SEQ", "", -1, sub)
            elif it[0] == "call":
                sub = self.blist(it[2], binds)
                self.builds[k] = ("CALL", it[1], -1, sub)
            else:
                raise ValueError(it)
            k += 1
        self.builds[k] = ("END", "", -1, -1)
        return start


def is_tail_call(rhs):
    return len(rhs[1]) == 1 and rhs[1][0][0] == "call"


def stitchable_pats(g, pstart):
    """Слог можно «сшить»: все e-переменные хвостовые в своих списках и без
    повторов (для повторов нужен перебор длин — остаёмся на общем матче)."""
    seen = set()

    def walk(i):
        while g.pats[i][0] != "END":
            typ, name, bind, sub = g.pats[i]
            if typ == "EVAR":
                if g.pats[i + 1][0] != "END" or bind in seen:
                    return False
                seen.add(bind)
            elif typ == "SEQ" and not walk(sub):
                return False
            elif typ == "ELEM" and not (walk(bind) and walk(sub)):
                return False
            i += 1
        return True

    return walk(pstart)


def emit_match_st(g, pstart, fail, depth, anyobj=False):
    """Прямой код сопоставления списка pstart с цепочкой v<depth>."""
    out, i = [], pstart
    v = "v%d" % depth
    while g.pats[i][0] != "END":
        typ, name, bind, sub = g.pats[i]
        if typ == "ATOM":
            out.append('        if (!%s || %s->kind != \'s\' || %s->name != PATS[%d].name) goto %s;'
                       % (v, v, v, i, fail))
            out.append("        %s = %s->sib;" % (v, v))
        elif typ == "SVAR":
            if anyobj:
                # --input term/none: s-переменная = любой один объект (атом|скобка)
                out.append("        if (!%s) goto %s;" % (v, fail))
                out.append("        if (be[%d] == UNBOUND) { bs[%d] = %s; be[%d] = %s->sib; }"
                           % (bind, bind, v, bind, v))
                out.append("        else if (!oeq(bs[%d], %s)) goto %s;" % (bind, v, fail))
            else:
                out.append("        if (!%s || %s->kind != 's') goto %s;" % (v, v, fail))
                out.append("        if (be[%d] == UNBOUND) { bs[%d] = %s; be[%d] = %s->sib; }"
                           % (bind, bind, v, bind, v))
                out.append("        else if (bs[%d]->name != %s->name) goto %s;" % (bind, v, fail))
            out.append("        %s = %s->sib;" % (v, v))
        elif typ == "EVAR":
            out.append("        if (be[%d] == UNBOUND) { bs[%d] = %s; be[%d] = 0; }"
                       % (bind, bind, v, bind))
            out.append("        else if (!teq(bs[%d], be[%d])) goto %s;" % (bind, bind, fail))
            out.append("        %s = 0;" % v)
        elif typ == "ELEM":
            wa, wk = "v%da" % depth, "v%db" % depth
            out.append("        if (!%s) goto %s;" % (v, fail))
            out.append("        { const char *tg%d; T *%s, *%s;" % (depth, wa, wk))
            out.append("          if (%s->kind == 'e') { tg%d = %s->name; %s = %s->sub; %s = %s->fwd; }"
                       % (v, depth, v, wa, v, wk, v))
            out.append("          else { T *mk%d = %s->sub;"
                       " if (%s->kind != 'b' || !mk%d || mk%d->kind != 'b' || !mk%d->sub || mk%d->sub->kind != 's') goto %s;"
                       " tg%d = mk%d->sub->name; %s = mk%d->sub->sib; %s = %s->sub->sib; }"
                       % (depth, v, v, depth, depth, depth, depth, fail, depth, depth, wa, depth, wk, v))
            out.append("          if (tg%d != PATS[%d].name) goto %s;" % (depth, i, fail))
            out.append("          { T *v%d = %s;" % (depth + 1, wa))
            out.extend("  " + ln for ln in emit_match_st(g, bind, fail, depth + 1, anyobj))
            out.append("            if (v%d) goto %s; }" % (depth + 1, fail))
            out.append("          { T *v%d = %s;" % (depth + 1, wk))
            out.extend("  " + ln for ln in emit_match_st(g, sub, fail, depth + 1, anyobj))
            out.append("            if (v%d) goto %s; } }" % (depth + 1, fail))
            out.append("        %s = %s->sib;" % (v, v))
        elif typ == "SEQ":
            w = "v%d" % (depth + 1)
            sv = "sv%d" % depth
            out.append("        if (!%s) goto %s;" % (v, fail))
            out.append("        { T *%s = %s->sib;" % (sv, v))
            out.append("          if (%s->kind == 'e') %s = plain_of(%s);" % (v, v, v))
            out.append("          if (%s->kind != 'b') goto %s;" % (v, fail))
            out.append("          { T *%s = %s->sub;" % (w, v))
            out.extend("  " + ln for ln in emit_match_st(g, sub, fail, depth + 1, anyobj))
            out.append("            if (%s) goto %s; }" % (w, fail))
            out.append("          %s = %s; }" % (v, sv))
        i += 1
    out.append("        if (%s) goto %s;" % (v, fail))
    return out


def emit_build_st(g, bstart, h, p, depth, known_fns, anyobj=False):
    """Прямой код сборки списка bstart в цепочку (h, p); tail=0 (как везде)."""
    out, i = [], bstart
    while g.builds[i][0] != "END":
        typ, name, bind, sub = g.builds[i]
        is_last = g.builds[i + 1][0] == "END"
        app = ("          if (%s) %s->sib = t; else %s = t; %s = t;" % (p, p, h, p))
        if typ == "ATOM":
            out.append("        { T *t = mk('s', BUILDS[%d].name, 0);" % i)
            out.append(app + " }")
        elif typ == "SVAR":
            if anyobj:
                out.append("        { T *t = shell_copy(bs[%d]);" % bind)

            else:
                out.append("        { T *t = mk('s', bs[%d]->name, 0);" % bind)
            out.append(app + " }")
        elif typ == "CONST":
            out.append("        { T *x = CONSTS[%d], *t = shell_copy(x);" % bind)
            out.append(app + " }")
        elif typ == "ELEM":
            ha, pa = "ha%d" % (depth + 1), "pa%d" % (depth + 1)
            hk, pk = "hk%d" % (depth + 1), "pk%d" % (depth + 1)
            out.append("        { T *%s = 0, *%s = 0, *%s = 0, *%s = 0;" % (ha, pa, hk, pk))
            out.append("          rpush(&%s, 1); rpush(&%s, 1); rpush(&%s, 1); rpush(&%s, 1);"
                       % (ha, pa, hk, pk))
            out.extend("  " + ln for ln in emit_build_st(g, bind, ha, pa, depth + 1, known_fns, anyobj))
            out.extend("  " + ln for ln in emit_build_st(g, sub, hk, pk, depth + 1, known_fns, anyobj))
            out.append("          rpop(4);")
            out.append("          T *t = mk('e', BUILDS[%d].name, %s); t->fwd = %s;" % (i, ha, hk))
            out.append(app + " }")
        elif typ == "SEQ":
            hn, pn = "h%d" % (depth + 1), "p%d" % (depth + 1)
            out.append("        { T *%s = 0, *%s = 0;" % (hn, pn))
            out.append("          rpush(&%s, 1); rpush(&%s, 1);" % (hn, pn))
            out.extend("  " + ln for ln in emit_build_st(g, sub, hn, pn, depth + 1, known_fns, anyobj))
            out.append("          rpop(2);")
            out.append("          T *t = mk('b', 0, %s);" % hn)
            out.append(app + " }")
        elif typ in ("EVAR", "CALL"):
            if typ == "CALL":
                an, ap = "ha%d" % (depth + 1), "pa%d" % (depth + 1)
                if name in known_fns:
                    call = "fn_%s(%s)" % (re.sub(r"[^A-Za-z0-9_]", "_", name), an)
                else:
                    call = 'call_fn(%s, %s)' % (cstr(name), an)
                pro = ["        { T *%s = 0, *%s = 0;" % (an, ap),
                       "          rpush(&%s, 1); rpush(&%s, 1);" % (an, ap)]
                pro += ["  " + ln for ln in emit_build_st(g, sub, an, ap, depth + 1, known_fns, anyobj)]
                pro += ["          rpop(2);"]
                segexpr, endexpr = call, "0"
            else:
                pro = ["        {"]
                segexpr, endexpr = "bs[%d]" % bind, "be[%d]" % bind
            if is_last:
                # хвостовой срез/вызов последним элементом — шарим (как blist)
                out.extend(pro)
                out.append("          T *seg = %s, *end = %s;" % (segexpr, endexpr))
                if typ == "EVAR":
                    out.append("          if (end == 0) { if (seg) { if (%s) %s->sib = seg; else %s = seg; } }"
                               % (p, p, h))
                    out.append("          else { T *last = 0;")
                    out.append("            for (T *x = seg; x != end; x = x->sib) {")
                    out.append("              T *c = shell_copy(x);")
                    out.append("              if (last) last->sib = c; else if (%s) %s->sib = c; else %s = c;"
                               % (p, p, h))
                    out.append("              last = c; }")
                    out.append("            if (last) %s = last; }" % p)
                else:
                    out.append("          if (seg) { if (%s) %s->sib = seg; else %s = seg; }" % (p, p, h))
                out.append("        }")
            else:
                out.extend(pro)
                out.append("          { T *seg = %s, *end = %s, *last = 0;" % (segexpr, endexpr))
                out.append("            for (T *x = seg; x != end; x = x->sib) {")
                out.append("              T *c = shell_copy(x);")
                out.append("              if (last) last->sib = c; else if (%s) %s->sib = c; else %s = c;"
                           % (p, p, h))
                out.append("              last = c; }")
                out.append("            if (last) %s = last; }" % p)
                out.append("        }")
        i += 1
    return out


C_RUNTIME = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <sys/mman.h>

typedef struct T T;
struct T { T *sib, *sub, *fwd; const char *name; unsigned char kind; };
static T *arena; static size_t arena_i, arena_n;

static unsigned long long n_mk, n_gc;
static int arena_mmap_ok;
static void *arena_alloc(size_t nbytes) {
    void *p = mmap(0, nbytes, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (p != MAP_FAILED) { arena_mmap_ok = 1; return p; }
    arena_mmap_ok = 0;
    return calloc(1, nbytes);
}
static T *mk(unsigned char kind, const char *name, T *sub) {
    n_mk++;
    if (arena_i >= arena_n) { fprintf(stderr, "arena overflow\n"); exit(2); }
    T *t = &arena[arena_i++];
    t->sib = 0; t->sub = sub; t->fwd = 0; t->name = name; t->kind = kind;
    return t;
}

static T *shell_copy(T *x) {
    T *t = mk(x->kind, x->name, x->sub);
    if (x->kind == 'e') t->fwd = x->fwd;
    return t;
}

/* 'e' -> plain-форма ((Tag attrs...) kids...): маркер+тег аллоцируются,
   attrs/kids шарятся. Нужно матчерам P_SEQ: 'e' равен plain всюду. */
static T *plain_of(T *t) {
    if (t->kind != 'e') return t;
    T *tag = mk('s', t->name, 0);
    tag->sib = t->sub;
    T *inner = mk('b', 0, tag);
    inner->sib = t->fwd;
    T *m = mk('b', 0, inner);
    m->sib = t->sib;
    return m;
}

/* ---------- теневой стек корней GC ---------- */
#define UNBOUND ((T *)1)
static struct { T **p; int n; } RS[1 << 20];
static int rt;
static void rpush(T **p, int n) { RS[rt].p = p; RS[rt].n = n; rt++; }
static void rpop(int k) { rt -= k; }

/* ---------- интернирование строк (парсер XML и таблицы паттернов) ---------- */
static char *POOL; static size_t pool_i;
static const char *intern(const char *s, size_t n) {
    for (size_t o = 0; o < pool_i; ) {
        size_t l = strlen(POOL + o);
        if (l == n && !memcmp(POOL + o, s, n)) return POOL + o;
        o += l + 1;
    }
    if (pool_i + n + 2 > (size_t)1 << 20) { fprintf(stderr, "pool overflow\n"); exit(2); }
    char *p = POOL + pool_i;
    memcpy(p, s, n); p[n] = 0; pool_i += n + 1;
    return p;
}

/* ---------- матчер ---------- */
typedef struct { unsigned char typ; const char *name; short bind, sub; } PNode;
enum { P_END, P_ATOM, P_SVAR, P_EVAR, P_SEQ, P_ELEM };
static PNode PATS[] = {
%(PATS)s
};

static int elem_decode(T *t, const char **tag, T **attrs, T **kids) {
    if (!t) return 0;
    if (t->kind == 'e') { *tag = t->name; *attrs = t->sub; *kids = t->fwd; return 1; }
    if (t->kind != 'b') return 0;
    T *m = t->sub;
    if (!m || m->kind != 'b' || !m->sub || m->sub->kind != 's') return 0;
    *tag = m->sub->name; *attrs = m->sub->sib; *kids = t->sub->sib;
    return 1;
}

static int teq(T *a, T *b) {
    while (a && b) {
        if (a->kind != b->kind) {
            const char *ta, *tb; T *aa, *ka, *ab, *kb;
            if (!elem_decode(a, &ta, &aa, &ka) || !elem_decode(b, &tb, &ab, &kb)) return 0;
            if (ta != tb || !teq(aa, ab) || !teq(ka, kb)) return 0;
        } else if (a->kind == 'e') {
            if (a->name != b->name || !teq(a->sub, b->sub) || !teq(a->fwd, b->fwd)) return 0;
        } else {
            if (a->name != b->name) return 0;
            if (a->kind == 'b' && !teq(a->sub, b->sub)) return 0;
        }
        a = a->sib; b = b->sib;
    }
    return a == b;
}

%(OEQ_FN)sstatic int mlist(int i, T *v, T **bs, T **be) {
    for (;;) {
        PNode p = PATS[i];
        if (p.typ == P_END) return v == 0;
        if (p.typ == P_EVAR) {
            if (PATS[i + 1].typ == P_END) {
                /* e-переменная в хвосте списка — весь остаток, без перебора */
                if (be[p.bind] == UNBOUND) { bs[p.bind] = v; be[p.bind] = 0; }
                else if (!teq(bs[p.bind], be[p.bind])) return 0;
                return 1;
            }
            T *end = v;
            for (;;) {
                if (be[p.bind] == UNBOUND) {
                    bs[p.bind] = v; be[p.bind] = end;
                    if (mlist(i + 1, end, bs, be)) return 1;
                    be[p.bind] = UNBOUND;
                } else if (teq(bs[p.bind], be[p.bind]) && mlist(i + 1, end, bs, be)) return 1;
                if (!end) break;
                end = end->sib;
            }
            return 0;
        }
        if (!v) return 0;
        if (p.typ == P_ATOM) {
            if (v->kind != 's' || v->name != p.name) return 0;
        } else if (p.typ == P_SVAR) {
            %(SVAR_KIND)s
            if (be[p.bind] == UNBOUND) { bs[p.bind] = v; be[p.bind] = v->sib; }
            else if (%(SVAR_REPEAT)s) return 0;
        } else if (p.typ == P_ELEM) {
            const char *tg; T *at, *kd;
            if (!elem_decode(v, &tg, &at, &kd) || tg != p.name) return 0;
            if (!mlist(p.bind, at, bs, be) || !mlist(p.sub, kd, bs, be)) return 0;
        } else { /* P_SEQ */
            T *nx = v->sib;
            if (v->kind == 'e') v = plain_of(v);
            if (v->kind != 'b' || !mlist(p.sub, v->sub, bs, be)) return 0;
            v = nx; i++; continue;
        }
        v = v->sib; i++;
    }
}

/* ---------- сборщик ---------- */
typedef struct { unsigned char typ; const char *name; short bind, sub; } BNode;
enum { B_END, B_ATOM, B_SVAR, B_EVAR, B_SEQ, B_CALL, B_CONST, B_ELEM };
static T *call_fn(const char *fname, T *args);
static T *blist(int i, T **bs, T **be, T *tail);

static BNode BUILDS[] = {
%(BUILDS)s
};

static T *CONSTS[%(NCONSTS)s];
static const short CONST_SUB[%(NCONSTS)s] = { %(CONSTSUB)s };
static void build_consts(void) {
    T *dbs[1] = {0}, *dbe[1]; dbe[0] = UNBOUND;
    for (int k = 0; k < %(NCONSTACT)s; k++) CONSTS[k] = blist(CONST_SUB[k], dbs, dbe, 0);
}

static T *bnode(int i, T **bs, T **be) {
    BNode b = BUILDS[i];
    switch (b.typ) {
    case B_ATOM: return mk('s', b.name, 0);
    case B_SVAR: return bs[b.bind];
    case B_SEQ:  return mk('b', 0, blist(b.sub, bs, be, 0));
    case B_ELEM: { T *t = mk('e', b.name, blist(b.bind, bs, be, 0));
                     t->fwd = blist(b.sub, bs, be, 0); return t; }
    case B_CONST: return CONSTS[b.bind];
    default: fprintf(stderr, "bnode %%d\n", b.typ); exit(2);
    }
}

static T *blist(int i, T **bs, T **be, T *tail) {
    T *head = 0, *prev = 0;
    rpush(&head, 1); rpush(&prev, 1);
    while (BUILDS[i].typ != B_END) {
        BNode b = BUILDS[i];
        if (b.typ == B_EVAR || b.typ == B_CALL) {
            T *seg, *end;
            if (b.typ == B_EVAR) { seg = bs[b.bind]; end = be[b.bind]; }
            else { seg = call_fn(b.name, blist(b.sub, bs, be, 0)); end = 0; }
            if (!seg) { i++; continue; }
            if (end == 0 && tail == 0 && BUILDS[i + 1].typ == B_END) {
                /* хвостовой срез/вызов последним элементом — шарим */
                if (prev) prev->sib = seg; else head = seg;
                rpop(2);
                return head;
            }
            T *last = 0;
            for (T *x = seg; x != end; x = x->sib) {
                T *c = shell_copy(x);
                if (last) last->sib = c; else if (prev) prev->sib = c; else head = c;
                last = c;
            }
            if (last) prev = last;
        } else {
            T *t;
            if (b.typ == B_CONST || b.typ == B_SVAR) {
                T *x = bnode(i, bs, be);
                t = shell_copy(x);   /* свежая оболочка, sub общий */
            } else {
                t = bnode(i, bs, be);
            }
            if (prev) prev->sib = t; else head = t;
            prev = t;
        }
        i++;
    }
    if (prev) prev->sib = tail; else head = tail;
    rpop(2);
    return head;
}

/* ---------- компактификация (корни + forward-указатели) ---------- */
static T *copy_chain(T *t);
static T *copy_node(T *t) {
    if (!t) return 0;
    if (t->kind == 'E') return t->fwd;   /* уже скопирован: fwd — форвард */
    if (t->kind == 'e') {
        T *at = t->sub, *kd = t->fwd;
        T *n = mk('e', t->name, 0);
        t->kind = 'E'; t->fwd = n;
        n->sub = copy_chain(at);
        n->fwd = copy_chain(kd);
        return n;
    }
    if (t->fwd) return t->fwd;
    T *n = mk(t->kind, t->name, 0);
    t->fwd = n;
    n->sub = copy_chain(t->sub);
    return n;
}
static T *copy_chain(T *t) {
    T *head = 0, *prev = 0;
    for (; t; t = t->sib) {
        T *n = copy_node(t);
        if (prev) prev->sib = n; else head = n;
        prev = n;
    }
    return head;
}
static T *gc(T *keep) {
    T *old = arena;
    size_t old_n = arena_n; int old_mmap = arena_mmap_ok; n_gc++;
    /* геометрический рост: gc редок на крупных прогонах; если памяти нет —
       обычная компактификация в арену прежнего размера */
    size_t new_n = arena_n << 1;
    if (new_n < arena_n || new_n > ((size_t)1 << 26)) new_n = arena_n;
    T *na = (T *)arena_alloc(new_n * sizeof(T));
    if (!na) { new_n = arena_n; na = (T *)arena_alloc(new_n * sizeof(T)); }
    if (!na) { fprintf(stderr, "gc: out of memory\n"); exit(2); }
    arena = na; arena_n = new_n; arena_i = 0;
    T *res = copy_chain(keep);
    for (int r = 0; r < rt; r++)
        for (int j = 0; j < RS[r].n; j++) {
            T *v = RS[r].p[j];
            if (v && v != UNBOUND) RS[r].p[j] = copy_chain(v);
        }
    build_consts();                 /* константы живут в текущей арене */
    if (old_mmap) munmap(old, old_n * sizeof(T)); else free(old);
    return res;
}

/* ---------- XML-парсер/сериализатор (кодировка стенда) ---------- */
static T *parse_elem(const char **pp);

static void skip_junk(const char **pp) {
    const char *s = *pp;
    for (;;) {
        while (*s == ' ' || *s == '\n' || *s == '\r' || *s == '\t') s++;
        if (s[0] == '<' && s[1] == '!' && s[2] == '-') {
            s = strstr(s + 3, "-->");
            if (!s) { fprintf(stderr, "XML: незакрытый комментарий\n"); exit(1); }
            s += 3;
        } else if (s[0] == '<' && (s[1] == '?' || s[1] == '!')) {
            s = strchr(s, '>');
            if (!s) { fprintf(stderr, "XML: служебная конструкция\n"); exit(1); }
            s += 1;
        } else break;
    }
    *pp = s;
}

static T *chain_rev(T *head) { /* не используется; оставлено для ясности */ (void)head; return 0; }

static void chain_add(T ***pp, T *t) { **pp = t; *pp = &t->sib; }

static T *parse_elem(const char **pp) {
    skip_junk(pp);
    const char *s = *pp;
    if (*s != '<') { fprintf(stderr, "XML: ожидался <\n"); exit(1); }
    s++;
    const char *nb = s;
    while (*s && *s != ' ' && *s != '>' && *s != '/' && *s != '\n' && *s != '\r' && *s != '\t') s++;
    const char *tag = intern(nb, (size_t)(s - nb));

    T *marker = mk('b', 0, mk('s', tag, 0));
    T *head = mk('b', 0, marker);          /* элемент = ((Tag атрибуты… )контент…) */
    T **tailp = &marker->sib;              /* контент — сиблинги маркера */
    T **atp = &marker->sub->sib;           /* атрибуты — ВНУТРИ маркера (формат 2001) */

    /* атрибуты */
    for (;;) {
        skip_junk(&s);
        if (*s == '>' || *s == '/') break;
        const char *ab = s;
        while (*s && *s != '=' && *s != ' ' && *s != '>') s++;
        const char *aname = intern(ab, (size_t)(s - ab));
        skip_junk(&s);
        if (*s == '=') {
            s++;
            skip_junk(&s);
            if (*s == '"') {
                s++;
                const char *vb = s;
                while (*s && *s != '"') s++;
                T *attr = mk('b', 0, mk('s', aname, 0));
                attr->sub->sib = mk('s', intern(vb, (size_t)(s - vb)), 0);
                chain_add(&atp, attr);
                s++;
            }
        }
    }
    if (*s == '/') {
        s += 2;             /* <Tag .../> */
        *pp = s;
        return head;
    }
    s++;                    /* > */
    /* содержимое: текст -> атомы, вложенные элементы */
    for (;;) {
        skip_junk(&s);
        if (*s == '<') {
            if (s[1] == '/') {
                s += 2;
                while (*s && *s != '>') s++;
                s++;
                break;
            }
            T *child = parse_elem(&s);
            chain_add(&tailp, child);
        } else if (*s) {
            const char *b = s;
            while (*s && *s != '<' && *s != ' ' && *s != '\n' && *s != '\r' && *s != '\t') s++;
            if (s > b) chain_add(&tailp, mk('s', intern(b, (size_t)(s - b)), 0));
        } else {
            fprintf(stderr, "XML: неожиданный конец\n"); exit(1);
        }
    }
    *pp = s;
    return head;
}

static int is_elem(T *t) {
    return t && t->kind == 'b' && t->sub && t->sub->kind == 'b' &&
           t->sub->sub && t->sub->sub->kind == 's' && !t->sub->sub->sub;
}

static void ser_term(T *t) {
    if (t->kind == 's') { fputs(t->name, stdout); return; }
    if (t->kind == 'e') {
        printf("<%%s", t->name);
        for (T *a = t->sub; a; a = a->sib)
            printf(" %%s=\"%%s\"", a->kind == 'e' ? a->name : a->sub->name,
                   a->kind == 'e' ? (a->fwd ? a->fwd->name : "")
                                  : (a->sub->sib ? a->sub->sib->name : ""));
        if (!t->fwd) { printf("/>"); return; }
        printf(">");
        for (T *c = t->fwd; c; c = c->sib) ser_term(c);
        printf("</%%s>", t->name);
        return;
    }
    if (is_elem(t)) {
        T *marker = t->sub;
        printf("<%%s", marker->sub->name);
        for (T *a = marker->sub->sib; a; a = a->sib)   /* атрибуты (X v) */
            printf(" %%s=\"%%s\"", a->sub->name,
                   a->sub->sib ? a->sub->sib->name : "");
        if (!marker->sib) { printf("/>"); return; }
        printf(">");
        for (T *c = marker->sib; c; c = c->sib) ser_term(c);
        printf("</%%s>", marker->sub->name);
        return;
    }
    fprintf(stderr, "сериализация: неизвестный терм\n"); exit(2);
}

static void dump_chain(T *t, int ind);

static void dump_term(T *t, int ind) {
    for (int k = 0; k < ind; k++) fputc(' ', stderr);
    if (t->kind == 's') { fprintf(stderr, "SYM %%s\n", t->name); return; }
    if (t->kind == 'e') { fprintf(stderr, "ELEM %%s\n", t->name);
                          dump_chain(t->sub, ind + 2); dump_chain(t->fwd, ind + 2); return; }
    fprintf(stderr, "BRACKET\n");
    dump_chain(t->sub, ind + 2);
}

static void dump_chain(T *t, int ind) {
    for (; t; t = t->sib) dump_term(t, ind);
}

/* ---------- функции остатка ---------- */
%(FUNCS)s%(LOX_RT_FN)s
static T *call_fn(const char *fname, T *args) {
%(DISPATCH)s%(LOX_RT_DISPATCH)s
    fprintf(stderr, "нет функции %%s\n", fname); exit(2);
}

%(TERM_PARSER)s/* ---------- main ---------- */
static int run_main(int argc, char **argv);
struct MARGS { int argc; char **argv; int rc; };
static void *mworker(void *p) {
    struct MARGS *q = (struct MARGS *)p;
    q->rc = run_main(q->argc, q->argv);
    return 0;
}

int main(int argc, char **argv) {
    /* остаток двойной интерпретации рекурсится на O(шагов) — считаем в
       потоке с большим стеком (виртуально 6 ГБ, физически — по касанию) */
    pthread_attr_t at; pthread_t th;
    pthread_attr_init(&at);
    struct MARGS a = { argc, argv, 0 };
    size_t s_sz = (size_t)6 << 30;
    int pr;
    for (;;) {
        pthread_attr_setstacksize(&at, s_sz);
        pr = pthread_create(&th, &at, mworker, &a);
        if (pr == 0 || s_sz <= (size_t)32 << 20) break;
        s_sz >>= 1;
    }
    if (pr != 0)
        return run_main(argc, argv);
    pthread_join(th, 0);
    return a.rc;
}

static int run_main(int argc, char **argv) {
%(INPUT_OPEN)s

    POOL = (char *)arena_alloc((size_t)1 << 20); pool_i = 0;
    /* интернируем имена таблиц — дальше сравнения указателей */
    for (size_t i = 0; i < sizeof PATS / sizeof PATS[0]; i++)
        if (PATS[i].name) PATS[i].name = intern(PATS[i].name, strlen(PATS[i].name));
    for (size_t i = 0; i < sizeof BUILDS / sizeof BUILDS[0]; i++)
        if (BUILDS[i].name) BUILDS[i].name = intern(BUILDS[i].name, strlen(BUILDS[i].name));
    arena_n = 1 << 22;                       /* живое сжимает gc в хвостовых точках */
    arena = (T *)arena_alloc(arena_n * sizeof(T));
    build_consts();

    int reps = 1;
    if (argc >= 3 && !strcmp(argv[2], "--bench")) reps = argc >= 4 ? atoi(argv[3]) : 200;

    double sum = 0, best = 1e30;
    for (int r = 0; r < reps; r++) {
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        arena_i = 0; n_mk = 0; build_consts();   /* тёплый повтор: страницы арены не рефолтятся */

%(INPUT_ARGS)s
        if (getenv("REFAL2C_DEBUG")) {
            fprintf(stderr, "--- root ---\n"); dump_term(root, 0);
            fprintf(stderr, "--- аргументы входа ---\n"); dump_chain(args, 0);
        }
        T *res = fn_%(ENTRY)s(args);

        clock_gettime(CLOCK_MONOTONIC, &t1);
        double dt = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;
        sum += dt; if (dt < best) best = dt;
        if (r == 0 && reps == 1) { for (T *t = res; t; t = t->sib) ser_term(t); }
    }
    if (reps > 1)
        fprintf(stderr, "median~%%.1f us  best %%.1f us  (n=%%d reps)\n",
                sum / reps * 1e6, best * 1e6, reps);
    if (reps > 1 || getenv("REFAL2C_STATS"))
        fprintf(stderr, "nodes=%%llu gc=%%llu\n", n_mk, n_gc);
    return 0;
}
'''

def cppify(code):
    """C++17-совместимый вид того же кода: только синтаксические мосты,
    семантика и структура — те же (MEETING.md, инварианты 1-10)."""
    code = code.replace("typedef struct T T;\nstruct T {", "struct T {", 1)
    code = code.replace(
        "typedef struct { unsigned char typ; const char *name; short bind, sub; } PNode;",
        "struct PNode { unsigned char typ; const char *name; short bind, sub; };", 1)
    code = code.replace(
        "typedef struct { unsigned char typ; const char *name; short bind, sub; } BNode;",
        "struct BNode { unsigned char typ; const char *name; short bind, sub; };", 1)
    code = code.replace("= malloc(", "= (char *)malloc(")
    return code

# ---------- B4: superinstruction (слияние слогов, только xml/sewn) ----------
# Идея: хвост A -> B. Виртуальный терм билда A (шаблон: конкретные поддеревья +
# runtime-сегменты EVAR_A (bs,be) + узлы SVAR_A bs[i]) унифицируется с паттерном
# B на этапе компиляции. Runtime-проверки на существующих узлах; при успехе
# строится составной терм (build_B с подстановкой привязок B) и хвост B.
# При провале любой проверки — обычный билд A и хвост A (полный fallback).
_FUSE_EXTRA = 8          # макс. дополнительные итерации самоцепочки (A + до 8, P2)


class _AbortFuse(Exception):
    pass


class _AbortFuseStatic(_AbortFuse):
    """Доказуемо дизъюнктно: паттерн никогда не сматчится (конкретные факты шаблона)."""


class _FuseStage:
    """Аккумулятор runtime-проверок одного этапа унификации."""

    def __init__(self, g):
        self.g = g
        self.decls = []            # [(typ, name)] — объявления в начале блока
        self.code = []             # строки проверок

    def newtemp(self, typ="T *", prefix="fu"):
        self.g.fu_ctr += 1
        nm = "%s%d" % (prefix, self.g.fu_ctr)
        self.decls.append((typ, nm))
        return nm

    def snap(self, expr):
        """Стабильное выражение-узел как есть; составное — через temp."""
        if re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", expr) or \
                re.fullmatch(r"(bs|be)\[\d+\]", expr):
            return expr
        nv = self.newtemp()
        self.code.append("          %s = %s;" % (nv, expr))
        return nv


def _f_pieces_from_builds(g, bstart, env=None):
    """builds-IR -> шаблонные кусочки. env=None: листья = bs/be этапа 0;
    env: подстановка привязок B (SVAR/EVAR), CALL и чужие листья — отказ."""
    out, i = [], bstart
    while g.builds[i][0] != "END":
        typ, name, bind, sub = g.builds[i]
        if typ == "ATOM":
            out.append(("atom", name, i))
        elif typ == "CONST":
            out.append(("const", bind))
        elif typ == "SVAR":
            if env is None:
                out.append(("nodeitem", "bs[%d]" % bind))
            else:
                v = env.get(bind)
                if v is None:
                    raise _AbortFuse
                if v[0] == "item":
                    out.append(v[1])
                elif v[0] == "node":
                    out.append(("nodeitem", v[1]))
                else:
                    raise _AbortFuse
        elif typ == "EVAR":
            if env is None:
                out.append(("seg", "bs[%d]" % bind, "be[%d]" % bind, False))
            else:
                v = env.get(bind)
                if v is None or v[0] != "pieces":
                    raise _AbortFuse
                out.extend(v[1])
        elif typ == "SEQ":
            out.append(("seq", _f_pieces_from_builds(g, sub, env)))
        elif typ == "ELEM":
            out.append(("elem", name, i,
                        _f_pieces_from_builds(g, bind, env),
                        _f_pieces_from_builds(g, sub, env)))
        else:
            raise _AbortFuse
        i += 1
    return out


def _f_est(pieces):
    """Нижняя оценка числа mk() шаблона (сегмент-линк = 0)."""
    s = 0
    for p in pieces:
        t = p[0]
        if t in ("atom", "const", "nodeitem"):
            s += 1
        elif t == "seq":
            s += 1 + _f_est(p[1])
        elif t == "elem":
            s += 1 + _f_est(p[3]) + _f_est(p[4])
    return s


def _f_check_atom_node(stage, fail, nodev, pat_i):
    stage.code.append(
        "          if (!%s || %s->kind != 's' || %s->name != PATS[%d].name) goto %s;"
        % (nodev, nodev, nodev, pat_i, fail))


def _f_unify_item_vs_node(g, pat_i, nodev, env, stage, fail):
    """Паттерн-элемент против существующего узла nodev (runtime-проверки)."""
    typ, name, bind, sub = g.pats[pat_i]
    if typ == "ATOM":
        _f_check_atom_node(stage, fail, nodev, pat_i)
    elif typ == "SVAR":
        if bind in env:
            raise _AbortFuse
        stage.code.append("          if (%s->kind != 's') goto %s;" % (nodev, fail))
        env[bind] = ("node", nodev)
    elif typ == "SEQ":
        stage.code.append("          if (%s->kind != 'b') goto %s;" % (nodev, fail))
        nv = stage.newtemp()
        stage.code.append("          %s = %s->sub;" % (nv, nodev))
        _f_unify_seq(g, sub, [("seg", nv, "0", True)], env, stage, fail)
    elif typ == "ELEM":
        tg = stage.newtemp("const char *", "ftg")
        wa = stage.newtemp()
        wk = stage.newtemp()
        mk = stage.newtemp(prefix="fmk")
        stage.code.append(
            "          if (%s->kind == 'e') { %s = %s->name; %s = %s->sub; %s = %s->fwd; }"
            % (nodev, tg, nodev, wa, nodev, wk, nodev))
        stage.code.append(
            "          else { %s = %s->sub; if (%s->kind != 'b' || !%s || %s->kind != 'b' "
            "|| !%s->sub || %s->sub->kind != 's') goto %s; %s = %s->sub->name; "
            "%s = %s->sub->sib; %s = %s->sub->sib; }"
            % (mk, nodev, nodev, mk, mk, mk, mk, fail, tg, mk, wa, mk, wk, nodev))
        stage.code.append("          if (%s != PATS[%d].name) goto %s;" % (tg, pat_i, fail))
        _f_unify_seq(g, bind, [("seg", wa, "0", True)], env, stage, fail)
        _f_unify_seq(g, sub, [("seg", wk, "0", True)], env, stage, fail)
    else:
        raise _AbortFuse


def _f_unify_item_vs_item(g, pat_i, item, env, stage, fail):
    """Паттерн-элемент против конкретного шаблонного элемента.
    nodeitem несёт факт kind=='s' (SVAR-матчер проверяет): kind-проверки сняты,
    SEQ/ELEM против nodeitem статически дизъюнктны."""
    typ, name, bind, sub = g.pats[pat_i]
    it = item[0]
    if typ == "SVAR":
        if bind in env:
            raise _AbortFuse
        if it == "atom":
            env[bind] = ("item", item)
        elif it == "const":
            ct = g.builds[g.constants[item[1]]]
            if ct[0] != "ATOM":
                raise _AbortFuseStatic
            env[bind] = ("item", item)
        elif it == "nodeitem":
            env[bind] = ("node", stage.snap(item[1]))
        else:
            raise _AbortFuseStatic
        return
    if typ == "ATOM":
        if it == "atom":
            if item[1] != name:
                raise _AbortFuseStatic
        elif it == "const":
            ct = g.builds[g.constants[item[1]]]
            if not (ct[0] == "ATOM" and ct[1] == name):
                raise _AbortFuseStatic
        elif it == "nodeitem":
            nv = stage.snap(item[1])
            stage.code.append(
                "          if (%s->name != PATS[%d].name) goto %s;" % (nv, pat_i, fail))
        else:
            raise _AbortFuseStatic
        return
    if typ == "SEQ":
        if it == "seq":
            _f_unify_seq(g, sub, item[1], env, stage, fail)
        elif it == "nodeitem":
            raise _AbortFuseStatic
        elif it == "atom":
            raise _AbortFuseStatic
        else:
            raise _AbortFuse
        return
    if typ == "ELEM":
        if it == "elem":
            if item[1] != name:
                raise _AbortFuseStatic
            _f_unify_seq(g, bind, item[3], env, stage, fail)
            _f_unify_seq(g, sub, item[4], env, stage, fail)
        elif it == "nodeitem":
            raise _AbortFuseStatic
        elif it == "atom":
            raise _AbortFuseStatic
        else:
            raise _AbortFuse
        return
    raise _AbortFuse

def _f_unify_seq(g, pat_i, pieces, env, stage, fail):
    """Унификация последовательности паттерна с шаблонными кусочками."""
    pieces = list(pieces)
    while g.pats[pat_i][0] != "END":
        typ, name, bind, sub = g.pats[pat_i]
        cur, pat_i = pat_i, pat_i + 1
        if typ == "EVAR":
            if bind in env:
                raise _AbortFuse
            env[bind] = ("pieces", list(pieces))
            pieces = []
            continue
        if not pieces:
            raise _AbortFuseStatic
        head = pieces[0]
        if head[0] == "seg":
            _, start, end, iszero = head
            nodev = stage.snap(start)
            if iszero:
                stage.code.append("          if (!%s) goto %s;" % (nodev, fail))
            else:
                stage.code.append("          if (%s == %s) goto %s;" % (nodev, end, fail))
            _f_unify_item_vs_node(g, cur, nodev, env, stage, fail)
            nv = stage.newtemp()
            stage.code.append("          %s = %s->sib;" % (nv, nodev))
            pieces[0] = ("seg", nv, end, iszero)
        else:
            _f_unify_item_vs_item(g, cur, head, env, stage, fail)
            pieces.pop(0)
    for p in pieces:
        if p[0] != "seg":
            raise _AbortFuseStatic
        _, start, end, iszero = p
        sv = stage.snap(start)
        if iszero:
            stage.code.append("          if (%s) goto %s;" % (sv, fail))
        else:
            stage.code.append("          if (%s != %s) goto %s;" % (sv, end, fail))


def _f_emit_build_pieces(g, pieces, h, p, depth):
    """Сборка шаблонных кусочков в цепочку (h, p) — аналог emit_build_st."""
    out = []
    app = "          if (%s) %s->sib = t; else %s = t; %s = t;" % (p, p, h, p)
    for idx, piece in enumerate(pieces):
        is_last = idx == len(pieces) - 1
        t0 = piece[0]
        if t0 == "seg":
            _, start, end, _iszero = piece
            out.append("        { T *seg = %s, *end = %s;" % (start, end))
            if is_last:
                out.append("          if (end == 0) { if (seg) { if (%s) %s->sib = seg; else %s = seg; } }"
                           % (p, p, h))
                out.append("          else { T *last = 0;")
                out.append("            for (T *x = seg; x != end; x = x->sib) { T *c = shell_copy(x);")
                out.append("              if (last) last->sib = c; else if (%s) %s->sib = c; else %s = c; last = c; }"
                           % (p, p, h))
                out.append("            if (last) %s = last; }" % p)
            else:
                out.append("          { T *last = 0;")
                out.append("            for (T *x = seg; x != end; x = x->sib) { T *c = shell_copy(x);")
                out.append("              if (last) last->sib = c; else if (%s) %s->sib = c; else %s = c; last = c; }"
                           % (p, p, h))
                out.append("            if (last) %s = last; }" % p)
            out.append("        }")
        elif t0 == "atom":
            out.append("        { T *t = mk('s', BUILDS[%d].name, 0);" % piece[2])
            out.append(app + " }")
        elif t0 == "const":
            out.append("        { T *x = CONSTS[%d], *t = shell_copy(x);" % piece[1])
            out.append(app + " }")
        elif t0 == "nodeitem":
            out.append("        { T *t = shell_copy(%s);" % piece[1])
            out.append(app + " }")
        elif t0 == "seq":
            hn, pn = "h%d" % (depth + 1), "p%d" % (depth + 1)
            out.append("        { T *%s = 0, *%s = 0;" % (hn, pn))
            out.append("          rpush(&%s, 1); rpush(&%s, 1);" % (hn, pn))
            out.extend("  " + ln for ln in _f_emit_build_pieces(g, piece[1], hn, pn, depth + 1))
            out.append("          rpop(2);")
            out.append("          T *t = mk('b', 0, %s);" % hn)
            out.append(app + " }")
        elif t0 == "elem":
            ha, pa = "ha%d" % (depth + 1), "pa%d" % (depth + 1)
            hk, pk = "hk%d" % (depth + 1), "pk%d" % (depth + 1)
            out.append("        { T *%s = 0, *%s = 0, *%s = 0, *%s = 0;" % (ha, pa, hk, pk))
            out.append("          rpush(&%s, 1); rpush(&%s, 1); rpush(&%s, 1); rpush(&%s, 1);"
                       % (ha, pa, hk, pk))
            out.extend("  " + ln for ln in _f_emit_build_pieces(g, piece[3], ha, pa, depth + 1))
            out.extend("  " + ln for ln in _f_emit_build_pieces(g, piece[4], hk, pk, depth + 1))
            out.append("          rpop(4);")
            out.append("          T *t = mk('e', BUILDS[%d].name, %s); t->fwd = %s;" % (piece[2], ha, hk))
            out.append(app + " }")
        else:
            raise AssertionError(t0)
    return out


def _f_emit_build_tail(g, tmpl, tail, cur_fn):
    """Блок: собрать tmpl в h и исполнить хвост (как в stitch_clause)."""
    kind, target = tail
    L = ["        { T *h = 0, *p = 0;",
         "          rpush(&h, 1); rpush(&p, 1);"]
    L.extend(_f_emit_build_pieces(g, tmpl, "h", "p", 0))
    L.append("          rpop(2);")
    L.append("          rpop(3);")
    if kind == "build":
        L.append("          return h;")
    elif target == cur_fn:
        L.append("          if (arena_i > (arena_n >> 1)) h = gc(h);")
        L.append("          a = h; continue;")
    else:
        L.append("          if (arena_i > (arena_n >> 1)) h = gc(h);")
        L.append("          f = FN_%s; a = h; goto next_fn;"
                 % re.sub(r"[^A-Za-z0-9_]", "_", target))
    L.append("        }")
    return L


def _f_emit_attempt(g, stages, lbl, cur_fn):
    """Вложенные stage-блоки: проверки i -> goto Lfu<lbl>_<i> на провале;
    глубочайший успех — build/tail последнего этапа; провал уровня i —
    build/tail этапа i-1 (уровня 0 здесь нет: его эмитит stitch_clause)."""
    L = []
    aid = stages[0].get("aid", lbl)
    k = len(stages) - 1
    for i in range(1, k + 1):
        L.append("    {")
        for typ, nm in stages[i]["decls"]:
            L.append("      %s%s;" % (typ, nm))
        L.extend(stages[i]["code"])
    L.extend(_f_emit_build_tail(g, stages[k]["tmpl"], stages[k]["tail"], cur_fn))
    for i in range(k, 0, -1):
        L.append("    Lfu%d_%d: ;" % (aid, i))
        L.append("    }")
        if i - 1 >= 1:
            L.extend(_f_emit_build_tail(g, stages[i - 1]["tmpl"], stages[i - 1]["tail"], cur_fn))
    return L


def _f_cl_parts(cl):
    if cl[0] == "tail":
        return cl[1], cl[2], cl[3]           # pstart, target, bstart
    if cl[0] == "build":
        return cl[1], None, cl[2]
    return None


def _f_hoist_pure(decls, code):
    """Проверки без stage-temp'ов — вперёд: дискриминаторы на стабильных узлах
    (bs/be/PATS) срабатывают раньше зависимых от temp'ов walks."""
    if len(code) < 2:
        return code
    temps = [nm for _t, nm in decls]
    if not temps:
        return code
    def _pure(ln):
        return not any(re.search(r"\b%s\b" % re.escape(t), ln) for t in temps)
    return [ln for ln in code if _pure(ln)] + [ln for ln in code if not _pure(ln)]


def _f_fuse_attempts(g, cl, fname_ix, lbl, by_name):
    """Кандидаты B из целевой функции A: унификация паттерна B с билдом A.
    Возвращает список stage-списков (этап 0 = сам A). Глубже первого
    этапа тянем только самоцепочку B=B (самовызов того же слога)."""
    out = []
    if not getattr(g, "fuse", False) or cl[0] != "tail":
        return out
    target = cl[2]
    if target not in fname_ix:
        return out
    try:
        tmpl0 = _f_pieces_from_builds(g, cl[3])
    except _AbortFuse:
        return out
    est0 = _f_est(tmpl0)
    for bix, bcl in enumerate(by_name.get(target, [])):
        if bcl is not cl:
            continue        # B4 v1: только самоцикл A->A (петля); кросс-пары позже
        bp = _f_cl_parts(bcl)
        if bp is None or not stitchable_pats(g, bp[0]):
            continue
        try:
            est_b = _f_est(_f_pieces_from_builds(g, bp[2]))
        except _AbortFuse:
            continue
        g.fu_ctr += 1
        aid = g.fu_ctr
        stages = [{"tmpl": tmpl0, "tail": ("tail", target), "aid": aid}]
        tmpl_cur, est_cur = tmpl0, est0
        bfn, bcl_cur = target, bcl
        for stage_i in range(1, _FUSE_EXTRA + 1):
            bp = _f_cl_parts(bcl_cur)
            if bp is None:
                break
            stage = _FuseStage(g)
            env = {}
            _pre_ok = True
            for _ei, _ex in enumerate(by_name.get(target, [])[:bix]):
                _ep = _f_cl_parts(_ex)
                if _ep is None:
                    _pre_ok = False; break
                _est = _FuseStage(g)
                _elbl = "Lpre%d_%d_%d" % (aid, stage_i, _ei)
                try:
                    _f_unify_seq(g, _ep[0], tmpl_cur, {}, _est, _elbl)
                except _AbortFuseStatic:
                    continue      # ранняя клауза доказуемо не сматчится — проверки не нужны
                except _AbortFuse:
                    if not _est.code:
                        _pre_ok = False; break
                    # partial-prefix: необходимые условия уже эмитированы; если все
                    # пройдут — фолбэк (как полный guard), провал любого — клауза мимо
                stage.decls.extend(_est.decls)
                stage.code.extend(_f_hoist_pure(_est.decls, _est.code))
                stage.code.append("          goto Lfu%d_%d;" % (aid, stage_i))
                stage.code.append("    %s: ;" % _elbl)
            if not _pre_ok:
                break
            try:
                _f_unify_seq(g, bp[0], tmpl_cur, env, stage,
                             "Lfu%d_%d" % (aid, stage_i))
                composed = _f_pieces_from_builds(g, bp[2], env=env)
            except _AbortFuse:
                break
            if _f_est(composed) >= est_cur + est_b:
                break
            tail = ("build", None) if bcl_cur[0] == "build" else ("tail", bp[1])
            stages.append({"tmpl": composed, "tail": tail,
                           "decls": stage.decls, "code": stage.code})
            tmpl_cur, est_cur = composed, _f_est(composed)
            # глубже — только если этот слог самовызывается (цепочка B=B)
            if bcl_cur[0] != "tail" or bp[1] != bfn:
                break
        if len(stages) > 1:
            out.append(stages)
    return out



def stitch_clause(g, cl, fname, nbinds, fname_ix, lbl, anyobj=False, fuse_ctx=None):
    """Полный «сшитый» блок слога (матч+сборка прямым кодом) или None."""
    if cl[0] == "tail":
        pstart, target, bstart = cl[1], cl[2], cl[3]
    else:
        pstart, target, bstart = cl[1], None, cl[2]
    if not stitchable_pats(g, pstart):
        return None
    fail = "Lf%d" % lbl
    L = []
    L.append("    {")
    L.append("      T *bs[%d] = {0}, *be[%d];" % (nbinds, nbinds))
    L.append("      for (int j = 0; j < %d; j++) be[j] = UNBOUND;" % nbinds)
    L.append("      rpush(&a, 1); rpush(bs, %d); rpush(be, %d);" % (nbinds, nbinds))
    L.append("      { T *v0 = a;")
    L.extend(emit_match_st(g, pstart, fail, 0, anyobj))
    if fuse_ctx is not None and not anyobj and getattr(g, "fuse", False):
        for _stages in _f_fuse_attempts(g, cl, fname_ix, lbl, fuse_ctx):
            L.extend(_f_emit_attempt(g, _stages, lbl, fname))
    L.append("        { T *h = 0, *p = 0;")
    L.append("          rpush(&h, 1); rpush(&p, 1);")
    L.extend(emit_build_st(g, bstart, "h", "p", 0, set(fname_ix), anyobj))
    L.append("          rpop(2);")
    L.append("          rpop(3);")
    if cl[0] == "build":
        L.append("          return h;")
    elif target == fname:
        L.append("          if (arena_i > (arena_n >> 1)) h = gc(h);")
        L.append("          a = h; continue;")
    else:
        if target not in fname_ix:
            return None
        L.append("          if (arena_i > (arena_n >> 1)) h = gc(h);")
        L.append("          f = FN_%s; a = h; goto next_fn;"
                 % re.sub(r"[^A-Za-z0-9_]", "_", target))
    L.append("        }")
    L.append("        %s: ;" % fail)
    L.append("      }")
    L.append("      rpop(3);")
    L.append("    }")
    return "\n".join(L)


def _compile_clauses(g, funcs):
    """Общий prep: клаузы -> (fn_bodies, all_names) + таблицы g.pats/g.builds.
    Используется emit_c и emit_go; g.elem ставит вызывающий."""
    fn_bodies = []      # (cname, [(clause_ix_patstart, body_kind, body_data, nbinds)])
    all_names = set()

    for name, is_ent, clauses in funcs:
        cname = "fn_" + re.sub(r"[^A-Za-z0-9_]", "_", name)
        compiled = []
        for pat, guards, rhs in clauses:
            binds = {}
            pstart = g.plist(pat[1], binds)
            gs = []
            for gcall, gpat in guards:
                garg = g.blist(gcall[2], binds)
                gp = g.plist(gpat[1], binds)
                gs.append((gcall[1], garg, gp))
            nbinds = len(binds)
            if is_tail_call(rhs):
                call = rhs[1][0]
                astart = g.blist(call[2], binds)
                if gs:
                    compiled.append(("gtail", pstart, gs, call[1], astart, nbinds))
                else:
                    compiled.append(("tail", pstart, call[1], astart, nbinds))
            else:
                bstart = g.blist(rhs[1], binds)
                if gs:
                    compiled.append(("gbuild", pstart, gs, bstart, nbinds))
                else:
                    compiled.append(("build", pstart, bstart, nbinds))
            for it in rhs[1]:
                for n in collect_atoms(it):
                    all_names.add(n)
        fn_bodies.append((name, cname, compiled))
    return fn_bodies, all_names


def emit_c(src_name, funcs, entry, style, generic=False, input_mode="xml", target="c"):
    g = Gen()
    g.elem = (input_mode == "xml")
    g.fuse = g.elem and not __import__("os").environ.get("REFAL2C_NOFUSE")
    fn_bodies, all_names = _compile_clauses(g, funcs)

    def pnode(t):
        typ, name, bind, sub = t
        return '{ %s, %s, %d, %d }' % (
            "P_" + typ, cstr(name) if typ in ("ATOM", "ELEM") else "0", bind, sub)

    def bnode(t):
        typ, name, bind, sub = t
        return '{ %s, %s, %d, %d }' % (
            "B_" + typ, cstr(name) if typ in ("ATOM", "CALL", "ELEM") else "0", bind, sub)

    # ---- трамплин: все функции остатка — в одном диспетчере run_fn -------
    # Хвостовые вызовы становятся goto-переходами между case-блоками (кадры
    # C-стека не растут); непосредственные вызовы идут через call_fn как раньше
    # (их глубина ограничена глубиной вложенности конструкций rhs).
    fname_ix = {name: i for i, (name, _, _) in enumerate(fn_bodies)}
    by_name = {name: compiled for name, _, compiled in fn_bodies}
    # Внешние $EXTRN-встроенные Lox: их хвостовые вызовы компилируются
    # как обычный call_fn (нет FN_-перечисления).
    known_extrns = set(("Ferr", "Ftick", "Fclock", "Fput", "Fcat", "Fnl",
                        "Fj2s", "Fadd", "Fsub", "Fmul", "Fdiv", "Fgt", "Fge",
                        "Fjeq", "Fdeep", "Fiset")) \
        if input_mode in ("term", "none") else set()
    funcs_c = []
    lbl_n = [0]
    protos = "\n".join("static T *%s(T *a);" % cname for _, cname, _ in fn_bodies)
    cases = []
    has_foreign = any((cl[0] == "tail" and cl[2] != name and cl[2] not in known_extrns) or
                      (cl[0] == "gtail" and cl[3] != name and cl[3] not in known_extrns)
                      for name, _, compiled in fn_bodies for cl in compiled)
    for name, cname, compiled in fn_bodies:
        lines = ["    case FN_%s: { /* %s */" % (cname[3:], name), "      for (;;) {"]
        for cl in compiled:
            nbinds = max(cl[-1], 1)
            if not generic and cl[0] in ("tail", "build"):
                st = stitch_clause(g, cl, name, nbinds, fname_ix, lbl_n[0],
                                   input_mode in ("term", "none"),
                                   fuse_ctx=by_name)
                if st is not None:
                    lbl_n[0] += 1
                    lines.append(st)
                    continue
            if cl[0] in ("tail", "gtail"):
                if cl[0] == "tail":
                    _, pstart, fname, astart, _ = cl
                    gs = []
                else:
                    _, pstart, gs, fname, astart, _ = cl
            else:
                if cl[0] == "build":
                    _, pstart, bstart, _ = cl
                    gs = []
                else:
                    _, pstart, gs, bstart, _ = cl
            open_n = 1
            lines.append("    {")
            lines.append("      T *bs[%d] = {0}, *be[%d];" % (nbinds, nbinds))
            lines.append("      for (int j = 0; j < %d; j++) be[j] = UNBOUND;" % nbinds)
            lines.append("      rpush(&a, 1); rpush(bs, %d); rpush(be, %d);" % (nbinds, nbinds))
            lines.append("      if (mlist(%d, a, bs, be)) {" % pstart)
            for i, (gn, garg, gpat) in enumerate(gs):
                cn = "fn_" + re.sub(r"[^A-Za-z0-9_]", "_", gn)
                lines.append("        T *ga%d = blist(%d, bs, be, 0);" % (i, garg))
                lines.append("        T *gr%d = %s(ga%d);" % (i, cn, i))
                lines.append("        if (mlist(%d, gr%d, bs, be)) {" % (gpat, i))
                open_n += 1
            if cl[0] in ("tail", "gtail"):
                if fname == name:      # самовызов в хвосту — петля + GC
                    lines.append("        a = blist(%d, bs, be, 0);" % astart)
                    lines.append("        rpop(3);")
                    lines.append("        if (arena_i > (arena_n >> 1)) a = gc(a);")
                    lines.append("        continue;")
                else:                  # чужой хвост
                    if fname in known_extrns:
                        # внешняя $EXTRN-встроенная (Lox): обычный call_fn в хвосте
                        lines.append("        T *na = blist(%d, bs, be, 0);" % astart)
                        lines.append("        rpop(3);")
                        lines.append("        T *r = call_fn(%s, na);" % cstr(fname))
                        lines.append("        return r;")
                    elif fname not in fname_ix:
                        raise ValueError(f"хвостовой вызов неизвестной функции {fname}")
                    else:                  # goto-хоп в диспетчере + GC
                        has_foreign = True
                        lines.append("        T *na = blist(%d, bs, be, 0);" % astart)
                        lines.append("        rpop(3);")
                        lines.append("        if (arena_i > (arena_n >> 1)) na = gc(na);")
                        lines.append("        f = FN_%s; a = na; goto next_fn;"
                                     % re.sub(r"[^A-Za-z0-9_]", "_", fname))
            else:
                lines.append("        T *r = blist(%d, bs, be, 0);" % bstart)
                lines.append("        rpop(3); return r;")
            for _ in range(open_n):
                lines.append("      }")
            lines.append("      rpop(3);")
            lines.append("    }")
        lines.append('    fprintf(stderr, "%s: ни один слог не подошёл\\n"); exit(3);' % name)
        lines.append("      }")
        lines.append("    }")
        cases.append("\n".join(lines))

    enum_c = ",\n".join("    FN_%s = %d" % (cname[3:], i)
                        for i, (_, cname, _) in enumerate(fn_bodies))
    dispatch_fn = ["static T *run_fn(int f, T *a) {", "  for (;;) {", "    switch (f) {"]
    dispatch_fn.extend(cases)
    dispatch_fn.append("    default: fprintf(stderr, \"run_fn: bad id %%d\\n\", f); exit(2);")
    dispatch_fn.append("    }")
    if has_foreign:
        dispatch_fn.append("    next_fn: ;")
    dispatch_fn.append("  }")
    dispatch_fn.append("}")
    wrappers = "\n".join("static T *%s(T *a) { return run_fn(FN_%s, a); }" % (cname, cname[3:])
                         for _, cname, _ in fn_bodies)
    funcs_c.append("enum {\n%s\n};\n" % enum_c + "\n".join(dispatch_fn) + "\n" + wrappers)

    dispatch = []
    for name, cname, _ in fn_bodies:
        dispatch.append('    if (!strcmp(fname, %s)) return %s(args);' % (cstr(name), cname))

    argexpr = "root->sub->sib" if style == "content" else "({ root->sib = 0; root; })"

    # ---- режим входа (--input): xml (по умолчанию) / none / term ----
    if input_mode == "none":
        input_open = ("    /* --input none: входа нет, entry вызывается с пустым "
                      "аргументом */")
        input_args = ("        T *args = 0;\n"
                      "        T *root = mk('s', intern(\"\", 0), 0);")
    elif input_mode == "term":
        input_open = (
            '    if (argc < 2) { fprintf(stderr, "usage: %s termfile '
            '[--bench [reps]]\\n", argv[0]); return 1; }\n'
            '    FILE *f = fopen(argv[1], "rb");\n'
            '    if (!f) { perror(argv[1]); return 1; }\n'
            '    fseek(f, 0, SEEK_END); long flen = ftell(f); fseek(f, 0, SEEK_SET);\n'
            '    char *fbuf = malloc((size_t)flen + 1);\n'
            '    if (fread(fbuf, 1, (size_t)flen, f) != (size_t)flen) return 1;\n'
            '    fbuf[flen] = 0; fclose(f);'
        )
        input_args = ("        TP = fbuf;\n"
                      "        T *args = parse_seq();\n"
                      "        T *root = args;")
    else:  # xml (по умолчанию, обратная совместимость)
        input_open = (
            '    if (argc < 2) { fprintf(stderr, "usage: %s input.xml '
            '[--bench [reps]]\\n", argv[0]); return 1; }\n'
            '    FILE *f = fopen(argv[1], "rb");\n'
            '    if (!f) { perror(argv[1]); return 1; }\n'
            '    fseek(f, 0, SEEK_END); long flen = ftell(f); fseek(f, 0, SEEK_SET);\n'
            '    char *fbuf = malloc((size_t)flen + 1);\n'
            '    if (fread(fbuf, 1, (size_t)flen, f) != (size_t)flen) return 1;\n'
            '    fbuf[flen] = 0; fclose(f);'
        )
        input_args = ("        const char *p = fbuf;\n"
                      "        T *root = parse_elem(&p);\n"
                      "        T *args = %s;" % argexpr)

    # ---- Lox-специфичные встроенные (только --input term/none) ----
    # В lox_eval.ref / sew_lox.py используются внешние $EXTRN-функции
    # Ferr Ftick Fclock Fput Fcat Fnl Fj2s Fadd Fsub Fmul Fdiv Fgt Fge
    # Fjeq Fdeep Fiset, которых нет в базовом рантайме.
    if input_mode in ("term", "none"):
        lox_rt_fn = r'''
/* ---------- Lox-встроенные (субстрат Case C) ----------
   Представление: атом = kind 's' (name), скобка = kind 'b' (sub — цепочка).
   Числа — атомы "#%.17g". Ferr(msg, #line) -> "msg\n[line N]\n" + exit 70.
   Fj2s — Java Double.toString (JDK21, кратчайшее round-trip) с jlox-стриппингом
   хвостового ".0" (как stringify в lox_py.py). Fjeq — побитовое равенство
   (NaN==NaN, +0!=-0 — их a.equals(b)). Fcat — конкатенация ВСЕХ аргументов.
   Fiset(iv, nm, val, state) -> state мутирует поля iv на месте (flds-узел
   общий у всех оболочек iv). Ftick/Fclock не интернируются (уникальны на каждый
   вызов; сравниваются только через s.u/Strfy или как числа). */
static const char *loxrt_str(T *a) {
    if (a && a->kind == 's' && a->name) return a->name;
    return "";
}
static double loxrt_num(T *a) {
    const char *s = loxrt_str(a);
    if (s[0] == '#') s++;
    return strtod(s, 0);
}
static T *loxrt_atom(const char *s) {
    return mk('s', intern(s, strlen(s)), 0);
}
static T *loxrt_bool(int v) {
    return mk('b', 0, loxrt_atom(v ? "bt" : "bf"));
}
static T *loxrt_num_atom(double d) {
    char buf[64];
    snprintf(buf, sizeof buf, "#%.17g", d);
    return loxrt_atom(buf);
}
static T *loxrt_num_atom_copy(double d) {
    char buf[64];
    snprintf(buf, sizeof buf, "#%.17g", d);
    char *copy = malloc(strlen(buf) + 1);
    strcpy(copy, buf);
    return mk('s', copy, 0);
}
static T *fn_Fput(T *a) {
    fputs(loxrt_str(a), stdout); fflush(stdout);
    return loxrt_atom("ok");
}
static T *fn_Fnl(T *a) { (void)a; return loxrt_atom("\n"); }
static T *fn_Ferr(T *a) {
    const char *msg = loxrt_str(a);
    const char *lns = (a && a->sib) ? loxrt_str(a->sib) : "#0";
    long ln = strtol(lns[0] == '#' ? lns + 1 : lns, 0, 10);
    fprintf(stderr, "%s\n[line %ld]\n", msg, ln);
    fflush(stderr);
    exit(70);
}
static T *fn_Ftick(T *a) {
    (void)a; static long _t = 0; char b[32];
    snprintf(b, sizeof b, "#t%ld", ++_t);
    char *copy = malloc(strlen(b) + 1);
    strcpy(copy, b);
    return mk('s', copy, 0);
}
static T *fn_Fclock(T *a) {
    (void)a;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return loxrt_num_atom_copy((double)ts.tv_sec + (double)ts.tv_nsec / 1e9);
}
static T *fn_Fcat(T *a) {
    size_t n = 0;
    for (T *x = a; x; x = x->sib) n += strlen(loxrt_str(x));
    char *buf = malloc(n + 1);
    char *o = buf;
    for (T *x = a; x; x = x->sib) {
        size_t m = strlen(loxrt_str(x));
        memcpy(o, loxrt_str(x), m); o += m;
    }
    *o = 0;
    T *r = loxrt_atom(buf);
    free(buf);
    return r;
}
static void loxrt_fmt_java(double d, char *out) {
    if (d != d) { strcpy(out, "NaN"); return; }
    if (d == 1.0/0.0) { strcpy(out, "Infinity"); return; }
    if (d == -1.0/0.0) { strcpy(out, "-Infinity"); return; }
    unsigned long long bits;
    memcpy(&bits, &d, sizeof bits);
    int neg = (int)(bits >> 63);
    if (d == 0.0) { strcpy(out, neg ? "-0" : "0"); return; }
    double av = neg ? -d : d;
    /* кратчайшие round-trip цифры: %.0e .. %.16e, первая округляющаяся обратно */
    char sci[64];
    for (int prec = 0; prec <= 16; prec++) {
        snprintf(sci, sizeof sci, "%.*e", prec, av);
        if (strtod(sci, 0) == av) break;
    }
    char digits[32];
    int nd = 0;
    char *epos = strchr(sci, 'e');
    int k = epos ? atoi(epos + 1) : 0;
    for (char *p = sci; epos && p < epos; p++)
        if (*p != '.') digits[nd++] = *p;
    digits[nd] = 0;
    while (nd > 1 && digits[nd - 1] == '0') digits[--nd] = 0;
    char *o = out;
    if (neg) *o++ = '-';
    if (k >= -3 && k < 7) {
        if (k < 0) {
            *o++ = '0'; *o++ = '.';
            for (int i = 0; i < -k - 1; i++) *o++ = '0';
            memcpy(o, digits, (size_t)nd); o += nd;
        } else if (k >= nd - 1) {
            memcpy(o, digits, (size_t)nd); o += nd;
            for (int i = 0; i < k - (nd - 1); i++) *o++ = '0';
            *o++ = '.'; *o++ = '0';
        } else {
            memcpy(o, digits, (size_t)(k + 1)); o += k + 1;
            *o++ = '.';
            memcpy(o, digits + k + 1, (size_t)(nd - k - 1)); o += nd - k - 1;
        }
    } else {
        *o++ = digits[0]; *o++ = '.';
        if (nd > 1) { memcpy(o, digits + 1, (size_t)(nd - 1)); o += nd - 1; }
        else *o++ = '0';
        *o++ = 'E';
        o += sprintf(o, "%d", k);
    }
    *o = 0;
    size_t L = strlen(out);
    if (L >= 2 && out[L - 2] == '.' && out[L - 1] == '0' && !strchr(out, 'E'))
        out[L - 2] = 0;
}
static T *fn_Fj2s(T *a) {
    char buf[64];
    loxrt_fmt_java(loxrt_num(a), buf);
    return loxrt_atom(buf);
}
static T *fn_Fadd(T *a) { return loxrt_num_atom(loxrt_num(a) + loxrt_num(a ? a->sib : 0)); }
static T *fn_Fsub(T *a) { return loxrt_num_atom(loxrt_num(a) - loxrt_num(a ? a->sib : 0)); }
static T *fn_Fmul(T *a) { return loxrt_num_atom(loxrt_num(a) * loxrt_num(a ? a->sib : 0)); }
static T *fn_Fdiv(T *a) { return loxrt_num_atom(loxrt_num(a) / loxrt_num(a ? a->sib : 0)); }
static T *fn_Fgt(T *a) { return loxrt_bool(loxrt_num(a) > loxrt_num(a ? a->sib : 0)); }
static T *fn_Fge(T *a) { return loxrt_bool(loxrt_num(a) >= loxrt_num(a ? a->sib : 0)); }
static T *fn_Fjeq(T *a) {
    double x = loxrt_num(a), y = loxrt_num(a ? a->sib : 0);
    return loxrt_bool(memcmp(&x, &y, sizeof(double)) == 0);
}
static int loxrt_deep(T *a, T *b);
static int loxrt_deep_chain(T *a, T *b) {
    while (a && b) {
        if (!loxrt_deep(a, b)) return 0;
        a = a->sib; b = b->sib;
    }
    return a == b;
}
static int loxrt_deep(T *a, T *b) {
    if (a == b) return 1;
    if (!a || !b || a->kind != b->kind) return 0;
    if (a->kind == 's') {
        return a->name == b->name ||
               (a->name && b->name && strcmp(a->name, b->name) == 0);
    }
    T *ah = a->sub, *bh = b->sub;
    if (ah && bh && ah->kind == 's' && bh->kind == 's' && ah->name && bh->name
        && strcmp(ah->name, bh->name) == 0 && !strcmp(ah->name, "iv")) {
        T *ai = ah->sib, *bi = bh->sib;   /* identity инстанса = его id */
        if (!ai || !bi) return ai == bi;
        if (ai->kind != bi->kind) return 0;
        return ai->name == bi->name ||
               (ai->name && bi->name && strcmp(ai->name, bi->name) == 0);
    }
    if (ah && bh && ah->kind == 's' && bh->kind == 's' && ah->name && bh->name
        && strcmp(ah->name, bh->name) == 0 && !strcmp(ah->name, "fv")) {
        T *au = ah, *bu = bh;             /* identity функции = uid (6-й след.) */
        for (int i = 0; i < 6 && au; i++) au = au->sib;
        for (int i = 0; i < 6 && bu; i++) bu = bu->sib;
        if (!au || !bu) return au == bu;
        if (au->kind != bu->kind) return 0;
        return au->name == bu->name ||
               (au->name && bu->name && strcmp(au->name, bu->name) == 0);
    }
    return loxrt_deep_chain(ah, bh);
}
static T *fn_Fdeep(T *a) {
    return loxrt_bool(loxrt_deep(a, a ? a->sib : 0));
}
static T *fn_Fiset(T *a) {
    /* a = iv nm val state; iv=(iv id (flds) cls), поле = (bd nm val) */
    T *iv = a;
    T *nm = a ? a->sib : 0;
    T *val = nm ? nm->sib : 0;
    T *state = val ? val->sib : 0;
    if (iv && iv->kind == 'b' && iv->sub && iv->sub->sib && iv->sub->sib->sib) {
        T *flds = iv->sub->sib->sib;
        const char *want = loxrt_str(nm);
        for (T *bd = flds->sub; bd; bd = bd->sib) {
            if (bd->kind != 'b' || !bd->sub || !bd->sub->sib) continue;
            const char *have = loxrt_str(bd->sub->sib);
            if (strcmp(have, want) == 0) {
                T *nv = val ? mk(val->kind, val->name, val->sub) : 0;
                bd->sub->sib->sib = nv;
                return state;
            }
        }
        T *bd = mk('b', 0, 0);
        T *bhead = mk('s', intern("bd", 2), 0);
        T *nmn = mk('s', intern(want, strlen(want)), 0);
        T *nv = val ? mk(val->kind, val->name, val->sub) : 0;
        bhead->sib = nmn;
        nmn->sib = nv;
        bd->sub = bhead;
        bd->sib = flds->sub;
        flds->sub = bd;
    }
    return state;
}
'''
        lox_rt_dispatch = (
            '    if (!strcmp(fname, "Ferr")) return fn_Ferr(args);\n'
            '    if (!strcmp(fname, "Ftick")) return fn_Ftick(args);\n'
            '    if (!strcmp(fname, "Fclock")) return fn_Fclock(args);\n'
            '    if (!strcmp(fname, "Fput")) return fn_Fput(args);\n'
            '    if (!strcmp(fname, "Fcat")) return fn_Fcat(args);\n'
            '    if (!strcmp(fname, "Fnl")) return fn_Fnl(args);\n'
            '    if (!strcmp(fname, "Fj2s")) return fn_Fj2s(args);\n'
            '    if (!strcmp(fname, "Fadd")) return fn_Fadd(args);\n'
            '    if (!strcmp(fname, "Fsub")) return fn_Fsub(args);\n'
            '    if (!strcmp(fname, "Fmul")) return fn_Fmul(args);\n'
            '    if (!strcmp(fname, "Fdiv")) return fn_Fdiv(args);\n'
            '    if (!strcmp(fname, "Fgt")) return fn_Fgt(args);\n'
            '    if (!strcmp(fname, "Fge")) return fn_Fge(args);\n'
            '    if (!strcmp(fname, "Fjeq")) return fn_Fjeq(args);\n'
            '    if (!strcmp(fname, "Fdeep")) return fn_Fdeep(args);\n'
            '    if (!strcmp(fname, "Fiset")) return fn_Fiset(args);\n'
        )
    else:
        lox_rt_fn = ""
        lox_rt_dispatch = ""

    # Парсер Refal-терма включается только в --input term (XML-вывод байт-в-байт как раньше)
    term_parser = r'''/* ---------- парсер Refal-терма (--input term) ----------
   Вход lox_eval.ref: (prog (stmts...)). Представление субстрата:
   атом = kind 's' (name), скобка ( obj* ) = kind 'b' (sub — цепочка).
   Атомы: всё, что не пробел/(/); '...' и "..." — строковые атомы
   (допускают пробелы; экранирование \n \t \\ \" — только в "...");
   #число и пр. — обычные атомы. */
static const char *TP;
static T *parse_obj(void);

static void tp_skip(void) {
    while (*TP == ' ' || *TP == '\t' || *TP == '\n' || *TP == '\r') TP++;
}

static T *parse_seq(void) {
    T *head = 0, **pp = &head;
    for (;;) {
        tp_skip();
        if (*TP == 0 || *TP == ')') break;
        T *o = parse_obj();
        *pp = o; pp = &o->sib;
    }
    return head;
}

static T *parse_obj(void) {
    tp_skip();
    if (*TP == '(') {
        TP++;
        T *sub = parse_seq();
        if (*TP == ')') TP++;
        return mk('b', 0, sub);
    }
    if (*TP == '\'' || *TP == '"') { /* строковый атом */
        char q = *TP++; char buf[1 << 16]; size_t n = 0;
        while (*TP && *TP != q) {
            if (q == '"' && *TP == '\\' && TP[1]) {
                char e = *++TP;
                if (e == 'n') buf[n++] = '\n';
                else if (e == 't') buf[n++] = '\t';
                else if (e == 'r') buf[n++] = '\r';
                else buf[n++] = e;
                TP++;
            } else buf[n++] = *TP++;
        }
        if (*TP == q) TP++;
        buf[n] = 0;
        return mk('s', intern(buf, n), 0);
    }
    const char *start = TP;           /* незакавыченный атом */
    while (*TP && *TP != ' ' && *TP != '\t' && *TP != '\n' && *TP != '\r'
           && *TP != '(' && *TP != ')' && *TP != '\'' && *TP != '"') TP++;
    size_t n = (size_t)(TP - start);
    return mk('s', intern(start, n), 0);
}

''' if input_mode == "term" else ""

    # s-переменная как любой объект — только term/none (XML-путь байт-в-байт прежний)
    if input_mode in ("term", "none"):
        oeq_fn = ("static int oeq(T *a, T *b) {\n"
                  "    if (a == b) return 1;\n"
                  "    if (!a || !b || a->kind != b->kind || a->name != b->name) return 0;\n"
                  "    if (a->kind == 's') return 1;\n"
                  "    return teq(a->sub, b->sub);\n"
                  "}\n\n")
        svar_kind = "/* s-var: любой один объект */"
        svar_repeat = "!oeq(bs[p.bind], v)"
    else:
        oeq_fn, svar_kind, svar_repeat = "", "if (v->kind != 's') return 0;", \
            "bs[p.bind]->name != v->name"

    code = C_RUNTIME % {
        "PATS": ",\n".join("    " + pnode(t) for t in g.pats),
        "BUILDS": ",\n".join("    " + bnode(t) for t in g.builds),
        "FUNCS": protos + "\n" + "\n".join(funcs_c),
        "DISPATCH": "\n".join(dispatch),
        "ENTRY": re.sub(r"[^A-Za-z0-9_]", "_", entry),
        "STYLE": style,
        "ARGEXPR": argexpr,
        "INPUT_OPEN": input_open,
        "INPUT_ARGS": input_args,
        "LOX_RT_FN": lox_rt_fn,
        "TERM_PARSER": term_parser,
        "OEQ_FN": oeq_fn,
        "SVAR_KIND": svar_kind,
        "SVAR_REPEAT": svar_repeat,
        "LOX_RT_DISPATCH": lox_rt_dispatch,
        "SOURCE": src_name,
        "NCONSTS": str(max(len(g.constants), 1)),
        "NCONSTACT": str(len(g.constants)),
        "CONSTSUB": ", ".join(str(x) for x in g.constants) or "0",
    }
    if target == "cpp":
        code = cppify(code)
    return code


GO_RUNTIME = r'''// refal2Go S1 (generic): runtime port of C_RUNTIME (mlist/blist tables).
// Embedded in refal2c.py as GO_RUNTIME; tables serialized by emit_go.
package main

import (
	"bufio"
	"bytes"
	"fmt"
	"os"
%%GOIMPORTS%%	"time"
)

type Node struct {
	sib, sub, fwd *Node
	name          string
	kind          byte
}

var nMk uint64

// Arena: preallocated node array bumped by index (mirrors the C arena and
// its per-rep reset). Pointers into the slice stay stable because the slice
// never grows after allocation; overflow falls back to heap nodes.
var arena []Node
var arenaI int

func mk(kind byte, name string, sub *Node) *Node {
	nMk++
	if arenaI < len(arena) {
		t := &arena[arenaI]
		arenaI++
		t.sib, t.sub, t.fwd = nil, sub, nil
		t.name = name
		t.kind = kind
		return t
	}
	return &Node{kind: kind, name: name, sub: sub}
}

func shellCopy(x *Node) *Node {
	t := mk(x.kind, x.name, x.sub)
	if x.kind == 'e' {
		t.fwd = x.fwd
	}
	return t
}

func plainOf(t *Node) *Node {
	if t.kind != 'e' {
		return t
	}
	tag := mk('s', t.name, nil)
	tag.sib = t.sub
	inner := mk('b', "", tag)
	inner.sib = t.fwd
	m := mk('b', "", inner)
	m.sib = t.sib
	return m
}

var unbound = &Node{kind: '!'}

const (
	P_END = iota
	P_ATOM
	P_SVAR
	P_EVAR
	P_SEQ
	P_ELEM
)

const (
	B_END = iota
	B_ATOM
	B_SVAR
	B_EVAR
	B_SEQ
	B_CALL
	B_CONST
	B_ELEM
)

type PNode struct {
	typ  int
	name string
	bind int
	sub  int
}

type BNode struct {
	typ  int
	name string
	bind int
	sub  int
}

var pats = []PNode{
%%PATS%%
}

var builds = []BNode{
%%BUILDS%%
}

var constSub = []int{%%CONSTSUB%%}
var consts []*Node

func elemDecode(t *Node) (string, *Node, *Node, bool) {
	if t == nil {
		return "", nil, nil, false
	}
	if t.kind == 'e' {
		return t.name, t.sub, t.fwd, true
	}
	if t.kind != 'b' {
		return "", nil, nil, false
	}
	m := t.sub
	if m == nil || m.kind != 'b' || m.sub == nil || m.sub.kind != 's' {
		return "", nil, nil, false
	}
	return m.sub.name, m.sub.sib, t.sub.sib, true
}

func teq(a, b *Node) bool {
	for a != nil && b != nil {
		if a.kind != b.kind {
			ta, aa, ka, oka := elemDecode(a)
			tb, ab, kb, okb := elemDecode(b)
			if !oka || !okb {
				return false
			}
			if ta != tb || !teq(aa, ab) || !teq(ka, kb) {
				return false
			}
		} else if a.kind == 'e' {
			if a.name != b.name || !teq(a.sub, b.sub) || !teq(a.fwd, b.fwd) {
				return false
			}
		} else {
			if a.name != b.name {
				return false
			}
			if a.kind == 'b' && !teq(a.sub, b.sub) {
				return false
			}
		}
		a = a.sib
		b = b.sib
	}
	return a == b
}

%%TERMBLOCK%%func mlist(i int, v *Node, bs, be []*Node) bool {
	for {
		p := pats[i]
		if p.typ == P_END {
			return v == nil
		}
		if p.typ == P_EVAR {
			if pats[i+1].typ == P_END {
				if be[p.bind] == unbound {
					bs[p.bind] = v
					be[p.bind] = nil
				} else if !teq(bs[p.bind], be[p.bind]) {
					return false
				}
				return true
			}
			end := v
			for {
				if be[p.bind] == unbound {
					bs[p.bind] = v
					be[p.bind] = end
					if mlist(i+1, end, bs, be) {
						return true
					}
					be[p.bind] = unbound
				} else if teq(bs[p.bind], be[p.bind]) && mlist(i+1, end, bs, be) {
					return true
				}
				if end == nil {
					break
				}
				end = end.sib
			}
			return false
		}
		if v == nil {
			return false
		}
		switch p.typ {
		case P_ATOM:
			if v.kind != 's' || v.name != p.name {
				return false
			}
		case P_SVAR:
			%%SVARKIND%%
			if be[p.bind] == unbound {
				bs[p.bind] = v
				be[p.bind] = v.sib
			} else if %%SVARREPEAT%% {
				return false
			}
		case P_ELEM:
			tg, at, kd, ok := elemDecode(v)
			if !ok || tg != p.name {
				return false
			}
			if !mlist(p.bind, at, bs, be) || !mlist(p.sub, kd, bs, be) {
				return false
			}
		default: // P_SEQ
			nx := v.sib
			if v.kind == 'e' {
				v = plainOf(v)
			}
			if v.kind != 'b' || !mlist(p.sub, v.sub, bs, be) {
				return false
			}
			v = nx
			i++
			continue
		}
		v = v.sib
		i++
	}
}

func buildConsts() {
	consts = make([]*Node, len(constSub))
	dbs := []*Node{nil}
	dbe := []*Node{unbound}
	for k := range constSub {
		consts[k] = blist(constSub[k], dbs, dbe, nil)
	}
}

func bnode(i int, bs, be []*Node) *Node {
	b := builds[i]
	switch b.typ {
	case B_ATOM:
		return mk('s', b.name, nil)
	case B_SVAR:
		return bs[b.bind]
	case B_SEQ:
		return mk('b', "", blist(b.sub, bs, be, nil))
	case B_CALL:
		return callFn(b.name, blist(b.sub, bs, be, nil))
	case B_CONST:
		return consts[b.bind]
	case B_ELEM:
		t := mk('e', b.name, blist(b.bind, bs, be, nil))
		t.fwd = blist(b.sub, bs, be, nil)
		return t
	}
	fmt.Fprintf(os.Stderr, "bnode %d\n", b.typ)
	os.Exit(2)
	return nil
}

func blist(i int, bs, be []*Node, tail *Node) *Node {
	var head, prev *Node
	for builds[i].typ != B_END {
		b := builds[i]
		if b.typ == B_EVAR || b.typ == B_CALL {
			var seg, end *Node
			if b.typ == B_EVAR {
				seg = bs[b.bind]
				end = be[b.bind]
			} else {
				seg = callFn(b.name, blist(b.sub, bs, be, nil))
				end = nil
			}
			if seg != nil {
				if end == nil && tail == nil && builds[i+1].typ == B_END {
					// хвостовой срез/вызов последним элементом — шарим
					if prev != nil {
						prev.sib = seg
					} else {
						head = seg
					}
					return head
				}
				var last *Node
				for x := seg; x != end; x = x.sib {
					c := shellCopy(x)
					if last != nil {
						last.sib = c
					} else if prev != nil {
						prev.sib = c
					} else {
						head = c
					}
					last = c
				}
				if last != nil {
					prev = last
				}
			}
		} else {
			var t *Node
			if b.typ == B_CONST || b.typ == B_SVAR {
				t = shellCopy(bnode(i, bs, be))
			} else {
				t = bnode(i, bs, be)
			}
			if prev != nil {
				prev.sib = t
			} else {
				head = t
			}
			prev = t
		}
		i++
	}
	if prev != nil {
		prev.sib = tail
	} else {
		head = tail
	}
	return head
}

// ---------- диспетчер (зеркало generic-эмиссии run_fn) ----------

type guardCall struct {
	fn   int
	garg int
	gpat int
}

type clause struct {
	kind   int // 0 tail, 1 gtail, 2 build, 3 gbuild
	pstart int
	guards []guardCall
	target int // индекс функции для tail/gtail, -1 для build
	body   int // astart (tail) или bstart (build)
	nbinds int
}

type rfunc struct {
	name    string
	clauses []clause
}

var funcs = []rfunc{
%%FUNCS%%
}

var fnByName map[string]int

func init() {
	fnByName = make(map[string]int, len(funcs))
	for i := range funcs {
		fnByName[funcs[i].name] = i
	}
}

func callFn(fname string, args *Node) *Node {
%%LOXDISPATCH%%	ix, ok := fnByName[fname]
	if !ok {
		fmt.Fprintf(os.Stderr, "нет функции %s\n", fname)
		os.Exit(2)
	}
	return runFn(ix, args)
}

func runFn(f int, a *Node) *Node {
	fn := funcs[f]
loop:
	for {
		for _, cl := range fn.clauses {
			bs := make([]*Node, cl.nbinds)
			be := make([]*Node, cl.nbinds)
			for j := range be {
				be[j] = unbound
			}
			if !mlist(cl.pstart, a, bs, be) {
				continue
			}
			ok := true
			for _, g := range cl.guards {
				ga := blist(g.garg, bs, be, nil)
%%FOREIGNGUARD%%
				if !mlist(g.gpat, gr, bs, be) {
					ok = false
					break
				}
			}
			if !ok {
				continue
			}
			if cl.kind == 0 || cl.kind == 1 {
				na := blist(cl.body, bs, be, nil)
				if cl.target == f {
					a = na
					continue loop
				}
%%FOREIGNTAIL%%
				fn = funcs[f]
				a = na
				continue loop
			}
			return blist(cl.body, bs, be, nil)
		}
		fmt.Fprintf(os.Stderr, "%s: ни один слог не подошёл\n", fn.name)
		os.Exit(3)
	}
}

// ---------- XML-парсер/сериализатор (кодировка стенда) ----------

type xmlParser struct {
	b   []byte
	pos int
}

func (p *xmlParser) at(i int) byte {
	if i >= 0 && i < len(p.b) {
		return p.b[i]
	}
	return 0
}

func xmlErr(msg string) {
	fmt.Fprint(os.Stderr, msg)
	os.Exit(1)
}

func (p *xmlParser) skipJunk() {
	for {
		for {
			c := p.at(p.pos)
			if c == ' ' || c == '\n' || c == '\r' || c == '\t' {
				p.pos++
			} else {
				break
			}
		}
		s := p.b[p.pos:]
		if len(s) >= 3 && s[0] == '<' && s[1] == '!' && s[2] == '-' {
			i := bytes.Index(s[3:], []byte("-->"))
			if i < 0 {
				xmlErr("XML: незакрытый комментарий\n")
			}
			p.pos += 3 + i + 3
		} else if len(s) >= 2 && s[0] == '<' && (s[1] == '?' || s[1] == '!') {
			i := bytes.IndexByte(s, '>')
			if i < 0 {
				xmlErr("XML: служебная конструкция\n")
			}
			p.pos += i + 1
		} else {
			break
		}
	}
}

func (p *xmlParser) parseElem() *Node {
	p.skipJunk()
	if p.at(p.pos) != '<' {
		xmlErr("XML: ожидался <\n")
	}
	p.pos++
	nb := p.pos
	for {
		c := p.at(p.pos)
		if c == 0 || c == ' ' || c == '>' || c == '/' || c == '\n' || c == '\r' || c == '\t' {
			break
		}
		p.pos++
	}
	tag := string(p.b[nb:p.pos])

	marker := mk('b', "", mk('s', tag, nil))
	head := mk('b', "", marker)
	tailp := &marker.sib
	atp := &marker.sub.sib
	tailAdd := func(t *Node) { *tailp = t; tailp = &t.sib }
	attrAdd := func(t *Node) { *atp = t; atp = &t.sib }

	for {
		p.skipJunk()
		c := p.at(p.pos)
		if c == '>' || c == '/' {
			break
		}
		ab := p.pos
		for {
			c = p.at(p.pos)
			if c == 0 || c == '=' || c == ' ' || c == '>' {
				break
			}
			p.pos++
		}
		aname := string(p.b[ab:p.pos])
		p.skipJunk()
		if p.at(p.pos) == '=' {
			p.pos++
			p.skipJunk()
			if p.at(p.pos) == '"' {
				p.pos++
				vb := p.pos
				for {
					c = p.at(p.pos)
					if c == 0 || c == '"' {
						break
					}
					p.pos++
				}
				attr := mk('b', "", mk('s', aname, nil))
				attr.sub.sib = mk('s', string(p.b[vb:p.pos]), nil)
				attrAdd(attr)
				p.pos++
			}
		}
	}
	if p.at(p.pos) == '/' {
		p.pos += 2
		return head
	}
	p.pos++
	for {
		p.skipJunk()
		c := p.at(p.pos)
		if c == '<' {
			if p.at(p.pos+1) == '/' {
				p.pos += 2
				for {
					c2 := p.at(p.pos)
					if c2 == 0 || c2 == '>' {
						break
					}
					p.pos++
				}
				p.pos++
				break
			}
			child := p.parseElem()
			tailAdd(child)
		} else if c != 0 {
			b := p.pos
			for {
				c2 := p.at(p.pos)
				if c2 == 0 || c2 == '<' || c2 == ' ' || c2 == '\n' || c2 == '\r' || c2 == '\t' {
					break
				}
				p.pos++
			}
			if p.pos > b {
				tailAdd(mk('s', string(p.b[b:p.pos]), nil))
			}
		} else {
			xmlErr("XML: неожиданный конец\n")
		}
	}
	return head
}

func isElem(t *Node) bool {
	return t != nil && t.kind == 'b' && t.sub != nil && t.sub.kind == 'b' &&
		t.sub.sub != nil && t.sub.sub.kind == 's' && t.sub.sub.sub == nil
}

var outw *bufio.Writer

func serTerm(t *Node) {
	if t.kind == 's' {
		outw.WriteString(t.name)
		return
	}
	if t.kind == 'e' {
		outw.WriteString("<" + t.name)
		for a := t.sub; a != nil; a = a.sib {
			var an, av string
			if a.kind == 'e' {
				an = a.name
				if a.fwd != nil {
					av = a.fwd.name
				}
			} else {
				an = a.sub.name
				if a.sub.sib != nil {
					av = a.sub.sib.name
				}
			}
			outw.WriteString(" " + an + "=\"" + av + "\"")
		}
		if t.fwd == nil {
			outw.WriteString("/>")
			return
		}
		outw.WriteString(">")
		for c := t.fwd; c != nil; c = c.sib {
			serTerm(c)
		}
		outw.WriteString("</" + t.name + ">")
		return
	}
	if isElem(t) {
		marker := t.sub
		outw.WriteString("<" + marker.sub.name)
		for a := marker.sub.sib; a != nil; a = a.sib {
			av := ""
			if a.sub.sib != nil {
				av = a.sub.sib.name
			}
			outw.WriteString(" " + a.sub.name + "=\"" + av + "\"")
		}
		if marker.sib == nil {
			outw.WriteString("/>")
			return
		}
		outw.WriteString(">")
		for c := marker.sib; c != nil; c = c.sib {
			serTerm(c)
		}
		outw.WriteString("</" + marker.sub.name + ">")
		return
	}
	fmt.Fprint(os.Stderr, "сериализация: неизвестный терм\n")
	os.Exit(2)
}

// ---------- main ----------

const entryIdx = %%ENTRYIDX%%
const styleDoc = %%STYLEDOC%%

func atoiGo(s string) int {
	n := 0
	sign := 1
	i := 0
	for i < len(s) && (s[i] == ' ' || s[i] == '\t') {
		i++
	}
	if i < len(s) && (s[i] == '-' || s[i] == '+') {
		if s[i] == '-' {
			sign = -1
		}
		i++
	}
	for i < len(s) && s[i] >= '0' && s[i] <= '9' {
		n = n*10 + int(s[i]-'0')
		i++
	}
	return sign * n
}

func runMain() int {
%%INPUTOPEN%%
	arena = make([]Node, 1<<22)
	buildConsts()

	reps := 1
	if len(args) >= 3 && args[2] == "--bench" {
		reps = 200
		if len(args) >= 4 {
			reps = atoiGo(args[3])
		}
	}

	outw = bufio.NewWriterSize(os.Stdout, 1<<16)
	defer outw.Flush()

	var sum, best float64
	best = 1e30
	for r := 0; r < reps; r++ {
		t0 := time.Now()
		nMk = 0
		arenaI = 0
		buildConsts()
%%INPUTARGS%%
		res := runFn(entryIdx, fargs)
		dt := time.Since(t0).Seconds()
		sum += dt
		if dt < best {
			best = dt
		}
		if r == 0 && reps == 1 {
			for t := res; t != nil; t = t.sib {
				serTerm(t)
			}
		}
	}
	if reps > 1 {
		fmt.Fprintf(os.Stderr, "median~%.1f us  best %.1f us  (n=%d reps)\n",
			sum/float64(reps)*1e6, best*1e6, reps)
	}
	_, hasStats := os.LookupEnv("REFAL2C_STATS")
	if reps > 1 || hasStats {
		fmt.Fprintf(os.Stderr, "nodes=%d gc=%d\n", nMk, 0)
	}
	return 0
}

func main() {
	if rc := runMain(); rc != 0 {
		os.Exit(rc)
	}
}
'''


# ---- refal2Go (S1): generic-Go (таблицы + интерпретирующий рантайм) ----

def _go_str(s):
    """Go-литерал строки: как cstr, но прочие control-char — в \\xNN."""
    out = []
    for ch in s:
        o = ord(ch)
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\n":
            out.append("\\n")
        elif ch == "\r":
            out.append("\\r")
        elif ch == "\t":
            out.append("\\t")
        elif o < 0x20 or o == 0x7f:
            out.append("\\x%02x" % o)
        else:
            out.append(ch)
    return '"' + "".join(out) + '"'



# ---- refal2Go: --input term/none (anyobj + Lox-рантайм; порт C) ----

_GO_XML_OPEN = r'''	args := os.Args
	if len(args) < 2 {
		fmt.Fprintf(os.Stderr, "usage: %s input.xml [--bench [reps]]\n", args[0])
		return 1
	}
	fbuf, err := os.ReadFile(args[1])
	if err != nil {
		if os.IsNotExist(err) {
			fmt.Fprintf(os.Stderr, "%s: No such file or directory\n", args[1])
		} else {
			fmt.Fprintf(os.Stderr, "%s: %v\n", args[1], err)
		}
		return 1
	}'''

_GO_XML_ARGS = r'''		p := &xmlParser{b: fbuf}
		root := p.parseElem()
		var fargs *Node
		if styleDoc {
			root.sib = nil
			fargs = root
		} else {
			fargs = root.sub.sib
		}'''

_GO_TERM_OPEN = _GO_XML_OPEN.replace("input.xml", "termfile")

_GO_EXT_IX = {nm: i for i, nm in enumerate(
    ("Ferr", "Ftick", "Fclock", "Fput", "Fcat", "Fnl", "Fj2s", "Fadd", "Fsub",
     "Fmul", "Fdiv", "Fgt", "Fge", "Fjeq", "Fdeep", "Fiset"))}

_LOX_DISPATCH = (
    '\tif fname == "Ferr" { return fnFerr(args) }\n'
    '\tif fname == "Ftick" { return fnFtick(args) }\n'
    '\tif fname == "Fclock" { return fnFclock(args) }\n'
    '\tif fname == "Fput" { return fnFput(args) }\n'
    '\tif fname == "Fcat" { return fnFcat(args) }\n'
    '\tif fname == "Fnl" { return fnFnl(args) }\n'
    '\tif fname == "Fj2s" { return fnFj2s(args) }\n'
    '\tif fname == "Fadd" { return fnFadd(args) }\n'
    '\tif fname == "Fsub" { return fnFsub(args) }\n'
    '\tif fname == "Fmul" { return fnFmul(args) }\n'
    '\tif fname == "Fdiv" { return fnFdiv(args) }\n'
    '\tif fname == "Fgt" { return fnFgt(args) }\n'
    '\tif fname == "Fge" { return fnFge(args) }\n'
    '\tif fname == "Fjeq" { return fnFjeq(args) }\n'
    '\tif fname == "Fdeep" { return fnFdeep(args) }\n'
    '\tif fname == "Fiset" { return fnFiset(args) }\n'
)

GO_TERM_BLOCK = r'''// ---------- Lox-рантайм (--input term/none; порт C lox_rt_fn/term_parser) ----------
func oeq(a, b *Node) bool {
	if a == b {
		return true
	}
	if a == nil || b == nil || a.kind != b.kind || a.name != b.name {
		return false
	}
	if a.kind == 's' {
		return true
	}
	return teq(a.sub, b.sub)
}

var extrns = []string{"Ferr", "Ftick", "Fclock", "Fput", "Fcat", "Fnl", "Fj2s", "Fadd", "Fsub", "Fmul", "Fdiv", "Fgt", "Fge", "Fjeq", "Fdeep", "Fiset"}

func loxrtStr(t *Node) string {
	if t != nil && t.kind == 's' {
		return t.name
	}
	return ""
}

func loxrtStrtod(s string) float64 {
	i := 0
	for i < len(s) && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r' || s[i] == '\v' || s[i] == '\f') {
		i++
	}
	start := i
	if i < len(s) && (s[i] == '+' || s[i] == '-') {
		i++
	}
	rest := s[i:]
	lowerHas := func(p string) bool {
		if len(rest) < len(p) {
			return false
		}
		for j := 0; j < len(p); j++ {
			c := rest[j]
			if 'A' <= c && c <= 'Z' {
				c += 'a' - 'A'
			}
			if c != p[j] {
				return false
			}
		}
		return true
	}
	if lowerHas("inf") {
		if start < len(s) && s[start] == '-' {
			return math.Inf(-1)
		}
		return math.Inf(1)
	}
	if lowerHas("nan") {
		v := math.NaN()
		if start < len(s) && s[start] == '-' {
			v = math.Copysign(v, -1)
		}
		return v
	}
	digits := false
	for i < len(s) && '0' <= s[i] && s[i] <= '9' {
		i++
		digits = true
	}
	if i < len(s) && s[i] == '.' {
		i++
		for i < len(s) && '0' <= s[i] && s[i] <= '9' {
			i++
			digits = true
		}
	}
	if !digits {
		return 0
	}
	if i < len(s) && (s[i] == 'e' || s[i] == 'E') {
		j := i + 1
		if j < len(s) && (s[j] == '+' || s[j] == '-') {
			j++
		}
		k := j
		for k < len(s) && '0' <= s[k] && s[k] <= '9' {
			k++
		}
		if k > j {
			i = k
		}
	}
	v, _ := strconv.ParseFloat(s[start:i], 64)
	return v
}

func loxrtNum(t *Node) float64 {
	s := loxrtStr(t)
	if len(s) > 0 && s[0] == '#' {
		s = s[1:]
	}
	return loxrtStrtod(s)
}

func loxrtAtom(s string) *Node {
	return mk('s', s, nil)
}

func loxrtBool(v bool) *Node {
	if v {
		return mk('b', "", loxrtAtom("bt"))
	}
	return mk('b', "", loxrtAtom("bf"))
}

func loxrtNumAtom(d float64) *Node {
	return loxrtAtom("#" + strconv.FormatFloat(d, 'g', 17, 64))
}

func fnFput(a *Node) *Node {
	fmt.Fprint(os.Stdout, loxrtStr(a))
	return loxrtAtom("ok")
}

func fnFnl(a *Node) *Node {
	return loxrtAtom("\n")
}

func fnFerr(a *Node) *Node {
	msg := loxrtStr(a)
	lns := "#0"
	if a != nil && a.sib != nil {
		lns = loxrtStr(a.sib)
	}
	if len(lns) > 0 && lns[0] == '#' {
		lns = lns[1:]
	}
	ln := atoiGo(lns)
	fmt.Fprintf(os.Stderr, "%s\n[line %d]\n", msg, ln)
	os.Exit(70)
	return nil
}

var loxTick int64

func fnFtick(a *Node) *Node {
	loxTick++
	return loxrtAtom("#t" + strconv.FormatInt(loxTick, 10))
}

func fnFclock(a *Node) *Node {
	ts := time.Now()
	return loxrtNumAtom(float64(ts.Unix()) + float64(ts.Nanosecond())/1e9)
}

func fnFcat(a *Node) *Node {
	var buf []byte
	for x := a; x != nil; x = x.sib {
		buf = append(buf, loxrtStr(x)...)
	}
	return loxrtAtom(string(buf))
}

func loxrtFmtJava(d float64) string {
	if math.IsNaN(d) {
		return "NaN"
	}
	if math.IsInf(d, 1) {
		return "Infinity"
	}
	if math.IsInf(d, -1) {
		return "-Infinity"
	}
	neg := math.Signbit(d)
	if d == 0 {
		if neg {
			return "-0"
		}
		return "0"
	}
	av := d
	if neg {
		av = -d
	}
	/* кратчайшие round-trip цифры: %.0e .. %.16e, первая округляющаяся обратно */
	sci := ""
	for prec := 0; prec <= 16; prec++ {
		sci = strconv.FormatFloat(av, 'e', prec, 64)
		if v, _ := strconv.ParseFloat(sci, 64); v == av {
			break
		}
	}
	var dig []byte
	k := 0
	for i := 0; i < len(sci); i++ {
		c := sci[i]
		if c == 'e' {
			k = atoiGo(sci[i+1:])
			break
		}
		if c != '.' {
			dig = append(dig, c)
		}
	}
	for len(dig) > 1 && dig[len(dig)-1] == '0' {
		dig = dig[:len(dig)-1]
	}
	nd := len(dig)
	var b []byte
	if neg {
		b = append(b, '-')
	}
	if k >= -3 && k < 7 {
		if k < 0 {
			b = append(b, "0."...)
			for i := 0; i < -k-1; i++ {
				b = append(b, '0')
			}
			b = append(b, dig...)
		} else if k >= nd-1 {
			b = append(b, dig...)
			for i := 0; i < k-(nd-1); i++ {
				b = append(b, '0')
			}
			b = append(b, ".0"...)
		} else {
			b = append(b, dig[:k+1]...)
			b = append(b, '.')
			b = append(b, dig[k+1:]...)
		}
	} else {
		b = append(b, dig[0], '.')
		if nd > 1 {
			b = append(b, dig[1:]...)
		} else {
			b = append(b, '0')
		}
		b = append(b, 'E')
		b = append(b, strconv.Itoa(k)...)
	}
	out := string(b)
	if len(out) >= 2 && out[len(out)-2] == '.' && out[len(out)-1] == '0' &&
		bytes.IndexByte([]byte(out), 'E') < 0 {
		out = out[:len(out)-2]
	}
	return out
}

func fnFj2s(a *Node) *Node {
	return loxrtAtom(loxrtFmtJava(loxrtNum(a)))
}

func loxrtNext(a *Node) *Node {
	if a == nil {
		return nil
	}
	return a.sib
}

func fnFadd(a *Node) *Node { return loxrtNumAtom(loxrtNum(a) + loxrtNum(loxrtNext(a))) }
func fnFsub(a *Node) *Node { return loxrtNumAtom(loxrtNum(a) - loxrtNum(loxrtNext(a))) }
func fnFmul(a *Node) *Node { return loxrtNumAtom(loxrtNum(a) * loxrtNum(loxrtNext(a))) }
func fnFdiv(a *Node) *Node { return loxrtNumAtom(loxrtNum(a) / loxrtNum(loxrtNext(a))) }
func fnFgt(a *Node) *Node  { return loxrtBool(loxrtNum(a) > loxrtNum(loxrtNext(a))) }
func fnFge(a *Node) *Node  { return loxrtBool(loxrtNum(a) >= loxrtNum(loxrtNext(a))) }

func fnFjeq(a *Node) *Node {
	return loxrtBool(math.Float64bits(loxrtNum(a)) == math.Float64bits(loxrtNum(loxrtNext(a))))
}

func loxrtDeep(a, b *Node) bool {
	if a == b {
		return true
	}
	if a == nil || b == nil || a.kind != b.kind {
		return false
	}
	if a.kind == 's' {
		return a.name == b.name
	}
	ah, bh := a.sub, b.sub
	if ah != nil && bh != nil && ah.kind == 's' && bh.kind == 's' &&
		ah.name != "" && bh.name != "" && ah.name == bh.name {
		if ah.name == "iv" {
			/* identity инстанса = его id */
			ai, bi := ah.sib, bh.sib
			if ai == nil || bi == nil {
				return ai == bi
			}
			if ai.kind != bi.kind {
				return false
			}
			return ai.name == bi.name
		}
		if ah.name == "fv" {
			/* identity функции = uid (6-й след.) */
			au, bu := ah, bh
			for i := 0; i < 6 && au != nil; i++ {
				au = au.sib
			}
			for i := 0; i < 6 && bu != nil; i++ {
				bu = bu.sib
			}
			if au == nil || bu == nil {
				return au == bu
			}
			if au.kind != bu.kind {
				return false
			}
			return au.name == bu.name
		}
	}
	return loxrtDeepChain(ah, bh)
}

func loxrtDeepChain(a, b *Node) bool {
	for a != nil && b != nil {
		if !loxrtDeep(a, b) {
			return false
		}
		a = a.sib
		b = b.sib
	}
	return a == b
}

func fnFdeep(a *Node) *Node {
	return loxrtBool(loxrtDeep(a, loxrtNext(a)))
}

func fnFiset(a *Node) *Node {
	/* a = iv nm val state; iv=(iv id (flds) cls), поле = (bd nm val) */
	iv := a
	var nm, val, state *Node
	if a != nil {
		nm = a.sib
	}
	if nm != nil {
		val = nm.sib
	}
	if val != nil {
		state = val.sib
	}
	if iv != nil && iv.kind == 'b' && iv.sub != nil && iv.sub.sib != nil && iv.sub.sib.sib != nil {
		flds := iv.sub.sib.sib
		want := loxrtStr(nm)
		for bd := flds.sub; bd != nil; bd = bd.sib {
			if bd.kind != 'b' || bd.sub == nil || bd.sub.sib == nil {
				continue
			}
			have := loxrtStr(bd.sub.sib)
			if have == want {
				var nv *Node
				if val != nil {
					nv = mk(val.kind, val.name, val.sub)
				}
				bd.sub.sib.sib = nv
				return state
			}
		}
		bd := mk('b', "", nil)
		bhead := mk('s', "bd", nil)
		nmn := mk('s', want, nil)
		var nv *Node
		if val != nil {
			nv = mk(val.kind, val.name, val.sub)
		}
		bhead.sib = nmn
		nmn.sib = nv
		bd.sub = bhead
		bd.sib = flds.sub
		flds.sub = bd
	}
	return state
}

/* ---------- парсер Refal-терма (--input term; порт C) ---------- */
var tpB []byte
var tpI int

func tpAt() byte {
	if tpI < len(tpB) {
		return tpB[tpI]
	}
	return 0
}

func tpSkip() {
	for tpI < len(tpB) {
		c := tpB[tpI]
		if c == ' ' || c == '\t' || c == '\n' || c == '\r' {
			tpI++
		} else {
			break
		}
	}
}

func parseSeq() *Node {
	var head, last *Node
	for {
		tpSkip()
		c := tpAt()
		if c == 0 || c == ')' {
			break
		}
		o := parseObj()
		if last != nil {
			last.sib = o
		} else {
			head = o
		}
		last = o
	}
	return head
}

func parseObj() *Node {
	tpSkip()
	if tpAt() == '(' {
		tpI++
		sub := parseSeq()
		if tpAt() == ')' {
			tpI++
		}
		return mk('b', "", sub)
	}
	if tpAt() == '\'' || tpAt() == '"' { /* строковый атом */
		q := tpB[tpI]
		tpI++
		var buf []byte
		for tpI < len(tpB) && tpB[tpI] != q {
			if q == '"' && tpB[tpI] == '\\' && tpI+1 < len(tpB) {
				tpI++
				e := tpB[tpI]
				switch e {
				case 'n':
					buf = append(buf, '\n')
				case 't':
					buf = append(buf, '\t')
				case 'r':
					buf = append(buf, '\r')
				default:
					buf = append(buf, e)
				}
				tpI++
			} else {
				buf = append(buf, tpB[tpI])
				tpI++
			}
		}
		if tpAt() == q {
			tpI++
		}
		return mk('s', string(buf), nil)
	}
	start := tpI /* незакавыченный атом */
	for tpI < len(tpB) {
		c := tpB[tpI]
		if c == ' ' || c == '\t' || c == '\n' || c == '\r' ||
			c == '(' || c == ')' || c == '\'' || c == '"' {
			break
		}
		tpI++
	}
	return mk('s', string(tpB[start:tpI]), nil)
}

'''

def _go_input_fill(code, input_mode):
    """Раскрывает term/none-плейсхолдеры Go-шаблонов. Для xml — прежний код
    байт-в-байт; для term/none — anyobj-семантика + Lox-рантайм (как в C)."""
    if input_mode == "xml":
        return (code.replace("%%GOIMPORTS%%", "")
                    .replace("%%TERMBLOCK%%", "")
                    .replace("%%LOXDISPATCH%%", "")
                    .replace("%%FOREIGNGUARD%%", "\t\t\t\tgr := runFn(g.fn, ga)")
                    .replace("%%FOREIGNTAIL%%", "\t\t\t\tf = cl.target")
                    .replace("%%SVARKIND%%", "if v.kind != 's' {\n\t\t\t\treturn false\n\t\t\t}")
                    .replace("%%SVARREPEAT%%", "bs[p.bind].name != v.name")
                    .replace("%%INPUTOPEN%%", _GO_XML_OPEN)
                    .replace("%%INPUTARGS%%", _GO_XML_ARGS))
    open_block = _GO_TERM_OPEN if input_mode == "term" else "\targs := os.Args"
    args_block = ("\t\ttpB = fbuf\n\t\ttpI = 0\n\t\tfargs := parseSeq()"
                  if input_mode == "term" else "\t\tvar fargs *Node")
    return (code.replace("%%GOIMPORTS%%", '\t"math"\n\t"strconv"\n')
                .replace("%%TERMBLOCK%%", GO_TERM_BLOCK)
                .replace("%%LOXDISPATCH%%", _LOX_DISPATCH)
                .replace("%%FOREIGNGUARD%%", "\t\t\t\tvar gr *Node\n\t\t\t\tif g.fn < 0 {\n\t\t\t\t\tgr = callFn(extrns[-1-g.fn], ga)\n\t\t\t\t} else {\n\t\t\t\t\tgr = runFn(g.fn, ga)\n\t\t\t\t}")
                .replace("%%FOREIGNTAIL%%", "\t\t\t\tif cl.target < 0 {\n\t\t\t\t\treturn callFn(extrns[-1-cl.target], na)\n\t\t\t\t}\n\t\t\t\tf = cl.target")
                .replace("%%SVARKIND%%", "// s-var: любой один объект")
                .replace("%%SVARREPEAT%%", "!oeq(bs[p.bind], v)")
                .replace("%%INPUTOPEN%%", open_block)
                .replace("%%INPUTARGS%%", args_block))


def emit_go(src_name, funcs, entry, style, input_mode="xml"):
    """S1: generic Go-программа (--target go всегда generic; sewn/fusion нет).

    Поддерживаются --input xml|term|none (term/none — anyobj + Lox-рантайм, как в C).
    Таблицы PATS/BUILDS и клаузы сериализуются из того же prep, что emit_c.
    """
    g = Gen()
    g.elem = (input_mode == "xml")
    fn_bodies, _all_names = _compile_clauses(g, funcs)
    fname_ix = {name: i for i, (name, _, _) in enumerate(fn_bodies)}

    def fn_ix(nm):
        if nm in fname_ix:
            return fname_ix[nm]
        if input_mode != "xml" and nm in _GO_EXT_IX:
            return -1 - _GO_EXT_IX[nm]
        raise SystemExit("хвостовой вызов неизвестной функции %s" % nm)

    pat_lines = []
    for t in g.pats:
        typ, name, bind, sub = t
        nm = _go_str(name) if typ in ("ATOM", "ELEM") else '""'
        pat_lines.append("{P_%s, %s, %d, %d}," % (typ, nm, bind, sub))
    bld_lines = []
    for t in g.builds:
        typ, name, bind, sub = t
        nm = _go_str(name) if typ in ("ATOM", "CALL", "ELEM") else '""'
        bld_lines.append("{B_%s, %s, %d, %d}," % (typ, nm, bind, sub))

    def guards_str(gs):
        return "[]guardCall{" + ", ".join(
            "{%d, %d, %d}" % (fn_ix(gn), garg, gp) for gn, garg, gp in gs) + "}"

    fn_lines = []
    for name, _cname, compiled in fn_bodies:
        cls = []
        for cl in compiled:
            if cl[0] == "tail":
                _, pstart, fname, astart, nbinds = cl
                cls.append("{0, %d, nil, %d, %d, %d}"
                           % (pstart, fn_ix(fname), astart, nbinds))
            elif cl[0] == "gtail":
                _, pstart, gs, fname, astart, nbinds = cl
                cls.append("{1, %d, %s, %d, %d, %d}"
                           % (pstart, guards_str(gs), fn_ix(fname), astart, nbinds))
            elif cl[0] == "build":
                _, pstart, bstart, nbinds = cl
                cls.append("{2, %d, nil, -1, %d, %d}" % (pstart, bstart, nbinds))
            else:  # gbuild
                _, pstart, gs, bstart, nbinds = cl
                cls.append("{3, %d, %s, -1, %d, %d}"
                           % (pstart, guards_str(gs), bstart, nbinds))
        fn_lines.append("{%s, []clause{%s}}," % (_go_str(name), ", ".join(cls)))

    code = (GO_RUNTIME.replace("%%PATS%%", "\n".join(pat_lines))
                      .replace("%%BUILDS%%", "\n".join(bld_lines))
                      .replace("%%FUNCS%%", "\n".join(fn_lines))
                      .replace("%%CONSTSUB%%", ", ".join(str(x) for x in g.constants) or "0")
                      .replace("%%ENTRYIDX%%", str(fname_ix[entry]))
                      .replace("%%STYLEDOC%%", "true" if style == "doc" else "false"))
    return _go_input_fill(code, input_mode)


GO_SEWN_RUNTIME = r'''// refal2Go S2b (sewn): runtime mirror of C run_fn emission (fusion).
// Embedded in refal2c.py as GO_SEWN_RUNTIME; clause code by emit_go_sewn.
package main

import (
	"bufio"
	"bytes"
	"fmt"
	"os"
%%GOIMPORTS%%	"time"
)

type Node struct {
	sib, sub, fwd *Node
	name          string
	kind          byte
}

var nMk uint64

// Arena: preallocated node array bumped by index (mirrors the C arena and
// its per-rep reset). Pointers into the slice stay stable because the slice
// never grows after allocation; overflow falls back to heap nodes.
var arena []Node
var arenaI int

func mk(kind byte, name string, sub *Node) *Node {
	nMk++
	if arenaI < len(arena) {
		t := &arena[arenaI]
		arenaI++
		t.sib, t.sub, t.fwd = nil, sub, nil
		t.name = name
		t.kind = kind
		return t
	}
	return &Node{kind: kind, name: name, sub: sub}
}

func shellCopy(x *Node) *Node {
	t := mk(x.kind, x.name, x.sub)
	if x.kind == 'e' {
		t.fwd = x.fwd
	}
	return t
}

func plainOf(t *Node) *Node {
	if t.kind != 'e' {
		return t
	}
	tag := mk('s', t.name, nil)
	tag.sib = t.sub
	inner := mk('b', "", tag)
	inner.sib = t.fwd
	m := mk('b', "", inner)
	m.sib = t.sib
	return m
}

var unbound = &Node{kind: '!'}

const (
	P_END = iota
	P_ATOM
	P_SVAR
	P_EVAR
	P_SEQ
	P_ELEM
)

const (
	B_END = iota
	B_ATOM
	B_SVAR
	B_EVAR
	B_SEQ
	B_CALL
	B_CONST
	B_ELEM
)

type PNode struct {
	typ  int
	name string
	bind int
	sub  int
}

type BNode struct {
	typ  int
	name string
	bind int
	sub  int
}

var pats = []PNode{
%%PATS%%
}

var builds = []BNode{
%%BUILDS%%
}

var constSub = []int{%%CONSTSUB%%}
var consts []*Node

func elemDecode(t *Node) (string, *Node, *Node, bool) {
	if t == nil {
		return "", nil, nil, false
	}
	if t.kind == 'e' {
		return t.name, t.sub, t.fwd, true
	}
	if t.kind != 'b' {
		return "", nil, nil, false
	}
	m := t.sub
	if m == nil || m.kind != 'b' || m.sub == nil || m.sub.kind != 's' {
		return "", nil, nil, false
	}
	return m.sub.name, m.sub.sib, t.sub.sib, true
}

func teq(a, b *Node) bool {
	for a != nil && b != nil {
		if a.kind != b.kind {
			ta, aa, ka, oka := elemDecode(a)
			tb, ab, kb, okb := elemDecode(b)
			if !oka || !okb {
				return false
			}
			if ta != tb || !teq(aa, ab) || !teq(ka, kb) {
				return false
			}
		} else if a.kind == 'e' {
			if a.name != b.name || !teq(a.sub, b.sub) || !teq(a.fwd, b.fwd) {
				return false
			}
		} else {
			if a.name != b.name {
				return false
			}
			if a.kind == 'b' && !teq(a.sub, b.sub) {
				return false
			}
		}
		a = a.sib
		b = b.sib
	}
	return a == b
}

%%TERMBLOCK%%func mlist(i int, v *Node, bs, be []*Node) bool {
	for {
		p := pats[i]
		if p.typ == P_END {
			return v == nil
		}
		if p.typ == P_EVAR {
			if pats[i+1].typ == P_END {
				if be[p.bind] == unbound {
					bs[p.bind] = v
					be[p.bind] = nil
				} else if !teq(bs[p.bind], be[p.bind]) {
					return false
				}
				return true
			}
			end := v
			for {
				if be[p.bind] == unbound {
					bs[p.bind] = v
					be[p.bind] = end
					if mlist(i+1, end, bs, be) {
						return true
					}
					be[p.bind] = unbound
				} else if teq(bs[p.bind], be[p.bind]) && mlist(i+1, end, bs, be) {
					return true
				}
				if end == nil {
					break
				}
				end = end.sib
			}
			return false
		}
		if v == nil {
			return false
		}
		switch p.typ {
		case P_ATOM:
			if v.kind != 's' || v.name != p.name {
				return false
			}
		case P_SVAR:
			%%SVARKIND%%
			if be[p.bind] == unbound {
				bs[p.bind] = v
				be[p.bind] = v.sib
			} else if %%SVARREPEAT%% {
				return false
			}
		case P_ELEM:
			tg, at, kd, ok := elemDecode(v)
			if !ok || tg != p.name {
				return false
			}
			if !mlist(p.bind, at, bs, be) || !mlist(p.sub, kd, bs, be) {
				return false
			}
		default: // P_SEQ
			nx := v.sib
			if v.kind == 'e' {
				v = plainOf(v)
			}
			if v.kind != 'b' || !mlist(p.sub, v.sub, bs, be) {
				return false
			}
			v = nx
			i++
			continue
		}
		v = v.sib
		i++
	}
}

func buildConsts() {
	consts = make([]*Node, len(constSub))
	dbs := []*Node{nil}
	dbe := []*Node{unbound}
	for k := range constSub {
		consts[k] = blist(constSub[k], dbs, dbe, nil)
	}
}

func bnode(i int, bs, be []*Node) *Node {
	b := builds[i]
	switch b.typ {
	case B_ATOM:
		return mk('s', b.name, nil)
	case B_SVAR:
		return bs[b.bind]
	case B_SEQ:
		return mk('b', "", blist(b.sub, bs, be, nil))
	case B_CALL:
		return callFn(b.name, blist(b.sub, bs, be, nil))
	case B_CONST:
		return consts[b.bind]
	case B_ELEM:
		t := mk('e', b.name, blist(b.bind, bs, be, nil))
		t.fwd = blist(b.sub, bs, be, nil)
		return t
	}
	fmt.Fprintf(os.Stderr, "bnode %d\n", b.typ)
	os.Exit(2)
	return nil
}

func blist(i int, bs, be []*Node, tail *Node) *Node {
	var head, prev *Node
	for builds[i].typ != B_END {
		b := builds[i]
		if b.typ == B_EVAR || b.typ == B_CALL {
			var seg, end *Node
			if b.typ == B_EVAR {
				seg = bs[b.bind]
				end = be[b.bind]
			} else {
				seg = callFn(b.name, blist(b.sub, bs, be, nil))
				end = nil
			}
			if seg != nil {
				if end == nil && tail == nil && builds[i+1].typ == B_END {
					// хвостовой срез/вызов последним элементом — шарим
					if prev != nil {
						prev.sib = seg
					} else {
						head = seg
					}
					return head
				}
				var last *Node
				for x := seg; x != end; x = x.sib {
					c := shellCopy(x)
					if last != nil {
						last.sib = c
					} else if prev != nil {
						prev.sib = c
					} else {
						head = c
					}
					last = c
				}
				if last != nil {
					prev = last
				}
			}
		} else {
			var t *Node
			if b.typ == B_CONST || b.typ == B_SVAR {
				t = shellCopy(bnode(i, bs, be))
			} else {
				t = bnode(i, bs, be)
			}
			if prev != nil {
				prev.sib = t
			} else {
				head = t
			}
			prev = t
		}
		i++
	}
	if prev != nil {
		prev.sib = tail
	} else {
		head = tail
	}
	return head
}

// ---------- диспетчер (sewn, зеркало C run_fn) ----------

var fnByName map[string]int

func init() {
	fnByName = map[string]int{%%FNAMES%%}
}

func callFn(fname string, args *Node) *Node {
%%LOXDISPATCH%%	ix, ok := fnByName[fname]
	if !ok {
		fmt.Fprintf(os.Stderr, "нет функции %s\n", fname)
		os.Exit(2)
	}
	return runFn(ix, args)
}

func runFn(f int, a *Node) *Node {
	for {
		switch f {
%%SEWNCASES%%
		default:
			fmt.Fprintf(os.Stderr, "run_fn: bad id %d\n", f)
			os.Exit(2)
		}
%%NEXTFN%%
	}
}


// ---------- XML-парсер/сериализатор (кодировка стенда) ----------

type xmlParser struct {
	b   []byte
	pos int
}

func (p *xmlParser) at(i int) byte {
	if i >= 0 && i < len(p.b) {
		return p.b[i]
	}
	return 0
}

func xmlErr(msg string) {
	fmt.Fprint(os.Stderr, msg)
	os.Exit(1)
}

func (p *xmlParser) skipJunk() {
	for {
		for {
			c := p.at(p.pos)
			if c == ' ' || c == '\n' || c == '\r' || c == '\t' {
				p.pos++
			} else {
				break
			}
		}
		s := p.b[p.pos:]
		if len(s) >= 3 && s[0] == '<' && s[1] == '!' && s[2] == '-' {
			i := bytes.Index(s[3:], []byte("-->"))
			if i < 0 {
				xmlErr("XML: незакрытый комментарий\n")
			}
			p.pos += 3 + i + 3
		} else if len(s) >= 2 && s[0] == '<' && (s[1] == '?' || s[1] == '!') {
			i := bytes.IndexByte(s, '>')
			if i < 0 {
				xmlErr("XML: служебная конструкция\n")
			}
			p.pos += i + 1
		} else {
			break
		}
	}
}

func (p *xmlParser) parseElem() *Node {
	p.skipJunk()
	if p.at(p.pos) != '<' {
		xmlErr("XML: ожидался <\n")
	}
	p.pos++
	nb := p.pos
	for {
		c := p.at(p.pos)
		if c == 0 || c == ' ' || c == '>' || c == '/' || c == '\n' || c == '\r' || c == '\t' {
			break
		}
		p.pos++
	}
	tag := string(p.b[nb:p.pos])

	marker := mk('b', "", mk('s', tag, nil))
	head := mk('b', "", marker)
	tailp := &marker.sib
	atp := &marker.sub.sib
	tailAdd := func(t *Node) { *tailp = t; tailp = &t.sib }
	attrAdd := func(t *Node) { *atp = t; atp = &t.sib }

	for {
		p.skipJunk()
		c := p.at(p.pos)
		if c == '>' || c == '/' {
			break
		}
		ab := p.pos
		for {
			c = p.at(p.pos)
			if c == 0 || c == '=' || c == ' ' || c == '>' {
				break
			}
			p.pos++
		}
		aname := string(p.b[ab:p.pos])
		p.skipJunk()
		if p.at(p.pos) == '=' {
			p.pos++
			p.skipJunk()
			if p.at(p.pos) == '"' {
				p.pos++
				vb := p.pos
				for {
					c = p.at(p.pos)
					if c == 0 || c == '"' {
						break
					}
					p.pos++
				}
				attr := mk('b', "", mk('s', aname, nil))
				attr.sub.sib = mk('s', string(p.b[vb:p.pos]), nil)
				attrAdd(attr)
				p.pos++
			}
		}
	}
	if p.at(p.pos) == '/' {
		p.pos += 2
		return head
	}
	p.pos++
	for {
		p.skipJunk()
		c := p.at(p.pos)
		if c == '<' {
			if p.at(p.pos+1) == '/' {
				p.pos += 2
				for {
					c2 := p.at(p.pos)
					if c2 == 0 || c2 == '>' {
						break
					}
					p.pos++
				}
				p.pos++
				break
			}
			child := p.parseElem()
			tailAdd(child)
		} else if c != 0 {
			b := p.pos
			for {
				c2 := p.at(p.pos)
				if c2 == 0 || c2 == '<' || c2 == ' ' || c2 == '\n' || c2 == '\r' || c2 == '\t' {
					break
				}
				p.pos++
			}
			if p.pos > b {
				tailAdd(mk('s', string(p.b[b:p.pos]), nil))
			}
		} else {
			xmlErr("XML: неожиданный конец\n")
		}
	}
	return head
}

func isElem(t *Node) bool {
	return t != nil && t.kind == 'b' && t.sub != nil && t.sub.kind == 'b' &&
		t.sub.sub != nil && t.sub.sub.kind == 's' && t.sub.sub.sub == nil
}

var outw *bufio.Writer

func serTerm(t *Node) {
	if t.kind == 's' {
		outw.WriteString(t.name)
		return
	}
	if t.kind == 'e' {
		outw.WriteString("<" + t.name)
		for a := t.sub; a != nil; a = a.sib {
			var an, av string
			if a.kind == 'e' {
				an = a.name
				if a.fwd != nil {
					av = a.fwd.name
				}
			} else {
				an = a.sub.name
				if a.sub.sib != nil {
					av = a.sub.sib.name
				}
			}
			outw.WriteString(" " + an + "=\"" + av + "\"")
		}
		if t.fwd == nil {
			outw.WriteString("/>")
			return
		}
		outw.WriteString(">")
		for c := t.fwd; c != nil; c = c.sib {
			serTerm(c)
		}
		outw.WriteString("</" + t.name + ">")
		return
	}
	if isElem(t) {
		marker := t.sub
		outw.WriteString("<" + marker.sub.name)
		for a := marker.sub.sib; a != nil; a = a.sib {
			av := ""
			if a.sub.sib != nil {
				av = a.sub.sib.name
			}
			outw.WriteString(" " + a.sub.name + "=\"" + av + "\"")
		}
		if marker.sib == nil {
			outw.WriteString("/>")
			return
		}
		outw.WriteString(">")
		for c := marker.sib; c != nil; c = c.sib {
			serTerm(c)
		}
		outw.WriteString("</" + marker.sub.name + ">")
		return
	}
	fmt.Fprint(os.Stderr, "сериализация: неизвестный терм\n")
	os.Exit(2)
}

// ---------- main ----------

const entryIdx = %%ENTRYIDX%%
const styleDoc = %%STYLEDOC%%

func atoiGo(s string) int {
	n := 0
	sign := 1
	i := 0
	for i < len(s) && (s[i] == ' ' || s[i] == '\t') {
		i++
	}
	if i < len(s) && (s[i] == '-' || s[i] == '+') {
		if s[i] == '-' {
			sign = -1
		}
		i++
	}
	for i < len(s) && s[i] >= '0' && s[i] <= '9' {
		n = n*10 + int(s[i]-'0')
		i++
	}
	return sign * n
}

func runMain() int {
%%INPUTOPEN%%
	arena = make([]Node, 1<<22)
	buildConsts()

	reps := 1
	if len(args) >= 3 && args[2] == "--bench" {
		reps = 200
		if len(args) >= 4 {
			reps = atoiGo(args[3])
		}
	}

	outw = bufio.NewWriterSize(os.Stdout, 1<<16)
	defer outw.Flush()

	var sum, best float64
	best = 1e30
	for r := 0; r < reps; r++ {
		t0 := time.Now()
		nMk = 0
		arenaI = 0
		buildConsts()
%%INPUTARGS%%
		res := runFn(entryIdx, fargs)
		dt := time.Since(t0).Seconds()
		sum += dt
		if dt < best {
			best = dt
		}
		if r == 0 && reps == 1 {
			for t := res; t != nil; t = t.sib {
				serTerm(t)
			}
		}
	}
	if reps > 1 {
		fmt.Fprintf(os.Stderr, "median~%.1f us  best %.1f us  (n=%d reps)\n",
			sum/float64(reps)*1e6, best*1e6, reps)
	}
	_, hasStats := os.LookupEnv("REFAL2C_STATS")
	if reps > 1 || hasStats {
		fmt.Fprintf(os.Stderr, "nodes=%d gc=%d\n", nMk, 0)
	}
	return 0
}

func main() {
	if rc := runMain(); rc != 0 {
		os.Exit(rc)
	}
}
'''
# ---- refal2Go (S2a spike): sewn-Go без fusion (emit_match_st/emit_build_st порты) ----

def _emit_match_go(g, pstart, fail, depth, anyobj=False):
    """Прямой Go-код сопоставления списка pstart с цепочкой v<depth> (xml-режим)."""
    out, i = [], pstart
    v = "v%d" % depth
    while g.pats[i][0] != "END":
        typ, name, bind, sub = g.pats[i]
        if typ == "ATOM":
            out.append("if %s == nil || %s.kind != 's' || %s.name != pats[%d].name { goto %s }"
                       % (v, v, v, i, fail))
            out.append("%s = %s.sib" % (v, v))
        elif typ == "SVAR":
            if anyobj:
                # --input term/none: s-переменная = любой один объект (атом|скобка)
                out.append("if %s == nil { goto %s }" % (v, fail))
                out.append("if be[%d] == unbound { bs[%d] = %s; be[%d] = %s.sib } "
                           "else if !oeq(bs[%d], %s) { goto %s }"
                           % (bind, bind, v, bind, v, bind, v, fail))
            else:
                out.append("if %s == nil || %s.kind != 's' { goto %s }" % (v, v, fail))
                out.append("if be[%d] == unbound { bs[%d] = %s; be[%d] = %s.sib } "
                           "else if bs[%d].name != %s.name { goto %s }"
                           % (bind, bind, v, bind, v, bind, v, fail))
            out.append("%s = %s.sib" % (v, v))
        elif typ == "EVAR":
            out.append("if be[%d] == unbound { bs[%d] = %s; be[%d] = nil } "
                       "else if !teq(bs[%d], be[%d]) { goto %s }"
                       % (bind, bind, v, bind, bind, bind, fail))
            out.append("%s = nil" % v)
        elif typ == "ELEM":
            wa, wk = "v%da" % depth, "v%db" % depth
            wn = "v%d" % (depth + 1)
            out.append("if %s == nil { goto %s }" % (v, fail))
            out.append("{")
            out.append("var tg%d string" % depth)
            out.append("var %s, %s *Node" % (wa, wk))
            out.append("if %s.kind == 'e' { tg%d = %s.name; %s = %s.sub; %s = %s.fwd } else {"
                       % (v, depth, v, wa, v, wk, v))
            out.append("mk%d := %s.sub" % (depth, v))
            out.append("if %s.kind != 'b' || mk%d == nil || mk%d.kind != 'b' "
                       "|| mk%d.sub == nil || mk%d.sub.kind != 's' { goto %s }"
                       % (v, depth, depth, depth, depth, fail))
            out.append("tg%d = mk%d.sub.name; %s = mk%d.sub.sib; %s = %s.sub.sib }"
                       % (depth, depth, wa, depth, wk, v))
            out.append("if tg%d != pats[%d].name { goto %s }" % (depth, i, fail))
            out.append("{")
            out.append("%s := %s" % (wn, wa))
            out.extend(_emit_match_go(g, bind, fail, depth + 1, anyobj))
            out.append("if %s != nil { goto %s }" % (wn, fail))
            out.append("}")
            out.append("{")
            out.append("%s := %s" % (wn, wk))
            out.extend(_emit_match_go(g, sub, fail, depth + 1, anyobj))
            out.append("if %s != nil { goto %s }" % (wn, fail))
            out.append("}")
            out.append("}")
            out.append("%s = %s.sib" % (v, v))
        elif typ == "SEQ":
            w = "v%d" % (depth + 1)
            sv = "sv%d" % depth
            out.append("if %s == nil { goto %s }" % (v, fail))
            out.append("{")
            out.append("%s := %s.sib" % (sv, v))
            out.append("if %s.kind == 'e' { %s = plainOf(%s) }" % (v, v, v))
            out.append("if %s.kind != 'b' { goto %s }" % (v, fail))
            out.append("{")
            out.append("%s := %s.sub" % (w, v))
            out.extend(_emit_match_go(g, sub, fail, depth + 1, anyobj))
            out.append("if %s != nil { goto %s }" % (w, fail))
            out.append("}")
            out.append("%s = %s" % (v, sv))
            out.append("}")
        i += 1
    out.append("if %s != nil { goto %s }" % (v, fail))
    return out


def _emit_build_go(g, bstart, h, p, depth, known_fns, anyobj=False):
    """Прямой Go-код сборки списка bstart в цепочку (h, p); tail=nil (как в C)."""
    out, i = [], bstart
    while g.builds[i][0] != "END":
        typ, name, bind, sub = g.builds[i]
        is_last = g.builds[i + 1][0] == "END"
        app = "if %s != nil { %s.sib = t } else { %s = t }; %s = t" % (p, p, h, p)
        if typ == "ATOM":
            out.append("{ t := mk('s', builds[%d].name, nil); %s }" % (i, app))
        elif typ == "SVAR":
            if anyobj:
                out.append("{ t := shellCopy(bs[%d]); %s }" % (bind, app))
            else:
                out.append("{ t := mk('s', bs[%d].name, nil); %s }" % (bind, app))
        elif typ == "CONST":
            out.append("{ t := shellCopy(consts[%d]); %s }" % (bind, app))
        elif typ == "ELEM":
            ha, pa = "ha%d" % (depth + 1), "pa%d" % (depth + 1)
            hk, pk = "hk%d" % (depth + 1), "pk%d" % (depth + 1)
            out.append("{")
            out.append("var %s, %s, %s, %s *Node" % (ha, pa, hk, pk))
            out.append("_ = %s; _ = %s" % (pa, pk))
            out.extend(_emit_build_go(g, bind, ha, pa, depth + 1, known_fns, anyobj))
            out.extend(_emit_build_go(g, sub, hk, pk, depth + 1, known_fns, anyobj))
            out.append("t := mk('e', builds[%d].name, %s); t.fwd = %s" % (i, ha, hk))
            out.append(app)
            out.append("}")
        elif typ == "SEQ":
            hn, pn = "h%d" % (depth + 1), "p%d" % (depth + 1)
            out.append("{")
            out.append("var %s, %s *Node" % (hn, pn))
            out.append("_ = %s" % pn)
            out.extend(_emit_build_go(g, sub, hn, pn, depth + 1, known_fns, anyobj))
            out.append('t := mk(\'b\', "", %s)' % hn)
            out.append(app)
            out.append("}")
        elif typ in ("EVAR", "CALL"):
            if typ == "CALL":
                an, ap = "ha%d" % (depth + 1), "pa%d" % (depth + 1)
                if name in known_fns:
                    call = "runFn(%d, %s)" % (known_fns[name], an)
                else:
                    call = "callFn(%s, %s)" % (_go_str(name), an)
                pro = ["{", "var %s, %s *Node" % (an, ap), "_ = %s" % ap]
                pro += _emit_build_go(g, sub, an, ap, depth + 1, known_fns, anyobj)
                segexpr, endexpr = call, "nil"
            else:
                pro = ["{"]
                segexpr, endexpr = "bs[%d]" % bind, "be[%d]" % bind
            if is_last:
                out.extend(pro)
                if typ == "EVAR":
                    out.append("seg := %s; end := %s" % (segexpr, endexpr))
                    out.append("if end == nil { if seg != nil { if %s != nil { %s.sib = seg } "
                               "else { %s = seg } } } else {" % (p, p, h))
                    out.append("var last *Node")
                    out.append("for x := seg; x != end; x = x.sib {")
                    out.append("c := shellCopy(x)")
                    out.append("if last != nil { last.sib = c } else if %s != nil { %s.sib = c } "
                               "else { %s = c }" % (p, p, h))
                    out.append("last = c }")
                    out.append("if last != nil { %s = last } }" % p)
                else:
                    out.append("seg := %s" % segexpr)
                    out.append("if seg != nil { if %s != nil { %s.sib = seg } else { %s = seg } }"
                               % (p, p, h))
                out.append("}")
            else:
                out.extend(pro)
                out.append("{")
                out.append("var seg, end, last *Node")
                out.append("seg = %s; end = %s" % (segexpr, endexpr))
                out.append("for x := seg; x != end; x = x.sib {")
                out.append("c := shellCopy(x)")
                out.append("if last != nil { last.sib = c } else if %s != nil { %s.sib = c } "
                           "else { %s = c }" % (p, p, h))
                out.append("last = c }")
                out.append("if last != nil { %s = last }" % p)
                out.append("}")
                out.append("}")
        i += 1
    return out


def _stitch_clause_go(g, cl, fname, nbinds, fname_ix, lbl, fuse_ctx=None, anyobj=False):
    """Полный «сшитый» блок слога прямым Go-кодом (S2a: без fusion) или None."""
    if not stitchable_pats(g, cl[1]):
        return None
    if cl[0] == "tail":
        pstart, target, bstart = cl[1], cl[2], cl[3]
    else:
        pstart, target, bstart = cl[1], None, cl[2]
    fail = "Lf%d" % lbl
    L = []
    L.append("{")
    L.append("var bs [%d]*Node" % nbinds)
    L.append("var be [%d]*Node" % nbinds)
    L.append("_ = bs")
    L.append("for j := 0; j < %d; j++ { be[j] = unbound }" % nbinds)
    L.append("{")
    L.append("v0 := a")
    L.extend(_emit_match_go(g, pstart, fail, 0, anyobj))
    if fuse_ctx is not None and not anyobj and getattr(g, "fuse", False):
        for _stages in _f_fuse_attempts_go(g, cl, fname_ix, lbl, fuse_ctx):
            L.extend(_f_emit_attempt_go(g, _stages, lbl, fname, fname_ix))
    L.append("{")
    L.append("var h, p *Node")
    L.append("_ = p")
    L.extend(_emit_build_go(g, bstart, "h", "p", 0, fname_ix, anyobj))
    if cl[0] == "build":
        L.append("return h")
    elif target == fname:
        L.append("a = h; continue")
    else:
        if target not in fname_ix:
            return None
        L.append("f = %d; a = h; goto nextFn" % fname_ix[target])
    L.append("}")
    L.append("%s: ;" % fail)
    L.append("}")
    L.append("}")
    return "\n".join(L)


def _generic_clause_go(cl, fname, fname_ix, nbinds, extrns=()):
    """Generic-стиль блок слога (для guard-клауз): mlist/blist, как в C-sewn."""
    if cl[0] in ("tail", "gtail"):
        if cl[0] == "tail":
            _, pstart, tname, astart, _ = cl
            gs = []
        else:
            _, pstart, gs, tname, astart, _ = cl
    else:
        if cl[0] == "build":
            _, pstart, bstart, _ = cl
            gs = []
        else:
            _, pstart, gs, bstart, _ = cl
    L = ["{",
         "var bs [%d]*Node" % nbinds,
         "var be [%d]*Node" % nbinds,
         "_ = bs",
         "for j := 0; j < %d; j++ { be[j] = unbound }" % nbinds]
    opens = 0
    L.append("if mlist(%d, a, bs[:], be[:]) {" % pstart)
    opens += 1
    for i, (gn, garg, gpat) in enumerate(gs):
        if gn in extrns:
            gcall = "callFn(%s, ga%d)" % (_go_str(gn), i)
        elif gn in fname_ix:
            gcall = "runFn(%d, ga%d)" % (fname_ix[gn], i)
        else:
            raise SystemExit("хвостовой вызов неизвестной функции %s" % gn)
        L.append("ga%d := blist(%d, bs[:], be[:], nil)" % (i, garg))
        L.append("gr%d := %s" % (i, gcall))
        L.append("if mlist(%d, gr%d, bs[:], be[:]) {" % (gpat, i))
        opens += 1
    if cl[0] in ("tail", "gtail"):
        if tname == fname:
            L.append("a = blist(%d, bs[:], be[:], nil)" % astart)
            L.append("continue")
        elif tname in extrns:
            L.append("return callFn(%s, blist(%d, bs[:], be[:], nil))" % (_go_str(tname), astart))
        else:
            if tname not in fname_ix:
                raise SystemExit("хвостовой вызов неизвестной функции %s" % tname)
            L.append("na := blist(%d, bs[:], be[:], nil)" % astart)
            L.append("f = %d; a = na; goto nextFn" % fname_ix[tname])
    else:
        L.append("return blist(%d, bs[:], be[:], nil)" % bstart)
    for _ in range(opens):
        L.append("}")
    L.append("}")
    return L


# ---- S2b: fusion stage-форматтеры для Go (порты _f_*; C-версии не трогаем) ----

class _FuseStageGo:
    """Аккумулятор runtime-проверок одного этапа унификации (Go)."""

    def __init__(self, g):
        self.g = g
        self.decls = []            # [(typ, name)] — var-объявления в начале блока
        self.code = []             # строки проверок (Go)

    def newtemp(self, typ="*Node", prefix="fu"):
        self.g.fu_ctr += 1
        nm = "%s%d" % (prefix, self.g.fu_ctr)
        self.decls.append((typ, nm))
        return nm

    def snap(self, expr):
        if re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", expr) or \
                re.fullmatch(r"(bs|be)\[\d+\]", expr):
            return expr
        nv = self.newtemp()
        self.code.append("%s = %s" % (nv, expr))
        return nv


def _f_check_atom_node_go(stage, fail, nodev, pat_i):
    stage.code.append(
        "if %s == nil || %s.kind != 's' || %s.name != pats[%d].name { goto %s }"
        % (nodev, nodev, nodev, pat_i, fail))


def _f_unify_item_vs_node_go(g, pat_i, nodev, env, stage, fail):
    """Паттерн-элемент против существующего узла nodev (Go-проверки)."""
    typ, name, bind, sub = g.pats[pat_i]
    if typ == "ATOM":
        _f_check_atom_node_go(stage, fail, nodev, pat_i)
    elif typ == "SVAR":
        if bind in env:
            raise _AbortFuse
        stage.code.append("if %s == nil || %s.kind != 's' { goto %s }" % (nodev, nodev, fail))
        env[bind] = ("node", nodev)
    elif typ == "SEQ":
        stage.code.append("if %s == nil || %s.kind != 'b' { goto %s }" % (nodev, nodev, fail))
        nv = stage.newtemp()
        stage.code.append("%s = %s.sub" % (nv, nodev))
        _f_unify_seq_go(g, sub, [("seg", nv, "0", True)], env, stage, fail)
    elif typ == "ELEM":
        tg = stage.newtemp("string", "ftg")
        wa = stage.newtemp()
        wk = stage.newtemp()
        mk = stage.newtemp(prefix="fmk")
        stage.code.append("if %s == nil { goto %s }" % (nodev, fail))
        stage.code.append(
            "if %s.kind == 'e' { %s = %s.name; %s = %s.sub; %s = %s.fwd } else {"
            % (nodev, tg, nodev, wa, nodev, wk, nodev))
        stage.code.append("%s = %s.sub" % (mk, nodev))
        stage.code.append(
            "if %s.kind != 'b' || %s == nil || %s.kind != 'b' "
            "|| %s.sub == nil || %s.sub.kind != 's' { goto %s }"
            % (nodev, mk, mk, mk, mk, fail))
        stage.code.append("%s = %s.sub.name; %s = %s.sub.sib; %s = %s.sub.sib }"
                          % (tg, mk, wa, mk, wk, nodev))
        stage.code.append("if %s != pats[%d].name { goto %s }" % (tg, pat_i, fail))
        _f_unify_seq_go(g, bind, [("seg", wa, "0", True)], env, stage, fail)
        _f_unify_seq_go(g, sub, [("seg", wk, "0", True)], env, stage, fail)
    else:
        raise _AbortFuse


def _f_unify_item_vs_item_go(g, pat_i, item, env, stage, fail):
    """Паттерн-элемент против конкретного шаблонного элемента (Go)."""
    typ, name, bind, sub = g.pats[pat_i]
    it = item[0]
    if typ == "SVAR":
        if bind in env:
            raise _AbortFuse
        if it == "atom":
            env[bind] = ("item", item)
        elif it == "const":
            ct = g.builds[g.constants[item[1]]]
            if ct[0] != "ATOM":
                raise _AbortFuseStatic
            env[bind] = ("item", item)
        elif it == "nodeitem":
            env[bind] = ("node", stage.snap(item[1]))
        else:
            raise _AbortFuseStatic
        return
    if typ == "ATOM":
        if it == "atom":
            if item[1] != name:
                raise _AbortFuseStatic
        elif it == "const":
            ct = g.builds[g.constants[item[1]]]
            if not (ct[0] == "ATOM" and ct[1] == name):
                raise _AbortFuseStatic
        elif it == "nodeitem":
            nv = stage.snap(item[1])
            stage.code.append("if %s.name != pats[%d].name { goto %s }" % (nv, pat_i, fail))
        else:
            raise _AbortFuseStatic
        return
    if typ == "SEQ":
        if it == "seq":
            _f_unify_seq_go(g, sub, item[1], env, stage, fail)
        elif it == "nodeitem":
            raise _AbortFuseStatic
        elif it == "atom":
            raise _AbortFuseStatic
        else:
            raise _AbortFuse
        return
    if typ == "ELEM":
        if it == "elem":
            if item[1] != name:
                raise _AbortFuseStatic
            _f_unify_seq_go(g, bind, item[3], env, stage, fail)
            _f_unify_seq_go(g, sub, item[4], env, stage, fail)
        elif it == "nodeitem":
            raise _AbortFuseStatic
        elif it == "atom":
            raise _AbortFuseStatic
        else:
            raise _AbortFuse
        return
    raise _AbortFuse


def _f_unify_seq_go(g, pat_i, pieces, env, stage, fail):
    """Унификация последовательности паттерна с шаблонными кусочками (Go)."""
    pieces = list(pieces)
    while g.pats[pat_i][0] != "END":
        typ, name, bind, sub = g.pats[pat_i]
        cur, pat_i = pat_i, pat_i + 1
        if typ == "EVAR":
            if bind in env:
                raise _AbortFuse
            env[bind] = ("pieces", list(pieces))
            pieces = []
            continue
        if not pieces:
            raise _AbortFuseStatic
        head = pieces[0]
        if head[0] == "seg":
            _, start, end, iszero = head
            nodev = stage.snap(start)
            if iszero:
                stage.code.append("if %s == nil { goto %s }" % (nodev, fail))
            else:
                stage.code.append("if %s == %s { goto %s }" % (nodev, end, fail))
            _f_unify_item_vs_node_go(g, cur, nodev, env, stage, fail)
            nv = stage.newtemp()
            stage.code.append("%s = %s.sib" % (nv, nodev))
            pieces[0] = ("seg", nv, end, iszero)
        else:
            _f_unify_item_vs_item_go(g, cur, head, env, stage, fail)
            pieces.pop(0)
    for p in pieces:
        if p[0] != "seg":
            raise _AbortFuseStatic
        _, start, end, iszero = p
        sv = stage.snap(start)
        if iszero:
            stage.code.append("if %s != nil { goto %s }" % (sv, fail))
        else:
            stage.code.append("if %s != %s { goto %s }" % (sv, end, fail))


def _f_emit_build_pieces_go(g, pieces, h, p, depth):
    """Сборка шаблонных кусочков в цепочку (h, p) — аналог emit_build_go (Go)."""
    out = []
    app = "if %s != nil { %s.sib = t } else { %s = t }; %s = t" % (p, p, h, p)
    for idx, piece in enumerate(pieces):
        is_last = idx == len(pieces) - 1
        t0 = piece[0]
        if t0 == "seg":
            _, start, end, _iszero = piece
            endexpr = "nil" if end == "0" else end
            out.append("{")
            out.append("var seg, end *Node")
            out.append("seg = %s; end = %s" % (start, endexpr))
            if is_last:
                out.append("if end == nil { if seg != nil { if %s != nil { %s.sib = seg } "
                           "else { %s = seg } } } else {" % (p, p, h))
                out.append("var last *Node")
                out.append("for x := seg; x != end; x = x.sib {")
                out.append("c := shellCopy(x)")
                out.append("if last != nil { last.sib = c } else if %s != nil { %s.sib = c } "
                           "else { %s = c }" % (p, p, h))
                out.append("last = c }")
                out.append("if last != nil { %s = last } }" % p)
            else:
                out.append("var last *Node")
                out.append("for x := seg; x != end; x = x.sib {")
                out.append("c := shellCopy(x)")
                out.append("if last != nil { last.sib = c } else if %s != nil { %s.sib = c } "
                           "else { %s = c }" % (p, p, h))
                out.append("last = c }")
                out.append("if last != nil { %s = last }" % p)
            out.append("}")
        elif t0 == "atom":
            out.append("{ t := mk('s', builds[%d].name, nil); %s }" % (piece[2], app))
        elif t0 == "const":
            out.append("{ t := shellCopy(consts[%d]); %s }" % (piece[1], app))
        elif t0 == "nodeitem":
            out.append("{ t := shellCopy(%s); %s }" % (piece[1], app))
        elif t0 == "seq":
            hn, pn = "h%d" % (depth + 1), "p%d" % (depth + 1)
            out.append("{")
            out.append("var %s, %s *Node" % (hn, pn))
            out.append("_ = %s" % pn)
            out.extend(_f_emit_build_pieces_go(g, piece[1], hn, pn, depth + 1))
            out.append('t := mk(\'b\', "", %s)' % hn)
            out.append(app)
            out.append("}")
        elif t0 == "elem":
            ha, pa = "ha%d" % (depth + 1), "pa%d" % (depth + 1)
            hk, pk = "hk%d" % (depth + 1), "pk%d" % (depth + 1)
            out.append("{")
            out.append("var %s, %s, %s, %s *Node" % (ha, pa, hk, pk))
            out.append("_ = %s; _ = %s" % (pa, pk))
            out.extend(_f_emit_build_pieces_go(g, piece[3], ha, pa, depth + 1))
            out.extend(_f_emit_build_pieces_go(g, piece[4], hk, pk, depth + 1))
            out.append("t := mk('e', builds[%d].name, %s); t.fwd = %s" % (piece[2], ha, hk))
            out.append(app)
            out.append("}")
        else:
            raise AssertionError(t0)
    return out


def _f_emit_build_tail_go(g, tmpl, tail, cur_fn, fname_ix):
    """Блок: собрать tmpl в h и исполнить хвост (Go, как в _stitch_clause_go)."""
    kind, target = tail
    L = ["{", "var h, p *Node", "_ = p"]
    L.extend(_f_emit_build_pieces_go(g, tmpl, "h", "p", 0))
    if kind == "build":
        L.append("return h")
    elif target == cur_fn:
        L.append("a = h; continue")
    else:
        L.append("f = %d; a = h; goto nextFn" % fname_ix[target])
    L.append("}")
    return L


def _f_emit_attempt_go(g, stages, lbl, cur_fn, fname_ix):
    """Вложенные stage-блоки (Go): проверки i -> goto Lfu<lbl>_<i> на провале."""
    L = []
    aid = stages[0].get("aid", lbl)
    k = len(stages) - 1
    all_code = "\n".join(ln for st in stages[1:] for ln in st["code"])
    for i in range(1, k + 1):
        L.append("{")
        for typ, nm in stages[i]["decls"]:
            L.append("var %s %s" % (nm, typ))
            L.append("_ = %s" % nm)
        L.extend(stages[i]["code"])
    L.extend(_f_emit_build_tail_go(g, stages[k]["tmpl"], stages[k]["tail"], cur_fn, fname_ix))
    for i in range(k, 0, -1):
        if ("goto Lfu%d_%d" % (aid, i)) in all_code:
            L.append("Lfu%d_%d: ;" % (aid, i))
        L.append("}")
        if i - 1 >= 1:
            L.extend(_f_emit_build_tail_go(g, stages[i - 1]["tmpl"], stages[i - 1]["tail"],
                                           cur_fn, fname_ix))
    return L


def _f_fuse_attempts_go(g, cl, fname_ix, lbl, by_name):
    """Go-версия _f_fuse_attempts: те же решения, Go-строки проверок."""
    out = []
    if not getattr(g, "fuse", False) or cl[0] != "tail":
        return out
    target = cl[2]
    if target not in fname_ix:
        return out
    try:
        tmpl0 = _f_pieces_from_builds(g, cl[3])
    except _AbortFuse:
        return out
    est0 = _f_est(tmpl0)
    for bix, bcl in enumerate(by_name.get(target, [])):
        if bcl is not cl:
            continue        # B4 v1: только самоцикл A->A (петля)
        bp = _f_cl_parts(bcl)
        if bp is None or not stitchable_pats(g, bp[0]):
            continue
        try:
            est_b = _f_est(_f_pieces_from_builds(g, bp[2]))
        except _AbortFuse:
            continue
        g.fu_ctr += 1
        aid = g.fu_ctr
        stages = [{"tmpl": tmpl0, "tail": ("tail", target), "aid": aid}]
        tmpl_cur, est_cur = tmpl0, est0
        bfn, bcl_cur = target, bcl
        for stage_i in range(1, _FUSE_EXTRA + 1):
            bp = _f_cl_parts(bcl_cur)
            if bp is None:
                break
            stage = _FuseStageGo(g)
            env = {}
            _pre_ok = True
            for _ei, _ex in enumerate(by_name.get(target, [])[:bix]):
                _ep = _f_cl_parts(_ex)
                if _ep is None:
                    _pre_ok = False; break
                _est = _FuseStageGo(g)
                _elbl = "Lpre%d_%d_%d" % (aid, stage_i, _ei)
                try:
                    _f_unify_seq_go(g, _ep[0], tmpl_cur, {}, _est, _elbl)
                except _AbortFuseStatic:
                    continue      # ранняя клауза доказуемо не сматчится
                except _AbortFuse:
                    if not _est.code:
                        _pre_ok = False; break
                stage.decls.extend(_est.decls)
                stage.code.extend(_f_hoist_pure(_est.decls, _est.code))
                stage.code.append("goto Lfu%d_%d" % (aid, stage_i))
                if any(("goto %s" % _elbl) in ln for ln in _est.code):
                    stage.code.append("%s: ;" % _elbl)
            if not _pre_ok:
                break
            try:
                _f_unify_seq_go(g, bp[0], tmpl_cur, env, stage,
                                "Lfu%d_%d" % (aid, stage_i))
                composed = _f_pieces_from_builds(g, bp[2], env=env)
            except _AbortFuse:
                break
            if _f_est(composed) >= est_cur + est_b:
                break
            tail = ("build", None) if bcl_cur[0] == "build" else ("tail", bp[1])
            stages.append({"tmpl": composed, "tail": tail,
                           "decls": stage.decls, "code": stage.code})
            tmpl_cur, est_cur = composed, _f_est(composed)
            if bcl_cur[0] != "tail" or bp[1] != bfn:
                break
        if len(stages) > 1:
            out.append(stages)
    return out


def emit_go_sewn(src_name, funcs, entry, style, input_mode="xml"):
    """S2b: sewn Go-программа (прямой код + fusion); term/none — без fusion, как в C."""
    g = Gen()
    g.elem = (input_mode == "xml")
    g.fuse = g.elem and not __import__("os").environ.get("REFAL2C_NOFUSE")
    fn_bodies, _all_names = _compile_clauses(g, funcs)
    fname_ix = {name: i for i, (name, _, _) in enumerate(fn_bodies)}
    by_name = {name: compiled for name, _, compiled in fn_bodies}
    extrns = _GO_EXT_IX if input_mode != "xml" else ()

    pat_lines = []
    for t in g.pats:
        typ, name, bind, sub = t
        nm = _go_str(name) if typ in ("ATOM", "ELEM") else '""'
        pat_lines.append("{P_%s, %s, %d, %d}," % (typ, nm, bind, sub))
    bld_lines = []
    for t in g.builds:
        typ, name, bind, sub = t
        nm = _go_str(name) if typ in ("ATOM", "CALL", "ELEM") else '""'
        bld_lines.append("{B_%s, %s, %d, %d}," % (typ, nm, bind, sub))

    has_foreign = any((cl[0] == "tail" and cl[2] != name and cl[2] in fname_ix) or
                      (cl[0] == "gtail" and cl[3] != name and cl[3] in fname_ix)
                      for name, _, compiled in fn_bodies for cl in compiled)
    cases = []
    lbl = 0
    for idx, (name, _cname, compiled) in enumerate(fn_bodies):
        lines = ["\tcase %d:" % idx, "\tfor {"]
        for cl in compiled:
            nbinds = max(cl[-1], 1)
            if cl[0] in ("tail", "build"):
                st = _stitch_clause_go(g, cl, name, nbinds, fname_ix, lbl, fuse_ctx=by_name, anyobj=(input_mode != "xml"))
                if st is not None:
                    lbl += 1
                    lines.append(st)
                    continue
            lines.extend(_generic_clause_go(cl, name, fname_ix, nbinds, extrns))
        lines.append('\tfmt.Fprintf(os.Stderr, "%s: ни один слог не подошёл\\n", '
                     + _go_str(name) + ')')
        lines.append("\tos.Exit(3)")
        lines.append("\t}")
        cases.append("\n".join(lines))

    fnames = ", ".join("%s: %d" % (_go_str(nm), ix) for nm, ix in fname_ix.items())
    code = (GO_SEWN_RUNTIME.replace("%%PATS%%", "\n".join(pat_lines))
                          .replace("%%BUILDS%%", "\n".join(bld_lines))
                          .replace("%%CONSTSUB%%", ", ".join(str(x) for x in g.constants) or "0")
                          .replace("%%FNAMES%%", fnames)
                          .replace("%%SEWNCASES%%", "\n".join(cases))
                          .replace("%%NEXTFN%%", "\tnextFn: ;" if has_foreign else "")
                          .replace("%%ENTRYIDX%%", str(fname_ix[entry]))
                          .replace("%%STYLEDOC%%", "true" if style == "doc" else "false"))
    return _go_input_fill(code, input_mode)


def collect_atoms(item):
    if item[0] == "atom":
        yield item[1]
    elif item[0] == "seq":
        for it in item[1]:
            yield from collect_atoms(it)
    elif item[0] == "call":
        for it in item[2]:
            yield from collect_atoms(it)


def main():
    args = sys.argv[1:]
    entry, style, generic, input_mode, target = None, "content", False, "xml", "c"
    files = []
    i = 0
    while i < len(args):
        if args[i] == "--entry":
            entry = args[i + 1]; i += 2
        elif args[i] == "--style":
            style = args[i + 1]; i += 2
        elif args[i] == "--input":
            input_mode = args[i + 1]; i += 2
        elif args[i] == "--generic":
            generic = True; i += 1
        elif args[i] == "--target":
            target = args[i + 1]; i += 2
        else:
            files.append(args[i]); i += 1
    if len(files) != 1:
        print(__doc__, file=sys.stderr); sys.exit(1)

    src = open(files[0]).read()
    funcs, entry_decl = parse_file(src)
    if entry is None:
        entry = entry_decl or funcs[0][0]
    known = {f[0] for f in funcs}
    if entry not in known:
        print(f"нет функции {entry}; есть: {sorted(known)}", file=sys.stderr); sys.exit(1)
    if style not in ("doc", "content"):
        print("--style должен быть doc или content", file=sys.stderr); sys.exit(1)
    if input_mode not in ("xml", "none", "term"):
        print("--input должен быть xml, none или term", file=sys.stderr); sys.exit(1)

    if target not in ("c", "cpp", "go"):
        print("--target должен быть c, cpp или go", file=sys.stderr); sys.exit(1)
    if target == "go":
        if generic:
            sys.stdout.write(emit_go(files[0], funcs, entry, style, input_mode))
        else:
            sys.stdout.write(emit_go_sewn(files[0], funcs, entry, style, input_mode))
    else:
        sys.stdout.write(emit_c(files[0], funcs, entry, style, generic, input_mode, target))


if __name__ == "__main__":
    main()
