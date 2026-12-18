/* cand_v2.c — «третий тир»: прямой код задачи TM «P → QQ» (итерация 2).
 * © Корлюков Павел Николаевич (Pavel Karliukou), 2026.
 *
 * Итерация 1 (cand_v1) прошла verify 6/6, но REJECTED: не было режима
 * --bench (ускорение не измерено). Правка: тот же CLI, что у gen_r2 —
 * cand input.xml [--bench [reps]] (warm-замер в процессе, вывод — в stderr).
 *
 * Семейство TMg: лента B^L P^k B^r, State=start, головка на первом P (L >= k).
 * Прямая формула O(L+k+r): P^k -> Q^2k, k новых Q занимают B-клетки слева;
 * останов — на первой B справа от блока, головка смещается вправо.
 * Вне семейства — точная симуляция пяти правил машины.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static char *slurp(const char *path, long *n) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(2); }
    fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc(*n + 1);
    if (!b || fread(b, 1, *n, f) != (size_t)*n) { fprintf(stderr, "read error\n"); exit(2); }
    b[*n] = 0; fclose(f); return b;
}

static int sect_cells(const char *s, const char *open, const char *close, char *out) {
    const char *a = strstr(s, open);
    if (!a) return -1;
    a += strlen(open);
    const char *b = strstr(a, close);
    if (!b) return -1;
    int n = 0;
    for (const char *p = a; p < b; ) {
        const char *c0 = strstr(p, "<Cell>");
        if (!c0 || c0 >= b) break;
        c0 += 6;
        const char *c1 = strstr(c0, "</Cell>");
        if (!c1 || c1 > b) break;
        char ch = 0;
        for (const char *q = c0; q < c1; q++) if ((unsigned char)*q > ' ') { ch = *q; break; }
        out[n++] = ch ? ch : 'B';
        p = c1 + 7;
    }
    return n;
}

static char sect_sym(const char *s) {
    const char *a = strstr(s, "<Symbol>");
    if (!a) return 'B';
    a += 8;
    const char *b = strstr(a, "</Symbol>");
    if (!b) return 'B';
    for (const char *q = a; q < b; q++) if ((unsigned char)*q > ' ') return *q;
    return 'B';
}

#define CAP (1 << 22)
static char g_tape[CAP];
static char g_left[1 << 21], g_right[1 << 21];

/* разбор входа + прямая формула (семейство) или симуляция (вне семьи) */
static void compute(const char *src, char *tape, int *plen, int *phead) {
    int L = sect_cells(src, "<LeftTape>", "</LeftTape>", g_left);
    int R = sect_cells(src, "<RightTape>", "</RightTape>", g_right);
    char sym = sect_sym(src);
    if (L < 0 || R < 0 || L + R + 2 >= CAP / 4) { fprintf(stderr, "bad input\n"); exit(2); }

    int family = (sym == 'P');
    for (int i = 0; family && i < L; i++) if (g_left[i] != 'B') family = 0;
    int k = 0;
    if (family) {
        k = 1;
        while (k - 1 < R && g_right[k - 1] == 'P') k++;
        if (k > L) family = 0;
        for (int i = k - 1; family && i < R; i++) if (g_right[i] != 'B') family = 0;
        if (family && R - (k - 1) < 1) family = 0;
    }

    if (family) {
        int total = L + R + 1;
        int lk = L - k;
        for (int i = 0; i < lk; i++) tape[i] = 'B';
        for (int i = lk; i < lk + 2 * k; i++) tape[i] = 'Q';
        for (int i = k - 1; i < R; i++) tape[lk + 2 * k + (i - (k - 1))] = g_right[i];
        *plen = total;
        *phead = L + k + 1;
        return;
    }

    /* вне семейства: точная симуляция правил машины */
    memset(tape, 'B', CAP);
    for (int i = 0; i < L; i++) tape[i] = g_left[L - 1 - i];
    tape[L] = sym;
    for (int i = 0; i < R; i++) tape[L + 1 + i] = g_right[i];
    int len = L + 1 + R, head = L;
    char state = 's';
    for (;;) {
        if (head < 0) { memmove(tape + 4096, tape, len); head += 4096; len += 4096; }
        if (head >= len) { if (len + 1 >= CAP) { fprintf(stderr, "tape overflow\n"); exit(2); } tape[len++] = 'B'; }
        char c = tape[head];
        if (state == 's' && c == 'B') { tape[head] = 'B'; head += 1; break; }
        else if (state == 's' && c == 'Q') { tape[head] = 'Q'; head += 1; }
        else if (state == 's' && c == 'P') { tape[head] = 'Q'; state = 'm'; head -= 1; }
        else if (state == 'm' && c == 'Q') { tape[head] = 'Q'; head -= 1; }
        else if (state == 'm' && c == 'B') { tape[head] = 'Q'; state = 's'; head += 1; }
        else break;
    }
    *plen = len; *phead = head;
}

/* сериализация — точная копия bench/tm_interp.py:serialize (+\n) */
static void emit(const char *tape, int len, int head) {
    fputs("<tm><LeftTape>", stdout);
    for (int i = head - 1; i >= 0; i--) printf("<Nod><Cell>%c</Cell>", tape[i]);
    for (int i = 0; i < head; i++) fputs("</Nod>", stdout);
    char sym = (head >= 0 && head < len) ? tape[head] : 'B';
    printf("</LeftTape><Symbol>%c</Symbol><RightTape>", sym);
    int r0 = head + 1, nright = (len > r0) ? len - r0 : 0;
    for (int i = (r0 > 0 ? r0 : 0); i < len; i++) printf("<Nod><Cell>%c</Cell>", tape[i]);
    for (int i = 0; i < nright; i++) fputs("</Nod>", stdout);
    fputs("</RightTape></tm>\n", stdout);
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: cand input.xml [--bench [reps]]\n"); return 2; }
    int reps = 0;
    if (argc >= 3 && !strcmp(argv[2], "--bench")) reps = argc >= 4 ? atoi(argv[3]) : 200;

    long flen; char *src = slurp(argv[1], &flen);

    if (reps > 0) {
        double sum = 0, best = 1e30;
        for (int r = 0; r < reps; r++) {
            struct timespec t0, t1;
            clock_gettime(CLOCK_MONOTONIC, &t0);
            int len, head;
            compute(src, g_tape, &len, &head);      /* как у gen_r2: разбор + вычисление */
            clock_gettime(CLOCK_MONOTONIC, &t1);
            double dt = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;
            sum += dt; if (dt < best) best = dt;
        }
        fprintf(stderr, "median~%.1f us  best %.1f us  (n=%d reps)\n",
                sum / reps * 1e6, best * 1e6, reps);
        return 0;
    }

    int len, head;
    compute(src, g_tape, &len, &head);
    emit(g_tape, len, head);
    return 0;
}
