/* residual.c — транслитерация остатка SCP4 в C, 1:1.
 * Источник: result/TMDoublePQ/r_TMDoublePQ_2.ref (остаток 2-го прохода SCP4,
 * Karliukou&Nemytykh 2002, задача TMDoublePQ: n P -> 2n Q).
 * © Корлюков Павел Николаевич (Pavel Karliukou), 2026.
 *
 * Каждая ветка C ниже соответствует слогу Gmst1/F16/F69 исходного остатка
 * (ссылки на слоги в комментариях). Представление данных: цепочка Nod
 * (Nod (Cell c) next) — как в термах Рефал; порядок = порядок файла (ближайшая
 * к головке ячейка — первая). Никаких таблиц инструкций — они свёрнуты SCP4.
 *
 * Сборка:  gcc -O2 -o residual residual.c
 * Запуск:  ./residual input.xml > output.xml        (байт-в-байт = остаток)
 *          ./residual input.xml --bench [reps]      (замер, медиана мкс)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct Nod { char cell; struct Nod *next; } Nod;

static Nod *arena; static size_t arena_i, arena_n;

static Nod *node(char c, Nod *next) {
    if (arena_i >= arena_n) { fprintf(stderr, "arena overflow\n"); exit(2); }
    Nod *p = &arena[arena_i++];
    p->cell = c; p->next = next;
    return p;
}

/* ---------------- парсер входа (лента из <Cell>-цепочек) ---------------- */
static char *slurp(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    fseek(f, 0, SEEK_END); *len = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc(*len + 1);
    if (fread(b, 1, *len, f) != *len) { perror("read"); exit(1); }
    b[*len] = 0; fclose(f); return b;
}

static Nod *parse_cells(const char *s, const char *e, Nod *tail) {
    /* собирает <Cell>X</Cell> в цепочку в порядке документа; tail — хвост */
    Nod *head = tail, *prev = NULL;
    const char *p = s;
    while (p < e) {
        const char *a = strstr(p, "<Cell>");
        if (!a || a >= e) break;
        a += 6;
        const char *b = strstr(a, "</Cell>");
        if (!b || b >= e) break;
        Nod *n = node(*a, NULL);   /* в задаче ячейка — 1 символ */
        if (prev) prev->next = n; else head = n;
        prev = n;
        p = b + 7;
    }
    return head;
}

static const char *between(const char *buf, const char *t1, const char *t2,
                           const char **end) {
    const char *a = strstr(buf, t1);
    if (!a) { fprintf(stderr, "no %s\n", t1); exit(1); }
    a += strlen(t1);
    const char *b = strstr(a, t2);
    if (!b) { fprintf(stderr, "no %s\n", t2); exit(1); }
    *end = b; return a;
}

/* ---------------- сериализация (байт-в-байт формат стенда) ---------------- */
static char *out_buf; static size_t out_i;

static void emit(const char *s) {
    size_t n = strlen(s);
    memcpy(out_buf + out_i, s, n); out_i += n;
}

static void emit_chain(Nod *c) {
    char tmp[64];
    size_t cnt = 0;
    for (Nod *p = c; p; p = p->next) {
        snprintf(tmp, sizeof tmp, "<Nod><Cell>%c</Cell>", p->cell);
        emit(tmp); cnt++;
    }
    for (size_t i = 0; i < cnt; i++) emit("</Nod>");
}

static void emit_result(Nod *left, char sym, Nod *right) {
    emit("<tm><LeftTape>"); emit_chain(left);
    emit("</LeftTape><Symbol>");
    char s2[2] = { sym, 0 }; emit(s2);
    emit("</Symbol><RightTape>"); emit_chain(right);
    emit("</RightTape></tm>");
}

/* ---------------- остаток SCP4: Gmst1 / F16 / F69 ----------------
 * Источник r_TMDoublePQ_2.ref. Цепочки: L = левая (от головки наружу),
 * R = правая (от головки наружу). sym — ячейка под головкой.
 */

static void F16(Nod *L, Nod *R, char sym);

