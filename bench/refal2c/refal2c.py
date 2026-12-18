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
  python3 refal2c.py residual.ref [--entry NAME] [--style doc|content] [--generic] > gen.c
  gcc -O2 -o gen gen.c
  ./gen input.xml [--bench [reps]]        # выход — байт-в-байт XML

«Сшитый» режим (по умолчанию): сопоставление и сборка каждого слога
генерируются прямым C-кодом (без интерпретации дескрипторов); --generic —
прежний дескрипторный путь (для A/B и отладки).
"""
import re
import sys

TOK = re.compile(r"\(|\)|\{|\}|<|>|;|=|,|:|\$[A-Za-z_]+|[es]\.[A-Za-z0-9_]+|"
                 r"[A-Za-z_][A-Za-z0-9_.]*|'[^']*'")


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
        return ("atom", tok[1:-1] if tok.startswith("'") else tok)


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
        self.constants = []          # индексы поддеревьев в builds, построенных один раз

    @staticmethod
    def is_const(item):
        """константа = ни переменных, ни вызовов — строится один раз и шарится"""
        if item[0] == "atom":
            return True
        if item[0] == "seq":
            return all(Gen.is_const(x) for x in item[1])
        return False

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
            i += 1
        return True

    return walk(pstart)


def emit_match_st(g, pstart, fail, depth):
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
        elif typ == "SEQ":
            w = "v%d" % (depth + 1)
            out.append("        if (!%s || %s->kind != 'b') goto %s;" % (v, v, fail))
            out.append("        { T *%s = %s->sub;" % (w, v))
            out.extend("  " + ln for ln in emit_match_st(g, sub, fail, depth + 1))
            out.append("          if (%s) goto %s;" % (w, fail))
            out.append("        }")
            out.append("        %s = %s->sib;" % (v, v))
        i += 1
    out.append("        if (%s) goto %s;" % (v, fail))
    return out


def emit_build_st(g, bstart, h, p, depth, known_fns):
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
            out.append("        { T *t = mk('s', bs[%d]->name, 0);" % bind)
            out.append(app + " }")
        elif typ == "CONST":
            out.append("        { T *x = CONSTS[%d], *t = mk(x->kind, x->name, x->sub);" % bind)
            out.append(app + " }")
        elif typ == "SEQ":
            hn, pn = "h%d" % (depth + 1), "p%d" % (depth + 1)
            out.append("        { T *%s = 0, *%s = 0;" % (hn, pn))
            out.append("          rpush(&%s, 1); rpush(&%s, 1);" % (hn, pn))
            out.extend("  " + ln for ln in emit_build_st(g, sub, hn, pn, depth + 1, known_fns))
            out.append("          rpop(2);")
            out.append("          T *t = mk('b', 0, %s);" % hn)
            out.append(app + " }")
        elif typ in ("EVAR", "CALL"):
            if typ == "CALL":
                an, ap = "ha%d" % (depth + 1), "pa%d" % (depth + 1)
                if name in known_fns:
                    call = "fn_%s(%s)" % (re.sub(r"[^A-Za-z0-9_]", "_", name), an)
                else:
                    call = 'call_fn("%s", %s)' % (name, an)
                pro = ["        { T *%s = 0, *%s = 0;" % (an, ap),
                       "          rpush(&%s, 1); rpush(&%s, 1);" % (an, ap)]
                pro += ["  " + ln for ln in emit_build_st(g, sub, an, ap, depth + 1, known_fns)]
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
                    out.append("              T *c = mk(x->kind, x->name, x->sub);")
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
                out.append("              T *c = mk(x->kind, x->name, x->sub);")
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

typedef struct T T;
struct T { T *sib, *sub, *fwd; const char *name; unsigned char kind; };
static T *arena; static size_t arena_i, arena_n;

static T *mk(unsigned char kind, const char *name, T *sub) {
    if (arena_i >= arena_n) { fprintf(stderr, "arena overflow\n"); exit(2); }
    T *t = &arena[arena_i++];
    t->sib = 0; t->sub = sub; t->fwd = 0; t->name = name; t->kind = kind;
    return t;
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
enum { P_END, P_ATOM, P_SVAR, P_EVAR, P_SEQ };
static PNode PATS[] = {
%(PATS)s
};

static int teq(T *a, T *b) {
    while (a && b) {
        if (a->kind != b->kind || a->name != b->name) return 0;
        if (a->kind == 'b' && !teq(a->sub, b->sub)) return 0;
        a = a->sib; b = b->sib;
    }
    return a == b;
}

static int mlist(int i, T *v, T **bs, T **be) {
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
            if (v->kind != 's') return 0;
            if (be[p.bind] == UNBOUND) { bs[p.bind] = v; be[p.bind] = v->sib; }
            else if (bs[p.bind]->name != v->name) return 0;
        } else { /* P_SEQ */
            if (v->kind != 'b' || !mlist(p.sub, v->sub, bs, be)) return 0;
        }
        v = v->sib; i++;
    }
}

/* ---------- сборщик ---------- */
typedef struct { unsigned char typ; const char *name; short bind, sub; } BNode;
enum { B_END, B_ATOM, B_SVAR, B_EVAR, B_SEQ, B_CALL, B_CONST };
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
                T *c = mk(x->kind, x->name, x->sub);
                if (last) last->sib = c; else if (prev) prev->sib = c; else head = c;
                last = c;
            }
            if (last) prev = last;
        } else {
            T *t;
            if (b.typ == B_CONST || b.typ == B_SVAR) {
                T *x = bnode(i, bs, be);
                t = mk(x->kind, x->name, x->sub);   /* свежая оболочка, sub общий */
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
    /* геометрический рост: gc редок на крупных прогонах; если памяти нет —
       обычная компактификация в арену прежнего размера */
    size_t new_n = arena_n << 1;
    if (new_n < arena_n || new_n > ((size_t)1 << 26)) new_n = arena_n;
    T *na = calloc(new_n, sizeof(T));
    if (!na) { new_n = arena_n; na = calloc(new_n, sizeof(T)); }
    if (!na) { fprintf(stderr, "gc: out of memory\n"); exit(2); }
    arena = na; arena_n = new_n; arena_i = 0;
    T *res = copy_chain(keep);
    for (int r = 0; r < rt; r++)
        for (int j = 0; j < RS[r].n; j++) {
            T *v = RS[r].p[j];
            if (v && v != UNBOUND) RS[r].p[j] = copy_chain(v);
        }
    build_consts();                 /* константы живут в текущей арене */
    free(old);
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
    fprintf(stderr, "BRACKET\n");
    dump_chain(t->sub, ind + 2);
}

static void dump_chain(T *t, int ind) {
    for (; t; t = t->sib) dump_term(t, ind);
}

/* ---------- функции остатка ---------- */
%(FUNCS)s
static T *call_fn(const char *fname, T *args) {
%(DISPATCH)s
    fprintf(stderr, "нет функции %%s\n", fname); exit(2);
}

/* ---------- main ---------- */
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
    if (argc < 2) { fprintf(stderr, "usage: %%s input.xml [--bench [reps]]\n", argv[0]); return 1; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END); long flen = ftell(f); fseek(f, 0, SEEK_SET);
    char *fbuf = malloc((size_t)flen + 1);
    if (fread(fbuf, 1, (size_t)flen, f) != (size_t)flen) return 1;
    fbuf[flen] = 0; fclose(f);

    POOL = malloc(1 << 20); pool_i = 0;
    /* интернируем имена таблиц — дальше сравнения указателей */
    for (size_t i = 0; i < sizeof PATS / sizeof PATS[0]; i++)
        if (PATS[i].name) PATS[i].name = intern(PATS[i].name, strlen(PATS[i].name));
    for (size_t i = 0; i < sizeof BUILDS / sizeof BUILDS[0]; i++)
        if (BUILDS[i].name) BUILDS[i].name = intern(BUILDS[i].name, strlen(BUILDS[i].name));
    arena_n = 1 << 22;                       /* живое сжимает gc в хвостовых точках */
    arena = calloc(arena_n, sizeof(T));
    build_consts();

    int reps = 1;
    if (argc >= 3 && !strcmp(argv[2], "--bench")) reps = argc >= 4 ? atoi(argv[3]) : 200;

    double sum = 0, best = 1e30;
    for (int r = 0; r < reps; r++) {
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        arena_i = 0; build_consts();   /* тёплый повтор: страницы арены не рефолтятся */

        const char *p = fbuf;
        T *root = parse_elem(&p);
        T *args = %(ARGEXPR)s;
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
    return 0;
}
'''


def stitch_clause(g, cl, fname, nbinds, fname_ix, lbl):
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
    L.extend(emit_match_st(g, pstart, fail, 0))
    L.append("        { T *h = 0, *p = 0;")
    L.append("          rpush(&h, 1); rpush(&p, 1);")
    L.extend(emit_build_st(g, bstart, "h", "p", 0, set(fname_ix)))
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


def emit_c(src_name, funcs, entry, style, generic=False):
    g = Gen()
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

    def pnode(t):
        typ, name, bind, sub = t
        return '{ %s, %s, %d, %d }' % (
            "P_" + typ, ('"%s"' % name) if typ == "ATOM" else "0", bind, sub)

    def bnode(t):
        typ, name, bind, sub = t
        return '{ %s, %s, %d, %d }' % (
            "B_" + typ, ('"%s"' % name) if typ in ("ATOM", "CALL") else "0", bind, sub)

    # ---- трамплин: все функции остатка — в одном диспетчере run_fn -------
    # Хвостовые вызовы становятся goto-переходами между case-блоками (кадры
    # C-стека не растут); непосредственные вызовы идут через call_fn как раньше
    # (их глубина ограничена глубиной вложенности конструкций rhs).
    fname_ix = {name: i for i, (name, _, _) in enumerate(fn_bodies)}
    funcs_c = []
    lbl_n = [0]
    protos = "\n".join("static T *%s(T *a);" % cname for _, cname, _ in fn_bodies)
    cases = []
    has_foreign = any((cl[0] == "tail" and cl[2] != name) or
                      (cl[0] == "gtail" and cl[3] != name)
                      for name, _, compiled in fn_bodies for cl in compiled)
    for name, cname, compiled in fn_bodies:
        lines = ["    case FN_%s: { /* %s */" % (cname[3:], name), "      for (;;) {"]
        for cl in compiled:
            nbinds = max(cl[-1], 1)
            if not generic and cl[0] in ("tail", "build"):
                st = stitch_clause(g, cl, name, nbinds, fname_ix, lbl_n[0])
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
                else:                  # чужой хвост — goto-хоп в диспетчере + GC
                    if fname not in fname_ix:
                        raise ValueError(f"хвостовой вызов неизвестной функции {fname}")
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
        dispatch.append('    if (!strcmp(fname, "%s")) return %s(args);' % (name, cname))

    argexpr = "root->sub->sib" if style == "content" else "({ root->sib = 0; root; })"

    code = C_RUNTIME % {
        "PATS": ",\n".join("    " + pnode(t) for t in g.pats),
        "BUILDS": ",\n".join("    " + bnode(t) for t in g.builds),
        "FUNCS": protos + "\n" + "\n".join(funcs_c),
        "DISPATCH": "\n".join(dispatch),
        "ENTRY": re.sub(r"[^A-Za-z0-9_]", "_", entry),
        "STYLE": style,
        "ARGEXPR": argexpr,
        "SOURCE": src_name,
        "NCONSTS": str(max(len(g.constants), 1)),
        "NCONSTACT": str(len(g.constants)),
        "CONSTSUB": ", ".join(str(x) for x in g.constants) or "0",
    }
    return code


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
    entry, style, generic = None, "content", False
    files = []
    i = 0
    while i < len(args):
        if args[i] == "--entry":
            entry = args[i + 1]; i += 2
        elif args[i] == "--style":
            style = args[i + 1]; i += 2
        elif args[i] == "--generic":
            generic = True; i += 1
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

    sys.stdout.write(emit_c(files[0], funcs, entry, style, generic))


if __name__ == "__main__":
    main()
