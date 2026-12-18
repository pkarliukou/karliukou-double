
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
    { P_SEQ, 0, -1, 7 },
    { P_SEQ, 0, -1, 13 },
    { P_SEQ, 0, -1, 18 },
    { P_SEQ, 0, -1, 23 },
    { P_SEQ, 0, -1, 28 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 10 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 16 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "State", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 21 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 26 },
    { P_SVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Symbol", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 31 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 37 },
    { P_SEQ, 0, -1, 57 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 40 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 45 },
    { P_SEQ, 0, -1, 47 },
    { P_SEQ, 0, -1, 52 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 50 },
    { P_ATOM, "Q", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 55 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 60 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 66 },
    { P_SEQ, 0, -1, 86 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 69 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 74 },
    { P_SEQ, 0, -1, 76 },
    { P_SEQ, 0, -1, 81 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 79 },
    { P_ATOM, "B", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 84 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 89 },
    { P_SEQ, 0, -1, 91 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 94 },
    { P_SVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 100 },
    { P_SEQ, 0, -1, 120 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 103 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 108 },
    { P_SEQ, 0, -1, 110 },
    { P_SEQ, 0, -1, 115 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 113 },
    { P_ATOM, "B", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 118 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 125 },
    { P_SEQ, 0, -1, 127 },
    { P_SEQ, 0, -1, 132 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 130 },
    { P_SVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 135 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 141 },
    { P_SEQ, 0, -1, 149 },
    { P_ATOM, "B", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 144 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 147 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 151 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 154 },
    { P_SEQ, 0, -1, 156 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 159 },
    { P_SVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 165 },
    { P_SEQ, 0, -1, 173 },
    { P_ATOM, "B", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 168 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 171 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 176 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 181 },
    { P_SEQ, 0, -1, 183 },
    { P_SEQ, 0, -1, 188 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 186 },
    { P_SVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 191 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 197 },
    { P_SEQ, 0, -1, 205 },
    { P_ATOM, "Q", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 200 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 203 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 207 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 210 },
    { P_SEQ, 0, -1, 212 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 215 },
    { P_SVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 221 },
    { P_SEQ, 0, -1, 229 },
    { P_ATOM, "Q", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 224 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 227 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 232 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 237 },
    { P_SEQ, 0, -1, 239 },
    { P_SEQ, 0, -1, 244 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 242 },
    { P_SVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 247 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 253 },
    { P_SEQ, 0, -1, 255 },
    { P_ATOM, "P", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 }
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
    { B_SEQ, 0, -1, 4 },
    { B_SEQ, 0, -1, 6 },
    { B_SVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 11 },
    { B_SEQ, 0, -1, 22 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 13 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 1, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 16 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 3, -1 },
    { B_CONST, 0, 7, -1 },
    { B_SEQ, 0, -1, 45 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 26 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 5, -1 },
    { B_CONST, 0, 6, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Cell", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 35 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Q", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 32 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 9, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 8, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 48 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 58 },
    { B_CONST, 0, 24, -1 },
    { B_SVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 60 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 11, -1 },
    { B_CONST, 0, 15, -1 },
    { B_SEQ, 0, -1, 83 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 10, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 64 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 13, -1 },
    { B_CONST, 0, 14, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 12, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Cell", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 73 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Q", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 70 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 17, -1 },
    { B_CONST, 0, 21, -1 },
    { B_SEQ, 0, -1, 106 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 16, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 87 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 19, -1 },
    { B_CONST, 0, 20, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 18, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Cell", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 96 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Q", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 93 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 23, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 22, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 109 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 115 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 122 },
    { B_SEQ, 0, -1, 179 },
    { B_SVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 124 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 26, -1 },
    { B_CONST, 0, 30, -1 },
    { B_SEQ, 0, -1, 147 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 25, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 128 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 28, -1 },
    { B_CONST, 0, 29, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 27, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Cell", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 137 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Q", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 134 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 32, -1 },
    { B_CONST, 0, 36, -1 },
    { B_SEQ, 0, -1, 170 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 31, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 151 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 34, -1 },
    { B_CONST, 0, 35, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 33, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Cell", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 160 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Q", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 157 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 38, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 37, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 173 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 181 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 40, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 39, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 184 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 192 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 42, -1 },
    { B_SEQ, 0, -1, 203 },
    { B_SEQ, 0, -1, 244 },
    { B_CONST, 0, 57, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 41, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "tm", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 197 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 44, -1 },
    { B_SEQ, 0, -1, 212 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 43, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 206 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 46, -1 },
    { B_CONST, 0, 50, -1 },
    { B_SEQ, 0, -1, 235 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 45, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 216 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 48, -1 },
    { B_CONST, 0, 49, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 47, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Cell", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 225 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "B", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 222 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 52, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 51, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 238 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 54, -1 },
    { B_SVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 53, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 247 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 56, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 55, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 255 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 253 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 265 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 59, -1 },
    { B_SEQ, 0, -1, 276 },
    { B_SEQ, 0, -1, 317 },
    { B_SEQ, 0, -1, 326 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 58, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "tm", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 270 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 61, -1 },
    { B_SEQ, 0, -1, 285 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 60, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 279 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 63, -1 },
    { B_CONST, 0, 67, -1 },
    { B_SEQ, 0, -1, 308 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 62, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 289 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 65, -1 },
    { B_CONST, 0, 66, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 64, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Cell", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 298 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "B", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 295 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 69, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 68, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 311 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 71, -1 },
    { B_SVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 70, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 320 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 73, -1 },
    { B_SEQ, 0, -1, 335 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 72, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 329 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 75, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 74, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 338 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 348 },
    { B_CONST, 0, 84, -1 },
    { B_SVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 350 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 77, -1 },
    { B_CONST, 0, 81, -1 },
    { B_SEQ, 0, -1, 373 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 76, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 354 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 79, -1 },
    { B_CONST, 0, 80, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 78, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Cell", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 363 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Q", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 360 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 83, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 82, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 376 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 382 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 389 },
    { B_SEQ, 0, -1, 423 },
    { B_SVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 391 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 86, -1 },
    { B_CONST, 0, 90, -1 },
    { B_SEQ, 0, -1, 414 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 85, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 395 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 88, -1 },
    { B_CONST, 0, 89, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 87, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Cell", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 404 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Q", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 401 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 92, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 91, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 417 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 425 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 94, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 93, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 428 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 437 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 }
};

static T *CONSTS[95];
static const short CONST_SUB[95] = { 18, 20, 28, 30, 37, 39, 41, 43, 50, 52, 66, 68, 75, 77, 79, 81, 89, 91, 98, 100, 102, 104, 111, 113, 116, 130, 132, 139, 141, 143, 145, 153, 155, 162, 164, 166, 168, 175, 177, 186, 188, 199, 201, 208, 210, 218, 220, 227, 229, 231, 233, 240, 242, 249, 251, 257, 259, 261, 272, 274, 281, 283, 291, 293, 300, 302, 304, 306, 313, 315, 322, 324, 331, 333, 340, 342, 356, 358, 365, 367, 369, 371, 378, 380, 383, 397, 399, 406, 408, 410, 412, 419, 421, 430, 432 };
static void build_consts(void) {
    T *dbs[1] = {0}, *dbe[1]; dbe[0] = UNBOUND;
    for (int k = 0; k < 95; k++) CONSTS[k] = blist(CONST_SUB[k], dbs, dbe, 0);
}

static T *bnode(int i, T **bs, T **be) {
    BNode b = BUILDS[i];
    switch (b.typ) {
    case B_ATOM: return mk('s', b.name, 0);
    case B_SVAR: return bs[b.bind];
    case B_SEQ:  return mk('b', 0, blist(b.sub, bs, be, 0));
    case B_CONST: return CONSTS[b.bind];
    default: fprintf(stderr, "bnode %d\n", b.typ); exit(2);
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
        printf("<%s", marker->sub->name);
        for (T *a = marker->sub->sib; a; a = a->sib)   /* атрибуты (X v) */
            printf(" %s=\"%s\"", a->sub->name,
                   a->sub->sib ? a->sub->sib->name : "");
        if (!marker->sib) { printf("/>"); return; }
        printf(">");
        for (T *c = marker->sib; c; c = c->sib) ser_term(c);
        printf("</%s>", marker->sub->name);
        return;
    }
    fprintf(stderr, "сериализация: неизвестный терм\n"); exit(2);
}

static void dump_chain(T *t, int ind);

static void dump_term(T *t, int ind) {
    for (int k = 0; k < ind; k++) fputc(' ', stderr);
    if (t->kind == 's') { fprintf(stderr, "SYM %s\n", t->name); return; }
    fprintf(stderr, "BRACKET\n");
    dump_chain(t->sub, ind + 2);
}

static void dump_chain(T *t, int ind) {
    for (; t; t = t->sib) dump_term(t, ind);
}

/* ---------- функции остатка ---------- */
static T *fn_Gmst1(T *a);
static T *fn_F69(T *a);
static T *fn_F16(T *a);
enum {
    FN_Gmst1 = 0,
    FN_F69 = 1,
    FN_F16 = 2
};
static T *run_fn(int f, T *a) {
  for (;;) {
    switch (f) {
    case FN_Gmst1: { /* Gmst1 */
      for (;;) {
    {
      T *bs[7] = {0}, *be[7];
      for (int j = 0; j < 7; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 7); rpush(be, 7);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf0;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf0;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[10].name) goto Lf0;
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf0;
            v2 = 0;
            if (v2) goto Lf0;
            if (v2) goto Lf0;
          }
          v1 = v1->sib;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf0;
          v1 = 0;
          if (v1) goto Lf0;
          if (v1) goto Lf0;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf0;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf0;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[16].name) goto Lf0;
            v2 = v2->sib;
            if (v2) goto Lf0;
            if (v2) goto Lf0;
          }
          v1 = v1->sib;
          if (be[2] == UNBOUND) { bs[2] = v1; be[2] = 0; }
          else if (!teq(bs[2], be[2])) goto Lf0;
          v1 = 0;
          if (v1) goto Lf0;
          if (v1) goto Lf0;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf0;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf0;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[21].name) goto Lf0;
            v2 = v2->sib;
            if (v2) goto Lf0;
            if (v2) goto Lf0;
          }
          v1 = v1->sib;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf0;
          v1 = 0;
          if (v1) goto Lf0;
          if (v1) goto Lf0;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf0;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf0;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[26].name) goto Lf0;
            v2 = v2->sib;
            if (v2) goto Lf0;
            if (v2) goto Lf0;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 's') goto Lf0;
          if (be[4] == UNBOUND) { bs[4] = v1; be[4] = v1->sib; }
          else if (bs[4]->name != v1->name) goto Lf0;
          v1 = v1->sib;
          if (v1) goto Lf0;
          if (v1) goto Lf0;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf0;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf0;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[31].name) goto Lf0;
            v2 = v2->sib;
            if (v2) goto Lf0;
            if (v2) goto Lf0;
          }
          v1 = v1->sib;
          if (be[5] == UNBOUND) { bs[5] = v1; be[5] = 0; }
          else if (!teq(bs[5], be[5])) goto Lf0;
          v1 = 0;
          if (v1) goto Lf0;
          if (v1) goto Lf0;
        }
        v0 = v0->sib;
        if (be[6] == UNBOUND) { bs[6] = v0; be[6] = 0; }
        else if (!teq(bs[6], be[6])) goto Lf0;
        v0 = 0;
        if (v0) goto Lf0;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          {
            T *seg = bs[3], *end = be[3];
            if (end == 0) { if (seg) { if (p1) p1->sib = seg; else h1 = seg; } }
            else { T *last = 0;
              for (T *x = seg; x != end; x = x->sib) {
                T *c = mk(x->kind, x->name, x->sub);
                if (last) last->sib = c; else if (p1) p1->sib = c; else h1 = c;
                last = c; }
              if (last) p1 = last; }
          }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          {
            T *seg = bs[5], *end = be[5];
            if (end == 0) { if (seg) { if (p1) p1->sib = seg; else h1 = seg; } }
            else { T *last = 0;
              for (T *x = seg; x != end; x = x->sib) {
                T *c = mk(x->kind, x->name, x->sub);
                if (last) last->sib = c; else if (p1) p1->sib = c; else h1 = c;
                last = c; }
              if (last) p1 = last; }
          }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *t = mk('s', bs[4]->name, 0);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          f = FN_F16; a = h; goto next_fn;
        }
        Lf0: ;
      }
      rpop(3);
    }
    fprintf(stderr, "Gmst1: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_F69: { /* F69 */
      for (;;) {
    {
      T *bs[5] = {0}, *be[5];
      for (int j = 0; j < 5; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 5); rpush(be, 5);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf1;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf1;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf1;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[45].name) goto Lf1;
              v3 = v3->sib;
              if (v3) goto Lf1;
              if (v3) goto Lf1;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf1;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf1;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[50].name) goto Lf1;
                v4 = v4->sib;
                if (v4) goto Lf1;
                if (v4) goto Lf1;
              }
              v3 = v3->sib;
              if (!v3 || v3->kind != 's' || v3->name != PATS[48].name) goto Lf1;
              v3 = v3->sib;
              if (v3) goto Lf1;
              if (v3) goto Lf1;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf1;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf1;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[55].name) goto Lf1;
                v4 = v4->sib;
                if (v4) goto Lf1;
                if (v4) goto Lf1;
              }
              v3 = v3->sib;
              if (be[0] == UNBOUND) { bs[0] = v3; be[0] = 0; }
              else if (!teq(bs[0], be[0])) goto Lf1;
              v3 = 0;
              if (v3) goto Lf1;
              if (v3) goto Lf1;
            }
            v2 = v2->sib;
            if (be[1] == UNBOUND) { bs[1] = v2; be[1] = 0; }
            else if (!teq(bs[1], be[1])) goto Lf1;
            v2 = 0;
            if (v2) goto Lf1;
            if (v2) goto Lf1;
          }
          v1 = v1->sib;
          if (be[2] == UNBOUND) { bs[2] = v1; be[2] = 0; }
          else if (!teq(bs[2], be[2])) goto Lf1;
          v1 = 0;
          if (v1) goto Lf1;
          if (v1) goto Lf1;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf1;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf1;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[60].name) goto Lf1;
            v2 = v2->sib;
            if (v2) goto Lf1;
            if (v2) goto Lf1;
          }
          v1 = v1->sib;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf1;
          v1 = 0;
          if (v1) goto Lf1;
          if (v1) goto Lf1;
        }
        v0 = v0->sib;
        if (be[4] == UNBOUND) { bs[4] = v0; be[4] = 0; }
        else if (!teq(bs[4], be[4])) goto Lf1;
        v0 = 0;
        if (v0) goto Lf1;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[1], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            {
              T *seg = bs[0], *end = be[0];
              if (end == 0) { if (seg) { if (p2) p2->sib = seg; else h2 = seg; } }
              else { T *last = 0;
                for (T *x = seg; x != end; x = x->sib) {
                  T *c = mk(x->kind, x->name, x->sub);
                  if (last) last->sib = c; else if (p2) p2->sib = c; else h2 = c;
                  last = c; }
                if (last) p2 = last; }
            }
            rpop(2);
            T *t = mk('b', 0, h2);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[3], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *x = CONSTS[7], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[9], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            {
              T *seg = bs[3], *end = be[3];
              if (end == 0) { if (seg) { if (p2) p2->sib = seg; else h2 = seg; } }
              else { T *last = 0;
                for (T *x = seg; x != end; x = x->sib) {
                  T *c = mk(x->kind, x->name, x->sub);
                  if (last) last->sib = c; else if (p2) p2->sib = c; else h2 = c;
                  last = c; }
                if (last) p2 = last; }
            }
            rpop(2);
            T *t = mk('b', 0, h2);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          a = h; continue;
        }
        Lf1: ;
      }
      rpop(3);
    }
    {
      T *bs[5] = {0}, *be[5];
      for (int j = 0; j < 5; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 5); rpush(be, 5);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf2;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf2;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf2;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[74].name) goto Lf2;
              v3 = v3->sib;
              if (v3) goto Lf2;
              if (v3) goto Lf2;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf2;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf2;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[79].name) goto Lf2;
                v4 = v4->sib;
                if (v4) goto Lf2;
                if (v4) goto Lf2;
              }
              v3 = v3->sib;
              if (!v3 || v3->kind != 's' || v3->name != PATS[77].name) goto Lf2;
              v3 = v3->sib;
              if (v3) goto Lf2;
              if (v3) goto Lf2;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf2;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf2;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[84].name) goto Lf2;
                v4 = v4->sib;
                if (v4) goto Lf2;
                if (v4) goto Lf2;
              }
              v3 = v3->sib;
              if (be[0] == UNBOUND) { bs[0] = v3; be[0] = 0; }
              else if (!teq(bs[0], be[0])) goto Lf2;
              v3 = 0;
              if (v3) goto Lf2;
              if (v3) goto Lf2;
            }
            v2 = v2->sib;
            if (be[1] == UNBOUND) { bs[1] = v2; be[1] = 0; }
            else if (!teq(bs[1], be[1])) goto Lf2;
            v2 = 0;
            if (v2) goto Lf2;
            if (v2) goto Lf2;
          }
          v1 = v1->sib;
          if (be[2] == UNBOUND) { bs[2] = v1; be[2] = 0; }
          else if (!teq(bs[2], be[2])) goto Lf2;
          v1 = 0;
          if (v1) goto Lf2;
          if (v1) goto Lf2;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf2;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf2;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[89].name) goto Lf2;
            v2 = v2->sib;
            if (v2) goto Lf2;
            if (v2) goto Lf2;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf2;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf2;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[94].name) goto Lf2;
              v3 = v3->sib;
              if (v3) goto Lf2;
              if (v3) goto Lf2;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 's') goto Lf2;
            if (be[3] == UNBOUND) { bs[3] = v2; be[3] = v2->sib; }
            else if (bs[3]->name != v2->name) goto Lf2;
            v2 = v2->sib;
            if (v2) goto Lf2;
            if (v2) goto Lf2;
          }
          v1 = v1->sib;
          if (v1) goto Lf2;
          if (v1) goto Lf2;
        }
        v0 = v0->sib;
        if (be[4] == UNBOUND) { bs[4] = v0; be[4] = 0; }
        else if (!teq(bs[4], be[4])) goto Lf2;
        v0 = 0;
        if (v0) goto Lf2;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[11], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *x = CONSTS[15], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[17], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *x = CONSTS[21], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[23], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[0], *end = be[0];
                  if (end == 0) { if (seg) { if (p4) p4->sib = seg; else h4 = seg; } }
                  else { T *last = 0;
                    for (T *x = seg; x != end; x = x->sib) {
                      T *c = mk(x->kind, x->name, x->sub);
                      if (last) last->sib = c; else if (p4) p4->sib = c; else h4 = c;
                      last = c; }
                    if (last) p4 = last; }
                }
                rpop(2);
                T *t = mk('b', 0, h4);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              rpop(2);
              T *t = mk('b', 0, h3);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            rpop(2);
            T *t = mk('b', 0, h2);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *x = CONSTS[24], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *t = mk('s', bs[3]->name, 0);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          f = FN_F16; a = h; goto next_fn;
        }
        Lf2: ;
      }
      rpop(3);
    }
    {
      T *bs[7] = {0}, *be[7];
      for (int j = 0; j < 7; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 7); rpush(be, 7);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf3;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf3;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf3;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[108].name) goto Lf3;
              v3 = v3->sib;
              if (v3) goto Lf3;
              if (v3) goto Lf3;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf3;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf3;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[113].name) goto Lf3;
                v4 = v4->sib;
                if (v4) goto Lf3;
                if (v4) goto Lf3;
              }
              v3 = v3->sib;
              if (!v3 || v3->kind != 's' || v3->name != PATS[111].name) goto Lf3;
              v3 = v3->sib;
              if (v3) goto Lf3;
              if (v3) goto Lf3;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf3;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf3;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[118].name) goto Lf3;
                v4 = v4->sib;
                if (v4) goto Lf3;
                if (v4) goto Lf3;
              }
              v3 = v3->sib;
              if (be[0] == UNBOUND) { bs[0] = v3; be[0] = 0; }
              else if (!teq(bs[0], be[0])) goto Lf3;
              v3 = 0;
              if (v3) goto Lf3;
              if (v3) goto Lf3;
            }
            v2 = v2->sib;
            if (be[1] == UNBOUND) { bs[1] = v2; be[1] = 0; }
            else if (!teq(bs[1], be[1])) goto Lf3;
            v2 = 0;
            if (v2) goto Lf3;
            if (v2) goto Lf3;
          }
          v1 = v1->sib;
          if (be[2] == UNBOUND) { bs[2] = v1; be[2] = 0; }
          else if (!teq(bs[2], be[2])) goto Lf3;
          v1 = 0;
          if (v1) goto Lf3;
          if (v1) goto Lf3;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf3;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf3;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[125].name) goto Lf3;
            v2 = v2->sib;
            if (v2) goto Lf3;
            if (v2) goto Lf3;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf3;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf3;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[130].name) goto Lf3;
              v3 = v3->sib;
              if (v3) goto Lf3;
              if (v3) goto Lf3;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 's') goto Lf3;
            if (be[3] == UNBOUND) { bs[3] = v2; be[3] = v2->sib; }
            else if (bs[3]->name != v2->name) goto Lf3;
            v2 = v2->sib;
            if (v2) goto Lf3;
            if (v2) goto Lf3;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf3;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf3;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[135].name) goto Lf3;
              v3 = v3->sib;
              if (v3) goto Lf3;
              if (v3) goto Lf3;
            }
            v2 = v2->sib;
            if (be[4] == UNBOUND) { bs[4] = v2; be[4] = 0; }
            else if (!teq(bs[4], be[4])) goto Lf3;
            v2 = 0;
            if (v2) goto Lf3;
            if (v2) goto Lf3;
          }
          v1 = v1->sib;
          if (be[5] == UNBOUND) { bs[5] = v1; be[5] = 0; }
          else if (!teq(bs[5], be[5])) goto Lf3;
          v1 = 0;
          if (v1) goto Lf3;
          if (v1) goto Lf3;
        }
        v0 = v0->sib;
        if (be[6] == UNBOUND) { bs[6] = v0; be[6] = 0; }
        else if (!teq(bs[6], be[6])) goto Lf3;
        v0 = 0;
        if (v0) goto Lf3;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[26], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *x = CONSTS[30], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[32], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *x = CONSTS[36], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[38], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[0], *end = be[0];
                  if (end == 0) { if (seg) { if (p4) p4->sib = seg; else h4 = seg; } }
                  else { T *last = 0;
                    for (T *x = seg; x != end; x = x->sib) {
                      T *c = mk(x->kind, x->name, x->sub);
                      if (last) last->sib = c; else if (p4) p4->sib = c; else h4 = c;
                      last = c; }
                    if (last) p4 = last; }
                }
                rpop(2);
                T *t = mk('b', 0, h4);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              rpop(2);
              T *t = mk('b', 0, h3);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            rpop(2);
            T *t = mk('b', 0, h2);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[40], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            {
              T *seg = bs[4], *end = be[4];
              if (end == 0) { if (seg) { if (p2) p2->sib = seg; else h2 = seg; } }
              else { T *last = 0;
                for (T *x = seg; x != end; x = x->sib) {
                  T *c = mk(x->kind, x->name, x->sub);
                  if (last) last->sib = c; else if (p2) p2->sib = c; else h2 = c;
                  last = c; }
                if (last) p2 = last; }
            }
            rpop(2);
            T *t = mk('b', 0, h2);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *t = mk('s', bs[3]->name, 0);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          f = FN_F16; a = h; goto next_fn;
        }
        Lf3: ;
      }
      rpop(3);
    }
    fprintf(stderr, "F69: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_F16: { /* F16 */
      for (;;) {
    {
      T *bs[3] = {0}, *be[3];
      for (int j = 0; j < 3; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 3); rpush(be, 3);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf4;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf4;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf4;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[147].name) goto Lf4;
              v3 = v3->sib;
              if (v3) goto Lf4;
              if (v3) goto Lf4;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf4;
            v2 = 0;
            if (v2) goto Lf4;
            if (v2) goto Lf4;
          }
          v1 = v1->sib;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf4;
          v1 = 0;
          if (v1) goto Lf4;
          if (v1) goto Lf4;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf4;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf4;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf4;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[154].name) goto Lf4;
              v3 = v3->sib;
              if (v3) goto Lf4;
              if (v3) goto Lf4;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf4;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf4;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[159].name) goto Lf4;
                v4 = v4->sib;
                if (v4) goto Lf4;
                if (v4) goto Lf4;
              }
              v3 = v3->sib;
              if (!v3 || v3->kind != 's') goto Lf4;
              if (be[2] == UNBOUND) { bs[2] = v3; be[2] = v3->sib; }
              else if (bs[2]->name != v3->name) goto Lf4;
              v3 = v3->sib;
              if (v3) goto Lf4;
              if (v3) goto Lf4;
            }
            v2 = v2->sib;
            if (v2) goto Lf4;
            if (v2) goto Lf4;
          }
          v1 = v1->sib;
          if (v1) goto Lf4;
          if (v1) goto Lf4;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[139].name) goto Lf4;
        v0 = v0->sib;
        if (v0) goto Lf4;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[42], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[44], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[46], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *x = CONSTS[50], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[52], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[0], *end = be[0];
                  if (end == 0) { if (seg) { if (p4) p4->sib = seg; else h4 = seg; } }
                  else { T *last = 0;
                    for (T *x = seg; x != end; x = x->sib) {
                      T *c = mk(x->kind, x->name, x->sub);
                      if (last) last->sib = c; else if (p4) p4->sib = c; else h4 = c;
                      last = c; }
                    if (last) p4 = last; }
                }
                rpop(2);
                T *t = mk('b', 0, h4);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              rpop(2);
              T *t = mk('b', 0, h3);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            rpop(2);
            T *t = mk('b', 0, h2);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[54], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *t = mk('s', bs[2]->name, 0);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            rpop(2);
            T *t = mk('b', 0, h2);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *x = CONSTS[57], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          return h;
        }
        Lf4: ;
      }
      rpop(3);
    }
    {
      T *bs[6] = {0}, *be[6];
      for (int j = 0; j < 6; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 6); rpush(be, 6);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf5;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf5;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf5;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[171].name) goto Lf5;
              v3 = v3->sib;
              if (v3) goto Lf5;
              if (v3) goto Lf5;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf5;
            v2 = 0;
            if (v2) goto Lf5;
            if (v2) goto Lf5;
          }
          v1 = v1->sib;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf5;
          v1 = 0;
          if (v1) goto Lf5;
          if (v1) goto Lf5;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf5;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf5;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf5;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[181].name) goto Lf5;
              v3 = v3->sib;
              if (v3) goto Lf5;
              if (v3) goto Lf5;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf5;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf5;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[186].name) goto Lf5;
                v4 = v4->sib;
                if (v4) goto Lf5;
                if (v4) goto Lf5;
              }
              v3 = v3->sib;
              if (!v3 || v3->kind != 's') goto Lf5;
              if (be[2] == UNBOUND) { bs[2] = v3; be[2] = v3->sib; }
              else if (bs[2]->name != v3->name) goto Lf5;
              v3 = v3->sib;
              if (v3) goto Lf5;
              if (v3) goto Lf5;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf5;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf5;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[191].name) goto Lf5;
                v4 = v4->sib;
                if (v4) goto Lf5;
                if (v4) goto Lf5;
              }
              v3 = v3->sib;
              if (be[3] == UNBOUND) { bs[3] = v3; be[3] = 0; }
              else if (!teq(bs[3], be[3])) goto Lf5;
              v3 = 0;
              if (v3) goto Lf5;
              if (v3) goto Lf5;
            }
            v2 = v2->sib;
            if (be[4] == UNBOUND) { bs[4] = v2; be[4] = 0; }
            else if (!teq(bs[4], be[4])) goto Lf5;
            v2 = 0;
            if (v2) goto Lf5;
            if (v2) goto Lf5;
          }
          v1 = v1->sib;
          if (be[5] == UNBOUND) { bs[5] = v1; be[5] = 0; }
          else if (!teq(bs[5], be[5])) goto Lf5;
          v1 = 0;
          if (v1) goto Lf5;
          if (v1) goto Lf5;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[163].name) goto Lf5;
        v0 = v0->sib;
        if (v0) goto Lf5;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[59], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[61], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[63], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *x = CONSTS[67], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[69], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[0], *end = be[0];
                  if (end == 0) { if (seg) { if (p4) p4->sib = seg; else h4 = seg; } }
                  else { T *last = 0;
                    for (T *x = seg; x != end; x = x->sib) {
                      T *c = mk(x->kind, x->name, x->sub);
                      if (last) last->sib = c; else if (p4) p4->sib = c; else h4 = c;
                      last = c; }
                    if (last) p4 = last; }
                }
                rpop(2);
                T *t = mk('b', 0, h4);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              rpop(2);
              T *t = mk('b', 0, h3);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            rpop(2);
            T *t = mk('b', 0, h2);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[71], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *t = mk('s', bs[2]->name, 0);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            rpop(2);
            T *t = mk('b', 0, h2);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[73], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[75], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[3], *end = be[3];
                if (end == 0) { if (seg) { if (p3) p3->sib = seg; else h3 = seg; } }
                else { T *last = 0;
                  for (T *x = seg; x != end; x = x->sib) {
                    T *c = mk(x->kind, x->name, x->sub);
                    if (last) last->sib = c; else if (p3) p3->sib = c; else h3 = c;
                    last = c; }
                  if (last) p3 = last; }
              }
              rpop(2);
              T *t = mk('b', 0, h3);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            rpop(2);
            T *t = mk('b', 0, h2);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          return h;
        }
        Lf5: ;
      }
      rpop(3);
    }
    {
      T *bs[3] = {0}, *be[3];
      for (int j = 0; j < 3; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 3); rpush(be, 3);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf6;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf6;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf6;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[203].name) goto Lf6;
              v3 = v3->sib;
              if (v3) goto Lf6;
              if (v3) goto Lf6;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf6;
            v2 = 0;
            if (v2) goto Lf6;
            if (v2) goto Lf6;
          }
          v1 = v1->sib;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf6;
          v1 = 0;
          if (v1) goto Lf6;
          if (v1) goto Lf6;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf6;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf6;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf6;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[210].name) goto Lf6;
              v3 = v3->sib;
              if (v3) goto Lf6;
              if (v3) goto Lf6;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf6;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf6;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[215].name) goto Lf6;
                v4 = v4->sib;
                if (v4) goto Lf6;
                if (v4) goto Lf6;
              }
              v3 = v3->sib;
              if (!v3 || v3->kind != 's') goto Lf6;
              if (be[2] == UNBOUND) { bs[2] = v3; be[2] = v3->sib; }
              else if (bs[2]->name != v3->name) goto Lf6;
              v3 = v3->sib;
              if (v3) goto Lf6;
              if (v3) goto Lf6;
            }
            v2 = v2->sib;
            if (v2) goto Lf6;
            if (v2) goto Lf6;
          }
          v1 = v1->sib;
          if (v1) goto Lf6;
          if (v1) goto Lf6;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[195].name) goto Lf6;
        v0 = v0->sib;
        if (v0) goto Lf6;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[77], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *x = CONSTS[81], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[83], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[0], *end = be[0];
                if (end == 0) { if (seg) { if (p3) p3->sib = seg; else h3 = seg; } }
                else { T *last = 0;
                  for (T *x = seg; x != end; x = x->sib) {
                    T *c = mk(x->kind, x->name, x->sub);
                    if (last) last->sib = c; else if (p3) p3->sib = c; else h3 = c;
                    last = c; }
                  if (last) p3 = last; }
              }
              rpop(2);
              T *t = mk('b', 0, h3);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            rpop(2);
            T *t = mk('b', 0, h2);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *x = CONSTS[84], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *t = mk('s', bs[2]->name, 0);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          a = h; continue;
        }
        Lf6: ;
      }
      rpop(3);
    }
    {
      T *bs[6] = {0}, *be[6];
      for (int j = 0; j < 6; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 6); rpush(be, 6);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf7;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf7;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf7;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[227].name) goto Lf7;
              v3 = v3->sib;
              if (v3) goto Lf7;
              if (v3) goto Lf7;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf7;
            v2 = 0;
            if (v2) goto Lf7;
            if (v2) goto Lf7;
          }
          v1 = v1->sib;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf7;
          v1 = 0;
          if (v1) goto Lf7;
          if (v1) goto Lf7;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf7;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf7;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf7;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[237].name) goto Lf7;
              v3 = v3->sib;
              if (v3) goto Lf7;
              if (v3) goto Lf7;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf7;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf7;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[242].name) goto Lf7;
                v4 = v4->sib;
                if (v4) goto Lf7;
                if (v4) goto Lf7;
              }
              v3 = v3->sib;
              if (!v3 || v3->kind != 's') goto Lf7;
              if (be[2] == UNBOUND) { bs[2] = v3; be[2] = v3->sib; }
              else if (bs[2]->name != v3->name) goto Lf7;
              v3 = v3->sib;
              if (v3) goto Lf7;
              if (v3) goto Lf7;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf7;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf7;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[247].name) goto Lf7;
                v4 = v4->sib;
                if (v4) goto Lf7;
                if (v4) goto Lf7;
              }
              v3 = v3->sib;
              if (be[3] == UNBOUND) { bs[3] = v3; be[3] = 0; }
              else if (!teq(bs[3], be[3])) goto Lf7;
              v3 = 0;
              if (v3) goto Lf7;
              if (v3) goto Lf7;
            }
            v2 = v2->sib;
            if (be[4] == UNBOUND) { bs[4] = v2; be[4] = 0; }
            else if (!teq(bs[4], be[4])) goto Lf7;
            v2 = 0;
            if (v2) goto Lf7;
            if (v2) goto Lf7;
          }
          v1 = v1->sib;
          if (be[5] == UNBOUND) { bs[5] = v1; be[5] = 0; }
          else if (!teq(bs[5], be[5])) goto Lf7;
          v1 = 0;
          if (v1) goto Lf7;
          if (v1) goto Lf7;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[219].name) goto Lf7;
        v0 = v0->sib;
        if (v0) goto Lf7;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[86], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *x = CONSTS[90], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[92], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[0], *end = be[0];
                if (end == 0) { if (seg) { if (p3) p3->sib = seg; else h3 = seg; } }
                else { T *last = 0;
                  for (T *x = seg; x != end; x = x->sib) {
                    T *c = mk(x->kind, x->name, x->sub);
                    if (last) last->sib = c; else if (p3) p3->sib = c; else h3 = c;
                    last = c; }
                  if (last) p3 = last; }
              }
              rpop(2);
              T *t = mk('b', 0, h3);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            rpop(2);
            T *t = mk('b', 0, h2);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[94], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            {
              T *seg = bs[3], *end = be[3];
              if (end == 0) { if (seg) { if (p2) p2->sib = seg; else h2 = seg; } }
              else { T *last = 0;
                for (T *x = seg; x != end; x = x->sib) {
                  T *c = mk(x->kind, x->name, x->sub);
                  if (last) last->sib = c; else if (p2) p2->sib = c; else h2 = c;
                  last = c; }
                if (last) p2 = last; }
            }
            rpop(2);
            T *t = mk('b', 0, h2);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *t = mk('s', bs[2]->name, 0);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          a = h; continue;
        }
        Lf7: ;
      }
      rpop(3);
    }
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf8;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf8;
          v1 = 0;
          if (v1) goto Lf8;
          if (v1) goto Lf8;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf8;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf8;
          v1 = 0;
          if (v1) goto Lf8;
          if (v1) goto Lf8;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[251].name) goto Lf8;
        v0 = v0->sib;
        if (v0) goto Lf8;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          {
            T *seg = bs[0], *end = be[0];
            if (end == 0) { if (seg) { if (p1) p1->sib = seg; else h1 = seg; } }
            else { T *last = 0;
              for (T *x = seg; x != end; x = x->sib) {
                T *c = mk(x->kind, x->name, x->sub);
                if (last) last->sib = c; else if (p1) p1->sib = c; else h1 = c;
                last = c; }
              if (last) p1 = last; }
          }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        {
          T *seg = bs[1], *end = be[1];
          if (end == 0) { if (seg) { if (p) p->sib = seg; else h = seg; } }
          else { T *last = 0;
            for (T *x = seg; x != end; x = x->sib) {
              T *c = mk(x->kind, x->name, x->sub);
              if (last) last->sib = c; else if (p) p->sib = c; else h = c;
              last = c; }
            if (last) p = last; }
        }
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          f = FN_F69; a = h; goto next_fn;
        }
        Lf8: ;
      }
      rpop(3);
    }
    fprintf(stderr, "F16: ни один слог не подошёл\n"); exit(3);
      }
    }
    default: fprintf(stderr, "run_fn: bad id %%d\n", f); exit(2);
    }
    next_fn: ;
  }
}
static T *fn_Gmst1(T *a) { return run_fn(FN_Gmst1, a); }
static T *fn_F69(T *a) { return run_fn(FN_F69, a); }
static T *fn_F16(T *a) { return run_fn(FN_F16, a); }
static T *call_fn(const char *fname, T *args) {
    if (!strcmp(fname, "Gmst1")) return fn_Gmst1(args);
    if (!strcmp(fname, "F69")) return fn_F69(args);
    if (!strcmp(fname, "F16")) return fn_F16(args);
    fprintf(stderr, "нет функции %s\n", fname); exit(2);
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
    if (argc < 2) { fprintf(stderr, "usage: %s input.xml [--bench [reps]]\n", argv[0]); return 1; }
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
        T *args = root->sub->sib;
        if (getenv("REFAL2C_DEBUG")) {
            fprintf(stderr, "--- root ---\n"); dump_term(root, 0);
            fprintf(stderr, "--- аргументы входа ---\n"); dump_chain(args, 0);
        }
        T *res = fn_Gmst1(args);

        clock_gettime(CLOCK_MONOTONIC, &t1);
        double dt = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;
        sum += dt; if (dt < best) best = dt;
        if (r == 0 && reps == 1) { for (T *t = res; t; t = t->sib) ser_term(t); }
    }
    if (reps > 1)
        fprintf(stderr, "median~%.1f us  best %.1f us  (n=%d reps)\n",
                sum / reps * 1e6, best * 1e6, reps);
    return 0;
}