/* F69 (e.106) e.110 — фаза moveleft; головка на первой ячейке L. */
static void F69(Nod *L, Nod *R) {
    if (!L) { fprintf(stderr, "F69: left exhausted\n"); exit(2); }
    if (L->cell == 'Q') {
        /* слог 1: ((Nod)((Cell)Q)((Nod)e.171)e.166) e.106) ((Nod)e.164) e.110
         *        = <F69 (((Nod)e.171)) ((Nod)((Cell)Q)((Nod)e.164)))>
         * (moveleft,Q)->(Q,moveleft,left): Q пишется в правую цепочку */
        F69(L->next, node('Q', R));
    } else if (L->cell == 'B') {
        /* слоги 2-3: ((Nod)((Cell)B)((Nod)e.176)e.166) ... ((Nod)((Cell)s.180)...)
         *        = <F16 (((Nod)((Cell)Q)((Nod)((Cell)Q)((Nod)e.176))))) ... s.180>
         * (moveleft,B)->(Q,start,right): B-узел заменяется двумя Q
         * (свёртка записи P->Q и B->Q одного шага машины) */
        if (!R) { fprintf(stderr, "F69: right exhausted\n"); exit(2); }
        F16(node('Q', node('Q', L->next)), R->next, R->cell);
    } else {
        fprintf(stderr, "F69: unexpected cell %c\n", L->cell); exit(2);
    }
}

/* F16 (e.106) (e.110) s.112 — фаза start; головка на sym. */
static void F16(Nod *L, Nod *R, char sym) {
    if (sym == 'B') {
        /* слоги 1-2: ... B = ((tm)((LeftTape)((Nod)((Cell)B)((Nod)e.115)))
         *               ((Symbol)s.119)((RightTape)...))
         * (start,B)->(B,stop,right): стоп; B в левую цепочку, головка вправо */
        if (!R) { fprintf(stderr, "F16 halt: right exhausted\n"); exit(2); }
        emit_result(node('B', L), R->cell, R->next);
    } else if (sym == 'Q') {
        /* слоги 3-4: ... Q = <F16 (((Nod)((Cell)Q)((Nod)e.137))) ... s.141>
         * (start,Q)->(Q,start,right): Q в левую цепочку, головка вправо */
        if (!R) { fprintf(stderr, "F16 Q: right exhausted\n"); exit(2); }
        F16(node('Q', L), R->next, R->cell);
    } else if (sym == 'P') {
        /* слог 5: (e.106)(e.110) P = <F69 (e.106) e.110>
         * (start,P)->(Q,moveleft,left): переход в moveleft (запись Q
         * свёрнута с B->Q шага moveleft — см. F69, слоги 2-3) */
        F69(L, R);
    } else {
        fprintf(stderr, "F16: unexpected symbol %c\n", sym); exit(2);
    }
}

/* Gmst1: входной документ -> F16. */
static void Gmst1(Nod *left, Nod *right, char sym) {
    F16(left, right, sym);
}

/* ---------------- main ---------------- */
int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s input.xml [--bench [reps]]\n", argv[0]); return 1; }
    size_t flen;
    char *file = slurp(argv[1], &flen);

    int reps = 1;
    if (argc >= 3 && strcmp(argv[2], "--bench") == 0)
        reps = argc >= 4 ? atoi(argv[3]) : 200;

    /* арена узлов: остаток сохраняет Θ(n²) шагов машины (2n²+7) — узлов ~n² */
    size_t cells = 0;
    for (const char *p = file; (p = strstr(p, "<Cell>")); p += 6) cells++;
    size_t n_est = cells / 2 + 2;
    arena_n = 2 * n_est * n_est + 8 * n_est + cells + 128;
    arena = calloc(arena_n, sizeof(Nod));
    out_buf = malloc(flen * 2 + 4096);

    double best = 1e30, sum = 0;
    for (int r = 0; r < reps; r++) {
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);

        /* сброс арены и выхода */
        arena_i = 0; out_i = 0;

        const char *e;
        const char *ls = between(file, "<LeftTape>", "</LeftTape>", &e);
        Nod *left = parse_cells(ls, e, NULL);
        const char *ss = between(file, "<Symbol>", "</Symbol>", &e);
        char sym = *ss;
        const char *rs = between(file, "<RightTape>", "</RightTape>", &e);
        Nod *right = parse_cells(rs, e, NULL);

        Gmst1(left, right, sym);

        clock_gettime(CLOCK_MONOTONIC, &t1);
        double dt = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;
        sum += dt; if (dt < best) best = dt;
    }

    if (reps == 1) {
        fwrite(out_buf, 1, out_i, stdout);
    } else {
        fprintf(stderr, "median~%.1f us  best %.1f us  (n=%d reps, out %zu bytes)\n",
                sum / reps * 1e6, best * 1e6, reps, out_i);
    }
    return 0;
}
