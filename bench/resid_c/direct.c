/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 Pavel Karliukou */
/* direct.c — прямой код (потолок задачи): n P -> 2n Q, замкнутая форма.
 * © Корлюков Павел Николаевич (Pavel Karliukou), 2026.
 * Сборка: gcc -O2 -o direct direct.c
 * Запуск: ./direct input.xml > output.xml   (байт-в-байт = остаток SCP4)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: %s input.xml [--bench [reps]]\n", argv[0]); return 1; }
    FILE *f = fopen(argv[1], "rb");
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    char *buf = malloc(len + 1);
    if (fread(buf, 1, len, f) != (size_t)len) return 1;
    buf[len] = 0; fclose(f);

    int reps = 1;
    if (argc >= 3 && strcmp(argv[2], "--bench") == 0)
        reps = argc >= 4 ? atoi(argv[3]) : 200;

    size_t out_cap = (size_t)len * 2 + 4096;
    char *out = malloc(out_cap);

    double sum = 0, best = 1e30;
    for (int r = 0; r < reps; r++) {
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);

        size_t n = 0;
        for (const char *p = buf; (p = strstr(p, "<Cell>P</Cell>")); p += 7) n++;
        if (strstr(buf, "<Symbol>P</Symbol>")) n++;

        size_t o = 0;
        o += sprintf(out + o, "<tm><LeftTape>");
        /* цепочка: 1 B + 2n Q + 6 B — все <Nod> открытия, затем закрытия */
        o += sprintf(out + o, "<Nod><Cell>B</Cell>");
        for (size_t i = 0; i < 2 * n; i++) o += sprintf(out + o, "<Nod><Cell>Q</Cell>");
        for (size_t i = 0; i < 6; i++)   o += sprintf(out + o, "<Nod><Cell>B</Cell>");
        for (size_t i = 0; i < 2 * n + 7; i++) o += sprintf(out + o, "</Nod>");
        o += sprintf(out + o, "</LeftTape><Symbol>B</Symbol><RightTape>");
        for (size_t i = 0; i < 3; i++) o += sprintf(out + o, "<Nod><Cell>B</Cell>");
        for (size_t i = 0; i < 3; i++) o += sprintf(out + o, "</Nod>");
        o += sprintf(out + o, "</RightTape></tm>");

        clock_gettime(CLOCK_MONOTONIC, &t1);
        double dt = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;
        sum += dt; if (dt < best) best = dt;
        if (r == 0 && reps == 1) fwrite(out, 1, o, stdout);
    }
    if (reps > 1)
        fprintf(stderr, "median~%.1f us  best %.1f us  (n=%d reps)\n",
                sum / reps * 1e6, best * 1e6, reps);
    return 0;
}
