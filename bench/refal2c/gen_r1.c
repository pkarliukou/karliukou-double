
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
    { P_SEQ, 0, -1, 2 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 5 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Go", -1, -1 },
    { P_SEQ, 0, -1, 12 },
    { P_SVAR, 0, 0, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Go2", -1, -1 },
    { P_SEQ, 0, -1, 18 },
    { P_SVAR, 0, 3, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 20 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 22 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 25 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_SVAR, 0, 0, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Step", -1, -1 },
    { P_SEQ, 0, -1, 33 },
    { P_SVAR, 0, 3, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 35 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 37 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 40 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_SVAR, 0, 0, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SVAR, 0, 0, -1 },
    { P_SEQ, 0, -1, 48 },
    { P_SVAR, 0, 2, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 54 },
    { P_SEQ, 0, -1, 67 },
    { P_ATOM, "Go", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 57 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 60 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_SEQ, 0, -1, 64 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrState", -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 72 },
    { P_SEQ, 0, -1, 74 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 79 },
    { P_SEQ, 0, -1, 81 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 86 },
    { P_SEQ, 0, -1, 88 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 93 },
    { P_SEQ, 0, -1, 95 },
    { P_ATOM, "Symbol", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 100 },
    { P_SEQ, 0, -1, 102 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 107 },
    { P_SEQ, 0, -1, 109 },
    { P_ATOM, "State", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 114 },
    { P_SEQ, 0, -1, 116 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 122 },
    { P_SEQ, 0, -1, 147 },
    { P_SEQ, 0, -1, 149 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 127 },
    { P_SEQ, 0, -1, 132 },
    { P_SEQ, 0, -1, 137 },
    { P_SEQ, 0, -1, 142 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 130 },
    { P_SVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "State", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 135 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 140 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Symbol", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 145 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 154 },
    { P_SEQ, 0, -1, 157 },
    { P_SEQ, 0, -1, 160 },
    { P_SEQ, 0, -1, 163 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrSymb", -1, -1 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextSymb", -1, -1 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextState", -1, -1 },
    { P_EVAR, 0, 7, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Movement", -1, -1 },
    { P_EVAR, 0, 8, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 171 },
    { P_SEQ, 0, -1, 179 },
    { P_SEQ, 0, -1, 181 },
    { P_SVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 174 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 177 },
    { P_SVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "State", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 184 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrSymb", -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 192 },
    { P_SEQ, 0, -1, 217 },
    { P_SEQ, 0, -1, 219 },
    { P_SVAR, 0, 9, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 197 },
    { P_SEQ, 0, -1, 202 },
    { P_SEQ, 0, -1, 207 },
    { P_SEQ, 0, -1, 212 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 200 },
    { P_SVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "State", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 205 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 210 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Symbol", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 215 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 224 },
    { P_SEQ, 0, -1, 227 },
    { P_SEQ, 0, -1, 230 },
    { P_SEQ, 0, -1, 233 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrSymb", -1, -1 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextSymb", -1, -1 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextState", -1, -1 },
    { P_EVAR, 0, 7, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Movement", -1, -1 },
    { P_EVAR, 0, 8, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 241 },
    { P_SEQ, 0, -1, 266 },
    { P_SEQ, 0, -1, 268 },
    { P_EVAR, 0, 9, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 246 },
    { P_SEQ, 0, -1, 251 },
    { P_SEQ, 0, -1, 256 },
    { P_SEQ, 0, -1, 261 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 249 },
    { P_SVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "State", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 254 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 259 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Symbol", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 264 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 273 },
    { P_SEQ, 0, -1, 276 },
    { P_SEQ, 0, -1, 279 },
    { P_SEQ, 0, -1, 282 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrSymb", -1, -1 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextSymb", -1, -1 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextState", -1, -1 },
    { P_EVAR, 0, 7, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Movement", -1, -1 },
    { P_EVAR, 0, 8, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 289 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 292 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_SEQ, 0, -1, 299 },
    { P_SEQ, 0, -1, 302 },
    { P_SEQ, 0, -1, 305 },
    { P_SEQ, 0, -1, 308 },
    { P_SEQ, 0, -1, 311 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrState", -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrSymb", -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextSymb", -1, -1 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextState", -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Movement", -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 318 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 321 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_SEQ, 0, -1, 328 },
    { P_SEQ, 0, -1, 331 },
    { P_SEQ, 0, -1, 334 },
    { P_SEQ, 0, -1, 337 },
    { P_SEQ, 0, -1, 340 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrState", -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrSymb", -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextSymb", -1, -1 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextState", -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Movement", -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 348 },
    { P_SEQ, 0, -1, 367 },
    { P_SEQ, 0, -1, 369 },
    { P_SVAR, 0, 7, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 352 },
    { P_SEQ, 0, -1, 357 },
    { P_SEQ, 0, -1, 362 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 355 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 360 },
    { P_SVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Symbol", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 365 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 373 },
    { P_SEQ, 0, -1, 376 },
    { P_SEQ, 0, -1, 379 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextSymb", -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextState", -1, -1 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Movement", -1, -1 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 388 },
    { P_SEQ, 0, -1, 402 },
    { P_SEQ, 0, -1, 404 },
    { P_SVAR, 0, 8, -1 },
    { P_SVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 392 },
    { P_SEQ, 0, -1, 397 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 395 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 400 },
    { P_SVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Symbol", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 409 },
    { P_SEQ, 0, -1, 412 },
    { P_SEQ, 0, -1, 415 },
    { P_EVAR, 0, 7, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextSymb", -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextState", -1, -1 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Movement", -1, -1 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 424 },
    { P_SEQ, 0, -1, 443 },
    { P_SEQ, 0, -1, 445 },
    { P_SVAR, 0, 7, -1 },
    { P_SVAR, 0, 8, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 428 },
    { P_SEQ, 0, -1, 433 },
    { P_SEQ, 0, -1, 438 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 431 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 436 },
    { P_SVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Symbol", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 441 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 449 },
    { P_SEQ, 0, -1, 452 },
    { P_SEQ, 0, -1, 455 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextSymb", -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextState", -1, -1 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Movement", -1, -1 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 464 },
    { P_SEQ, 0, -1, 483 },
    { P_SEQ, 0, -1, 485 },
    { P_SVAR, 0, 7, -1 },
    { P_EVAR, 0, 8, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 468 },
    { P_SEQ, 0, -1, 473 },
    { P_SEQ, 0, -1, 478 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 471 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 476 },
    { P_SVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Symbol", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 481 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 489 },
    { P_SEQ, 0, -1, 492 },
    { P_SEQ, 0, -1, 495 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextSymb", -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextState", -1, -1 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Movement", -1, -1 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 502 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 505 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_SEQ, 0, -1, 512 },
    { P_SEQ, 0, -1, 515 },
    { P_SEQ, 0, -1, 518 },
    { P_SEQ, 0, -1, 521 },
    { P_SEQ, 0, -1, 524 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrState", -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrSymb", -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextSymb", -1, -1 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextState", -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Movement", -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 531 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 534 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_SEQ, 0, -1, 541 },
    { P_SEQ, 0, -1, 544 },
    { P_SEQ, 0, -1, 547 },
    { P_SEQ, 0, -1, 550 },
    { P_SEQ, 0, -1, 553 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrState", -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrSymb", -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextSymb", -1, -1 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextState", -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Movement", -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 562 },
    { P_SEQ, 0, -1, 569 },
    { P_SEQ, 0, -1, 571 },
    { P_SEQ, 0, -1, 573 },
    { P_SEQ, 0, -1, 575 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 564 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 567 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 584 },
    { P_SEQ, 0, -1, 604 },
    { P_SEQ, 0, -1, 606 },
    { P_SEQ, 0, -1, 614 },
    { P_SEQ, 0, -1, 616 },
    { P_ATOM, "right", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 587 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 591 },
    { P_SEQ, 0, -1, 593 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 597 },
    { P_SEQ, 0, -1, 599 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 602 },
    { P_SVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 609 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 612 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 7, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 8, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 625 },
    { P_SEQ, 0, -1, 639 },
    { P_SEQ, 0, -1, 641 },
    { P_SEQ, 0, -1, 655 },
    { P_SEQ, 0, -1, 657 },
    { P_ATOM, "left", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 628 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 632 },
    { P_SEQ, 0, -1, 634 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 637 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 644 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 648 },
    { P_SEQ, 0, -1, 650 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 653 },
    { P_SVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 7, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 8, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 666 },
    { P_SEQ, 0, -1, 668 },
    { P_SEQ, 0, -1, 670 },
    { P_SEQ, 0, -1, 672 },
    { P_SEQ, 0, -1, 674 },
    { P_SVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 683 },
    { P_SEQ, 0, -1, 690 },
    { P_SEQ, 0, -1, 691 },
    { P_SEQ, 0, -1, 693 },
    { P_SEQ, 0, -1, 695 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 685 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 688 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 700 },
    { P_SEQ, 0, -1, 707 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 702 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 705 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 713 },
    { P_SEQ, 0, -1, 715 },
    { P_SVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 721 },
    { P_SEQ, 0, -1, 728 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 723 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 726 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 732 },
    { P_SEQ, 0, -1, 739 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 734 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 737 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 745 },
    { P_SEQ, 0, -1, 747 },
    { P_SEQ, 0, -1, 749 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 752 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 757 },
    { P_SEQ, 0, -1, 764 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 759 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 762 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 770 },
    { P_SEQ, 0, -1, 772 },
    { P_SVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 778 },
    { P_SEQ, 0, -1, 785 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 780 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 783 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 789 },
    { P_SEQ, 0, -1, 790 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 796 },
    { P_SEQ, 0, -1, 798 },
    { P_SEQ, 0, -1, 800 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 803 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 808 },
    { P_SEQ, 0, -1, 815 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 810 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 813 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 821 },
    { P_SEQ, 0, -1, 823 },
    { P_SVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 829 },
    { P_SEQ, 0, -1, 836 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 831 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 834 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 840 },
    { P_SEQ, 0, -1, 847 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 842 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 845 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 853 },
    { P_SEQ, 0, -1, 855 },
    { P_SVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 861 },
    { P_SEQ, 0, -1, 868 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 863 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 866 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 873 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 876 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_SEQ, 0, -1, 883 },
    { P_SEQ, 0, -1, 886 },
    { P_SEQ, 0, -1, 889 },
    { P_SEQ, 0, -1, 892 },
    { P_SEQ, 0, -1, 895 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrState", -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrSymb", -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextSymb", -1, -1 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextState", -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Movement", -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 902 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 905 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_SEQ, 0, -1, 912 },
    { P_SEQ, 0, -1, 915 },
    { P_SEQ, 0, -1, 918 },
    { P_SEQ, 0, -1, 921 },
    { P_SEQ, 0, -1, 924 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrState", -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrSymb", -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextSymb", -1, -1 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextState", -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Movement", -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 931 },
    { P_SEQ, 0, -1, 950 },
    { P_ATOM, "Go", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 935 },
    { P_SEQ, 0, -1, 945 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 938 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_SEQ, 0, -1, 942 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrState", -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 948 },
    { P_SVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "State", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 955 },
    { P_SEQ, 0, -1, 957 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 962 },
    { P_SEQ, 0, -1, 964 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 969 },
    { P_SEQ, 0, -1, 971 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 976 },
    { P_SEQ, 0, -1, 978 },
    { P_ATOM, "Symbol", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 983 },
    { P_SEQ, 0, -1, 985 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 990 },
    { P_SEQ, 0, -1, 992 },
    { P_ATOM, "State", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 997 },
    { P_SEQ, 0, -1, 999 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1007 },
    { P_SEQ, 0, -1, 1027 },
    { P_SEQ, 0, -1, 1029 },
    { P_SEQ, 0, -1, 1031 },
    { P_ATOM, "stop", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1012 },
    { P_SEQ, 0, -1, 1017 },
    { P_SEQ, 0, -1, 1022 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1015 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1020 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Symbol", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1025 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1039 },
    { P_SEQ, 0, -1, 1058 },
    { P_SEQ, 0, -1, 1060 },
    { P_SEQ, 0, -1, 1077 },
    { P_SVAR, 0, 9, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1043 },
    { P_SEQ, 0, -1, 1048 },
    { P_SEQ, 0, -1, 1053 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1046 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1051 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Symbol", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1056 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1065 },
    { P_SEQ, 0, -1, 1068 },
    { P_SEQ, 0, -1, 1071 },
    { P_SEQ, 0, -1, 1074 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "CurrSymb", -1, -1 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextSymb", -1, -1 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "NextState", -1, -1 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Movement", -1, -1 },
    { P_EVAR, 0, 7, -1 },
    { P_END, 0, -1, -1 },
    { P_EVAR, 0, 8, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Go", -1, -1 },
    { P_SEQ, 0, -1, 1089 },
    { P_SEQ, 0, -1, 1095 },
    { P_SEQ, 0, -1, 1100 },
    { P_SEQ, 0, -1, 1105 },
    { P_SEQ, 0, -1, 1110 },
    { P_EVAR, 0, 6, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1092 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1098 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "State", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1103 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1108 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Symbol", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1113 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_SEQ, 0, -1, 1118 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1121 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_SEQ, 0, -1, 1126 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1129 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_SEQ, 0, -1, 1134 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1137 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_SEQ, 0, -1, 1143 },
    { P_SEQ, 0, -1, 1148 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1146 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1151 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Go", -1, -1 },
    { P_SEQ, 0, -1, 1162 },
    { P_SEQ, 0, -1, 1168 },
    { P_SEQ, 0, -1, 1173 },
    { P_SEQ, 0, -1, 1178 },
    { P_EVAR, 0, 5, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1165 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1171 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "State", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1176 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1181 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Symbol", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_SEQ, 0, -1, 1186 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1189 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_SEQ, 0, -1, 1194 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1197 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_SEQ, 0, -1, 1202 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1205 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_SEQ, 0, -1, 1211 },
    { P_SEQ, 0, -1, 1216 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1214 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1219 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Go", -1, -1 },
    { P_SEQ, 0, -1, 1229 },
    { P_SEQ, 0, -1, 1235 },
    { P_SEQ, 0, -1, 1240 },
    { P_EVAR, 0, 4, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1232 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Instruction", -1, -1 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1238 },
    { P_EVAR, 0, 2, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "State", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1243 },
    { P_EVAR, 0, 3, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "LeftTape", -1, -1 },
    { P_SEQ, 0, -1, 1248 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1251 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "RightTape", -1, -1 },
    { P_SEQ, 0, -1, 1256 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1259 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_SEQ, 0, -1, 1264 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1267 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
    { P_SEQ, 0, -1, 1273 },
    { P_SEQ, 0, -1, 1278 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1276 },
    { P_EVAR, 0, 0, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Cell", -1, -1 },
    { P_END, 0, -1, -1 },
    { P_SEQ, 0, -1, 1281 },
    { P_EVAR, 0, 1, -1 },
    { P_END, 0, -1, -1 },
    { P_ATOM, "Nod", -1, -1 },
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
    { B_SVAR, 0, 0, -1 },
    { B_CONST, 0, 0, -1 },
    { B_SVAR, 0, 0, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 5 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 1, -1 },
    { B_SEQ, 0, -1, 15 },
    { B_SVAR, 0, 0, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go2", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 17 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 19 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 3, -1 },
    { B_CONST, 0, 93, -1 },
    { B_CONST, 0, 97, -1 },
    { B_CALL, "S1", -1, 349 },
    { B_CALL, "S2", -1, 352 },
    { B_CALL, "S3", -1, 355 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 26 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 20, -1 },
    { B_CONST, 0, 92, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 4, -1 },
    { B_CONST, 0, 7, -1 },
    { B_CONST, 0, 10, -1 },
    { B_CONST, 0, 13, -1 },
    { B_CONST, 0, 16, -1 },
    { B_CONST, 0, 19, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 5, -1 },
    { B_CONST, 0, 6, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "start", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 44 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 8, -1 },
    { B_CONST, 0, 9, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "B", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 53 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 11, -1 },
    { B_CONST, 0, 12, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "B", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 62 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 14, -1 },
    { B_CONST, 0, 15, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "stop", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 71 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 17, -1 },
    { B_CONST, 0, 18, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "right", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 80 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 35 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 37, -1 },
    { B_CONST, 0, 91, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 21, -1 },
    { B_CONST, 0, 24, -1 },
    { B_CONST, 0, 27, -1 },
    { B_CONST, 0, 30, -1 },
    { B_CONST, 0, 33, -1 },
    { B_CONST, 0, 36, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 22, -1 },
    { B_CONST, 0, 23, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "start", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 103 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 25, -1 },
    { B_CONST, 0, 26, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Q", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 112 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 28, -1 },
    { B_CONST, 0, 29, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Q", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 121 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 31, -1 },
    { B_CONST, 0, 32, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "start", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 130 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 34, -1 },
    { B_CONST, 0, 35, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "right", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 139 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 94 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 54, -1 },
    { B_CONST, 0, 90, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 38, -1 },
    { B_CONST, 0, 41, -1 },
    { B_CONST, 0, 44, -1 },
    { B_CONST, 0, 47, -1 },
    { B_CONST, 0, 50, -1 },
    { B_CONST, 0, 53, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 39, -1 },
    { B_CONST, 0, 40, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "start", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 162 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 42, -1 },
    { B_CONST, 0, 43, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "P", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 171 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 45, -1 },
    { B_CONST, 0, 46, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Q", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 180 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 48, -1 },
    { B_CONST, 0, 49, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "moveleft", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 189 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 51, -1 },
    { B_CONST, 0, 52, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "left", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 198 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 153 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 71, -1 },
    { B_CONST, 0, 89, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 55, -1 },
    { B_CONST, 0, 58, -1 },
    { B_CONST, 0, 61, -1 },
    { B_CONST, 0, 64, -1 },
    { B_CONST, 0, 67, -1 },
    { B_CONST, 0, 70, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 56, -1 },
    { B_CONST, 0, 57, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "moveleft", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 221 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 59, -1 },
    { B_CONST, 0, 60, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Q", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 230 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 62, -1 },
    { B_CONST, 0, 63, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Q", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 239 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 65, -1 },
    { B_CONST, 0, 66, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "moveleft", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 248 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 68, -1 },
    { B_CONST, 0, 69, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "left", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 257 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 212 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 88, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 72, -1 },
    { B_CONST, 0, 75, -1 },
    { B_CONST, 0, 78, -1 },
    { B_CONST, 0, 81, -1 },
    { B_CONST, 0, 84, -1 },
    { B_CONST, 0, 87, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 73, -1 },
    { B_CONST, 0, 74, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "moveleft", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 279 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 76, -1 },
    { B_CONST, 0, 77, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "B", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 288 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 79, -1 },
    { B_CONST, 0, 80, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Q", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 297 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 82, -1 },
    { B_CONST, 0, 83, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "start", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 306 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 85, -1 },
    { B_CONST, 0, 86, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "right", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 315 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 270 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 268 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 209 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 150 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 91 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 32 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 95, -1 },
    { B_CONST, 0, 96, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 94, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 339 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "start", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 336 },
    { B_END, 0, -1, -1 },
    { B_SVAR, 0, 0, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_SVAR, 0, 0, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_SVAR, 0, 0, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 362 },
    { B_SEQ, 0, -1, 364 },
    { B_SVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 370 },
    { B_SEQ, 0, -1, 372 },
    { B_SVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 380 },
    { B_SEQ, 0, -1, 382 },
    { B_SEQ, 0, -1, 384 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 98, -1 },
    { B_SEQ, 0, -1, 404 },
    { B_CONST, 0, 109, -1 },
    { B_SEQ, 0, -1, 461 },
    { B_SEQ, 0, -1, 499 },
    { B_SEQ, 0, -1, 508 },
    { B_SEQ, 0, -1, 517 },
    { B_SEQ, 0, -1, 526 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Step", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 406 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 408 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 100, -1 },
    { B_CALL, "S8", -1, 421 },
    { B_SEQ, 0, -1, 423 },
    { B_SEQ, 0, -1, 432 },
    { B_SEQ, 0, -1, 441 },
    { B_SEQ, 0, -1, 450 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 99, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 415 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 102, -1 },
    { B_SVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 101, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 426 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 104, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 103, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 435 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 106, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 105, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 444 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 108, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 107, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 453 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 464 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 110, -1 },
    { B_CONST, 0, 112, -1 },
    { B_SEQ, 0, -1, 479 },
    { B_SEQ, 0, -1, 484 },
    { B_SEQ, 0, -1, 489 },
    { B_SEQ, 0, -1, 494 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 111, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 473 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 113, -1 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 114, -1 },
    { B_EVAR, 0, 6, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 115, -1 },
    { B_EVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 116, -1 },
    { B_EVAR, 0, 8, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 118, -1 },
    { B_SVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 117, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 502 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 120, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 119, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 511 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 122, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 121, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 520 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 124, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 123, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 529 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 541 },
    { B_SEQ, 0, -1, 543 },
    { B_SEQ, 0, -1, 545 },
    { B_SVAR, 0, 0, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 125, -1 },
    { B_SEQ, 0, -1, 558 },
    { B_CONST, 0, 136, -1 },
    { B_SEQ, 0, -1, 615 },
    { B_SEQ, 0, -1, 652 },
    { B_SEQ, 0, -1, 661 },
    { B_SEQ, 0, -1, 670 },
    { B_SEQ, 0, -1, 679 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Step", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 560 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 562 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 127, -1 },
    { B_CALL, "S20", -1, 575 },
    { B_SEQ, 0, -1, 577 },
    { B_SEQ, 0, -1, 586 },
    { B_SEQ, 0, -1, 595 },
    { B_SEQ, 0, -1, 604 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 126, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 569 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 129, -1 },
    { B_SVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 128, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 580 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 131, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 130, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 589 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 133, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 132, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 598 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 135, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 134, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 607 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 618 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 137, -1 },
    { B_SEQ, 0, -1, 627 },
    { B_SEQ, 0, -1, 632 },
    { B_SEQ, 0, -1, 637 },
    { B_SEQ, 0, -1, 642 },
    { B_SEQ, 0, -1, 647 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 138, -1 },
    { B_SVAR, 0, 9, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 139, -1 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 140, -1 },
    { B_EVAR, 0, 6, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 141, -1 },
    { B_EVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 142, -1 },
    { B_EVAR, 0, 8, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 144, -1 },
    { B_SVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 143, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 655 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 146, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 145, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 664 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 148, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 147, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 673 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 150, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 149, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 682 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 151, -1 },
    { B_SEQ, 0, -1, 699 },
    { B_CONST, 0, 162, -1 },
    { B_SEQ, 0, -1, 756 },
    { B_SEQ, 0, -1, 793 },
    { B_SEQ, 0, -1, 802 },
    { B_SEQ, 0, -1, 811 },
    { B_SEQ, 0, -1, 820 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Step", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 701 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 703 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 153, -1 },
    { B_CALL, "S21", -1, 716 },
    { B_SEQ, 0, -1, 718 },
    { B_SEQ, 0, -1, 727 },
    { B_SEQ, 0, -1, 736 },
    { B_SEQ, 0, -1, 745 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 152, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 710 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 155, -1 },
    { B_SVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 154, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 721 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 157, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 156, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 730 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 159, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 158, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 739 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 161, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 160, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 748 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 759 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 163, -1 },
    { B_SEQ, 0, -1, 768 },
    { B_SEQ, 0, -1, 773 },
    { B_SEQ, 0, -1, 778 },
    { B_SEQ, 0, -1, 783 },
    { B_SEQ, 0, -1, 788 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 164, -1 },
    { B_EVAR, 0, 9, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 165, -1 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 166, -1 },
    { B_EVAR, 0, 6, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 167, -1 },
    { B_EVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 168, -1 },
    { B_EVAR, 0, 8, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 170, -1 },
    { B_SVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 169, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 796 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 172, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 171, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 805 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 174, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 173, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 814 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 176, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 175, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 823 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 832 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 835 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 177, -1 },
    { B_SEQ, 0, -1, 844 },
    { B_SEQ, 0, -1, 849 },
    { B_SEQ, 0, -1, 854 },
    { B_SEQ, 0, -1, 859 },
    { B_SEQ, 0, -1, 864 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 178, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 179, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 180, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 181, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 182, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 872 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 875 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 183, -1 },
    { B_SEQ, 0, -1, 884 },
    { B_SEQ, 0, -1, 889 },
    { B_SEQ, 0, -1, 894 },
    { B_SEQ, 0, -1, 899 },
    { B_SEQ, 0, -1, 904 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 184, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 185, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 186, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 187, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 188, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 189, -1 },
    { B_SEQ, 0, -1, 920 },
    { B_CONST, 0, 200, -1 },
    { B_SEQ, 0, -1, 977 },
    { B_SEQ, 0, -1, 1015 },
    { B_SEQ, 0, -1, 1024 },
    { B_SEQ, 0, -1, 1033 },
    { B_SEQ, 0, -1, 1042 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Step", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 922 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 924 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 191, -1 },
    { B_CALL, "S10", -1, 937 },
    { B_SEQ, 0, -1, 939 },
    { B_SEQ, 0, -1, 948 },
    { B_SEQ, 0, -1, 957 },
    { B_SEQ, 0, -1, 966 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 190, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 931 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 193, -1 },
    { B_SVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 192, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 942 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 195, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 194, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 951 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 197, -1 },
    { B_SVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 196, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 960 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 199, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 198, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 969 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 980 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 201, -1 },
    { B_SEQ, 0, -1, 989 },
    { B_CONST, 0, 204, -1 },
    { B_SEQ, 0, -1, 1000 },
    { B_SEQ, 0, -1, 1005 },
    { B_SEQ, 0, -1, 1010 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 202, -1 },
    { B_SVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 203, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 994 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 205, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 206, -1 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 207, -1 },
    { B_EVAR, 0, 6, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 209, -1 },
    { B_SVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 208, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1018 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 211, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 210, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1027 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 213, -1 },
    { B_SVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 212, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1036 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 215, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 214, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1045 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1058 },
    { B_SEQ, 0, -1, 1060 },
    { B_SEQ, 0, -1, 1062 },
    { B_SEQ, 0, -1, 1064 },
    { B_SEQ, 0, -1, 1066 },
    { B_EVAR, 0, 6, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 216, -1 },
    { B_SEQ, 0, -1, 1079 },
    { B_CONST, 0, 227, -1 },
    { B_SEQ, 0, -1, 1136 },
    { B_SEQ, 0, -1, 1173 },
    { B_SEQ, 0, -1, 1182 },
    { B_SEQ, 0, -1, 1191 },
    { B_SEQ, 0, -1, 1200 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Step", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1081 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1083 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 218, -1 },
    { B_CALL, "S18", -1, 1096 },
    { B_SEQ, 0, -1, 1098 },
    { B_SEQ, 0, -1, 1107 },
    { B_SEQ, 0, -1, 1116 },
    { B_SEQ, 0, -1, 1125 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 217, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1090 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 220, -1 },
    { B_SVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 219, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1101 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 222, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 221, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1110 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 224, -1 },
    { B_SVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 223, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1119 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 226, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 225, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1128 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1139 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 228, -1 },
    { B_SEQ, 0, -1, 1148 },
    { B_SEQ, 0, -1, 1153 },
    { B_SEQ, 0, -1, 1158 },
    { B_SEQ, 0, -1, 1163 },
    { B_SEQ, 0, -1, 1168 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 229, -1 },
    { B_SVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 230, -1 },
    { B_SVAR, 0, 8, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 231, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 232, -1 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 233, -1 },
    { B_EVAR, 0, 6, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 235, -1 },
    { B_SVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 234, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1176 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 237, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 236, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1185 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 239, -1 },
    { B_SVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 238, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1194 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 241, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 240, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1203 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 242, -1 },
    { B_SEQ, 0, -1, 1220 },
    { B_CONST, 0, 253, -1 },
    { B_SEQ, 0, -1, 1277 },
    { B_SEQ, 0, -1, 1314 },
    { B_SEQ, 0, -1, 1323 },
    { B_SEQ, 0, -1, 1332 },
    { B_SEQ, 0, -1, 1341 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Step", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1222 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1224 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 244, -1 },
    { B_CALL, "S19", -1, 1237 },
    { B_SEQ, 0, -1, 1239 },
    { B_SEQ, 0, -1, 1248 },
    { B_SEQ, 0, -1, 1257 },
    { B_SEQ, 0, -1, 1266 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 243, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1231 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 246, -1 },
    { B_SVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 245, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1242 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 248, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 247, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1251 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 250, -1 },
    { B_SVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 249, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1260 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 252, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 251, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1269 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1280 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 254, -1 },
    { B_SEQ, 0, -1, 1289 },
    { B_SEQ, 0, -1, 1294 },
    { B_SEQ, 0, -1, 1299 },
    { B_SEQ, 0, -1, 1304 },
    { B_SEQ, 0, -1, 1309 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 255, -1 },
    { B_SVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 256, -1 },
    { B_EVAR, 0, 8, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 257, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 258, -1 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 259, -1 },
    { B_EVAR, 0, 6, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 261, -1 },
    { B_SVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 260, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1317 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 263, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 262, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1326 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 265, -1 },
    { B_SVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 264, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1335 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 267, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 266, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1344 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1353 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1356 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 268, -1 },
    { B_SEQ, 0, -1, 1365 },
    { B_SEQ, 0, -1, 1370 },
    { B_SEQ, 0, -1, 1375 },
    { B_SEQ, 0, -1, 1380 },
    { B_SEQ, 0, -1, 1385 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 269, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 270, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 271, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 272, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 273, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1393 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1396 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 274, -1 },
    { B_SEQ, 0, -1, 1405 },
    { B_SEQ, 0, -1, 1410 },
    { B_SEQ, 0, -1, 1415 },
    { B_SEQ, 0, -1, 1420 },
    { B_SEQ, 0, -1, 1425 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 275, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 276, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 277, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 278, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 279, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1436 },
    { B_SEQ, 0, -1, 1483 },
    { B_SEQ, 0, -1, 1558 },
    { B_SEQ, 0, -1, 1567 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 281, -1 },
    { B_CALL, "S12", -1, 1445 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 280, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1439 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1449 },
    { B_SEQ, 0, -1, 1481 },
    { B_EVAR, 0, 8, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1452 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 283, -1 },
    { B_SEQ, 0, -1, 1462 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 282, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1456 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 285, -1 },
    { B_SEQ, 0, -1, 1472 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 284, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1466 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 287, -1 },
    { B_SVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 286, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Cell", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1475 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 289, -1 },
    { B_SEQ, 0, -1, 1492 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 288, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1486 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 291, -1 },
    { B_SEQ, 0, -1, 1502 },
    { B_SEQ, 0, -1, 1549 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 290, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1496 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 293, -1 },
    { B_CALL, "S13", -1, 1511 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 292, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Cell", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1505 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1515 },
    { B_SEQ, 0, -1, 1547 },
    { B_EVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1518 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 295, -1 },
    { B_SEQ, 0, -1, 1528 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 294, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1522 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 297, -1 },
    { B_SEQ, 0, -1, 1538 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 296, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1532 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 299, -1 },
    { B_SVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 298, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Cell", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1541 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 301, -1 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 300, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1552 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 303, -1 },
    { B_SVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 302, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1561 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 305, -1 },
    { B_CALL, "S14", -1, 1576 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 304, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1570 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1580 },
    { B_SEQ, 0, -1, 1582 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1589 },
    { B_SEQ, 0, -1, 1626 },
    { B_SEQ, 0, -1, 1663 },
    { B_SEQ, 0, -1, 1672 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 307, -1 },
    { B_CALL, "S15", -1, 1598 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 306, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1592 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1602 },
    { B_SEQ, 0, -1, 1624 },
    { B_EVAR, 0, 8, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1605 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 309, -1 },
    { B_SEQ, 0, -1, 1615 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 308, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1609 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 311, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 310, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1618 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 313, -1 },
    { B_CALL, "S16", -1, 1635 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 312, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1629 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1639 },
    { B_SEQ, 0, -1, 1661 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1642 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 315, -1 },
    { B_SEQ, 0, -1, 1652 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 314, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1646 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 317, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 316, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1655 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 6, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 319, -1 },
    { B_SVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 318, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1666 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 321, -1 },
    { B_SEQ, 0, -1, 1681 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 320, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1675 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 323, -1 },
    { B_SEQ, 0, -1, 1691 },
    { B_SEQ, 0, -1, 1728 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 322, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1685 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 325, -1 },
    { B_CALL, "S17", -1, 1700 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 324, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Cell", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1694 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1704 },
    { B_SEQ, 0, -1, 1726 },
    { B_EVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1707 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 327, -1 },
    { B_SEQ, 0, -1, 1717 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 326, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1711 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 329, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 328, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1720 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 331, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 330, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1731 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1746 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 333, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 332, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1749 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1762 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 335, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 334, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Nod", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1765 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1782 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1785 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 336, -1 },
    { B_SEQ, 0, -1, 1794 },
    { B_SEQ, 0, -1, 1799 },
    { B_SEQ, 0, -1, 1804 },
    { B_SEQ, 0, -1, 1809 },
    { B_SEQ, 0, -1, 1814 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 337, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 338, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 339, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 340, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 341, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1822 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1825 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 342, -1 },
    { B_SEQ, 0, -1, 1834 },
    { B_SEQ, 0, -1, 1839 },
    { B_SEQ, 0, -1, 1844 },
    { B_SEQ, 0, -1, 1849 },
    { B_SEQ, 0, -1, 1854 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 343, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 344, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 345, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 346, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 347, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1865 },
    { B_SEQ, 0, -1, 1867 },
    { B_SEQ, 0, -1, 1869 },
    { B_SEQ, 0, -1, 1871 },
    { B_SVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1882 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 349, -1 },
    { B_SEQ, 0, -1, 1893 },
    { B_SEQ, 0, -1, 1902 },
    { B_SEQ, 0, -1, 1911 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 348, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "tm", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1887 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 351, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 350, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1896 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 353, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 352, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1905 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 355, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 354, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1914 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 356, -1 },
    { B_SEQ, 0, -1, 1931 },
    { B_CONST, 0, 397, -1 },
    { B_SEQ, 0, -1, 2160 },
    { B_SEQ, 0, -1, 2197 },
    { B_SEQ, 0, -1, 2206 },
    { B_SEQ, 0, -1, 2215 },
    { B_SEQ, 0, -1, 2224 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go2", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1933 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1935 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 358, -1 },
    { B_SEQ, 0, -1, 1945 },
    { B_CALL, "F124", -1, 1982 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 357, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1939 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1948 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 359, -1 },
    { B_SEQ, 0, -1, 1957 },
    { B_SEQ, 0, -1, 1962 },
    { B_SEQ, 0, -1, 1967 },
    { B_SEQ, 0, -1, 1972 },
    { B_SEQ, 0, -1, 1977 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 360, -1 },
    { B_EVAR, 0, 8, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 361, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 362, -1 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 363, -1 },
    { B_EVAR, 0, 6, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 364, -1 },
    { B_EVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 365, -1 },
    { B_SEQ, 0, -1, 1993 },
    { B_CONST, 0, 382, -1 },
    { B_SEQ, 0, -1, 2085 },
    { B_SEQ, 0, -1, 2122 },
    { B_SEQ, 0, -1, 2131 },
    { B_SEQ, 0, -1, 2140 },
    { B_SEQ, 0, -1, 2149 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Step", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1995 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 1997 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 367, -1 },
    { B_SEQ, 0, -1, 2010 },
    { B_SEQ, 0, -1, 2047 },
    { B_SEQ, 0, -1, 2056 },
    { B_SEQ, 0, -1, 2065 },
    { B_SEQ, 0, -1, 2074 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 366, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2004 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2013 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 368, -1 },
    { B_SEQ, 0, -1, 2022 },
    { B_SEQ, 0, -1, 2027 },
    { B_SEQ, 0, -1, 2032 },
    { B_SEQ, 0, -1, 2037 },
    { B_SEQ, 0, -1, 2042 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 369, -1 },
    { B_EVAR, 0, 8, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 370, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 371, -1 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 372, -1 },
    { B_EVAR, 0, 6, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 373, -1 },
    { B_EVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 375, -1 },
    { B_SVAR, 0, 9, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 374, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2050 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 377, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 376, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2059 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 379, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 378, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2068 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 381, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 380, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2077 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2088 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 383, -1 },
    { B_SEQ, 0, -1, 2097 },
    { B_SEQ, 0, -1, 2102 },
    { B_SEQ, 0, -1, 2107 },
    { B_SEQ, 0, -1, 2112 },
    { B_SEQ, 0, -1, 2117 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 384, -1 },
    { B_EVAR, 0, 8, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 385, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 386, -1 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 387, -1 },
    { B_EVAR, 0, 6, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 388, -1 },
    { B_EVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 390, -1 },
    { B_SVAR, 0, 9, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 389, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2125 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 392, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 391, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2134 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 394, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 393, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2143 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 396, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 395, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2152 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Go", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2163 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 398, -1 },
    { B_SEQ, 0, -1, 2172 },
    { B_SEQ, 0, -1, 2177 },
    { B_SEQ, 0, -1, 2182 },
    { B_SEQ, 0, -1, 2187 },
    { B_SEQ, 0, -1, 2192 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Instruction", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 399, -1 },
    { B_EVAR, 0, 8, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 400, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "CurrSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 401, -1 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextSymb", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 402, -1 },
    { B_EVAR, 0, 6, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "NextState", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 403, -1 },
    { B_EVAR, 0, 7, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Movement", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 405, -1 },
    { B_SVAR, 0, 9, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 404, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "State", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2200 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 407, -1 },
    { B_EVAR, 0, 0, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 406, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2209 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 409, -1 },
    { B_EVAR, 0, 1, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 408, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2218 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 411, -1 },
    { B_EVAR, 0, 2, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 410, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2227 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2236 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 413, -1 },
    { B_EVAR, 0, 5, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 412, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "RightTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2239 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2252 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 415, -1 },
    { B_EVAR, 0, 4, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 414, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "Symbol", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2255 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2268 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 417, -1 },
    { B_EVAR, 0, 3, -1 },
    { B_END, 0, -1, -1 },
    { B_CONST, 0, 416, -1 },
    { B_END, 0, -1, -1 },
    { B_ATOM, "LeftTape", -1, -1 },
    { B_END, 0, -1, -1 },
    { B_SEQ, 0, -1, 2271 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 },
    { B_END, 0, -1, -1 }
};

static T *CONSTS[418];
static const short CONST_SUB[418] = { 6, 13, 28, 30, 42, 47, 49, 51, 56, 58, 60, 65, 67, 69, 74, 76, 78, 83, 85, 87, 89, 101, 106, 108, 110, 115, 117, 119, 124, 126, 128, 133, 135, 137, 142, 144, 146, 148, 160, 165, 167, 169, 174, 176, 178, 183, 185, 187, 192, 194, 196, 201, 203, 205, 207, 219, 224, 226, 228, 233, 235, 237, 242, 244, 246, 251, 253, 255, 260, 262, 264, 266, 277, 282, 284, 286, 291, 293, 295, 300, 302, 304, 309, 311, 313, 318, 320, 322, 324, 326, 328, 330, 332, 334, 341, 343, 345, 347, 402, 417, 419, 428, 430, 437, 439, 446, 448, 455, 457, 459, 471, 475, 477, 482, 487, 492, 497, 504, 506, 513, 515, 522, 524, 531, 533, 556, 571, 573, 582, 584, 591, 593, 600, 602, 609, 611, 613, 625, 630, 635, 640, 645, 650, 657, 659, 666, 668, 675, 677, 684, 686, 697, 712, 714, 723, 725, 732, 734, 741, 743, 750, 752, 754, 766, 771, 776, 781, 786, 791, 798, 800, 807, 809, 816, 818, 825, 827, 842, 847, 852, 857, 862, 867, 882, 887, 892, 897, 902, 907, 918, 933, 935, 944, 946, 953, 955, 962, 964, 971, 973, 975, 987, 992, 996, 998, 1003, 1008, 1013, 1020, 1022, 1029, 1031, 1038, 1040, 1047, 1049, 1077, 1092, 1094, 1103, 1105, 1112, 1114, 1121, 1123, 1130, 1132, 1134, 1146, 1151, 1156, 1161, 1166, 1171, 1178, 1180, 1187, 1189, 1196, 1198, 1205, 1207, 1218, 1233, 1235, 1244, 1246, 1253, 1255, 1262, 1264, 1271, 1273, 1275, 1287, 1292, 1297, 1302, 1307, 1312, 1319, 1321, 1328, 1330, 1337, 1339, 1346, 1348, 1363, 1368, 1373, 1378, 1383, 1388, 1403, 1408, 1413, 1418, 1423, 1428, 1441, 1443, 1458, 1460, 1468, 1470, 1477, 1479, 1488, 1490, 1498, 1500, 1507, 1509, 1524, 1526, 1534, 1536, 1543, 1545, 1554, 1556, 1563, 1565, 1572, 1574, 1594, 1596, 1611, 1613, 1620, 1622, 1631, 1633, 1648, 1650, 1657, 1659, 1668, 1670, 1677, 1679, 1687, 1689, 1696, 1698, 1713, 1715, 1722, 1724, 1733, 1735, 1751, 1753, 1767, 1769, 1792, 1797, 1802, 1807, 1812, 1817, 1832, 1837, 1842, 1847, 1852, 1857, 1889, 1891, 1898, 1900, 1907, 1909, 1916, 1918, 1929, 1941, 1943, 1955, 1960, 1965, 1970, 1975, 1980, 1991, 2006, 2008, 2020, 2025, 2030, 2035, 2040, 2045, 2052, 2054, 2061, 2063, 2070, 2072, 2079, 2081, 2083, 2095, 2100, 2105, 2110, 2115, 2120, 2127, 2129, 2136, 2138, 2145, 2147, 2154, 2156, 2158, 2170, 2175, 2180, 2185, 2190, 2195, 2202, 2204, 2211, 2213, 2220, 2222, 2229, 2231, 2241, 2243, 2257, 2259, 2273, 2275 };
static void build_consts(void) {
    T *dbs[1] = {0}, *dbe[1]; dbe[0] = UNBOUND;
    for (int k = 0; k < 418; k++) CONSTS[k] = blist(CONST_SUB[k], dbs, dbe, 0);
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
static T *fn_VT(T *a);
static T *fn_F124(T *a);
static T *fn_S6(T *a);
static T *fn_S7(T *a);
static T *fn_S21(T *a);
static T *fn_S20(T *a);
static T *fn_S9(T *a);
static T *fn_S19(T *a);
static T *fn_S18(T *a);
static T *fn_S11(T *a);
static T *fn_S17(T *a);
static T *fn_S16(T *a);
static T *fn_S15(T *a);
static T *fn_S14(T *a);
static T *fn_S13(T *a);
static T *fn_S12(T *a);
static T *fn_S10(T *a);
static T *fn_S8(T *a);
static T *fn_S4(T *a);
static T *fn_S5(T *a);
static T *fn_S3(T *a);
static T *fn_S2(T *a);
static T *fn_S1(T *a);
enum {
    FN_VT = 0,
    FN_F124 = 1,
    FN_S6 = 2,
    FN_S7 = 3,
    FN_S21 = 4,
    FN_S20 = 5,
    FN_S9 = 6,
    FN_S19 = 7,
    FN_S18 = 8,
    FN_S11 = 9,
    FN_S17 = 10,
    FN_S16 = 11,
    FN_S15 = 12,
    FN_S14 = 13,
    FN_S13 = 14,
    FN_S12 = 15,
    FN_S10 = 16,
    FN_S8 = 17,
    FN_S4 = 18,
    FN_S5 = 19,
    FN_S3 = 20,
    FN_S2 = 21,
    FN_S1 = 22
};
static T *run_fn(int f, T *a) {
  for (;;) {
    switch (f) {
    case FN_VT: { /* VT */
      for (;;) {
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf0;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf0;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's') goto Lf0;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = v2->sib; }
            else if (bs[0]->name != v2->name) goto Lf0;
            v2 = v2->sib;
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
        if (v0) goto Lf0;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *t = mk('s', bs[0]->name, 0);
          if (p) p->sib = t; else h = t; p = t; }
        { T *x = CONSTS[0], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *t = mk('s', bs[0]->name, 0);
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
          f = FN_F124; a = h; goto next_fn;
        }
        Lf0: ;
      }
      rpop(3);
    }
    fprintf(stderr, "VT: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_F124: { /* F124 */
      for (;;) {
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[7].name) goto Lf1;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf1;
        { T *v1 = v0->sub;
          if (v1) goto Lf1;
          if (v1) goto Lf1;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf1;
        if (be[0] == UNBOUND) { bs[0] = v0; be[0] = v0->sib; }
        else if (bs[0]->name != v0->name) goto Lf1;
        v0 = v0->sib;
        if (be[1] == UNBOUND) { bs[1] = v0; be[1] = 0; }
        else if (!teq(bs[1], be[1])) goto Lf1;
        v0 = 0;
        if (v0) goto Lf1;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *x = CONSTS[1], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[3], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *x = CONSTS[93], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *x = CONSTS[97], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *ha4 = 0, *pa4 = 0;
                rpush(&ha4, 1); rpush(&pa4, 1);
                { T *t = mk('s', bs[0]->name, 0);
                  if (pa4) pa4->sib = t; else ha4 = t; pa4 = t; }
                {
                  T *seg = bs[1], *end = be[1];
                  if (end == 0) { if (seg) { if (pa4) pa4->sib = seg; else ha4 = seg; } }
                  else { T *last = 0;
                    for (T *x = seg; x != end; x = x->sib) {
                      T *c = mk(x->kind, x->name, x->sub);
                      if (last) last->sib = c; else if (pa4) pa4->sib = c; else ha4 = c;
                      last = c; }
                    if (last) pa4 = last; }
                }
                rpop(2);
                { T *seg = fn_S1(ha4), *end = 0, *last = 0;
                  for (T *x = seg; x != end; x = x->sib) {
                    T *c = mk(x->kind, x->name, x->sub);
                    if (last) last->sib = c; else if (p3) p3->sib = c; else h3 = c;
                    last = c; }
                  if (last) p3 = last; }
              }
              { T *ha4 = 0, *pa4 = 0;
                rpush(&ha4, 1); rpush(&pa4, 1);
                { T *t = mk('s', bs[0]->name, 0);
                  if (pa4) pa4->sib = t; else ha4 = t; pa4 = t; }
                {
                  T *seg = bs[1], *end = be[1];
                  if (end == 0) { if (seg) { if (pa4) pa4->sib = seg; else ha4 = seg; } }
                  else { T *last = 0;
                    for (T *x = seg; x != end; x = x->sib) {
                      T *c = mk(x->kind, x->name, x->sub);
                      if (last) last->sib = c; else if (pa4) pa4->sib = c; else ha4 = c;
                      last = c; }
                    if (last) pa4 = last; }
                }
                rpop(2);
                { T *seg = fn_S2(ha4), *end = 0, *last = 0;
                  for (T *x = seg; x != end; x = x->sib) {
                    T *c = mk(x->kind, x->name, x->sub);
                    if (last) last->sib = c; else if (p3) p3->sib = c; else h3 = c;
                    last = c; }
                  if (last) p3 = last; }
              }
              { T *ha4 = 0, *pa4 = 0;
                rpush(&ha4, 1); rpush(&pa4, 1);
                { T *t = mk('s', bs[0]->name, 0);
                  if (pa4) pa4->sib = t; else ha4 = t; pa4 = t; }
                {
                  T *seg = bs[1], *end = be[1];
                  if (end == 0) { if (seg) { if (pa4) pa4->sib = seg; else ha4 = seg; } }
                  else { T *last = 0;
                    for (T *x = seg; x != end; x = x->sib) {
                      T *c = mk(x->kind, x->name, x->sub);
                      if (last) last->sib = c; else if (pa4) pa4->sib = c; else ha4 = c;
                      last = c; }
                    if (last) pa4 = last; }
                }
                rpop(2);
                T *seg = fn_S3(ha4), *end = 0;
                if (seg) { if (p3) p3->sib = seg; else h3 = seg; }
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
        { T *t = mk('s', bs[0]->name, 0);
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
        if (!v0 || v0->kind != 's' || v0->name != PATS[13].name) goto Lf2;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf2;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf2;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf2;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf2;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's') goto Lf2;
                if (be[0] == UNBOUND) { bs[0] = v4; be[0] = v4->sib; }
                else if (bs[0]->name != v4->name) goto Lf2;
                v4 = v4->sib;
                if (be[1] == UNBOUND) { bs[1] = v4; be[1] = 0; }
                else if (!teq(bs[1], be[1])) goto Lf2;
                v4 = 0;
                if (v4) goto Lf2;
                if (v4) goto Lf2;
              }
              v3 = v3->sib;
              if (be[2] == UNBOUND) { bs[2] = v3; be[2] = 0; }
              else if (!teq(bs[2], be[2])) goto Lf2;
              v3 = 0;
              if (v3) goto Lf2;
              if (v3) goto Lf2;
            }
            v2 = v2->sib;
            if (v2) goto Lf2;
            if (v2) goto Lf2;
          }
          v1 = v1->sib;
          if (v1) goto Lf2;
          if (v1) goto Lf2;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf2;
        if (be[3] == UNBOUND) { bs[3] = v0; be[3] = v0->sib; }
        else if (bs[3]->name != v0->name) goto Lf2;
        v0 = v0->sib;
        if (be[4] == UNBOUND) { bs[4] = v0; be[4] = 0; }
        else if (!teq(bs[4], be[4])) goto Lf2;
        v0 = 0;
        if (v0) goto Lf2;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          {
            T *seg = bs[2], *end = be[2];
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
            T *seg = bs[1], *end = be[1];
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
        { T *t = mk('s', bs[0]->name, 0);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          f = FN_S4; a = h; goto next_fn;
        }
        Lf2: ;
      }
      rpop(3);
    }
    {
      T *bs[5] = {0}, *be[5];
      for (int j = 0; j < 5; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 5); rpush(be, 5);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[28].name) goto Lf3;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf3;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf3;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf3;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf3;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's') goto Lf3;
                if (be[0] == UNBOUND) { bs[0] = v4; be[0] = v4->sib; }
                else if (bs[0]->name != v4->name) goto Lf3;
                v4 = v4->sib;
                if (be[1] == UNBOUND) { bs[1] = v4; be[1] = 0; }
                else if (!teq(bs[1], be[1])) goto Lf3;
                v4 = 0;
                if (v4) goto Lf3;
                if (v4) goto Lf3;
              }
              v3 = v3->sib;
              if (be[2] == UNBOUND) { bs[2] = v3; be[2] = 0; }
              else if (!teq(bs[2], be[2])) goto Lf3;
              v3 = 0;
              if (v3) goto Lf3;
              if (v3) goto Lf3;
            }
            v2 = v2->sib;
            if (v2) goto Lf3;
            if (v2) goto Lf3;
          }
          v1 = v1->sib;
          if (v1) goto Lf3;
          if (v1) goto Lf3;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf3;
        if (be[3] == UNBOUND) { bs[3] = v0; be[3] = v0->sib; }
        else if (bs[3]->name != v0->name) goto Lf3;
        v0 = v0->sib;
        if (be[4] == UNBOUND) { bs[4] = v0; be[4] = 0; }
        else if (!teq(bs[4], be[4])) goto Lf3;
        v0 = 0;
        if (v0) goto Lf3;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          {
            T *seg = bs[2], *end = be[2];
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
            T *seg = bs[1], *end = be[1];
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
        { T *t = mk('s', bs[0]->name, 0);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          f = FN_S6; a = h; goto next_fn;
        }
        Lf3: ;
      }
      rpop(3);
    }
    {
      T *bs[4] = {0}, *be[4];
      for (int j = 0; j < 4; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 4); rpush(be, 4);
      { T *v0 = a;
        if (!v0 || v0->kind != 's') goto Lf4;
        if (be[0] == UNBOUND) { bs[0] = v0; be[0] = v0->sib; }
        else if (bs[0]->name != v0->name) goto Lf4;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf4;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf4;
          v1 = 0;
          if (v1) goto Lf4;
          if (v1) goto Lf4;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf4;
        if (be[2] == UNBOUND) { bs[2] = v0; be[2] = v0->sib; }
        else if (bs[2]->name != v0->name) goto Lf4;
        v0 = v0->sib;
        if (be[3] == UNBOUND) { bs[3] = v0; be[3] = 0; }
        else if (!teq(bs[3], be[3])) goto Lf4;
        v0 = 0;
        if (v0) goto Lf4;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf4: ;
      }
      rpop(3);
    }
    fprintf(stderr, "F124: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S6: { /* S6 */
      for (;;) {
    {
      T *bs[4] = {0}, *be[4];
      for (int j = 0; j < 4; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 4); rpush(be, 4);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf5;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf5;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf5;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[60].name) goto Lf5;
              v3 = v3->sib;
              if (!v3 || v3->kind != 'b') goto Lf5;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[64].name) goto Lf5;
                v4 = v4->sib;
                if (be[0] == UNBOUND) { bs[0] = v4; be[0] = 0; }
                else if (!teq(bs[0], be[0])) goto Lf5;
                v4 = 0;
                if (v4) goto Lf5;
                if (v4) goto Lf5;
              }
              v3 = v3->sib;
              if (be[1] == UNBOUND) { bs[1] = v3; be[1] = 0; }
              else if (!teq(bs[1], be[1])) goto Lf5;
              v3 = 0;
              if (v3) goto Lf5;
              if (v3) goto Lf5;
            }
            v2 = v2->sib;
            if (be[2] == UNBOUND) { bs[2] = v2; be[2] = 0; }
            else if (!teq(bs[2], be[2])) goto Lf5;
            v2 = 0;
            if (v2) goto Lf5;
            if (v2) goto Lf5;
          }
          v1 = v1->sib;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf5;
          v1 = 0;
          if (v1) goto Lf5;
          if (v1) goto Lf5;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf5;
        { T *v1 = v0->sub;
          if (v1) goto Lf5;
          if (v1) goto Lf5;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[52].name) goto Lf5;
        v0 = v0->sib;
        if (v0) goto Lf5;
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
            T *seg = bs[2], *end = be[2];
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
            T *seg = bs[1], *end = be[1];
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
          T *seg = bs[0], *end = be[0];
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
          f = FN_S7; a = h; goto next_fn;
        }
        Lf5: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf6;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf6;
          v1 = 0;
          if (v1) goto Lf6;
          if (v1) goto Lf6;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf6;
        { T *v1 = v0->sub;
          if (v1) goto Lf6;
          if (v1) goto Lf6;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[70].name) goto Lf6;
        v0 = v0->sib;
        if (v0) goto Lf6;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf6: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf7;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf7;
          v1 = 0;
          if (v1) goto Lf7;
          if (v1) goto Lf7;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf7;
        { T *v1 = v0->sub;
          if (v1) goto Lf7;
          if (v1) goto Lf7;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[77].name) goto Lf7;
        v0 = v0->sib;
        if (v0) goto Lf7;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf7: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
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
          if (v1) goto Lf8;
          if (v1) goto Lf8;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[84].name) goto Lf8;
        v0 = v0->sib;
        if (v0) goto Lf8;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf8: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf9;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf9;
          v1 = 0;
          if (v1) goto Lf9;
          if (v1) goto Lf9;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf9;
        { T *v1 = v0->sub;
          if (v1) goto Lf9;
          if (v1) goto Lf9;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[91].name) goto Lf9;
        v0 = v0->sib;
        if (v0) goto Lf9;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf9: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf10;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf10;
          v1 = 0;
          if (v1) goto Lf10;
          if (v1) goto Lf10;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf10;
        { T *v1 = v0->sub;
          if (v1) goto Lf10;
          if (v1) goto Lf10;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[98].name) goto Lf10;
        v0 = v0->sib;
        if (v0) goto Lf10;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf10: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf11;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf11;
          v1 = 0;
          if (v1) goto Lf11;
          if (v1) goto Lf11;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf11;
        { T *v1 = v0->sub;
          if (v1) goto Lf11;
          if (v1) goto Lf11;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[105].name) goto Lf11;
        v0 = v0->sib;
        if (v0) goto Lf11;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf11: ;
      }
      rpop(3);
    }
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf12;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf12;
          v1 = 0;
          if (v1) goto Lf12;
          if (v1) goto Lf12;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf12;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf12;
          v1 = 0;
          if (v1) goto Lf12;
          if (v1) goto Lf12;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[112].name) goto Lf12;
        v0 = v0->sib;
        if (v0) goto Lf12;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf12: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S6: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S7: { /* S7 */
      for (;;) {
    {
      T *bs[9] = {0}, *be[9];
      for (int j = 0; j < 9; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 9); rpush(be, 9);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf13;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf13;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf13;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[130].name) goto Lf13;
              v3 = v3->sib;
              if (v3) goto Lf13;
              if (v3) goto Lf13;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 's') goto Lf13;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = v2->sib; }
            else if (bs[0]->name != v2->name) goto Lf13;
            v2 = v2->sib;
            if (v2) goto Lf13;
            if (v2) goto Lf13;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf13;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf13;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[135].name) goto Lf13;
              v3 = v3->sib;
              if (v3) goto Lf13;
              if (v3) goto Lf13;
            }
            v2 = v2->sib;
            if (be[1] == UNBOUND) { bs[1] = v2; be[1] = 0; }
            else if (!teq(bs[1], be[1])) goto Lf13;
            v2 = 0;
            if (v2) goto Lf13;
            if (v2) goto Lf13;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf13;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf13;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[140].name) goto Lf13;
              v3 = v3->sib;
              if (v3) goto Lf13;
              if (v3) goto Lf13;
            }
            v2 = v2->sib;
            if (be[2] == UNBOUND) { bs[2] = v2; be[2] = 0; }
            else if (!teq(bs[2], be[2])) goto Lf13;
            v2 = 0;
            if (v2) goto Lf13;
            if (v2) goto Lf13;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf13;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf13;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[145].name) goto Lf13;
              v3 = v3->sib;
              if (v3) goto Lf13;
              if (v3) goto Lf13;
            }
            v2 = v2->sib;
            if (be[3] == UNBOUND) { bs[3] = v2; be[3] = 0; }
            else if (!teq(bs[3], be[3])) goto Lf13;
            v2 = 0;
            if (v2) goto Lf13;
            if (v2) goto Lf13;
          }
          v1 = v1->sib;
          if (v1) goto Lf13;
          if (v1) goto Lf13;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf13;
        { T *v1 = v0->sub;
          if (be[4] == UNBOUND) { bs[4] = v1; be[4] = 0; }
          else if (!teq(bs[4], be[4])) goto Lf13;
          v1 = 0;
          if (v1) goto Lf13;
          if (v1) goto Lf13;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf13;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf13;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[154].name) goto Lf13;
            v2 = v2->sib;
            if (be[5] == UNBOUND) { bs[5] = v2; be[5] = 0; }
            else if (!teq(bs[5], be[5])) goto Lf13;
            v2 = 0;
            if (v2) goto Lf13;
            if (v2) goto Lf13;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf13;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[157].name) goto Lf13;
            v2 = v2->sib;
            if (be[6] == UNBOUND) { bs[6] = v2; be[6] = 0; }
            else if (!teq(bs[6], be[6])) goto Lf13;
            v2 = 0;
            if (v2) goto Lf13;
            if (v2) goto Lf13;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf13;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[160].name) goto Lf13;
            v2 = v2->sib;
            if (be[7] == UNBOUND) { bs[7] = v2; be[7] = 0; }
            else if (!teq(bs[7], be[7])) goto Lf13;
            v2 = 0;
            if (v2) goto Lf13;
            if (v2) goto Lf13;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf13;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[163].name) goto Lf13;
            v2 = v2->sib;
            if (be[8] == UNBOUND) { bs[8] = v2; be[8] = 0; }
            else if (!teq(bs[8], be[8])) goto Lf13;
            v2 = 0;
            if (v2) goto Lf13;
            if (v2) goto Lf13;
          }
          v1 = v1->sib;
          if (v1) goto Lf13;
          if (v1) goto Lf13;
        }
        v0 = v0->sib;
        if (v0) goto Lf13;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *x = CONSTS[98], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[100], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *ha4 = 0, *pa4 = 0;
                rpush(&ha4, 1); rpush(&pa4, 1);
                {
                  T *seg = bs[4], *end = be[4];
                  if (end == 0) { if (seg) { if (pa4) pa4->sib = seg; else ha4 = seg; } }
                  else { T *last = 0;
                    for (T *x = seg; x != end; x = x->sib) {
                      T *c = mk(x->kind, x->name, x->sub);
                      if (last) last->sib = c; else if (pa4) pa4->sib = c; else ha4 = c;
                      last = c; }
                    if (last) pa4 = last; }
                }
                rpop(2);
                { T *seg = fn_S8(ha4), *end = 0, *last = 0;
                  for (T *x = seg; x != end; x = x->sib) {
                    T *c = mk(x->kind, x->name, x->sub);
                    if (last) last->sib = c; else if (p3) p3->sib = c; else h3 = c;
                    last = c; }
                  if (last) p3 = last; }
              }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[102], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                { T *t = mk('s', bs[0]->name, 0);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                rpop(2);
                T *t = mk('b', 0, h4);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[104], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[1], *end = be[1];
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
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[106], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[2], *end = be[2];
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
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[108], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[3], *end = be[3];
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
        { T *x = CONSTS[109], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[110], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *x = CONSTS[112], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[113], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[5], *end = be[5];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[114], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[6], *end = be[6];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[115], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[7], *end = be[7];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[116], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[8], *end = be[8];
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
          {
            T *seg = bs[4], *end = be[4];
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
          { T *x = CONSTS[118], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *t = mk('s', bs[0]->name, 0);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[120], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          {
            T *seg = bs[1], *end = be[1];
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
          { T *x = CONSTS[122], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          {
            T *seg = bs[2], *end = be[2];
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
          { T *x = CONSTS[124], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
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
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          f = FN_F124; a = h; goto next_fn;
        }
        Lf13: ;
      }
      rpop(3);
    }
    {
      T *bs[5] = {0}, *be[5];
      for (int j = 0; j < 5; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 5); rpush(be, 5);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf14;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf14;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf14;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[177].name) goto Lf14;
              v3 = v3->sib;
              if (v3) goto Lf14;
              if (v3) goto Lf14;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 's') goto Lf14;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = v2->sib; }
            else if (bs[0]->name != v2->name) goto Lf14;
            v2 = v2->sib;
            if (v2) goto Lf14;
            if (v2) goto Lf14;
          }
          v1 = v1->sib;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf14;
          v1 = 0;
          if (v1) goto Lf14;
          if (v1) goto Lf14;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf14;
        { T *v1 = v0->sub;
          if (be[2] == UNBOUND) { bs[2] = v1; be[2] = 0; }
          else if (!teq(bs[2], be[2])) goto Lf14;
          v1 = 0;
          if (v1) goto Lf14;
          if (v1) goto Lf14;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf14;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf14;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[184].name) goto Lf14;
            v2 = v2->sib;
            if (be[3] == UNBOUND) { bs[3] = v2; be[3] = 0; }
            else if (!teq(bs[3], be[3])) goto Lf14;
            v2 = 0;
            if (v2) goto Lf14;
            if (v2) goto Lf14;
          }
          v1 = v1->sib;
          if (be[4] == UNBOUND) { bs[4] = v1; be[4] = 0; }
          else if (!teq(bs[4], be[4])) goto Lf14;
          v1 = 0;
          if (v1) goto Lf14;
          if (v1) goto Lf14;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf14;
        if (be[0] == UNBOUND) { bs[0] = v0; be[0] = v0->sib; }
        else if (bs[0]->name != v0->name) goto Lf14;
        v0 = v0->sib;
        if (v0) goto Lf14;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          {
            T *seg = bs[1], *end = be[1];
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
            T *seg = bs[2], *end = be[2];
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
            T *seg = bs[4], *end = be[4];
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
        { T *t = mk('s', bs[0]->name, 0);
          if (p) p->sib = t; else h = t; p = t; }
        {
          T *seg = bs[3], *end = be[3];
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
          f = FN_S9; a = h; goto next_fn;
        }
        Lf14: ;
      }
      rpop(3);
    }
    {
      T *bs[10] = {0}, *be[10];
      for (int j = 0; j < 10; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 10); rpush(be, 10);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf15;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf15;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf15;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[200].name) goto Lf15;
              v3 = v3->sib;
              if (v3) goto Lf15;
              if (v3) goto Lf15;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 's') goto Lf15;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = v2->sib; }
            else if (bs[0]->name != v2->name) goto Lf15;
            v2 = v2->sib;
            if (v2) goto Lf15;
            if (v2) goto Lf15;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf15;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf15;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[205].name) goto Lf15;
              v3 = v3->sib;
              if (v3) goto Lf15;
              if (v3) goto Lf15;
            }
            v2 = v2->sib;
            if (be[1] == UNBOUND) { bs[1] = v2; be[1] = 0; }
            else if (!teq(bs[1], be[1])) goto Lf15;
            v2 = 0;
            if (v2) goto Lf15;
            if (v2) goto Lf15;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf15;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf15;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[210].name) goto Lf15;
              v3 = v3->sib;
              if (v3) goto Lf15;
              if (v3) goto Lf15;
            }
            v2 = v2->sib;
            if (be[2] == UNBOUND) { bs[2] = v2; be[2] = 0; }
            else if (!teq(bs[2], be[2])) goto Lf15;
            v2 = 0;
            if (v2) goto Lf15;
            if (v2) goto Lf15;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf15;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf15;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[215].name) goto Lf15;
              v3 = v3->sib;
              if (v3) goto Lf15;
              if (v3) goto Lf15;
            }
            v2 = v2->sib;
            if (be[3] == UNBOUND) { bs[3] = v2; be[3] = 0; }
            else if (!teq(bs[3], be[3])) goto Lf15;
            v2 = 0;
            if (v2) goto Lf15;
            if (v2) goto Lf15;
          }
          v1 = v1->sib;
          if (v1) goto Lf15;
          if (v1) goto Lf15;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf15;
        { T *v1 = v0->sub;
          if (be[4] == UNBOUND) { bs[4] = v1; be[4] = 0; }
          else if (!teq(bs[4], be[4])) goto Lf15;
          v1 = 0;
          if (v1) goto Lf15;
          if (v1) goto Lf15;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf15;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf15;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[224].name) goto Lf15;
            v2 = v2->sib;
            if (be[5] == UNBOUND) { bs[5] = v2; be[5] = 0; }
            else if (!teq(bs[5], be[5])) goto Lf15;
            v2 = 0;
            if (v2) goto Lf15;
            if (v2) goto Lf15;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf15;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[227].name) goto Lf15;
            v2 = v2->sib;
            if (be[6] == UNBOUND) { bs[6] = v2; be[6] = 0; }
            else if (!teq(bs[6], be[6])) goto Lf15;
            v2 = 0;
            if (v2) goto Lf15;
            if (v2) goto Lf15;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf15;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[230].name) goto Lf15;
            v2 = v2->sib;
            if (be[7] == UNBOUND) { bs[7] = v2; be[7] = 0; }
            else if (!teq(bs[7], be[7])) goto Lf15;
            v2 = 0;
            if (v2) goto Lf15;
            if (v2) goto Lf15;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf15;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[233].name) goto Lf15;
            v2 = v2->sib;
            if (be[8] == UNBOUND) { bs[8] = v2; be[8] = 0; }
            else if (!teq(bs[8], be[8])) goto Lf15;
            v2 = 0;
            if (v2) goto Lf15;
            if (v2) goto Lf15;
          }
          v1 = v1->sib;
          if (v1) goto Lf15;
          if (v1) goto Lf15;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf15;
        if (be[9] == UNBOUND) { bs[9] = v0; be[9] = v0->sib; }
        else if (bs[9]->name != v0->name) goto Lf15;
        v0 = v0->sib;
        if (v0) goto Lf15;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *x = CONSTS[125], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[127], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *ha4 = 0, *pa4 = 0;
                rpush(&ha4, 1); rpush(&pa4, 1);
                {
                  T *seg = bs[4], *end = be[4];
                  if (end == 0) { if (seg) { if (pa4) pa4->sib = seg; else ha4 = seg; } }
                  else { T *last = 0;
                    for (T *x = seg; x != end; x = x->sib) {
                      T *c = mk(x->kind, x->name, x->sub);
                      if (last) last->sib = c; else if (pa4) pa4->sib = c; else ha4 = c;
                      last = c; }
                    if (last) pa4 = last; }
                }
                rpop(2);
                { T *seg = fn_S20(ha4), *end = 0, *last = 0;
                  for (T *x = seg; x != end; x = x->sib) {
                    T *c = mk(x->kind, x->name, x->sub);
                    if (last) last->sib = c; else if (p3) p3->sib = c; else h3 = c;
                    last = c; }
                  if (last) p3 = last; }
              }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[129], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                { T *t = mk('s', bs[0]->name, 0);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                rpop(2);
                T *t = mk('b', 0, h4);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[131], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[1], *end = be[1];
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
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[133], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[2], *end = be[2];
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
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[135], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[3], *end = be[3];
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
        { T *x = CONSTS[136], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[137], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[138], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *t = mk('s', bs[9]->name, 0);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              rpop(2);
              T *t = mk('b', 0, h3);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[139], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[5], *end = be[5];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[140], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[6], *end = be[6];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[141], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[7], *end = be[7];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[142], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[8], *end = be[8];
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
          {
            T *seg = bs[4], *end = be[4];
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
          { T *x = CONSTS[144], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *t = mk('s', bs[0]->name, 0);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[146], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          {
            T *seg = bs[1], *end = be[1];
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
          { T *x = CONSTS[148], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          {
            T *seg = bs[2], *end = be[2];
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
          { T *x = CONSTS[150], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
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
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          f = FN_F124; a = h; goto next_fn;
        }
        Lf15: ;
      }
      rpop(3);
    }
    {
      T *bs[10] = {0}, *be[10];
      for (int j = 0; j < 10; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 10); rpush(be, 10);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf16;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf16;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf16;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[249].name) goto Lf16;
              v3 = v3->sib;
              if (v3) goto Lf16;
              if (v3) goto Lf16;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 's') goto Lf16;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = v2->sib; }
            else if (bs[0]->name != v2->name) goto Lf16;
            v2 = v2->sib;
            if (v2) goto Lf16;
            if (v2) goto Lf16;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf16;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf16;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[254].name) goto Lf16;
              v3 = v3->sib;
              if (v3) goto Lf16;
              if (v3) goto Lf16;
            }
            v2 = v2->sib;
            if (be[1] == UNBOUND) { bs[1] = v2; be[1] = 0; }
            else if (!teq(bs[1], be[1])) goto Lf16;
            v2 = 0;
            if (v2) goto Lf16;
            if (v2) goto Lf16;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf16;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf16;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[259].name) goto Lf16;
              v3 = v3->sib;
              if (v3) goto Lf16;
              if (v3) goto Lf16;
            }
            v2 = v2->sib;
            if (be[2] == UNBOUND) { bs[2] = v2; be[2] = 0; }
            else if (!teq(bs[2], be[2])) goto Lf16;
            v2 = 0;
            if (v2) goto Lf16;
            if (v2) goto Lf16;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf16;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf16;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[264].name) goto Lf16;
              v3 = v3->sib;
              if (v3) goto Lf16;
              if (v3) goto Lf16;
            }
            v2 = v2->sib;
            if (be[3] == UNBOUND) { bs[3] = v2; be[3] = 0; }
            else if (!teq(bs[3], be[3])) goto Lf16;
            v2 = 0;
            if (v2) goto Lf16;
            if (v2) goto Lf16;
          }
          v1 = v1->sib;
          if (v1) goto Lf16;
          if (v1) goto Lf16;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf16;
        { T *v1 = v0->sub;
          if (be[4] == UNBOUND) { bs[4] = v1; be[4] = 0; }
          else if (!teq(bs[4], be[4])) goto Lf16;
          v1 = 0;
          if (v1) goto Lf16;
          if (v1) goto Lf16;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf16;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf16;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[273].name) goto Lf16;
            v2 = v2->sib;
            if (be[5] == UNBOUND) { bs[5] = v2; be[5] = 0; }
            else if (!teq(bs[5], be[5])) goto Lf16;
            v2 = 0;
            if (v2) goto Lf16;
            if (v2) goto Lf16;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf16;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[276].name) goto Lf16;
            v2 = v2->sib;
            if (be[6] == UNBOUND) { bs[6] = v2; be[6] = 0; }
            else if (!teq(bs[6], be[6])) goto Lf16;
            v2 = 0;
            if (v2) goto Lf16;
            if (v2) goto Lf16;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf16;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[279].name) goto Lf16;
            v2 = v2->sib;
            if (be[7] == UNBOUND) { bs[7] = v2; be[7] = 0; }
            else if (!teq(bs[7], be[7])) goto Lf16;
            v2 = 0;
            if (v2) goto Lf16;
            if (v2) goto Lf16;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf16;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[282].name) goto Lf16;
            v2 = v2->sib;
            if (be[8] == UNBOUND) { bs[8] = v2; be[8] = 0; }
            else if (!teq(bs[8], be[8])) goto Lf16;
            v2 = 0;
            if (v2) goto Lf16;
            if (v2) goto Lf16;
          }
          v1 = v1->sib;
          if (v1) goto Lf16;
          if (v1) goto Lf16;
        }
        v0 = v0->sib;
        if (be[9] == UNBOUND) { bs[9] = v0; be[9] = 0; }
        else if (!teq(bs[9], be[9])) goto Lf16;
        v0 = 0;
        if (v0) goto Lf16;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *x = CONSTS[151], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[153], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *ha4 = 0, *pa4 = 0;
                rpush(&ha4, 1); rpush(&pa4, 1);
                {
                  T *seg = bs[4], *end = be[4];
                  if (end == 0) { if (seg) { if (pa4) pa4->sib = seg; else ha4 = seg; } }
                  else { T *last = 0;
                    for (T *x = seg; x != end; x = x->sib) {
                      T *c = mk(x->kind, x->name, x->sub);
                      if (last) last->sib = c; else if (pa4) pa4->sib = c; else ha4 = c;
                      last = c; }
                    if (last) pa4 = last; }
                }
                rpop(2);
                { T *seg = fn_S21(ha4), *end = 0, *last = 0;
                  for (T *x = seg; x != end; x = x->sib) {
                    T *c = mk(x->kind, x->name, x->sub);
                    if (last) last->sib = c; else if (p3) p3->sib = c; else h3 = c;
                    last = c; }
                  if (last) p3 = last; }
              }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[155], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                { T *t = mk('s', bs[0]->name, 0);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                rpop(2);
                T *t = mk('b', 0, h4);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[157], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[1], *end = be[1];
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
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[159], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[2], *end = be[2];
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
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[161], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[3], *end = be[3];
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
        { T *x = CONSTS[162], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[163], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[164], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[9], *end = be[9];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[165], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[5], *end = be[5];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[166], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[6], *end = be[6];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[167], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[7], *end = be[7];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[168], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[8], *end = be[8];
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
          {
            T *seg = bs[4], *end = be[4];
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
          { T *x = CONSTS[170], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *t = mk('s', bs[0]->name, 0);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[172], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          {
            T *seg = bs[1], *end = be[1];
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
          { T *x = CONSTS[174], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          {
            T *seg = bs[2], *end = be[2];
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
          { T *x = CONSTS[176], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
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
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          f = FN_F124; a = h; goto next_fn;
        }
        Lf16: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S7: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S21: { /* S21 */
      for (;;) {
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (v0) goto Lf17;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf17: ;
      }
      rpop(3);
    }
    {
      T *bs[7] = {0}, *be[7];
      for (int j = 0; j < 7; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 7); rpush(be, 7);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf18;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf18;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[292].name) goto Lf18;
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf18;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[299].name) goto Lf18;
              v3 = v3->sib;
              if (be[0] == UNBOUND) { bs[0] = v3; be[0] = 0; }
              else if (!teq(bs[0], be[0])) goto Lf18;
              v3 = 0;
              if (v3) goto Lf18;
              if (v3) goto Lf18;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf18;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[302].name) goto Lf18;
              v3 = v3->sib;
              if (be[1] == UNBOUND) { bs[1] = v3; be[1] = 0; }
              else if (!teq(bs[1], be[1])) goto Lf18;
              v3 = 0;
              if (v3) goto Lf18;
              if (v3) goto Lf18;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf18;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[305].name) goto Lf18;
              v3 = v3->sib;
              if (be[2] == UNBOUND) { bs[2] = v3; be[2] = 0; }
              else if (!teq(bs[2], be[2])) goto Lf18;
              v3 = 0;
              if (v3) goto Lf18;
              if (v3) goto Lf18;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf18;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[308].name) goto Lf18;
              v3 = v3->sib;
              if (be[3] == UNBOUND) { bs[3] = v3; be[3] = 0; }
              else if (!teq(bs[3], be[3])) goto Lf18;
              v3 = 0;
              if (v3) goto Lf18;
              if (v3) goto Lf18;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf18;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[311].name) goto Lf18;
              v3 = v3->sib;
              if (be[4] == UNBOUND) { bs[4] = v3; be[4] = 0; }
              else if (!teq(bs[4], be[4])) goto Lf18;
              v3 = 0;
              if (v3) goto Lf18;
              if (v3) goto Lf18;
            }
            v2 = v2->sib;
            if (v2) goto Lf18;
            if (v2) goto Lf18;
          }
          v1 = v1->sib;
          if (be[5] == UNBOUND) { bs[5] = v1; be[5] = 0; }
          else if (!teq(bs[5], be[5])) goto Lf18;
          v1 = 0;
          if (v1) goto Lf18;
          if (v1) goto Lf18;
        }
        v0 = v0->sib;
        if (be[6] == UNBOUND) { bs[6] = v0; be[6] = 0; }
        else if (!teq(bs[6], be[6])) goto Lf18;
        v0 = 0;
        if (v0) goto Lf18;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[177], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[178], *t = mk(x->kind, x->name, x->sub);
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[179], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[1], *end = be[1];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[180], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[2], *end = be[2];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[181], *t = mk(x->kind, x->name, x->sub);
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[182], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[4], *end = be[4];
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
          rpop(2);
          rpop(3);
          return h;
        }
        Lf18: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S21: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S20: { /* S20 */
      for (;;) {
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (v0) goto Lf19;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf19: ;
      }
      rpop(3);
    }
    {
      T *bs[7] = {0}, *be[7];
      for (int j = 0; j < 7; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 7); rpush(be, 7);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf20;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf20;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[321].name) goto Lf20;
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf20;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[328].name) goto Lf20;
              v3 = v3->sib;
              if (be[0] == UNBOUND) { bs[0] = v3; be[0] = 0; }
              else if (!teq(bs[0], be[0])) goto Lf20;
              v3 = 0;
              if (v3) goto Lf20;
              if (v3) goto Lf20;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf20;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[331].name) goto Lf20;
              v3 = v3->sib;
              if (be[1] == UNBOUND) { bs[1] = v3; be[1] = 0; }
              else if (!teq(bs[1], be[1])) goto Lf20;
              v3 = 0;
              if (v3) goto Lf20;
              if (v3) goto Lf20;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf20;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[334].name) goto Lf20;
              v3 = v3->sib;
              if (be[2] == UNBOUND) { bs[2] = v3; be[2] = 0; }
              else if (!teq(bs[2], be[2])) goto Lf20;
              v3 = 0;
              if (v3) goto Lf20;
              if (v3) goto Lf20;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf20;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[337].name) goto Lf20;
              v3 = v3->sib;
              if (be[3] == UNBOUND) { bs[3] = v3; be[3] = 0; }
              else if (!teq(bs[3], be[3])) goto Lf20;
              v3 = 0;
              if (v3) goto Lf20;
              if (v3) goto Lf20;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf20;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[340].name) goto Lf20;
              v3 = v3->sib;
              if (be[4] == UNBOUND) { bs[4] = v3; be[4] = 0; }
              else if (!teq(bs[4], be[4])) goto Lf20;
              v3 = 0;
              if (v3) goto Lf20;
              if (v3) goto Lf20;
            }
            v2 = v2->sib;
            if (v2) goto Lf20;
            if (v2) goto Lf20;
          }
          v1 = v1->sib;
          if (be[5] == UNBOUND) { bs[5] = v1; be[5] = 0; }
          else if (!teq(bs[5], be[5])) goto Lf20;
          v1 = 0;
          if (v1) goto Lf20;
          if (v1) goto Lf20;
        }
        v0 = v0->sib;
        if (be[6] == UNBOUND) { bs[6] = v0; be[6] = 0; }
        else if (!teq(bs[6], be[6])) goto Lf20;
        v0 = 0;
        if (v0) goto Lf20;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[183], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[184], *t = mk(x->kind, x->name, x->sub);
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[185], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[1], *end = be[1];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[186], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[2], *end = be[2];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[187], *t = mk(x->kind, x->name, x->sub);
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[188], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[4], *end = be[4];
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
          rpop(2);
          rpop(3);
          return h;
        }
        Lf20: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S20: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S9: { /* S9 */
      for (;;) {
    {
      T *bs[8] = {0}, *be[8];
      for (int j = 0; j < 8; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 8); rpush(be, 8);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf21;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf21;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf21;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[355].name) goto Lf21;
              v3 = v3->sib;
              if (v3) goto Lf21;
              if (v3) goto Lf21;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf21;
            v2 = 0;
            if (v2) goto Lf21;
            if (v2) goto Lf21;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf21;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf21;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[360].name) goto Lf21;
              v3 = v3->sib;
              if (v3) goto Lf21;
              if (v3) goto Lf21;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 's') goto Lf21;
            if (be[1] == UNBOUND) { bs[1] = v2; be[1] = v2->sib; }
            else if (bs[1]->name != v2->name) goto Lf21;
            v2 = v2->sib;
            if (v2) goto Lf21;
            if (v2) goto Lf21;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf21;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf21;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[365].name) goto Lf21;
              v3 = v3->sib;
              if (v3) goto Lf21;
              if (v3) goto Lf21;
            }
            v2 = v2->sib;
            if (be[2] == UNBOUND) { bs[2] = v2; be[2] = 0; }
            else if (!teq(bs[2], be[2])) goto Lf21;
            v2 = 0;
            if (v2) goto Lf21;
            if (v2) goto Lf21;
          }
          v1 = v1->sib;
          if (v1) goto Lf21;
          if (v1) goto Lf21;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf21;
        { T *v1 = v0->sub;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf21;
          v1 = 0;
          if (v1) goto Lf21;
          if (v1) goto Lf21;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf21;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf21;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[373].name) goto Lf21;
            v2 = v2->sib;
            if (be[4] == UNBOUND) { bs[4] = v2; be[4] = 0; }
            else if (!teq(bs[4], be[4])) goto Lf21;
            v2 = 0;
            if (v2) goto Lf21;
            if (v2) goto Lf21;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf21;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[376].name) goto Lf21;
            v2 = v2->sib;
            if (be[5] == UNBOUND) { bs[5] = v2; be[5] = 0; }
            else if (!teq(bs[5], be[5])) goto Lf21;
            v2 = 0;
            if (v2) goto Lf21;
            if (v2) goto Lf21;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf21;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[379].name) goto Lf21;
            v2 = v2->sib;
            if (be[6] == UNBOUND) { bs[6] = v2; be[6] = 0; }
            else if (!teq(bs[6], be[6])) goto Lf21;
            v2 = 0;
            if (v2) goto Lf21;
            if (v2) goto Lf21;
          }
          v1 = v1->sib;
          if (v1) goto Lf21;
          if (v1) goto Lf21;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf21;
        if (be[7] == UNBOUND) { bs[7] = v0; be[7] = v0->sib; }
        else if (bs[7]->name != v0->name) goto Lf21;
        v0 = v0->sib;
        if (v0) goto Lf21;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *x = CONSTS[189], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[191], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *ha4 = 0, *pa4 = 0;
                rpush(&ha4, 1); rpush(&pa4, 1);
                {
                  T *seg = bs[3], *end = be[3];
                  if (end == 0) { if (seg) { if (pa4) pa4->sib = seg; else ha4 = seg; } }
                  else { T *last = 0;
                    for (T *x = seg; x != end; x = x->sib) {
                      T *c = mk(x->kind, x->name, x->sub);
                      if (last) last->sib = c; else if (pa4) pa4->sib = c; else ha4 = c;
                      last = c; }
                    if (last) pa4 = last; }
                }
                rpop(2);
                { T *seg = fn_S10(ha4), *end = 0, *last = 0;
                  for (T *x = seg; x != end; x = x->sib) {
                    T *c = mk(x->kind, x->name, x->sub);
                    if (last) last->sib = c; else if (p3) p3->sib = c; else h3 = c;
                    last = c; }
                  if (last) p3 = last; }
              }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[193], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                { T *t = mk('s', bs[7]->name, 0);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                rpop(2);
                T *t = mk('b', 0, h4);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[195], *t = mk(x->kind, x->name, x->sub);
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
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[197], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                { T *t = mk('s', bs[1]->name, 0);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                rpop(2);
                T *t = mk('b', 0, h4);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[199], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[2], *end = be[2];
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
        { T *x = CONSTS[200], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[201], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[202], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *t = mk('s', bs[7]->name, 0);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              rpop(2);
              T *t = mk('b', 0, h3);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *x = CONSTS[204], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[205], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[4], *end = be[4];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[206], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[5], *end = be[5];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[207], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[6], *end = be[6];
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
          { T *x = CONSTS[209], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *t = mk('s', bs[7]->name, 0);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[211], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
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
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[213], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *t = mk('s', bs[1]->name, 0);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[215], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          {
            T *seg = bs[2], *end = be[2];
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
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          f = FN_F124; a = h; goto next_fn;
        }
        Lf21: ;
      }
      rpop(3);
    }
    {
      T *bs[9] = {0}, *be[9];
      for (int j = 0; j < 9; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 9); rpush(be, 9);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf22;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf22;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf22;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[395].name) goto Lf22;
              v3 = v3->sib;
              if (v3) goto Lf22;
              if (v3) goto Lf22;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf22;
            v2 = 0;
            if (v2) goto Lf22;
            if (v2) goto Lf22;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf22;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf22;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[400].name) goto Lf22;
              v3 = v3->sib;
              if (v3) goto Lf22;
              if (v3) goto Lf22;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 's') goto Lf22;
            if (be[1] == UNBOUND) { bs[1] = v2; be[1] = v2->sib; }
            else if (bs[1]->name != v2->name) goto Lf22;
            v2 = v2->sib;
            if (v2) goto Lf22;
            if (v2) goto Lf22;
          }
          v1 = v1->sib;
          if (be[2] == UNBOUND) { bs[2] = v1; be[2] = 0; }
          else if (!teq(bs[2], be[2])) goto Lf22;
          v1 = 0;
          if (v1) goto Lf22;
          if (v1) goto Lf22;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf22;
        { T *v1 = v0->sub;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf22;
          v1 = 0;
          if (v1) goto Lf22;
          if (v1) goto Lf22;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf22;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf22;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[409].name) goto Lf22;
            v2 = v2->sib;
            if (be[4] == UNBOUND) { bs[4] = v2; be[4] = 0; }
            else if (!teq(bs[4], be[4])) goto Lf22;
            v2 = 0;
            if (v2) goto Lf22;
            if (v2) goto Lf22;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf22;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[412].name) goto Lf22;
            v2 = v2->sib;
            if (be[5] == UNBOUND) { bs[5] = v2; be[5] = 0; }
            else if (!teq(bs[5], be[5])) goto Lf22;
            v2 = 0;
            if (v2) goto Lf22;
            if (v2) goto Lf22;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf22;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[415].name) goto Lf22;
            v2 = v2->sib;
            if (be[6] == UNBOUND) { bs[6] = v2; be[6] = 0; }
            else if (!teq(bs[6], be[6])) goto Lf22;
            v2 = 0;
            if (v2) goto Lf22;
            if (v2) goto Lf22;
          }
          v1 = v1->sib;
          if (be[7] == UNBOUND) { bs[7] = v1; be[7] = 0; }
          else if (!teq(bs[7], be[7])) goto Lf22;
          v1 = 0;
          if (v1) goto Lf22;
          if (v1) goto Lf22;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf22;
        if (be[8] == UNBOUND) { bs[8] = v0; be[8] = v0->sib; }
        else if (bs[8]->name != v0->name) goto Lf22;
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf22;
        if (be[1] == UNBOUND) { bs[1] = v0; be[1] = v0->sib; }
        else if (bs[1]->name != v0->name) goto Lf22;
        v0 = v0->sib;
        if (v0) goto Lf22;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          {
            T *seg = bs[2], *end = be[2];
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
            T *seg = bs[7], *end = be[7];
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
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          {
            T *seg = bs[4], *end = be[4];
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
        {
          T *seg = bs[6], *end = be[6];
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
          f = FN_S11; a = h; goto next_fn;
        }
        Lf22: ;
      }
      rpop(3);
    }
    {
      T *bs[9] = {0}, *be[9];
      for (int j = 0; j < 9; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 9); rpush(be, 9);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf23;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf23;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf23;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[431].name) goto Lf23;
              v3 = v3->sib;
              if (v3) goto Lf23;
              if (v3) goto Lf23;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf23;
            v2 = 0;
            if (v2) goto Lf23;
            if (v2) goto Lf23;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf23;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf23;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[436].name) goto Lf23;
              v3 = v3->sib;
              if (v3) goto Lf23;
              if (v3) goto Lf23;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 's') goto Lf23;
            if (be[1] == UNBOUND) { bs[1] = v2; be[1] = v2->sib; }
            else if (bs[1]->name != v2->name) goto Lf23;
            v2 = v2->sib;
            if (v2) goto Lf23;
            if (v2) goto Lf23;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf23;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf23;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[441].name) goto Lf23;
              v3 = v3->sib;
              if (v3) goto Lf23;
              if (v3) goto Lf23;
            }
            v2 = v2->sib;
            if (be[2] == UNBOUND) { bs[2] = v2; be[2] = 0; }
            else if (!teq(bs[2], be[2])) goto Lf23;
            v2 = 0;
            if (v2) goto Lf23;
            if (v2) goto Lf23;
          }
          v1 = v1->sib;
          if (v1) goto Lf23;
          if (v1) goto Lf23;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf23;
        { T *v1 = v0->sub;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf23;
          v1 = 0;
          if (v1) goto Lf23;
          if (v1) goto Lf23;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf23;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf23;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[449].name) goto Lf23;
            v2 = v2->sib;
            if (be[4] == UNBOUND) { bs[4] = v2; be[4] = 0; }
            else if (!teq(bs[4], be[4])) goto Lf23;
            v2 = 0;
            if (v2) goto Lf23;
            if (v2) goto Lf23;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf23;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[452].name) goto Lf23;
            v2 = v2->sib;
            if (be[5] == UNBOUND) { bs[5] = v2; be[5] = 0; }
            else if (!teq(bs[5], be[5])) goto Lf23;
            v2 = 0;
            if (v2) goto Lf23;
            if (v2) goto Lf23;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf23;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[455].name) goto Lf23;
            v2 = v2->sib;
            if (be[6] == UNBOUND) { bs[6] = v2; be[6] = 0; }
            else if (!teq(bs[6], be[6])) goto Lf23;
            v2 = 0;
            if (v2) goto Lf23;
            if (v2) goto Lf23;
          }
          v1 = v1->sib;
          if (v1) goto Lf23;
          if (v1) goto Lf23;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf23;
        if (be[7] == UNBOUND) { bs[7] = v0; be[7] = v0->sib; }
        else if (bs[7]->name != v0->name) goto Lf23;
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf23;
        if (be[8] == UNBOUND) { bs[8] = v0; be[8] = v0->sib; }
        else if (bs[8]->name != v0->name) goto Lf23;
        v0 = v0->sib;
        if (v0) goto Lf23;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *x = CONSTS[216], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[218], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *ha4 = 0, *pa4 = 0;
                rpush(&ha4, 1); rpush(&pa4, 1);
                {
                  T *seg = bs[3], *end = be[3];
                  if (end == 0) { if (seg) { if (pa4) pa4->sib = seg; else ha4 = seg; } }
                  else { T *last = 0;
                    for (T *x = seg; x != end; x = x->sib) {
                      T *c = mk(x->kind, x->name, x->sub);
                      if (last) last->sib = c; else if (pa4) pa4->sib = c; else ha4 = c;
                      last = c; }
                    if (last) pa4 = last; }
                }
                rpop(2);
                { T *seg = fn_S18(ha4), *end = 0, *last = 0;
                  for (T *x = seg; x != end; x = x->sib) {
                    T *c = mk(x->kind, x->name, x->sub);
                    if (last) last->sib = c; else if (p3) p3->sib = c; else h3 = c;
                    last = c; }
                  if (last) p3 = last; }
              }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[220], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                { T *t = mk('s', bs[7]->name, 0);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                rpop(2);
                T *t = mk('b', 0, h4);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[222], *t = mk(x->kind, x->name, x->sub);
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
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[224], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                { T *t = mk('s', bs[1]->name, 0);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                rpop(2);
                T *t = mk('b', 0, h4);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[226], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[2], *end = be[2];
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
        { T *x = CONSTS[227], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[228], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[229], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *t = mk('s', bs[7]->name, 0);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              rpop(2);
              T *t = mk('b', 0, h3);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[230], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *t = mk('s', bs[8]->name, 0);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              rpop(2);
              T *t = mk('b', 0, h3);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[231], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[4], *end = be[4];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[232], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[5], *end = be[5];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[233], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[6], *end = be[6];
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
          { T *x = CONSTS[235], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *t = mk('s', bs[7]->name, 0);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[237], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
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
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[239], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *t = mk('s', bs[1]->name, 0);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[241], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          {
            T *seg = bs[2], *end = be[2];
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
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          f = FN_F124; a = h; goto next_fn;
        }
        Lf23: ;
      }
      rpop(3);
    }
    {
      T *bs[9] = {0}, *be[9];
      for (int j = 0; j < 9; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 9); rpush(be, 9);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf24;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf24;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf24;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[471].name) goto Lf24;
              v3 = v3->sib;
              if (v3) goto Lf24;
              if (v3) goto Lf24;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf24;
            v2 = 0;
            if (v2) goto Lf24;
            if (v2) goto Lf24;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf24;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf24;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[476].name) goto Lf24;
              v3 = v3->sib;
              if (v3) goto Lf24;
              if (v3) goto Lf24;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 's') goto Lf24;
            if (be[1] == UNBOUND) { bs[1] = v2; be[1] = v2->sib; }
            else if (bs[1]->name != v2->name) goto Lf24;
            v2 = v2->sib;
            if (v2) goto Lf24;
            if (v2) goto Lf24;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf24;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf24;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[481].name) goto Lf24;
              v3 = v3->sib;
              if (v3) goto Lf24;
              if (v3) goto Lf24;
            }
            v2 = v2->sib;
            if (be[2] == UNBOUND) { bs[2] = v2; be[2] = 0; }
            else if (!teq(bs[2], be[2])) goto Lf24;
            v2 = 0;
            if (v2) goto Lf24;
            if (v2) goto Lf24;
          }
          v1 = v1->sib;
          if (v1) goto Lf24;
          if (v1) goto Lf24;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf24;
        { T *v1 = v0->sub;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf24;
          v1 = 0;
          if (v1) goto Lf24;
          if (v1) goto Lf24;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf24;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf24;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[489].name) goto Lf24;
            v2 = v2->sib;
            if (be[4] == UNBOUND) { bs[4] = v2; be[4] = 0; }
            else if (!teq(bs[4], be[4])) goto Lf24;
            v2 = 0;
            if (v2) goto Lf24;
            if (v2) goto Lf24;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf24;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[492].name) goto Lf24;
            v2 = v2->sib;
            if (be[5] == UNBOUND) { bs[5] = v2; be[5] = 0; }
            else if (!teq(bs[5], be[5])) goto Lf24;
            v2 = 0;
            if (v2) goto Lf24;
            if (v2) goto Lf24;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf24;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[495].name) goto Lf24;
            v2 = v2->sib;
            if (be[6] == UNBOUND) { bs[6] = v2; be[6] = 0; }
            else if (!teq(bs[6], be[6])) goto Lf24;
            v2 = 0;
            if (v2) goto Lf24;
            if (v2) goto Lf24;
          }
          v1 = v1->sib;
          if (v1) goto Lf24;
          if (v1) goto Lf24;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf24;
        if (be[7] == UNBOUND) { bs[7] = v0; be[7] = v0->sib; }
        else if (bs[7]->name != v0->name) goto Lf24;
        v0 = v0->sib;
        if (be[8] == UNBOUND) { bs[8] = v0; be[8] = 0; }
        else if (!teq(bs[8], be[8])) goto Lf24;
        v0 = 0;
        if (v0) goto Lf24;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *x = CONSTS[242], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[244], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *ha4 = 0, *pa4 = 0;
                rpush(&ha4, 1); rpush(&pa4, 1);
                {
                  T *seg = bs[3], *end = be[3];
                  if (end == 0) { if (seg) { if (pa4) pa4->sib = seg; else ha4 = seg; } }
                  else { T *last = 0;
                    for (T *x = seg; x != end; x = x->sib) {
                      T *c = mk(x->kind, x->name, x->sub);
                      if (last) last->sib = c; else if (pa4) pa4->sib = c; else ha4 = c;
                      last = c; }
                    if (last) pa4 = last; }
                }
                rpop(2);
                { T *seg = fn_S19(ha4), *end = 0, *last = 0;
                  for (T *x = seg; x != end; x = x->sib) {
                    T *c = mk(x->kind, x->name, x->sub);
                    if (last) last->sib = c; else if (p3) p3->sib = c; else h3 = c;
                    last = c; }
                  if (last) p3 = last; }
              }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[246], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                { T *t = mk('s', bs[7]->name, 0);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                rpop(2);
                T *t = mk('b', 0, h4);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[248], *t = mk(x->kind, x->name, x->sub);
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
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[250], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                { T *t = mk('s', bs[1]->name, 0);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                rpop(2);
                T *t = mk('b', 0, h4);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[252], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[2], *end = be[2];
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
        { T *x = CONSTS[253], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[254], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[255], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *t = mk('s', bs[7]->name, 0);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              rpop(2);
              T *t = mk('b', 0, h3);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[256], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[8], *end = be[8];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[257], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[4], *end = be[4];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[258], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[5], *end = be[5];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[259], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[6], *end = be[6];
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
          { T *x = CONSTS[261], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *t = mk('s', bs[7]->name, 0);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[263], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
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
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[265], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *t = mk('s', bs[1]->name, 0);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[267], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          {
            T *seg = bs[2], *end = be[2];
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
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          f = FN_F124; a = h; goto next_fn;
        }
        Lf24: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S9: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S19: { /* S19 */
      for (;;) {
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (v0) goto Lf25;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf25: ;
      }
      rpop(3);
    }
    {
      T *bs[7] = {0}, *be[7];
      for (int j = 0; j < 7; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 7); rpush(be, 7);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf26;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf26;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[505].name) goto Lf26;
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf26;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[512].name) goto Lf26;
              v3 = v3->sib;
              if (be[0] == UNBOUND) { bs[0] = v3; be[0] = 0; }
              else if (!teq(bs[0], be[0])) goto Lf26;
              v3 = 0;
              if (v3) goto Lf26;
              if (v3) goto Lf26;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf26;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[515].name) goto Lf26;
              v3 = v3->sib;
              if (be[1] == UNBOUND) { bs[1] = v3; be[1] = 0; }
              else if (!teq(bs[1], be[1])) goto Lf26;
              v3 = 0;
              if (v3) goto Lf26;
              if (v3) goto Lf26;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf26;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[518].name) goto Lf26;
              v3 = v3->sib;
              if (be[2] == UNBOUND) { bs[2] = v3; be[2] = 0; }
              else if (!teq(bs[2], be[2])) goto Lf26;
              v3 = 0;
              if (v3) goto Lf26;
              if (v3) goto Lf26;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf26;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[521].name) goto Lf26;
              v3 = v3->sib;
              if (be[3] == UNBOUND) { bs[3] = v3; be[3] = 0; }
              else if (!teq(bs[3], be[3])) goto Lf26;
              v3 = 0;
              if (v3) goto Lf26;
              if (v3) goto Lf26;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf26;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[524].name) goto Lf26;
              v3 = v3->sib;
              if (be[4] == UNBOUND) { bs[4] = v3; be[4] = 0; }
              else if (!teq(bs[4], be[4])) goto Lf26;
              v3 = 0;
              if (v3) goto Lf26;
              if (v3) goto Lf26;
            }
            v2 = v2->sib;
            if (v2) goto Lf26;
            if (v2) goto Lf26;
          }
          v1 = v1->sib;
          if (be[5] == UNBOUND) { bs[5] = v1; be[5] = 0; }
          else if (!teq(bs[5], be[5])) goto Lf26;
          v1 = 0;
          if (v1) goto Lf26;
          if (v1) goto Lf26;
        }
        v0 = v0->sib;
        if (be[6] == UNBOUND) { bs[6] = v0; be[6] = 0; }
        else if (!teq(bs[6], be[6])) goto Lf26;
        v0 = 0;
        if (v0) goto Lf26;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[268], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[269], *t = mk(x->kind, x->name, x->sub);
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[270], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[1], *end = be[1];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[271], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[2], *end = be[2];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[272], *t = mk(x->kind, x->name, x->sub);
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[273], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[4], *end = be[4];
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
          rpop(2);
          rpop(3);
          return h;
        }
        Lf26: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S19: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S18: { /* S18 */
      for (;;) {
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (v0) goto Lf27;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf27: ;
      }
      rpop(3);
    }
    {
      T *bs[7] = {0}, *be[7];
      for (int j = 0; j < 7; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 7); rpush(be, 7);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf28;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf28;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[534].name) goto Lf28;
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf28;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[541].name) goto Lf28;
              v3 = v3->sib;
              if (be[0] == UNBOUND) { bs[0] = v3; be[0] = 0; }
              else if (!teq(bs[0], be[0])) goto Lf28;
              v3 = 0;
              if (v3) goto Lf28;
              if (v3) goto Lf28;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf28;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[544].name) goto Lf28;
              v3 = v3->sib;
              if (be[1] == UNBOUND) { bs[1] = v3; be[1] = 0; }
              else if (!teq(bs[1], be[1])) goto Lf28;
              v3 = 0;
              if (v3) goto Lf28;
              if (v3) goto Lf28;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf28;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[547].name) goto Lf28;
              v3 = v3->sib;
              if (be[2] == UNBOUND) { bs[2] = v3; be[2] = 0; }
              else if (!teq(bs[2], be[2])) goto Lf28;
              v3 = 0;
              if (v3) goto Lf28;
              if (v3) goto Lf28;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf28;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[550].name) goto Lf28;
              v3 = v3->sib;
              if (be[3] == UNBOUND) { bs[3] = v3; be[3] = 0; }
              else if (!teq(bs[3], be[3])) goto Lf28;
              v3 = 0;
              if (v3) goto Lf28;
              if (v3) goto Lf28;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf28;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[553].name) goto Lf28;
              v3 = v3->sib;
              if (be[4] == UNBOUND) { bs[4] = v3; be[4] = 0; }
              else if (!teq(bs[4], be[4])) goto Lf28;
              v3 = 0;
              if (v3) goto Lf28;
              if (v3) goto Lf28;
            }
            v2 = v2->sib;
            if (v2) goto Lf28;
            if (v2) goto Lf28;
          }
          v1 = v1->sib;
          if (be[5] == UNBOUND) { bs[5] = v1; be[5] = 0; }
          else if (!teq(bs[5], be[5])) goto Lf28;
          v1 = 0;
          if (v1) goto Lf28;
          if (v1) goto Lf28;
        }
        v0 = v0->sib;
        if (be[6] == UNBOUND) { bs[6] = v0; be[6] = 0; }
        else if (!teq(bs[6], be[6])) goto Lf28;
        v0 = 0;
        if (v0) goto Lf28;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[274], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[275], *t = mk(x->kind, x->name, x->sub);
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[276], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[1], *end = be[1];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[277], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[2], *end = be[2];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[278], *t = mk(x->kind, x->name, x->sub);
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[279], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[4], *end = be[4];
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
          rpop(2);
          rpop(3);
          return h;
        }
        Lf28: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S18: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S11: { /* S11 */
      for (;;) {
    {
      T *bs[5] = {0}, *be[5];
      for (int j = 0; j < 5; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 5); rpush(be, 5);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf29;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf29;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf29;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[567].name) goto Lf29;
              v3 = v3->sib;
              if (v3) goto Lf29;
              if (v3) goto Lf29;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf29;
            v2 = 0;
            if (v2) goto Lf29;
            if (v2) goto Lf29;
          }
          v1 = v1->sib;
          if (v1) goto Lf29;
          if (v1) goto Lf29;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf29;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf29;
          v1 = 0;
          if (v1) goto Lf29;
          if (v1) goto Lf29;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf29;
        { T *v1 = v0->sub;
          if (be[2] == UNBOUND) { bs[2] = v1; be[2] = 0; }
          else if (!teq(bs[2], be[2])) goto Lf29;
          v1 = 0;
          if (v1) goto Lf29;
          if (v1) goto Lf29;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf29;
        { T *v1 = v0->sub;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf29;
          v1 = 0;
          if (v1) goto Lf29;
          if (v1) goto Lf29;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf29;
        { T *v1 = v0->sub;
          if (be[4] == UNBOUND) { bs[4] = v1; be[4] = 0; }
          else if (!teq(bs[4], be[4])) goto Lf29;
          v1 = 0;
          if (v1) goto Lf29;
          if (v1) goto Lf29;
        }
        v0 = v0->sib;
        if (v0) goto Lf29;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf29: ;
      }
      rpop(3);
    }
    {
      T *bs[9] = {0}, *be[9];
      for (int j = 0; j < 9; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 9); rpush(be, 9);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf30;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf30;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf30;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[591].name) goto Lf30;
              v3 = v3->sib;
              if (v3) goto Lf30;
              if (v3) goto Lf30;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf30;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf30;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[597].name) goto Lf30;
                v4 = v4->sib;
                if (v4) goto Lf30;
                if (v4) goto Lf30;
              }
              v3 = v3->sib;
              if (!v3 || v3->kind != 'b') goto Lf30;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 'b') goto Lf30;
                { T *v5 = v4->sub;
                  if (!v5 || v5->kind != 's' || v5->name != PATS[602].name) goto Lf30;
                  v5 = v5->sib;
                  if (v5) goto Lf30;
                  if (v5) goto Lf30;
                }
                v4 = v4->sib;
                if (!v4 || v4->kind != 's') goto Lf30;
                if (be[0] == UNBOUND) { bs[0] = v4; be[0] = v4->sib; }
                else if (bs[0]->name != v4->name) goto Lf30;
                v4 = v4->sib;
                if (v4) goto Lf30;
                if (v4) goto Lf30;
              }
              v3 = v3->sib;
              if (be[1] == UNBOUND) { bs[1] = v3; be[1] = 0; }
              else if (!teq(bs[1], be[1])) goto Lf30;
              v3 = 0;
              if (v3) goto Lf30;
              if (v3) goto Lf30;
            }
            v2 = v2->sib;
            if (be[2] == UNBOUND) { bs[2] = v2; be[2] = 0; }
            else if (!teq(bs[2], be[2])) goto Lf30;
            v2 = 0;
            if (v2) goto Lf30;
            if (v2) goto Lf30;
          }
          v1 = v1->sib;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf30;
          v1 = 0;
          if (v1) goto Lf30;
          if (v1) goto Lf30;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf30;
        { T *v1 = v0->sub;
          if (be[4] == UNBOUND) { bs[4] = v1; be[4] = 0; }
          else if (!teq(bs[4], be[4])) goto Lf30;
          v1 = 0;
          if (v1) goto Lf30;
          if (v1) goto Lf30;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf30;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf30;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf30;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[612].name) goto Lf30;
              v3 = v3->sib;
              if (v3) goto Lf30;
              if (v3) goto Lf30;
            }
            v2 = v2->sib;
            if (be[5] == UNBOUND) { bs[5] = v2; be[5] = 0; }
            else if (!teq(bs[5], be[5])) goto Lf30;
            v2 = 0;
            if (v2) goto Lf30;
            if (v2) goto Lf30;
          }
          v1 = v1->sib;
          if (be[6] == UNBOUND) { bs[6] = v1; be[6] = 0; }
          else if (!teq(bs[6], be[6])) goto Lf30;
          v1 = 0;
          if (v1) goto Lf30;
          if (v1) goto Lf30;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf30;
        { T *v1 = v0->sub;
          if (be[7] == UNBOUND) { bs[7] = v1; be[7] = 0; }
          else if (!teq(bs[7], be[7])) goto Lf30;
          v1 = 0;
          if (v1) goto Lf30;
          if (v1) goto Lf30;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf30;
        { T *v1 = v0->sub;
          if (be[8] == UNBOUND) { bs[8] = v1; be[8] = 0; }
          else if (!teq(bs[8], be[8])) goto Lf30;
          v1 = 0;
          if (v1) goto Lf30;
          if (v1) goto Lf30;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[582].name) goto Lf30;
        v0 = v0->sib;
        if (v0) goto Lf30;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[281], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *ha2 = 0, *pa2 = 0;
            rpush(&ha2, 1); rpush(&pa2, 1);
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[283], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                { T *h5 = 0, *p5 = 0;
                  rpush(&h5, 1); rpush(&p5, 1);
                  { T *x = CONSTS[285], *t = mk(x->kind, x->name, x->sub);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  { T *h6 = 0, *p6 = 0;
                    rpush(&h6, 1); rpush(&p6, 1);
                    { T *x = CONSTS[287], *t = mk(x->kind, x->name, x->sub);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    { T *t = mk('s', bs[0]->name, 0);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    rpop(2);
                    T *t = mk('b', 0, h6);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  {
                    T *seg = bs[1], *end = be[1];
                    if (end == 0) { if (seg) { if (p5) p5->sib = seg; else h5 = seg; } }
                    else { T *last = 0;
                      for (T *x = seg; x != end; x = x->sib) {
                        T *c = mk(x->kind, x->name, x->sub);
                        if (last) last->sib = c; else if (p5) p5->sib = c; else h5 = c;
                        last = c; }
                      if (last) p5 = last; }
                  }
                  rpop(2);
                  T *t = mk('b', 0, h5);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[2], *end = be[2];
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
              if (pa2) pa2->sib = t; else ha2 = t; pa2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              {
                T *seg = bs[4], *end = be[4];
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
              if (pa2) pa2->sib = t; else ha2 = t; pa2 = t; }
            {
              T *seg = bs[8], *end = be[8];
              if (end == 0) { if (seg) { if (pa2) pa2->sib = seg; else ha2 = seg; } }
              else { T *last = 0;
                for (T *x = seg; x != end; x = x->sib) {
                  T *c = mk(x->kind, x->name, x->sub);
                  if (last) last->sib = c; else if (pa2) pa2->sib = c; else ha2 = c;
                  last = c; }
                if (last) pa2 = last; }
            }
            rpop(2);
            T *seg = fn_S12(ha2), *end = 0;
            if (seg) { if (p1) p1->sib = seg; else h1 = seg; }
          }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[289], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[291], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[293], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *ha4 = 0, *pa4 = 0;
                rpush(&ha4, 1); rpush(&pa4, 1);
                { T *h5 = 0, *p5 = 0;
                  rpush(&h5, 1); rpush(&p5, 1);
                  { T *h6 = 0, *p6 = 0;
                    rpush(&h6, 1); rpush(&p6, 1);
                    { T *x = CONSTS[295], *t = mk(x->kind, x->name, x->sub);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    { T *h7 = 0, *p7 = 0;
                      rpush(&h7, 1); rpush(&p7, 1);
                      { T *x = CONSTS[297], *t = mk(x->kind, x->name, x->sub);
                        if (p7) p7->sib = t; else h7 = t; p7 = t; }
                      { T *h8 = 0, *p8 = 0;
                        rpush(&h8, 1); rpush(&p8, 1);
                        { T *x = CONSTS[299], *t = mk(x->kind, x->name, x->sub);
                          if (p8) p8->sib = t; else h8 = t; p8 = t; }
                        { T *t = mk('s', bs[0]->name, 0);
                          if (p8) p8->sib = t; else h8 = t; p8 = t; }
                        rpop(2);
                        T *t = mk('b', 0, h8);
                        if (p7) p7->sib = t; else h7 = t; p7 = t; }
                      {
                        T *seg = bs[1], *end = be[1];
                        if (end == 0) { if (seg) { if (p7) p7->sib = seg; else h7 = seg; } }
                        else { T *last = 0;
                          for (T *x = seg; x != end; x = x->sib) {
                            T *c = mk(x->kind, x->name, x->sub);
                            if (last) last->sib = c; else if (p7) p7->sib = c; else h7 = c;
                            last = c; }
                          if (last) p7 = last; }
                      }
                      rpop(2);
                      T *t = mk('b', 0, h7);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    {
                      T *seg = bs[2], *end = be[2];
                      if (end == 0) { if (seg) { if (p6) p6->sib = seg; else h6 = seg; } }
                      else { T *last = 0;
                        for (T *x = seg; x != end; x = x->sib) {
                          T *c = mk(x->kind, x->name, x->sub);
                          if (last) last->sib = c; else if (p6) p6->sib = c; else h6 = c;
                          last = c; }
                        if (last) p6 = last; }
                    }
                    rpop(2);
                    T *t = mk('b', 0, h6);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  {
                    T *seg = bs[3], *end = be[3];
                    if (end == 0) { if (seg) { if (p5) p5->sib = seg; else h5 = seg; } }
                    else { T *last = 0;
                      for (T *x = seg; x != end; x = x->sib) {
                        T *c = mk(x->kind, x->name, x->sub);
                        if (last) last->sib = c; else if (p5) p5->sib = c; else h5 = c;
                        last = c; }
                      if (last) p5 = last; }
                  }
                  rpop(2);
                  T *t = mk('b', 0, h5);
                  if (pa4) pa4->sib = t; else ha4 = t; pa4 = t; }
                { T *h5 = 0, *p5 = 0;
                  rpush(&h5, 1); rpush(&p5, 1);
                  {
                    T *seg = bs[4], *end = be[4];
                    if (end == 0) { if (seg) { if (p5) p5->sib = seg; else h5 = seg; } }
                    else { T *last = 0;
                      for (T *x = seg; x != end; x = x->sib) {
                        T *c = mk(x->kind, x->name, x->sub);
                        if (last) last->sib = c; else if (p5) p5->sib = c; else h5 = c;
                        last = c; }
                      if (last) p5 = last; }
                  }
                  rpop(2);
                  T *t = mk('b', 0, h5);
                  if (pa4) pa4->sib = t; else ha4 = t; pa4 = t; }
                {
                  T *seg = bs[7], *end = be[7];
                  if (end == 0) { if (seg) { if (pa4) pa4->sib = seg; else ha4 = seg; } }
                  else { T *last = 0;
                    for (T *x = seg; x != end; x = x->sib) {
                      T *c = mk(x->kind, x->name, x->sub);
                      if (last) last->sib = c; else if (pa4) pa4->sib = c; else ha4 = c;
                      last = c; }
                    if (last) pa4 = last; }
                }
                rpop(2);
                T *seg = fn_S13(ha4), *end = 0;
                if (seg) { if (p3) p3->sib = seg; else h3 = seg; }
              }
              rpop(2);
              T *t = mk('b', 0, h3);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[301], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[5], *end = be[5];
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
          { T *x = CONSTS[303], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *t = mk('s', bs[0]->name, 0);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[305], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *ha2 = 0, *pa2 = 0;
            rpush(&ha2, 1); rpush(&pa2, 1);
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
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
              if (pa2) pa2->sib = t; else ha2 = t; pa2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              {
                T *seg = bs[2], *end = be[2];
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
              if (pa2) pa2->sib = t; else ha2 = t; pa2 = t; }
            {
              T *seg = bs[1], *end = be[1];
              if (end == 0) { if (seg) { if (pa2) pa2->sib = seg; else ha2 = seg; } }
              else { T *last = 0;
                for (T *x = seg; x != end; x = x->sib) {
                  T *c = mk(x->kind, x->name, x->sub);
                  if (last) last->sib = c; else if (pa2) pa2->sib = c; else ha2 = c;
                  last = c; }
                if (last) pa2 = last; }
            }
            rpop(2);
            T *seg = fn_S14(ha2), *end = 0;
            if (seg) { if (p1) p1->sib = seg; else h1 = seg; }
          }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          return h;
        }
        Lf30: ;
      }
      rpop(3);
    }
    {
      T *bs[9] = {0}, *be[9];
      for (int j = 0; j < 9; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 9); rpush(be, 9);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf31;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf31;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf31;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[632].name) goto Lf31;
              v3 = v3->sib;
              if (v3) goto Lf31;
              if (v3) goto Lf31;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf31;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf31;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[637].name) goto Lf31;
                v4 = v4->sib;
                if (v4) goto Lf31;
                if (v4) goto Lf31;
              }
              v3 = v3->sib;
              if (be[0] == UNBOUND) { bs[0] = v3; be[0] = 0; }
              else if (!teq(bs[0], be[0])) goto Lf31;
              v3 = 0;
              if (v3) goto Lf31;
              if (v3) goto Lf31;
            }
            v2 = v2->sib;
            if (be[1] == UNBOUND) { bs[1] = v2; be[1] = 0; }
            else if (!teq(bs[1], be[1])) goto Lf31;
            v2 = 0;
            if (v2) goto Lf31;
            if (v2) goto Lf31;
          }
          v1 = v1->sib;
          if (be[2] == UNBOUND) { bs[2] = v1; be[2] = 0; }
          else if (!teq(bs[2], be[2])) goto Lf31;
          v1 = 0;
          if (v1) goto Lf31;
          if (v1) goto Lf31;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf31;
        { T *v1 = v0->sub;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf31;
          v1 = 0;
          if (v1) goto Lf31;
          if (v1) goto Lf31;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf31;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf31;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf31;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[648].name) goto Lf31;
              v3 = v3->sib;
              if (v3) goto Lf31;
              if (v3) goto Lf31;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf31;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 'b') goto Lf31;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[653].name) goto Lf31;
                v4 = v4->sib;
                if (v4) goto Lf31;
                if (v4) goto Lf31;
              }
              v3 = v3->sib;
              if (!v3 || v3->kind != 's') goto Lf31;
              if (be[4] == UNBOUND) { bs[4] = v3; be[4] = v3->sib; }
              else if (bs[4]->name != v3->name) goto Lf31;
              v3 = v3->sib;
              if (v3) goto Lf31;
              if (v3) goto Lf31;
            }
            v2 = v2->sib;
            if (be[5] == UNBOUND) { bs[5] = v2; be[5] = 0; }
            else if (!teq(bs[5], be[5])) goto Lf31;
            v2 = 0;
            if (v2) goto Lf31;
            if (v2) goto Lf31;
          }
          v1 = v1->sib;
          if (be[6] == UNBOUND) { bs[6] = v1; be[6] = 0; }
          else if (!teq(bs[6], be[6])) goto Lf31;
          v1 = 0;
          if (v1) goto Lf31;
          if (v1) goto Lf31;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf31;
        { T *v1 = v0->sub;
          if (be[7] == UNBOUND) { bs[7] = v1; be[7] = 0; }
          else if (!teq(bs[7], be[7])) goto Lf31;
          v1 = 0;
          if (v1) goto Lf31;
          if (v1) goto Lf31;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf31;
        { T *v1 = v0->sub;
          if (be[8] == UNBOUND) { bs[8] = v1; be[8] = 0; }
          else if (!teq(bs[8], be[8])) goto Lf31;
          v1 = 0;
          if (v1) goto Lf31;
          if (v1) goto Lf31;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[623].name) goto Lf31;
        v0 = v0->sib;
        if (v0) goto Lf31;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[307], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *ha2 = 0, *pa2 = 0;
            rpush(&ha2, 1); rpush(&pa2, 1);
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[309], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                { T *h5 = 0, *p5 = 0;
                  rpush(&h5, 1); rpush(&p5, 1);
                  { T *x = CONSTS[311], *t = mk(x->kind, x->name, x->sub);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  {
                    T *seg = bs[0], *end = be[0];
                    if (end == 0) { if (seg) { if (p5) p5->sib = seg; else h5 = seg; } }
                    else { T *last = 0;
                      for (T *x = seg; x != end; x = x->sib) {
                        T *c = mk(x->kind, x->name, x->sub);
                        if (last) last->sib = c; else if (p5) p5->sib = c; else h5 = c;
                        last = c; }
                      if (last) p5 = last; }
                  }
                  rpop(2);
                  T *t = mk('b', 0, h5);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[1], *end = be[1];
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
              {
                T *seg = bs[2], *end = be[2];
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
              if (pa2) pa2->sib = t; else ha2 = t; pa2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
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
              if (pa2) pa2->sib = t; else ha2 = t; pa2 = t; }
            {
              T *seg = bs[8], *end = be[8];
              if (end == 0) { if (seg) { if (pa2) pa2->sib = seg; else ha2 = seg; } }
              else { T *last = 0;
                for (T *x = seg; x != end; x = x->sib) {
                  T *c = mk(x->kind, x->name, x->sub);
                  if (last) last->sib = c; else if (pa2) pa2->sib = c; else ha2 = c;
                  last = c; }
                if (last) pa2 = last; }
            }
            rpop(2);
            T *seg = fn_S15(ha2), *end = 0;
            if (seg) { if (p1) p1->sib = seg; else h1 = seg; }
          }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[313], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *ha2 = 0, *pa2 = 0;
            rpush(&ha2, 1); rpush(&pa2, 1);
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *x = CONSTS[315], *t = mk(x->kind, x->name, x->sub);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                { T *h5 = 0, *p5 = 0;
                  rpush(&h5, 1); rpush(&p5, 1);
                  { T *x = CONSTS[317], *t = mk(x->kind, x->name, x->sub);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  {
                    T *seg = bs[0], *end = be[0];
                    if (end == 0) { if (seg) { if (p5) p5->sib = seg; else h5 = seg; } }
                    else { T *last = 0;
                      for (T *x = seg; x != end; x = x->sib) {
                        T *c = mk(x->kind, x->name, x->sub);
                        if (last) last->sib = c; else if (p5) p5->sib = c; else h5 = c;
                        last = c; }
                      if (last) p5 = last; }
                  }
                  rpop(2);
                  T *t = mk('b', 0, h5);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[1], *end = be[1];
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
              {
                T *seg = bs[2], *end = be[2];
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
              if (pa2) pa2->sib = t; else ha2 = t; pa2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              {
                T *seg = bs[6], *end = be[6];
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
              if (pa2) pa2->sib = t; else ha2 = t; pa2 = t; }
            {
              T *seg = bs[5], *end = be[5];
              if (end == 0) { if (seg) { if (pa2) pa2->sib = seg; else ha2 = seg; } }
              else { T *last = 0;
                for (T *x = seg; x != end; x = x->sib) {
                  T *c = mk(x->kind, x->name, x->sub);
                  if (last) last->sib = c; else if (pa2) pa2->sib = c; else ha2 = c;
                  last = c; }
                if (last) pa2 = last; }
            }
            rpop(2);
            T *seg = fn_S16(ha2), *end = 0;
            if (seg) { if (p1) p1->sib = seg; else h1 = seg; }
          }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[319], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *t = mk('s', bs[4]->name, 0);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[321], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[323], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[325], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *ha4 = 0, *pa4 = 0;
                rpush(&ha4, 1); rpush(&pa4, 1);
                { T *h5 = 0, *p5 = 0;
                  rpush(&h5, 1); rpush(&p5, 1);
                  { T *h6 = 0, *p6 = 0;
                    rpush(&h6, 1); rpush(&p6, 1);
                    { T *x = CONSTS[327], *t = mk(x->kind, x->name, x->sub);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    { T *h7 = 0, *p7 = 0;
                      rpush(&h7, 1); rpush(&p7, 1);
                      { T *x = CONSTS[329], *t = mk(x->kind, x->name, x->sub);
                        if (p7) p7->sib = t; else h7 = t; p7 = t; }
                      {
                        T *seg = bs[0], *end = be[0];
                        if (end == 0) { if (seg) { if (p7) p7->sib = seg; else h7 = seg; } }
                        else { T *last = 0;
                          for (T *x = seg; x != end; x = x->sib) {
                            T *c = mk(x->kind, x->name, x->sub);
                            if (last) last->sib = c; else if (p7) p7->sib = c; else h7 = c;
                            last = c; }
                          if (last) p7 = last; }
                      }
                      rpop(2);
                      T *t = mk('b', 0, h7);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    {
                      T *seg = bs[1], *end = be[1];
                      if (end == 0) { if (seg) { if (p6) p6->sib = seg; else h6 = seg; } }
                      else { T *last = 0;
                        for (T *x = seg; x != end; x = x->sib) {
                          T *c = mk(x->kind, x->name, x->sub);
                          if (last) last->sib = c; else if (p6) p6->sib = c; else h6 = c;
                          last = c; }
                        if (last) p6 = last; }
                    }
                    rpop(2);
                    T *t = mk('b', 0, h6);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  {
                    T *seg = bs[2], *end = be[2];
                    if (end == 0) { if (seg) { if (p5) p5->sib = seg; else h5 = seg; } }
                    else { T *last = 0;
                      for (T *x = seg; x != end; x = x->sib) {
                        T *c = mk(x->kind, x->name, x->sub);
                        if (last) last->sib = c; else if (p5) p5->sib = c; else h5 = c;
                        last = c; }
                      if (last) p5 = last; }
                  }
                  rpop(2);
                  T *t = mk('b', 0, h5);
                  if (pa4) pa4->sib = t; else ha4 = t; pa4 = t; }
                { T *h5 = 0, *p5 = 0;
                  rpush(&h5, 1); rpush(&p5, 1);
                  {
                    T *seg = bs[3], *end = be[3];
                    if (end == 0) { if (seg) { if (p5) p5->sib = seg; else h5 = seg; } }
                    else { T *last = 0;
                      for (T *x = seg; x != end; x = x->sib) {
                        T *c = mk(x->kind, x->name, x->sub);
                        if (last) last->sib = c; else if (p5) p5->sib = c; else h5 = c;
                        last = c; }
                      if (last) p5 = last; }
                  }
                  rpop(2);
                  T *t = mk('b', 0, h5);
                  if (pa4) pa4->sib = t; else ha4 = t; pa4 = t; }
                {
                  T *seg = bs[7], *end = be[7];
                  if (end == 0) { if (seg) { if (pa4) pa4->sib = seg; else ha4 = seg; } }
                  else { T *last = 0;
                    for (T *x = seg; x != end; x = x->sib) {
                      T *c = mk(x->kind, x->name, x->sub);
                      if (last) last->sib = c; else if (pa4) pa4->sib = c; else ha4 = c;
                      last = c; }
                    if (last) pa4 = last; }
                }
                rpop(2);
                T *seg = fn_S17(ha4), *end = 0;
                if (seg) { if (p3) p3->sib = seg; else h3 = seg; }
              }
              rpop(2);
              T *t = mk('b', 0, h3);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[331], *t = mk(x->kind, x->name, x->sub);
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
          rpop(2);
          rpop(3);
          return h;
        }
        Lf31: ;
      }
      rpop(3);
    }
    {
      T *bs[6] = {0}, *be[6];
      for (int j = 0; j < 6; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 6); rpush(be, 6);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf32;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf32;
          v1 = 0;
          if (v1) goto Lf32;
          if (v1) goto Lf32;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf32;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf32;
          v1 = 0;
          if (v1) goto Lf32;
          if (v1) goto Lf32;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf32;
        { T *v1 = v0->sub;
          if (be[2] == UNBOUND) { bs[2] = v1; be[2] = 0; }
          else if (!teq(bs[2], be[2])) goto Lf32;
          v1 = 0;
          if (v1) goto Lf32;
          if (v1) goto Lf32;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf32;
        { T *v1 = v0->sub;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf32;
          v1 = 0;
          if (v1) goto Lf32;
          if (v1) goto Lf32;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf32;
        { T *v1 = v0->sub;
          if (be[4] == UNBOUND) { bs[4] = v1; be[4] = 0; }
          else if (!teq(bs[4], be[4])) goto Lf32;
          v1 = 0;
          if (v1) goto Lf32;
          if (v1) goto Lf32;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf32;
        if (be[5] == UNBOUND) { bs[5] = v0; be[5] = v0->sib; }
        else if (bs[5]->name != v0->name) goto Lf32;
        v0 = v0->sib;
        if (v0) goto Lf32;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf32: ;
      }
      rpop(3);
    }
    {
      T *bs[5] = {0}, *be[5];
      for (int j = 0; j < 5; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 5); rpush(be, 5);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf33;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf33;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf33;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[688].name) goto Lf33;
              v3 = v3->sib;
              if (v3) goto Lf33;
              if (v3) goto Lf33;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf33;
            v2 = 0;
            if (v2) goto Lf33;
            if (v2) goto Lf33;
          }
          v1 = v1->sib;
          if (v1) goto Lf33;
          if (v1) goto Lf33;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf33;
        { T *v1 = v0->sub;
          if (v1) goto Lf33;
          if (v1) goto Lf33;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf33;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf33;
          v1 = 0;
          if (v1) goto Lf33;
          if (v1) goto Lf33;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf33;
        { T *v1 = v0->sub;
          if (be[2] == UNBOUND) { bs[2] = v1; be[2] = 0; }
          else if (!teq(bs[2], be[2])) goto Lf33;
          v1 = 0;
          if (v1) goto Lf33;
          if (v1) goto Lf33;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf33;
        { T *v1 = v0->sub;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf33;
          v1 = 0;
          if (v1) goto Lf33;
          if (v1) goto Lf33;
        }
        v0 = v0->sib;
        if (be[4] == UNBOUND) { bs[4] = v0; be[4] = 0; }
        else if (!teq(bs[4], be[4])) goto Lf33;
        v0 = 0;
        if (v0) goto Lf33;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf33: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S11: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S17: { /* S17 */
      for (;;) {
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf34;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf34;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf34;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[705].name) goto Lf34;
              v3 = v3->sib;
              if (v3) goto Lf34;
              if (v3) goto Lf34;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf34;
            v2 = 0;
            if (v2) goto Lf34;
            if (v2) goto Lf34;
          }
          v1 = v1->sib;
          if (v1) goto Lf34;
          if (v1) goto Lf34;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf34;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf34;
          v1 = 0;
          if (v1) goto Lf34;
          if (v1) goto Lf34;
        }
        v0 = v0->sib;
        if (v0) goto Lf34;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf34: ;
      }
      rpop(3);
    }
    {
      T *bs[3] = {0}, *be[3];
      for (int j = 0; j < 3; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 3); rpush(be, 3);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf35;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf35;
          v1 = 0;
          if (v1) goto Lf35;
          if (v1) goto Lf35;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf35;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf35;
          v1 = 0;
          if (v1) goto Lf35;
          if (v1) goto Lf35;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf35;
        if (be[2] == UNBOUND) { bs[2] = v0; be[2] = v0->sib; }
        else if (bs[2]->name != v0->name) goto Lf35;
        v0 = v0->sib;
        if (v0) goto Lf35;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *t = mk('s', bs[2]->name, 0);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          return h;
        }
        Lf35: ;
      }
      rpop(3);
    }
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf36;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf36;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf36;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[726].name) goto Lf36;
              v3 = v3->sib;
              if (v3) goto Lf36;
              if (v3) goto Lf36;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf36;
            v2 = 0;
            if (v2) goto Lf36;
            if (v2) goto Lf36;
          }
          v1 = v1->sib;
          if (v1) goto Lf36;
          if (v1) goto Lf36;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf36;
        { T *v1 = v0->sub;
          if (v1) goto Lf36;
          if (v1) goto Lf36;
        }
        v0 = v0->sib;
        if (be[1] == UNBOUND) { bs[1] = v0; be[1] = 0; }
        else if (!teq(bs[1], be[1])) goto Lf36;
        v0 = 0;
        if (v0) goto Lf36;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf36: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S17: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S16: { /* S16 */
      for (;;) {
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf37;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf37;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf37;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[737].name) goto Lf37;
              v3 = v3->sib;
              if (v3) goto Lf37;
              if (v3) goto Lf37;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf37;
            v2 = 0;
            if (v2) goto Lf37;
            if (v2) goto Lf37;
          }
          v1 = v1->sib;
          if (v1) goto Lf37;
          if (v1) goto Lf37;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf37;
        { T *v1 = v0->sub;
          if (v1) goto Lf37;
          if (v1) goto Lf37;
        }
        v0 = v0->sib;
        if (v0) goto Lf37;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf37: ;
      }
      rpop(3);
    }
    {
      T *bs[4] = {0}, *be[4];
      for (int j = 0; j < 4; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 4); rpush(be, 4);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf38;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf38;
          v1 = 0;
          if (v1) goto Lf38;
          if (v1) goto Lf38;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf38;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf38;
          v1 = 0;
          if (v1) goto Lf38;
          if (v1) goto Lf38;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf38;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf38;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[752].name) goto Lf38;
            v2 = v2->sib;
            if (v2) goto Lf38;
            if (v2) goto Lf38;
          }
          v1 = v1->sib;
          if (be[2] == UNBOUND) { bs[2] = v1; be[2] = 0; }
          else if (!teq(bs[2], be[2])) goto Lf38;
          v1 = 0;
          if (v1) goto Lf38;
          if (v1) goto Lf38;
        }
        v0 = v0->sib;
        if (be[3] == UNBOUND) { bs[3] = v0; be[3] = 0; }
        else if (!teq(bs[3], be[3])) goto Lf38;
        v0 = 0;
        if (v0) goto Lf38;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[333], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          {
            T *seg = bs[2], *end = be[2];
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
          rpop(2);
          rpop(3);
          return h;
        }
        Lf38: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S16: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S15: { /* S15 */
      for (;;) {
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf39;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf39;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf39;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[762].name) goto Lf39;
              v3 = v3->sib;
              if (v3) goto Lf39;
              if (v3) goto Lf39;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf39;
            v2 = 0;
            if (v2) goto Lf39;
            if (v2) goto Lf39;
          }
          v1 = v1->sib;
          if (v1) goto Lf39;
          if (v1) goto Lf39;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf39;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf39;
          v1 = 0;
          if (v1) goto Lf39;
          if (v1) goto Lf39;
        }
        v0 = v0->sib;
        if (v0) goto Lf39;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf39: ;
      }
      rpop(3);
    }
    {
      T *bs[3] = {0}, *be[3];
      for (int j = 0; j < 3; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 3); rpush(be, 3);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf40;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf40;
          v1 = 0;
          if (v1) goto Lf40;
          if (v1) goto Lf40;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf40;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf40;
          v1 = 0;
          if (v1) goto Lf40;
          if (v1) goto Lf40;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf40;
        if (be[2] == UNBOUND) { bs[2] = v0; be[2] = v0->sib; }
        else if (bs[2]->name != v0->name) goto Lf40;
        v0 = v0->sib;
        if (v0) goto Lf40;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *t = mk('s', bs[2]->name, 0);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          return h;
        }
        Lf40: ;
      }
      rpop(3);
    }
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf41;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf41;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf41;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[783].name) goto Lf41;
              v3 = v3->sib;
              if (v3) goto Lf41;
              if (v3) goto Lf41;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf41;
            v2 = 0;
            if (v2) goto Lf41;
            if (v2) goto Lf41;
          }
          v1 = v1->sib;
          if (v1) goto Lf41;
          if (v1) goto Lf41;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf41;
        { T *v1 = v0->sub;
          if (v1) goto Lf41;
          if (v1) goto Lf41;
        }
        v0 = v0->sib;
        if (be[1] == UNBOUND) { bs[1] = v0; be[1] = 0; }
        else if (!teq(bs[1], be[1])) goto Lf41;
        v0 = 0;
        if (v0) goto Lf41;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf41: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S15: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S14: { /* S14 */
      for (;;) {
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf42;
        { T *v1 = v0->sub;
          if (v1) goto Lf42;
          if (v1) goto Lf42;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf42;
        { T *v1 = v0->sub;
          if (v1) goto Lf42;
          if (v1) goto Lf42;
        }
        v0 = v0->sib;
        if (v0) goto Lf42;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf42: ;
      }
      rpop(3);
    }
    {
      T *bs[4] = {0}, *be[4];
      for (int j = 0; j < 4; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 4); rpush(be, 4);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf43;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf43;
          v1 = 0;
          if (v1) goto Lf43;
          if (v1) goto Lf43;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf43;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf43;
          v1 = 0;
          if (v1) goto Lf43;
          if (v1) goto Lf43;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf43;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf43;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[803].name) goto Lf43;
            v2 = v2->sib;
            if (v2) goto Lf43;
            if (v2) goto Lf43;
          }
          v1 = v1->sib;
          if (be[2] == UNBOUND) { bs[2] = v1; be[2] = 0; }
          else if (!teq(bs[2], be[2])) goto Lf43;
          v1 = 0;
          if (v1) goto Lf43;
          if (v1) goto Lf43;
        }
        v0 = v0->sib;
        if (be[3] == UNBOUND) { bs[3] = v0; be[3] = 0; }
        else if (!teq(bs[3], be[3])) goto Lf43;
        v0 = 0;
        if (v0) goto Lf43;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[335], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          {
            T *seg = bs[2], *end = be[2];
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
          rpop(2);
          rpop(3);
          return h;
        }
        Lf43: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S14: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S13: { /* S13 */
      for (;;) {
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf44;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf44;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf44;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[813].name) goto Lf44;
              v3 = v3->sib;
              if (v3) goto Lf44;
              if (v3) goto Lf44;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf44;
            v2 = 0;
            if (v2) goto Lf44;
            if (v2) goto Lf44;
          }
          v1 = v1->sib;
          if (v1) goto Lf44;
          if (v1) goto Lf44;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf44;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf44;
          v1 = 0;
          if (v1) goto Lf44;
          if (v1) goto Lf44;
        }
        v0 = v0->sib;
        if (v0) goto Lf44;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf44: ;
      }
      rpop(3);
    }
    {
      T *bs[3] = {0}, *be[3];
      for (int j = 0; j < 3; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 3); rpush(be, 3);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf45;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf45;
          v1 = 0;
          if (v1) goto Lf45;
          if (v1) goto Lf45;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf45;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf45;
          v1 = 0;
          if (v1) goto Lf45;
          if (v1) goto Lf45;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf45;
        if (be[2] == UNBOUND) { bs[2] = v0; be[2] = v0->sib; }
        else if (bs[2]->name != v0->name) goto Lf45;
        v0 = v0->sib;
        if (v0) goto Lf45;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *t = mk('s', bs[2]->name, 0);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          return h;
        }
        Lf45: ;
      }
      rpop(3);
    }
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf46;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf46;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf46;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[834].name) goto Lf46;
              v3 = v3->sib;
              if (v3) goto Lf46;
              if (v3) goto Lf46;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf46;
            v2 = 0;
            if (v2) goto Lf46;
            if (v2) goto Lf46;
          }
          v1 = v1->sib;
          if (v1) goto Lf46;
          if (v1) goto Lf46;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf46;
        { T *v1 = v0->sub;
          if (v1) goto Lf46;
          if (v1) goto Lf46;
        }
        v0 = v0->sib;
        if (be[1] == UNBOUND) { bs[1] = v0; be[1] = 0; }
        else if (!teq(bs[1], be[1])) goto Lf46;
        v0 = 0;
        if (v0) goto Lf46;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf46: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S13: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S12: { /* S12 */
      for (;;) {
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf47;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf47;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf47;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[845].name) goto Lf47;
              v3 = v3->sib;
              if (v3) goto Lf47;
              if (v3) goto Lf47;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf47;
            v2 = 0;
            if (v2) goto Lf47;
            if (v2) goto Lf47;
          }
          v1 = v1->sib;
          if (v1) goto Lf47;
          if (v1) goto Lf47;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf47;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf47;
          v1 = 0;
          if (v1) goto Lf47;
          if (v1) goto Lf47;
        }
        v0 = v0->sib;
        if (v0) goto Lf47;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf47: ;
      }
      rpop(3);
    }
    {
      T *bs[3] = {0}, *be[3];
      for (int j = 0; j < 3; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 3); rpush(be, 3);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf48;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf48;
          v1 = 0;
          if (v1) goto Lf48;
          if (v1) goto Lf48;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf48;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf48;
          v1 = 0;
          if (v1) goto Lf48;
          if (v1) goto Lf48;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf48;
        if (be[2] == UNBOUND) { bs[2] = v0; be[2] = v0->sib; }
        else if (bs[2]->name != v0->name) goto Lf48;
        v0 = v0->sib;
        if (v0) goto Lf48;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *t = mk('s', bs[2]->name, 0);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          return h;
        }
        Lf48: ;
      }
      rpop(3);
    }
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf49;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf49;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf49;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[866].name) goto Lf49;
              v3 = v3->sib;
              if (v3) goto Lf49;
              if (v3) goto Lf49;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf49;
            v2 = 0;
            if (v2) goto Lf49;
            if (v2) goto Lf49;
          }
          v1 = v1->sib;
          if (v1) goto Lf49;
          if (v1) goto Lf49;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf49;
        { T *v1 = v0->sub;
          if (v1) goto Lf49;
          if (v1) goto Lf49;
        }
        v0 = v0->sib;
        if (be[1] == UNBOUND) { bs[1] = v0; be[1] = 0; }
        else if (!teq(bs[1], be[1])) goto Lf49;
        v0 = 0;
        if (v0) goto Lf49;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf49: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S12: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S10: { /* S10 */
      for (;;) {
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (v0) goto Lf50;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf50: ;
      }
      rpop(3);
    }
    {
      T *bs[7] = {0}, *be[7];
      for (int j = 0; j < 7; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 7); rpush(be, 7);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf51;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf51;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[876].name) goto Lf51;
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf51;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[883].name) goto Lf51;
              v3 = v3->sib;
              if (be[0] == UNBOUND) { bs[0] = v3; be[0] = 0; }
              else if (!teq(bs[0], be[0])) goto Lf51;
              v3 = 0;
              if (v3) goto Lf51;
              if (v3) goto Lf51;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf51;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[886].name) goto Lf51;
              v3 = v3->sib;
              if (be[1] == UNBOUND) { bs[1] = v3; be[1] = 0; }
              else if (!teq(bs[1], be[1])) goto Lf51;
              v3 = 0;
              if (v3) goto Lf51;
              if (v3) goto Lf51;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf51;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[889].name) goto Lf51;
              v3 = v3->sib;
              if (be[2] == UNBOUND) { bs[2] = v3; be[2] = 0; }
              else if (!teq(bs[2], be[2])) goto Lf51;
              v3 = 0;
              if (v3) goto Lf51;
              if (v3) goto Lf51;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf51;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[892].name) goto Lf51;
              v3 = v3->sib;
              if (be[3] == UNBOUND) { bs[3] = v3; be[3] = 0; }
              else if (!teq(bs[3], be[3])) goto Lf51;
              v3 = 0;
              if (v3) goto Lf51;
              if (v3) goto Lf51;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf51;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[895].name) goto Lf51;
              v3 = v3->sib;
              if (be[4] == UNBOUND) { bs[4] = v3; be[4] = 0; }
              else if (!teq(bs[4], be[4])) goto Lf51;
              v3 = 0;
              if (v3) goto Lf51;
              if (v3) goto Lf51;
            }
            v2 = v2->sib;
            if (v2) goto Lf51;
            if (v2) goto Lf51;
          }
          v1 = v1->sib;
          if (be[5] == UNBOUND) { bs[5] = v1; be[5] = 0; }
          else if (!teq(bs[5], be[5])) goto Lf51;
          v1 = 0;
          if (v1) goto Lf51;
          if (v1) goto Lf51;
        }
        v0 = v0->sib;
        if (be[6] == UNBOUND) { bs[6] = v0; be[6] = 0; }
        else if (!teq(bs[6], be[6])) goto Lf51;
        v0 = 0;
        if (v0) goto Lf51;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[336], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[337], *t = mk(x->kind, x->name, x->sub);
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[338], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[1], *end = be[1];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[339], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[2], *end = be[2];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[340], *t = mk(x->kind, x->name, x->sub);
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[341], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[4], *end = be[4];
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
          rpop(2);
          rpop(3);
          return h;
        }
        Lf51: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S10: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S8: { /* S8 */
      for (;;) {
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (v0) goto Lf52;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf52: ;
      }
      rpop(3);
    }
    {
      T *bs[7] = {0}, *be[7];
      for (int j = 0; j < 7; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 7); rpush(be, 7);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf53;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf53;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[905].name) goto Lf53;
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf53;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[912].name) goto Lf53;
              v3 = v3->sib;
              if (be[0] == UNBOUND) { bs[0] = v3; be[0] = 0; }
              else if (!teq(bs[0], be[0])) goto Lf53;
              v3 = 0;
              if (v3) goto Lf53;
              if (v3) goto Lf53;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf53;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[915].name) goto Lf53;
              v3 = v3->sib;
              if (be[1] == UNBOUND) { bs[1] = v3; be[1] = 0; }
              else if (!teq(bs[1], be[1])) goto Lf53;
              v3 = 0;
              if (v3) goto Lf53;
              if (v3) goto Lf53;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf53;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[918].name) goto Lf53;
              v3 = v3->sib;
              if (be[2] == UNBOUND) { bs[2] = v3; be[2] = 0; }
              else if (!teq(bs[2], be[2])) goto Lf53;
              v3 = 0;
              if (v3) goto Lf53;
              if (v3) goto Lf53;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf53;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[921].name) goto Lf53;
              v3 = v3->sib;
              if (be[3] == UNBOUND) { bs[3] = v3; be[3] = 0; }
              else if (!teq(bs[3], be[3])) goto Lf53;
              v3 = 0;
              if (v3) goto Lf53;
              if (v3) goto Lf53;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 'b') goto Lf53;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[924].name) goto Lf53;
              v3 = v3->sib;
              if (be[4] == UNBOUND) { bs[4] = v3; be[4] = 0; }
              else if (!teq(bs[4], be[4])) goto Lf53;
              v3 = 0;
              if (v3) goto Lf53;
              if (v3) goto Lf53;
            }
            v2 = v2->sib;
            if (v2) goto Lf53;
            if (v2) goto Lf53;
          }
          v1 = v1->sib;
          if (be[5] == UNBOUND) { bs[5] = v1; be[5] = 0; }
          else if (!teq(bs[5], be[5])) goto Lf53;
          v1 = 0;
          if (v1) goto Lf53;
          if (v1) goto Lf53;
        }
        v0 = v0->sib;
        if (be[6] == UNBOUND) { bs[6] = v0; be[6] = 0; }
        else if (!teq(bs[6], be[6])) goto Lf53;
        v0 = 0;
        if (v0) goto Lf53;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[342], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[343], *t = mk(x->kind, x->name, x->sub);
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[344], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[1], *end = be[1];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[345], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[2], *end = be[2];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[346], *t = mk(x->kind, x->name, x->sub);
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[347], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[4], *end = be[4];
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
          rpop(2);
          rpop(3);
          return h;
        }
        Lf53: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S8: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S4: { /* S4 */
      for (;;) {
    {
      T *bs[5] = {0}, *be[5];
      for (int j = 0; j < 5; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 5); rpush(be, 5);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf54;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf54;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf54;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[938].name) goto Lf54;
              v3 = v3->sib;
              if (!v3 || v3->kind != 'b') goto Lf54;
              { T *v4 = v3->sub;
                if (!v4 || v4->kind != 's' || v4->name != PATS[942].name) goto Lf54;
                v4 = v4->sib;
                if (be[0] == UNBOUND) { bs[0] = v4; be[0] = 0; }
                else if (!teq(bs[0], be[0])) goto Lf54;
                v4 = 0;
                if (v4) goto Lf54;
                if (v4) goto Lf54;
              }
              v3 = v3->sib;
              if (be[1] == UNBOUND) { bs[1] = v3; be[1] = 0; }
              else if (!teq(bs[1], be[1])) goto Lf54;
              v3 = 0;
              if (v3) goto Lf54;
              if (v3) goto Lf54;
            }
            v2 = v2->sib;
            if (be[2] == UNBOUND) { bs[2] = v2; be[2] = 0; }
            else if (!teq(bs[2], be[2])) goto Lf54;
            v2 = 0;
            if (v2) goto Lf54;
            if (v2) goto Lf54;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf54;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf54;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[948].name) goto Lf54;
              v3 = v3->sib;
              if (v3) goto Lf54;
              if (v3) goto Lf54;
            }
            v2 = v2->sib;
            if (!v2 || v2->kind != 's') goto Lf54;
            if (be[3] == UNBOUND) { bs[3] = v2; be[3] = v2->sib; }
            else if (bs[3]->name != v2->name) goto Lf54;
            v2 = v2->sib;
            if (v2) goto Lf54;
            if (v2) goto Lf54;
          }
          v1 = v1->sib;
          if (be[4] == UNBOUND) { bs[4] = v1; be[4] = 0; }
          else if (!teq(bs[4], be[4])) goto Lf54;
          v1 = 0;
          if (v1) goto Lf54;
          if (v1) goto Lf54;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf54;
        { T *v1 = v0->sub;
          if (v1) goto Lf54;
          if (v1) goto Lf54;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[929].name) goto Lf54;
        v0 = v0->sib;
        if (v0) goto Lf54;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          {
            T *seg = bs[4], *end = be[4];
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
            T *seg = bs[2], *end = be[2];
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
            T *seg = bs[1], *end = be[1];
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
        { T *t = mk('s', bs[3]->name, 0);
          if (p) p->sib = t; else h = t; p = t; }
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          f = FN_S5; a = h; goto next_fn;
        }
        Lf54: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf55;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf55;
          v1 = 0;
          if (v1) goto Lf55;
          if (v1) goto Lf55;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf55;
        { T *v1 = v0->sub;
          if (v1) goto Lf55;
          if (v1) goto Lf55;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[953].name) goto Lf55;
        v0 = v0->sib;
        if (v0) goto Lf55;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf55: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf56;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf56;
          v1 = 0;
          if (v1) goto Lf56;
          if (v1) goto Lf56;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf56;
        { T *v1 = v0->sub;
          if (v1) goto Lf56;
          if (v1) goto Lf56;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[960].name) goto Lf56;
        v0 = v0->sib;
        if (v0) goto Lf56;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf56: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf57;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf57;
          v1 = 0;
          if (v1) goto Lf57;
          if (v1) goto Lf57;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf57;
        { T *v1 = v0->sub;
          if (v1) goto Lf57;
          if (v1) goto Lf57;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[967].name) goto Lf57;
        v0 = v0->sib;
        if (v0) goto Lf57;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf57: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf58;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf58;
          v1 = 0;
          if (v1) goto Lf58;
          if (v1) goto Lf58;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf58;
        { T *v1 = v0->sub;
          if (v1) goto Lf58;
          if (v1) goto Lf58;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[974].name) goto Lf58;
        v0 = v0->sib;
        if (v0) goto Lf58;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf58: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf59;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf59;
          v1 = 0;
          if (v1) goto Lf59;
          if (v1) goto Lf59;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf59;
        { T *v1 = v0->sub;
          if (v1) goto Lf59;
          if (v1) goto Lf59;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[981].name) goto Lf59;
        v0 = v0->sib;
        if (v0) goto Lf59;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf59: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf60;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf60;
          v1 = 0;
          if (v1) goto Lf60;
          if (v1) goto Lf60;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf60;
        { T *v1 = v0->sub;
          if (v1) goto Lf60;
          if (v1) goto Lf60;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[988].name) goto Lf60;
        v0 = v0->sib;
        if (v0) goto Lf60;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf60: ;
      }
      rpop(3);
    }
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf61;
        { T *v1 = v0->sub;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf61;
          v1 = 0;
          if (v1) goto Lf61;
          if (v1) goto Lf61;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf61;
        { T *v1 = v0->sub;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf61;
          v1 = 0;
          if (v1) goto Lf61;
          if (v1) goto Lf61;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[995].name) goto Lf61;
        v0 = v0->sib;
        if (v0) goto Lf61;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf61: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S4: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S5: { /* S5 */
      for (;;) {
    {
      T *bs[7] = {0}, *be[7];
      for (int j = 0; j < 7; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 7); rpush(be, 7);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf62;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf62;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf62;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[1015].name) goto Lf62;
              v3 = v3->sib;
              if (v3) goto Lf62;
              if (v3) goto Lf62;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf62;
            v2 = 0;
            if (v2) goto Lf62;
            if (v2) goto Lf62;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf62;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf62;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[1020].name) goto Lf62;
              v3 = v3->sib;
              if (v3) goto Lf62;
              if (v3) goto Lf62;
            }
            v2 = v2->sib;
            if (be[1] == UNBOUND) { bs[1] = v2; be[1] = 0; }
            else if (!teq(bs[1], be[1])) goto Lf62;
            v2 = 0;
            if (v2) goto Lf62;
            if (v2) goto Lf62;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf62;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf62;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[1025].name) goto Lf62;
              v3 = v3->sib;
              if (v3) goto Lf62;
              if (v3) goto Lf62;
            }
            v2 = v2->sib;
            if (be[2] == UNBOUND) { bs[2] = v2; be[2] = 0; }
            else if (!teq(bs[2], be[2])) goto Lf62;
            v2 = 0;
            if (v2) goto Lf62;
            if (v2) goto Lf62;
          }
          v1 = v1->sib;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf62;
          v1 = 0;
          if (v1) goto Lf62;
          if (v1) goto Lf62;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf62;
        { T *v1 = v0->sub;
          if (be[4] == UNBOUND) { bs[4] = v1; be[4] = 0; }
          else if (!teq(bs[4], be[4])) goto Lf62;
          v1 = 0;
          if (v1) goto Lf62;
          if (v1) goto Lf62;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf62;
        { T *v1 = v0->sub;
          if (be[5] == UNBOUND) { bs[5] = v1; be[5] = 0; }
          else if (!teq(bs[5], be[5])) goto Lf62;
          v1 = 0;
          if (v1) goto Lf62;
          if (v1) goto Lf62;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf62;
        { T *v1 = v0->sub;
          if (be[6] == UNBOUND) { bs[6] = v1; be[6] = 0; }
          else if (!teq(bs[6], be[6])) goto Lf62;
          v1 = 0;
          if (v1) goto Lf62;
          if (v1) goto Lf62;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1005].name) goto Lf62;
        v0 = v0->sib;
        if (v0) goto Lf62;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[349], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[351], *t = mk(x->kind, x->name, x->sub);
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
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[353], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            {
              T *seg = bs[1], *end = be[1];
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
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[355], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            {
              T *seg = bs[2], *end = be[2];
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
          return h;
        }
        Lf62: ;
      }
      rpop(3);
    }
    {
      T *bs[10] = {0}, *be[10];
      for (int j = 0; j < 10; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 10); rpush(be, 10);
      { T *v0 = a;
        if (!v0 || v0->kind != 'b') goto Lf63;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf63;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf63;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[1046].name) goto Lf63;
              v3 = v3->sib;
              if (v3) goto Lf63;
              if (v3) goto Lf63;
            }
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf63;
            v2 = 0;
            if (v2) goto Lf63;
            if (v2) goto Lf63;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf63;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf63;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[1051].name) goto Lf63;
              v3 = v3->sib;
              if (v3) goto Lf63;
              if (v3) goto Lf63;
            }
            v2 = v2->sib;
            if (be[1] == UNBOUND) { bs[1] = v2; be[1] = 0; }
            else if (!teq(bs[1], be[1])) goto Lf63;
            v2 = 0;
            if (v2) goto Lf63;
            if (v2) goto Lf63;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf63;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 'b') goto Lf63;
            { T *v3 = v2->sub;
              if (!v3 || v3->kind != 's' || v3->name != PATS[1056].name) goto Lf63;
              v3 = v3->sib;
              if (v3) goto Lf63;
              if (v3) goto Lf63;
            }
            v2 = v2->sib;
            if (be[2] == UNBOUND) { bs[2] = v2; be[2] = 0; }
            else if (!teq(bs[2], be[2])) goto Lf63;
            v2 = 0;
            if (v2) goto Lf63;
            if (v2) goto Lf63;
          }
          v1 = v1->sib;
          if (v1) goto Lf63;
          if (v1) goto Lf63;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf63;
        { T *v1 = v0->sub;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf63;
          v1 = 0;
          if (v1) goto Lf63;
          if (v1) goto Lf63;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf63;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf63;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1065].name) goto Lf63;
            v2 = v2->sib;
            if (be[4] == UNBOUND) { bs[4] = v2; be[4] = 0; }
            else if (!teq(bs[4], be[4])) goto Lf63;
            v2 = 0;
            if (v2) goto Lf63;
            if (v2) goto Lf63;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf63;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1068].name) goto Lf63;
            v2 = v2->sib;
            if (be[5] == UNBOUND) { bs[5] = v2; be[5] = 0; }
            else if (!teq(bs[5], be[5])) goto Lf63;
            v2 = 0;
            if (v2) goto Lf63;
            if (v2) goto Lf63;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf63;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1071].name) goto Lf63;
            v2 = v2->sib;
            if (be[6] == UNBOUND) { bs[6] = v2; be[6] = 0; }
            else if (!teq(bs[6], be[6])) goto Lf63;
            v2 = 0;
            if (v2) goto Lf63;
            if (v2) goto Lf63;
          }
          v1 = v1->sib;
          if (!v1 || v1->kind != 'b') goto Lf63;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1074].name) goto Lf63;
            v2 = v2->sib;
            if (be[7] == UNBOUND) { bs[7] = v2; be[7] = 0; }
            else if (!teq(bs[7], be[7])) goto Lf63;
            v2 = 0;
            if (v2) goto Lf63;
            if (v2) goto Lf63;
          }
          v1 = v1->sib;
          if (v1) goto Lf63;
          if (v1) goto Lf63;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf63;
        { T *v1 = v0->sub;
          if (be[8] == UNBOUND) { bs[8] = v1; be[8] = 0; }
          else if (!teq(bs[8], be[8])) goto Lf63;
          v1 = 0;
          if (v1) goto Lf63;
          if (v1) goto Lf63;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 's') goto Lf63;
        if (be[9] == UNBOUND) { bs[9] = v0; be[9] = v0->sib; }
        else if (bs[9]->name != v0->name) goto Lf63;
        v0 = v0->sib;
        if (v0) goto Lf63;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *x = CONSTS[356], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[358], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              { T *h4 = 0, *p4 = 0;
                rpush(&h4, 1); rpush(&p4, 1);
                { T *h5 = 0, *p5 = 0;
                  rpush(&h5, 1); rpush(&p5, 1);
                  { T *x = CONSTS[359], *t = mk(x->kind, x->name, x->sub);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  { T *h6 = 0, *p6 = 0;
                    rpush(&h6, 1); rpush(&p6, 1);
                    { T *x = CONSTS[360], *t = mk(x->kind, x->name, x->sub);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    {
                      T *seg = bs[8], *end = be[8];
                      if (end == 0) { if (seg) { if (p6) p6->sib = seg; else h6 = seg; } }
                      else { T *last = 0;
                        for (T *x = seg; x != end; x = x->sib) {
                          T *c = mk(x->kind, x->name, x->sub);
                          if (last) last->sib = c; else if (p6) p6->sib = c; else h6 = c;
                          last = c; }
                        if (last) p6 = last; }
                    }
                    rpop(2);
                    T *t = mk('b', 0, h6);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  { T *h6 = 0, *p6 = 0;
                    rpush(&h6, 1); rpush(&p6, 1);
                    { T *x = CONSTS[361], *t = mk(x->kind, x->name, x->sub);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    {
                      T *seg = bs[4], *end = be[4];
                      if (end == 0) { if (seg) { if (p6) p6->sib = seg; else h6 = seg; } }
                      else { T *last = 0;
                        for (T *x = seg; x != end; x = x->sib) {
                          T *c = mk(x->kind, x->name, x->sub);
                          if (last) last->sib = c; else if (p6) p6->sib = c; else h6 = c;
                          last = c; }
                        if (last) p6 = last; }
                    }
                    rpop(2);
                    T *t = mk('b', 0, h6);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  { T *h6 = 0, *p6 = 0;
                    rpush(&h6, 1); rpush(&p6, 1);
                    { T *x = CONSTS[362], *t = mk(x->kind, x->name, x->sub);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    {
                      T *seg = bs[5], *end = be[5];
                      if (end == 0) { if (seg) { if (p6) p6->sib = seg; else h6 = seg; } }
                      else { T *last = 0;
                        for (T *x = seg; x != end; x = x->sib) {
                          T *c = mk(x->kind, x->name, x->sub);
                          if (last) last->sib = c; else if (p6) p6->sib = c; else h6 = c;
                          last = c; }
                        if (last) p6 = last; }
                    }
                    rpop(2);
                    T *t = mk('b', 0, h6);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  { T *h6 = 0, *p6 = 0;
                    rpush(&h6, 1); rpush(&p6, 1);
                    { T *x = CONSTS[363], *t = mk(x->kind, x->name, x->sub);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    {
                      T *seg = bs[6], *end = be[6];
                      if (end == 0) { if (seg) { if (p6) p6->sib = seg; else h6 = seg; } }
                      else { T *last = 0;
                        for (T *x = seg; x != end; x = x->sib) {
                          T *c = mk(x->kind, x->name, x->sub);
                          if (last) last->sib = c; else if (p6) p6->sib = c; else h6 = c;
                          last = c; }
                        if (last) p6 = last; }
                    }
                    rpop(2);
                    T *t = mk('b', 0, h6);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  { T *h6 = 0, *p6 = 0;
                    rpush(&h6, 1); rpush(&p6, 1);
                    { T *x = CONSTS[364], *t = mk(x->kind, x->name, x->sub);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    {
                      T *seg = bs[7], *end = be[7];
                      if (end == 0) { if (seg) { if (p6) p6->sib = seg; else h6 = seg; } }
                      else { T *last = 0;
                        for (T *x = seg; x != end; x = x->sib) {
                          T *c = mk(x->kind, x->name, x->sub);
                          if (last) last->sib = c; else if (p6) p6->sib = c; else h6 = c;
                          last = c; }
                        if (last) p6 = last; }
                    }
                    rpop(2);
                    T *t = mk('b', 0, h6);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  rpop(2);
                  T *t = mk('b', 0, h5);
                  if (p4) p4->sib = t; else h4 = t; p4 = t; }
                {
                  T *seg = bs[3], *end = be[3];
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
              { T *ha4 = 0, *pa4 = 0;
                rpush(&ha4, 1); rpush(&pa4, 1);
                { T *x = CONSTS[365], *t = mk(x->kind, x->name, x->sub);
                  if (pa4) pa4->sib = t; else ha4 = t; pa4 = t; }
                { T *h5 = 0, *p5 = 0;
                  rpush(&h5, 1); rpush(&p5, 1);
                  { T *h6 = 0, *p6 = 0;
                    rpush(&h6, 1); rpush(&p6, 1);
                    { T *h7 = 0, *p7 = 0;
                      rpush(&h7, 1); rpush(&p7, 1);
                      { T *x = CONSTS[367], *t = mk(x->kind, x->name, x->sub);
                        if (p7) p7->sib = t; else h7 = t; p7 = t; }
                      { T *h8 = 0, *p8 = 0;
                        rpush(&h8, 1); rpush(&p8, 1);
                        { T *h9 = 0, *p9 = 0;
                          rpush(&h9, 1); rpush(&p9, 1);
                          { T *x = CONSTS[368], *t = mk(x->kind, x->name, x->sub);
                            if (p9) p9->sib = t; else h9 = t; p9 = t; }
                          { T *h10 = 0, *p10 = 0;
                            rpush(&h10, 1); rpush(&p10, 1);
                            { T *x = CONSTS[369], *t = mk(x->kind, x->name, x->sub);
                              if (p10) p10->sib = t; else h10 = t; p10 = t; }
                            {
                              T *seg = bs[8], *end = be[8];
                              if (end == 0) { if (seg) { if (p10) p10->sib = seg; else h10 = seg; } }
                              else { T *last = 0;
                                for (T *x = seg; x != end; x = x->sib) {
                                  T *c = mk(x->kind, x->name, x->sub);
                                  if (last) last->sib = c; else if (p10) p10->sib = c; else h10 = c;
                                  last = c; }
                                if (last) p10 = last; }
                            }
                            rpop(2);
                            T *t = mk('b', 0, h10);
                            if (p9) p9->sib = t; else h9 = t; p9 = t; }
                          { T *h10 = 0, *p10 = 0;
                            rpush(&h10, 1); rpush(&p10, 1);
                            { T *x = CONSTS[370], *t = mk(x->kind, x->name, x->sub);
                              if (p10) p10->sib = t; else h10 = t; p10 = t; }
                            {
                              T *seg = bs[4], *end = be[4];
                              if (end == 0) { if (seg) { if (p10) p10->sib = seg; else h10 = seg; } }
                              else { T *last = 0;
                                for (T *x = seg; x != end; x = x->sib) {
                                  T *c = mk(x->kind, x->name, x->sub);
                                  if (last) last->sib = c; else if (p10) p10->sib = c; else h10 = c;
                                  last = c; }
                                if (last) p10 = last; }
                            }
                            rpop(2);
                            T *t = mk('b', 0, h10);
                            if (p9) p9->sib = t; else h9 = t; p9 = t; }
                          { T *h10 = 0, *p10 = 0;
                            rpush(&h10, 1); rpush(&p10, 1);
                            { T *x = CONSTS[371], *t = mk(x->kind, x->name, x->sub);
                              if (p10) p10->sib = t; else h10 = t; p10 = t; }
                            {
                              T *seg = bs[5], *end = be[5];
                              if (end == 0) { if (seg) { if (p10) p10->sib = seg; else h10 = seg; } }
                              else { T *last = 0;
                                for (T *x = seg; x != end; x = x->sib) {
                                  T *c = mk(x->kind, x->name, x->sub);
                                  if (last) last->sib = c; else if (p10) p10->sib = c; else h10 = c;
                                  last = c; }
                                if (last) p10 = last; }
                            }
                            rpop(2);
                            T *t = mk('b', 0, h10);
                            if (p9) p9->sib = t; else h9 = t; p9 = t; }
                          { T *h10 = 0, *p10 = 0;
                            rpush(&h10, 1); rpush(&p10, 1);
                            { T *x = CONSTS[372], *t = mk(x->kind, x->name, x->sub);
                              if (p10) p10->sib = t; else h10 = t; p10 = t; }
                            {
                              T *seg = bs[6], *end = be[6];
                              if (end == 0) { if (seg) { if (p10) p10->sib = seg; else h10 = seg; } }
                              else { T *last = 0;
                                for (T *x = seg; x != end; x = x->sib) {
                                  T *c = mk(x->kind, x->name, x->sub);
                                  if (last) last->sib = c; else if (p10) p10->sib = c; else h10 = c;
                                  last = c; }
                                if (last) p10 = last; }
                            }
                            rpop(2);
                            T *t = mk('b', 0, h10);
                            if (p9) p9->sib = t; else h9 = t; p9 = t; }
                          { T *h10 = 0, *p10 = 0;
                            rpush(&h10, 1); rpush(&p10, 1);
                            { T *x = CONSTS[373], *t = mk(x->kind, x->name, x->sub);
                              if (p10) p10->sib = t; else h10 = t; p10 = t; }
                            {
                              T *seg = bs[7], *end = be[7];
                              if (end == 0) { if (seg) { if (p10) p10->sib = seg; else h10 = seg; } }
                              else { T *last = 0;
                                for (T *x = seg; x != end; x = x->sib) {
                                  T *c = mk(x->kind, x->name, x->sub);
                                  if (last) last->sib = c; else if (p10) p10->sib = c; else h10 = c;
                                  last = c; }
                                if (last) p10 = last; }
                            }
                            rpop(2);
                            T *t = mk('b', 0, h10);
                            if (p9) p9->sib = t; else h9 = t; p9 = t; }
                          rpop(2);
                          T *t = mk('b', 0, h9);
                          if (p8) p8->sib = t; else h8 = t; p8 = t; }
                        {
                          T *seg = bs[3], *end = be[3];
                          if (end == 0) { if (seg) { if (p8) p8->sib = seg; else h8 = seg; } }
                          else { T *last = 0;
                            for (T *x = seg; x != end; x = x->sib) {
                              T *c = mk(x->kind, x->name, x->sub);
                              if (last) last->sib = c; else if (p8) p8->sib = c; else h8 = c;
                              last = c; }
                            if (last) p8 = last; }
                        }
                        rpop(2);
                        T *t = mk('b', 0, h8);
                        if (p7) p7->sib = t; else h7 = t; p7 = t; }
                      { T *h8 = 0, *p8 = 0;
                        rpush(&h8, 1); rpush(&p8, 1);
                        { T *x = CONSTS[375], *t = mk(x->kind, x->name, x->sub);
                          if (p8) p8->sib = t; else h8 = t; p8 = t; }
                        { T *t = mk('s', bs[9]->name, 0);
                          if (p8) p8->sib = t; else h8 = t; p8 = t; }
                        rpop(2);
                        T *t = mk('b', 0, h8);
                        if (p7) p7->sib = t; else h7 = t; p7 = t; }
                      { T *h8 = 0, *p8 = 0;
                        rpush(&h8, 1); rpush(&p8, 1);
                        { T *x = CONSTS[377], *t = mk(x->kind, x->name, x->sub);
                          if (p8) p8->sib = t; else h8 = t; p8 = t; }
                        {
                          T *seg = bs[0], *end = be[0];
                          if (end == 0) { if (seg) { if (p8) p8->sib = seg; else h8 = seg; } }
                          else { T *last = 0;
                            for (T *x = seg; x != end; x = x->sib) {
                              T *c = mk(x->kind, x->name, x->sub);
                              if (last) last->sib = c; else if (p8) p8->sib = c; else h8 = c;
                              last = c; }
                            if (last) p8 = last; }
                        }
                        rpop(2);
                        T *t = mk('b', 0, h8);
                        if (p7) p7->sib = t; else h7 = t; p7 = t; }
                      { T *h8 = 0, *p8 = 0;
                        rpush(&h8, 1); rpush(&p8, 1);
                        { T *x = CONSTS[379], *t = mk(x->kind, x->name, x->sub);
                          if (p8) p8->sib = t; else h8 = t; p8 = t; }
                        {
                          T *seg = bs[1], *end = be[1];
                          if (end == 0) { if (seg) { if (p8) p8->sib = seg; else h8 = seg; } }
                          else { T *last = 0;
                            for (T *x = seg; x != end; x = x->sib) {
                              T *c = mk(x->kind, x->name, x->sub);
                              if (last) last->sib = c; else if (p8) p8->sib = c; else h8 = c;
                              last = c; }
                            if (last) p8 = last; }
                        }
                        rpop(2);
                        T *t = mk('b', 0, h8);
                        if (p7) p7->sib = t; else h7 = t; p7 = t; }
                      { T *h8 = 0, *p8 = 0;
                        rpush(&h8, 1); rpush(&p8, 1);
                        { T *x = CONSTS[381], *t = mk(x->kind, x->name, x->sub);
                          if (p8) p8->sib = t; else h8 = t; p8 = t; }
                        {
                          T *seg = bs[2], *end = be[2];
                          if (end == 0) { if (seg) { if (p8) p8->sib = seg; else h8 = seg; } }
                          else { T *last = 0;
                            for (T *x = seg; x != end; x = x->sib) {
                              T *c = mk(x->kind, x->name, x->sub);
                              if (last) last->sib = c; else if (p8) p8->sib = c; else h8 = c;
                              last = c; }
                            if (last) p8 = last; }
                        }
                        rpop(2);
                        T *t = mk('b', 0, h8);
                        if (p7) p7->sib = t; else h7 = t; p7 = t; }
                      rpop(2);
                      T *t = mk('b', 0, h7);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    rpop(2);
                    T *t = mk('b', 0, h6);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  rpop(2);
                  T *t = mk('b', 0, h5);
                  if (pa4) pa4->sib = t; else ha4 = t; pa4 = t; }
                { T *x = CONSTS[382], *t = mk(x->kind, x->name, x->sub);
                  if (pa4) pa4->sib = t; else ha4 = t; pa4 = t; }
                { T *h5 = 0, *p5 = 0;
                  rpush(&h5, 1); rpush(&p5, 1);
                  { T *h6 = 0, *p6 = 0;
                    rpush(&h6, 1); rpush(&p6, 1);
                    { T *x = CONSTS[383], *t = mk(x->kind, x->name, x->sub);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    { T *h7 = 0, *p7 = 0;
                      rpush(&h7, 1); rpush(&p7, 1);
                      { T *x = CONSTS[384], *t = mk(x->kind, x->name, x->sub);
                        if (p7) p7->sib = t; else h7 = t; p7 = t; }
                      {
                        T *seg = bs[8], *end = be[8];
                        if (end == 0) { if (seg) { if (p7) p7->sib = seg; else h7 = seg; } }
                        else { T *last = 0;
                          for (T *x = seg; x != end; x = x->sib) {
                            T *c = mk(x->kind, x->name, x->sub);
                            if (last) last->sib = c; else if (p7) p7->sib = c; else h7 = c;
                            last = c; }
                          if (last) p7 = last; }
                      }
                      rpop(2);
                      T *t = mk('b', 0, h7);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    { T *h7 = 0, *p7 = 0;
                      rpush(&h7, 1); rpush(&p7, 1);
                      { T *x = CONSTS[385], *t = mk(x->kind, x->name, x->sub);
                        if (p7) p7->sib = t; else h7 = t; p7 = t; }
                      {
                        T *seg = bs[4], *end = be[4];
                        if (end == 0) { if (seg) { if (p7) p7->sib = seg; else h7 = seg; } }
                        else { T *last = 0;
                          for (T *x = seg; x != end; x = x->sib) {
                            T *c = mk(x->kind, x->name, x->sub);
                            if (last) last->sib = c; else if (p7) p7->sib = c; else h7 = c;
                            last = c; }
                          if (last) p7 = last; }
                      }
                      rpop(2);
                      T *t = mk('b', 0, h7);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    { T *h7 = 0, *p7 = 0;
                      rpush(&h7, 1); rpush(&p7, 1);
                      { T *x = CONSTS[386], *t = mk(x->kind, x->name, x->sub);
                        if (p7) p7->sib = t; else h7 = t; p7 = t; }
                      {
                        T *seg = bs[5], *end = be[5];
                        if (end == 0) { if (seg) { if (p7) p7->sib = seg; else h7 = seg; } }
                        else { T *last = 0;
                          for (T *x = seg; x != end; x = x->sib) {
                            T *c = mk(x->kind, x->name, x->sub);
                            if (last) last->sib = c; else if (p7) p7->sib = c; else h7 = c;
                            last = c; }
                          if (last) p7 = last; }
                      }
                      rpop(2);
                      T *t = mk('b', 0, h7);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    { T *h7 = 0, *p7 = 0;
                      rpush(&h7, 1); rpush(&p7, 1);
                      { T *x = CONSTS[387], *t = mk(x->kind, x->name, x->sub);
                        if (p7) p7->sib = t; else h7 = t; p7 = t; }
                      {
                        T *seg = bs[6], *end = be[6];
                        if (end == 0) { if (seg) { if (p7) p7->sib = seg; else h7 = seg; } }
                        else { T *last = 0;
                          for (T *x = seg; x != end; x = x->sib) {
                            T *c = mk(x->kind, x->name, x->sub);
                            if (last) last->sib = c; else if (p7) p7->sib = c; else h7 = c;
                            last = c; }
                          if (last) p7 = last; }
                      }
                      rpop(2);
                      T *t = mk('b', 0, h7);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    { T *h7 = 0, *p7 = 0;
                      rpush(&h7, 1); rpush(&p7, 1);
                      { T *x = CONSTS[388], *t = mk(x->kind, x->name, x->sub);
                        if (p7) p7->sib = t; else h7 = t; p7 = t; }
                      {
                        T *seg = bs[7], *end = be[7];
                        if (end == 0) { if (seg) { if (p7) p7->sib = seg; else h7 = seg; } }
                        else { T *last = 0;
                          for (T *x = seg; x != end; x = x->sib) {
                            T *c = mk(x->kind, x->name, x->sub);
                            if (last) last->sib = c; else if (p7) p7->sib = c; else h7 = c;
                            last = c; }
                          if (last) p7 = last; }
                      }
                      rpop(2);
                      T *t = mk('b', 0, h7);
                      if (p6) p6->sib = t; else h6 = t; p6 = t; }
                    rpop(2);
                    T *t = mk('b', 0, h6);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  {
                    T *seg = bs[3], *end = be[3];
                    if (end == 0) { if (seg) { if (p5) p5->sib = seg; else h5 = seg; } }
                    else { T *last = 0;
                      for (T *x = seg; x != end; x = x->sib) {
                        T *c = mk(x->kind, x->name, x->sub);
                        if (last) last->sib = c; else if (p5) p5->sib = c; else h5 = c;
                        last = c; }
                      if (last) p5 = last; }
                  }
                  rpop(2);
                  T *t = mk('b', 0, h5);
                  if (pa4) pa4->sib = t; else ha4 = t; pa4 = t; }
                { T *h5 = 0, *p5 = 0;
                  rpush(&h5, 1); rpush(&p5, 1);
                  { T *x = CONSTS[390], *t = mk(x->kind, x->name, x->sub);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  { T *t = mk('s', bs[9]->name, 0);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  rpop(2);
                  T *t = mk('b', 0, h5);
                  if (pa4) pa4->sib = t; else ha4 = t; pa4 = t; }
                { T *h5 = 0, *p5 = 0;
                  rpush(&h5, 1); rpush(&p5, 1);
                  { T *x = CONSTS[392], *t = mk(x->kind, x->name, x->sub);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  {
                    T *seg = bs[0], *end = be[0];
                    if (end == 0) { if (seg) { if (p5) p5->sib = seg; else h5 = seg; } }
                    else { T *last = 0;
                      for (T *x = seg; x != end; x = x->sib) {
                        T *c = mk(x->kind, x->name, x->sub);
                        if (last) last->sib = c; else if (p5) p5->sib = c; else h5 = c;
                        last = c; }
                      if (last) p5 = last; }
                  }
                  rpop(2);
                  T *t = mk('b', 0, h5);
                  if (pa4) pa4->sib = t; else ha4 = t; pa4 = t; }
                { T *h5 = 0, *p5 = 0;
                  rpush(&h5, 1); rpush(&p5, 1);
                  { T *x = CONSTS[394], *t = mk(x->kind, x->name, x->sub);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  {
                    T *seg = bs[1], *end = be[1];
                    if (end == 0) { if (seg) { if (p5) p5->sib = seg; else h5 = seg; } }
                    else { T *last = 0;
                      for (T *x = seg; x != end; x = x->sib) {
                        T *c = mk(x->kind, x->name, x->sub);
                        if (last) last->sib = c; else if (p5) p5->sib = c; else h5 = c;
                        last = c; }
                      if (last) p5 = last; }
                  }
                  rpop(2);
                  T *t = mk('b', 0, h5);
                  if (pa4) pa4->sib = t; else ha4 = t; pa4 = t; }
                { T *h5 = 0, *p5 = 0;
                  rpush(&h5, 1); rpush(&p5, 1);
                  { T *x = CONSTS[396], *t = mk(x->kind, x->name, x->sub);
                    if (p5) p5->sib = t; else h5 = t; p5 = t; }
                  {
                    T *seg = bs[2], *end = be[2];
                    if (end == 0) { if (seg) { if (p5) p5->sib = seg; else h5 = seg; } }
                    else { T *last = 0;
                      for (T *x = seg; x != end; x = x->sib) {
                        T *c = mk(x->kind, x->name, x->sub);
                        if (last) last->sib = c; else if (p5) p5->sib = c; else h5 = c;
                        last = c; }
                      if (last) p5 = last; }
                  }
                  rpop(2);
                  T *t = mk('b', 0, h5);
                  if (pa4) pa4->sib = t; else ha4 = t; pa4 = t; }
                rpop(2);
                T *seg = fn_F124(ha4), *end = 0;
                if (seg) { if (p3) p3->sib = seg; else h3 = seg; }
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
        { T *x = CONSTS[397], *t = mk(x->kind, x->name, x->sub);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *h2 = 0, *p2 = 0;
            rpush(&h2, 1); rpush(&p2, 1);
            { T *x = CONSTS[398], *t = mk(x->kind, x->name, x->sub);
              if (p2) p2->sib = t; else h2 = t; p2 = t; }
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[399], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[8], *end = be[8];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[400], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[4], *end = be[4];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[401], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[5], *end = be[5];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[402], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[6], *end = be[6];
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
            { T *h3 = 0, *p3 = 0;
              rpush(&h3, 1); rpush(&p3, 1);
              { T *x = CONSTS[403], *t = mk(x->kind, x->name, x->sub);
                if (p3) p3->sib = t; else h3 = t; p3 = t; }
              {
                T *seg = bs[7], *end = be[7];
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
          { T *x = CONSTS[405], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          { T *t = mk('s', bs[9]->name, 0);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          rpop(2);
          T *t = mk('b', 0, h1);
          if (p) p->sib = t; else h = t; p = t; }
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[407], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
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
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[409], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          {
            T *seg = bs[1], *end = be[1];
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
          { T *x = CONSTS[411], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          {
            T *seg = bs[2], *end = be[2];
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
          rpop(2);
          rpop(3);
          if (arena_i > (arena_n >> 1)) h = gc(h);
          f = FN_F124; a = h; goto next_fn;
        }
        Lf63: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S5: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S3: { /* S3 */
      for (;;) {
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1079].name) goto Lf64;
        v0 = v0->sib;
        if (v0) goto Lf64;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf64: ;
      }
      rpop(3);
    }
    {
      T *bs[7] = {0}, *be[7];
      for (int j = 0; j < 7; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 7); rpush(be, 7);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1081].name) goto Lf65;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf65;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf65;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1092].name) goto Lf65;
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf65;
            v2 = 0;
            if (v2) goto Lf65;
            if (v2) goto Lf65;
          }
          v1 = v1->sib;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf65;
          v1 = 0;
          if (v1) goto Lf65;
          if (v1) goto Lf65;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf65;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf65;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1098].name) goto Lf65;
            v2 = v2->sib;
            if (v2) goto Lf65;
            if (v2) goto Lf65;
          }
          v1 = v1->sib;
          if (be[2] == UNBOUND) { bs[2] = v1; be[2] = 0; }
          else if (!teq(bs[2], be[2])) goto Lf65;
          v1 = 0;
          if (v1) goto Lf65;
          if (v1) goto Lf65;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf65;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf65;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1103].name) goto Lf65;
            v2 = v2->sib;
            if (v2) goto Lf65;
            if (v2) goto Lf65;
          }
          v1 = v1->sib;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf65;
          v1 = 0;
          if (v1) goto Lf65;
          if (v1) goto Lf65;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf65;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf65;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1108].name) goto Lf65;
            v2 = v2->sib;
            if (v2) goto Lf65;
            if (v2) goto Lf65;
          }
          v1 = v1->sib;
          if (be[4] == UNBOUND) { bs[4] = v1; be[4] = 0; }
          else if (!teq(bs[4], be[4])) goto Lf65;
          v1 = 0;
          if (v1) goto Lf65;
          if (v1) goto Lf65;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf65;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf65;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1113].name) goto Lf65;
            v2 = v2->sib;
            if (v2) goto Lf65;
            if (v2) goto Lf65;
          }
          v1 = v1->sib;
          if (be[5] == UNBOUND) { bs[5] = v1; be[5] = 0; }
          else if (!teq(bs[5], be[5])) goto Lf65;
          v1 = 0;
          if (v1) goto Lf65;
          if (v1) goto Lf65;
        }
        v0 = v0->sib;
        if (be[6] == UNBOUND) { bs[6] = v0; be[6] = 0; }
        else if (!teq(bs[6], be[6])) goto Lf65;
        v0 = 0;
        if (v0) goto Lf65;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[413], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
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
          rpop(2);
          rpop(3);
          return h;
        }
        Lf65: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1115].name) goto Lf66;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf66;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf66;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1121].name) goto Lf66;
            v2 = v2->sib;
            if (v2) goto Lf66;
            if (v2) goto Lf66;
          }
          v1 = v1->sib;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf66;
          v1 = 0;
          if (v1) goto Lf66;
          if (v1) goto Lf66;
        }
        v0 = v0->sib;
        if (v0) goto Lf66;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf66: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1123].name) goto Lf67;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf67;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf67;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1129].name) goto Lf67;
            v2 = v2->sib;
            if (v2) goto Lf67;
            if (v2) goto Lf67;
          }
          v1 = v1->sib;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf67;
          v1 = 0;
          if (v1) goto Lf67;
          if (v1) goto Lf67;
        }
        v0 = v0->sib;
        if (v0) goto Lf67;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf67: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1131].name) goto Lf68;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf68;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf68;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1137].name) goto Lf68;
            v2 = v2->sib;
            if (v2) goto Lf68;
            if (v2) goto Lf68;
          }
          v1 = v1->sib;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf68;
          v1 = 0;
          if (v1) goto Lf68;
          if (v1) goto Lf68;
        }
        v0 = v0->sib;
        if (v0) goto Lf68;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf68: ;
      }
      rpop(3);
    }
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1139].name) goto Lf69;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf69;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf69;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1146].name) goto Lf69;
            v2 = v2->sib;
            if (v2) goto Lf69;
            if (v2) goto Lf69;
          }
          v1 = v1->sib;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf69;
          v1 = 0;
          if (v1) goto Lf69;
          if (v1) goto Lf69;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf69;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf69;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1151].name) goto Lf69;
            v2 = v2->sib;
            if (v2) goto Lf69;
            if (v2) goto Lf69;
          }
          v1 = v1->sib;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf69;
          v1 = 0;
          if (v1) goto Lf69;
          if (v1) goto Lf69;
        }
        v0 = v0->sib;
        if (v0) goto Lf69;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf69: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S3: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S2: { /* S2 */
      for (;;) {
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1153].name) goto Lf70;
        v0 = v0->sib;
        if (v0) goto Lf70;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf70: ;
      }
      rpop(3);
    }
    {
      T *bs[6] = {0}, *be[6];
      for (int j = 0; j < 6; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 6); rpush(be, 6);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1155].name) goto Lf71;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf71;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf71;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1165].name) goto Lf71;
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf71;
            v2 = 0;
            if (v2) goto Lf71;
            if (v2) goto Lf71;
          }
          v1 = v1->sib;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf71;
          v1 = 0;
          if (v1) goto Lf71;
          if (v1) goto Lf71;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf71;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf71;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1171].name) goto Lf71;
            v2 = v2->sib;
            if (v2) goto Lf71;
            if (v2) goto Lf71;
          }
          v1 = v1->sib;
          if (be[2] == UNBOUND) { bs[2] = v1; be[2] = 0; }
          else if (!teq(bs[2], be[2])) goto Lf71;
          v1 = 0;
          if (v1) goto Lf71;
          if (v1) goto Lf71;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf71;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf71;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1176].name) goto Lf71;
            v2 = v2->sib;
            if (v2) goto Lf71;
            if (v2) goto Lf71;
          }
          v1 = v1->sib;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf71;
          v1 = 0;
          if (v1) goto Lf71;
          if (v1) goto Lf71;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf71;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf71;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1181].name) goto Lf71;
            v2 = v2->sib;
            if (v2) goto Lf71;
            if (v2) goto Lf71;
          }
          v1 = v1->sib;
          if (be[4] == UNBOUND) { bs[4] = v1; be[4] = 0; }
          else if (!teq(bs[4], be[4])) goto Lf71;
          v1 = 0;
          if (v1) goto Lf71;
          if (v1) goto Lf71;
        }
        v0 = v0->sib;
        if (be[5] == UNBOUND) { bs[5] = v0; be[5] = 0; }
        else if (!teq(bs[5], be[5])) goto Lf71;
        v0 = 0;
        if (v0) goto Lf71;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[415], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
          {
            T *seg = bs[4], *end = be[4];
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
          rpop(2);
          rpop(3);
          return h;
        }
        Lf71: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1183].name) goto Lf72;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf72;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf72;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1189].name) goto Lf72;
            v2 = v2->sib;
            if (v2) goto Lf72;
            if (v2) goto Lf72;
          }
          v1 = v1->sib;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf72;
          v1 = 0;
          if (v1) goto Lf72;
          if (v1) goto Lf72;
        }
        v0 = v0->sib;
        if (v0) goto Lf72;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf72: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1191].name) goto Lf73;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf73;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf73;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1197].name) goto Lf73;
            v2 = v2->sib;
            if (v2) goto Lf73;
            if (v2) goto Lf73;
          }
          v1 = v1->sib;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf73;
          v1 = 0;
          if (v1) goto Lf73;
          if (v1) goto Lf73;
        }
        v0 = v0->sib;
        if (v0) goto Lf73;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf73: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1199].name) goto Lf74;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf74;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf74;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1205].name) goto Lf74;
            v2 = v2->sib;
            if (v2) goto Lf74;
            if (v2) goto Lf74;
          }
          v1 = v1->sib;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf74;
          v1 = 0;
          if (v1) goto Lf74;
          if (v1) goto Lf74;
        }
        v0 = v0->sib;
        if (v0) goto Lf74;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf74: ;
      }
      rpop(3);
    }
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1207].name) goto Lf75;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf75;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf75;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1214].name) goto Lf75;
            v2 = v2->sib;
            if (v2) goto Lf75;
            if (v2) goto Lf75;
          }
          v1 = v1->sib;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf75;
          v1 = 0;
          if (v1) goto Lf75;
          if (v1) goto Lf75;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf75;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf75;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1219].name) goto Lf75;
            v2 = v2->sib;
            if (v2) goto Lf75;
            if (v2) goto Lf75;
          }
          v1 = v1->sib;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf75;
          v1 = 0;
          if (v1) goto Lf75;
          if (v1) goto Lf75;
        }
        v0 = v0->sib;
        if (v0) goto Lf75;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf75: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S2: ни один слог не подошёл\n"); exit(3);
      }
    }
    case FN_S1: { /* S1 */
      for (;;) {
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1221].name) goto Lf76;
        v0 = v0->sib;
        if (v0) goto Lf76;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf76: ;
      }
      rpop(3);
    }
    {
      T *bs[5] = {0}, *be[5];
      for (int j = 0; j < 5; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 5); rpush(be, 5);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1223].name) goto Lf77;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf77;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf77;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1232].name) goto Lf77;
            v2 = v2->sib;
            if (be[0] == UNBOUND) { bs[0] = v2; be[0] = 0; }
            else if (!teq(bs[0], be[0])) goto Lf77;
            v2 = 0;
            if (v2) goto Lf77;
            if (v2) goto Lf77;
          }
          v1 = v1->sib;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf77;
          v1 = 0;
          if (v1) goto Lf77;
          if (v1) goto Lf77;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf77;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf77;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1238].name) goto Lf77;
            v2 = v2->sib;
            if (v2) goto Lf77;
            if (v2) goto Lf77;
          }
          v1 = v1->sib;
          if (be[2] == UNBOUND) { bs[2] = v1; be[2] = 0; }
          else if (!teq(bs[2], be[2])) goto Lf77;
          v1 = 0;
          if (v1) goto Lf77;
          if (v1) goto Lf77;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf77;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf77;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1243].name) goto Lf77;
            v2 = v2->sib;
            if (v2) goto Lf77;
            if (v2) goto Lf77;
          }
          v1 = v1->sib;
          if (be[3] == UNBOUND) { bs[3] = v1; be[3] = 0; }
          else if (!teq(bs[3], be[3])) goto Lf77;
          v1 = 0;
          if (v1) goto Lf77;
          if (v1) goto Lf77;
        }
        v0 = v0->sib;
        if (be[4] == UNBOUND) { bs[4] = v0; be[4] = 0; }
        else if (!teq(bs[4], be[4])) goto Lf77;
        v0 = 0;
        if (v0) goto Lf77;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
        { T *h1 = 0, *p1 = 0;
          rpush(&h1, 1); rpush(&p1, 1);
          { T *x = CONSTS[417], *t = mk(x->kind, x->name, x->sub);
            if (p1) p1->sib = t; else h1 = t; p1 = t; }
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
          rpop(2);
          rpop(3);
          return h;
        }
        Lf77: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1245].name) goto Lf78;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf78;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf78;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1251].name) goto Lf78;
            v2 = v2->sib;
            if (v2) goto Lf78;
            if (v2) goto Lf78;
          }
          v1 = v1->sib;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf78;
          v1 = 0;
          if (v1) goto Lf78;
          if (v1) goto Lf78;
        }
        v0 = v0->sib;
        if (v0) goto Lf78;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf78: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1253].name) goto Lf79;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf79;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf79;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1259].name) goto Lf79;
            v2 = v2->sib;
            if (v2) goto Lf79;
            if (v2) goto Lf79;
          }
          v1 = v1->sib;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf79;
          v1 = 0;
          if (v1) goto Lf79;
          if (v1) goto Lf79;
        }
        v0 = v0->sib;
        if (v0) goto Lf79;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf79: ;
      }
      rpop(3);
    }
    {
      T *bs[1] = {0}, *be[1];
      for (int j = 0; j < 1; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 1); rpush(be, 1);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1261].name) goto Lf80;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf80;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf80;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1267].name) goto Lf80;
            v2 = v2->sib;
            if (v2) goto Lf80;
            if (v2) goto Lf80;
          }
          v1 = v1->sib;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf80;
          v1 = 0;
          if (v1) goto Lf80;
          if (v1) goto Lf80;
        }
        v0 = v0->sib;
        if (v0) goto Lf80;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf80: ;
      }
      rpop(3);
    }
    {
      T *bs[2] = {0}, *be[2];
      for (int j = 0; j < 2; j++) be[j] = UNBOUND;
      rpush(&a, 1); rpush(bs, 2); rpush(be, 2);
      { T *v0 = a;
        if (!v0 || v0->kind != 's' || v0->name != PATS[1269].name) goto Lf81;
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf81;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf81;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1276].name) goto Lf81;
            v2 = v2->sib;
            if (v2) goto Lf81;
            if (v2) goto Lf81;
          }
          v1 = v1->sib;
          if (be[0] == UNBOUND) { bs[0] = v1; be[0] = 0; }
          else if (!teq(bs[0], be[0])) goto Lf81;
          v1 = 0;
          if (v1) goto Lf81;
          if (v1) goto Lf81;
        }
        v0 = v0->sib;
        if (!v0 || v0->kind != 'b') goto Lf81;
        { T *v1 = v0->sub;
          if (!v1 || v1->kind != 'b') goto Lf81;
          { T *v2 = v1->sub;
            if (!v2 || v2->kind != 's' || v2->name != PATS[1281].name) goto Lf81;
            v2 = v2->sib;
            if (v2) goto Lf81;
            if (v2) goto Lf81;
          }
          v1 = v1->sib;
          if (be[1] == UNBOUND) { bs[1] = v1; be[1] = 0; }
          else if (!teq(bs[1], be[1])) goto Lf81;
          v1 = 0;
          if (v1) goto Lf81;
          if (v1) goto Lf81;
        }
        v0 = v0->sib;
        if (v0) goto Lf81;
        { T *h = 0, *p = 0;
          rpush(&h, 1); rpush(&p, 1);
          rpop(2);
          rpop(3);
          return h;
        }
        Lf81: ;
      }
      rpop(3);
    }
    fprintf(stderr, "S1: ни один слог не подошёл\n"); exit(3);
      }
    }
    default: fprintf(stderr, "run_fn: bad id %%d\n", f); exit(2);
    }
    next_fn: ;
  }
}
static T *fn_VT(T *a) { return run_fn(FN_VT, a); }
static T *fn_F124(T *a) { return run_fn(FN_F124, a); }
static T *fn_S6(T *a) { return run_fn(FN_S6, a); }
static T *fn_S7(T *a) { return run_fn(FN_S7, a); }
static T *fn_S21(T *a) { return run_fn(FN_S21, a); }
static T *fn_S20(T *a) { return run_fn(FN_S20, a); }
static T *fn_S9(T *a) { return run_fn(FN_S9, a); }
static T *fn_S19(T *a) { return run_fn(FN_S19, a); }
static T *fn_S18(T *a) { return run_fn(FN_S18, a); }
static T *fn_S11(T *a) { return run_fn(FN_S11, a); }
static T *fn_S17(T *a) { return run_fn(FN_S17, a); }
static T *fn_S16(T *a) { return run_fn(FN_S16, a); }
static T *fn_S15(T *a) { return run_fn(FN_S15, a); }
static T *fn_S14(T *a) { return run_fn(FN_S14, a); }
static T *fn_S13(T *a) { return run_fn(FN_S13, a); }
static T *fn_S12(T *a) { return run_fn(FN_S12, a); }
static T *fn_S10(T *a) { return run_fn(FN_S10, a); }
static T *fn_S8(T *a) { return run_fn(FN_S8, a); }
static T *fn_S4(T *a) { return run_fn(FN_S4, a); }
static T *fn_S5(T *a) { return run_fn(FN_S5, a); }
static T *fn_S3(T *a) { return run_fn(FN_S3, a); }
static T *fn_S2(T *a) { return run_fn(FN_S2, a); }
static T *fn_S1(T *a) { return run_fn(FN_S1, a); }
static T *call_fn(const char *fname, T *args) {
    if (!strcmp(fname, "VT")) return fn_VT(args);
    if (!strcmp(fname, "F124")) return fn_F124(args);
    if (!strcmp(fname, "S6")) return fn_S6(args);
    if (!strcmp(fname, "S7")) return fn_S7(args);
    if (!strcmp(fname, "S21")) return fn_S21(args);
    if (!strcmp(fname, "S20")) return fn_S20(args);
    if (!strcmp(fname, "S9")) return fn_S9(args);
    if (!strcmp(fname, "S19")) return fn_S19(args);
    if (!strcmp(fname, "S18")) return fn_S18(args);
    if (!strcmp(fname, "S11")) return fn_S11(args);
    if (!strcmp(fname, "S17")) return fn_S17(args);
    if (!strcmp(fname, "S16")) return fn_S16(args);
    if (!strcmp(fname, "S15")) return fn_S15(args);
    if (!strcmp(fname, "S14")) return fn_S14(args);
    if (!strcmp(fname, "S13")) return fn_S13(args);
    if (!strcmp(fname, "S12")) return fn_S12(args);
    if (!strcmp(fname, "S10")) return fn_S10(args);
    if (!strcmp(fname, "S8")) return fn_S8(args);
    if (!strcmp(fname, "S4")) return fn_S4(args);
    if (!strcmp(fname, "S5")) return fn_S5(args);
    if (!strcmp(fname, "S3")) return fn_S3(args);
    if (!strcmp(fname, "S2")) return fn_S2(args);
    if (!strcmp(fname, "S1")) return fn_S1(args);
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
        T *args = ({ root->sib = 0; root; });
        if (getenv("REFAL2C_DEBUG")) {
            fprintf(stderr, "--- root ---\n"); dump_term(root, 0);
            fprintf(stderr, "--- аргументы входа ---\n"); dump_chain(args, 0);
        }
        T *res = fn_VT(args);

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
