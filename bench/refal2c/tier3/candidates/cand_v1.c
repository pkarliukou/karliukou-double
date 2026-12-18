/* cand_v1.c — «третий тир»: прямой код задачи TM «P → QQ».
 * © Корлюков Павел Николаевич (Pavel Karliukou), 2026.
 *
 * Контракт: argv[1] — входной XML (семейство TMg), stdout — <tm>…</tm>\n.
 * Семейство: лента B^L P^k B^r, State=start, головка на первом P (L >= k).
 * Прямая формула O(L+k+r): блок P^k под головкой -> Q^2k, k новых Q
 * занимают k B-ячеек слева; останов — на первой B справа от блока,
 * головка смещается вправо последним движением.
 * Вне семейства — точная симуляция пяти правил машины (корректно, не быстро).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *slurp(const char *path, long *n) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(2); }
    fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc(*n + 1);
    if (!b || fread(b, 1, *n, f) != (size_t)*n) { fprintf(stderr, "read error\n"); exit(2); }
    b[*n] = 0; fclose(f); return b;
}

/* клетки секции в порядке документа; возвращает количество (-1 — нет секции) */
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

/* сериализация — точная копия bench/tm_interp.py:serialize */
static void emit(const char *tape, int len, int head) {
    fputs("<tm><LeftTape>", stdout);           /* tape[:head][::-1] */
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
    if (argc < 2) { fprintf(stderr, "usage: cand input.xml\n"); return 2; }
    long flen; char *src = slurp(argv[1], &flen);

    static char left[1 << 21], right[1 << 21];
    int L = sect_cells(src, "<LeftTape>", "</LeftTape>", left);
    int R = sect_cells(src, "<RightTape>", "</RightTape>", right);
    char sym = sect_sym(src);
    if (L < 0 || R < 0) { fprintf(stderr, "нет секций ленты\n"); return 2; }

    /* ---- проверка семейства: B^L P^k B^r, головка на первом P ---- */
    int family = (sym == 'P');
    for (int i = 0; family && i < L; i++) if (left[i] != 'B') family = 0;
    int k = 0;
    if (family) {
        k = 1;
        while (k - 1 < R && right[k - 1] == 'P') k++;
        if (k > L) family = 0;                       /* слева потребовался бы рост ленты */
        for (int i = k - 1; family && i < R; i++) if (right[i] != 'B') family = 0;
        if (family && R - (k - 1) < 1) family = 0;   /* нужна B для останова */
    }

    if (family) {
        /* прямая формула: длина ленты сохраняется */
        int total = L + R + 1;
        char *tape = malloc(total + 1);
        int lk = L - k;                              /* B-клетки слева, которые остаются */
        for (int i = 0; i < lk; i++) tape[i] = 'B';
        for (int i = lk; i < lk + 2 * k; i++) tape[i] = 'Q';
        for (int i = k - 1; i < R; i++) tape[lk + 2 * k + (i - (k - 1))] = right[i];
        int head = L + k + 1;                        /* останов на tail[0], движение вправо */
        emit(tape, total, head);
        return 0;
    }

    /* ---- вне семейства: точная симуляция правил машины ---- */
    int cap = 4 * (L + R + 2) + 16384;
    char *tape = malloc(cap);
    memset(tape, 'B', cap);
    for (int i = 0; i < L; i++) tape[i] = left[L - 1 - i];   /* reverse(left) */
    tape[L] = sym;
    for (int i = 0; i < R; i++) tape[L + 1 + i] = right[i];
    int len = L + 1 + R, head = L;
    char state = 's';   /* 's' = start, 'm' = moveleft */
    for (;;) {
        if (head < 0) { memmove(tape + 4096, tape, len); head += 4096; len += 4096; }
        if (head >= len) { tape[len++] = 'B'; }
        char c = tape[head];
        if (state == 's' && c == 'B') { tape[head] = 'B'; head += 1; break; }   /* стоп */
        else if (state == 's' && c == 'Q') { tape[head] = 'Q'; head += 1; }
        else if (state == 's' && c == 'P') { tape[head] = 'Q'; state = 'm'; head -= 1; }
        else if (state == 'm' && c == 'Q') { tape[head] = 'Q'; head -= 1; }
        else if (state == 'm' && c == 'B') { tape[head] = 'Q'; state = 's'; head += 1; }
        else break;   /* нет инструкции — останов */
    }
    emit(tape, len, head);
    return 0;
}
