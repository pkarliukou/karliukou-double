#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
collect_stats.py — сводка замеров демонстрации double interpretation
(демо А.В. Корлюкова demo_scp4xslt, 26.12.2001) против эталона 2001 года.

Читает result/*/{r_,s_}*.txt (шаги/время машины Рефала), сверяет выходы .xml
и остаточные программы .ref с reference_2001/ и печатает таблицы.
"""
import os
import re
import sys
import glob

BASE = os.path.dirname(os.path.abspath(__file__))
RES = os.path.join(BASE, "result")
def _find_ref(base):
    """reference_2001: локально (стенд) или в соседнем karliukou-legacy-archive (публикация)."""
    for c in (os.path.join(base, "reference_2001"),
              os.path.join(os.path.dirname(base), "karliukou-legacy-archive", "reference_2001"),
              os.path.join(os.path.dirname(base), "pub", "karliukou-legacy-archive", "reference_2001")):
        if os.path.isdir(c):
            return c
    return os.path.join(base, "reference_2001")
REF = _find_ref(BASE)

EXPS = ["TM", "TMPQ", "TMDoublePQ", "TMNPQ", "TMNDoublePQ"]
SUFFIX = {"TM": "TM", "TMPQ": "TMPQ", "TMDoublePQ": "TMDoublePQ",
          "TMNPQ": "TMNPQ", "TMNDoublePQ": "TMNDoublePQ"}

LINE = re.compile(r"\(\s*(\d+)\s*\)\s+([\d.]+)\s*-\s*(.*)")


def parse_txt(path):
    """-> {phase: (steps, time)}"""
    out = {}
    if not os.path.exists(path):
        return out
    with open(path) as f:
        for line in f:
            m = LINE.match(line.strip())
            if m:
                out[m.group(3).strip()] = (int(m.group(1)), float(m.group(2)))
    return out


def trans_steps_time(d):
    for key in ("transformation",):
        if key in d:
            return d[key]
    return (None, None)


def norm_bytes(path):
    with open(path, "rb") as f:
        data = f.read()
    return data.replace(b"\r\n", b"\n").replace(b"\r", b"\n")


def xml_equal(a, b):
    try:
        return norm_bytes(a) == norm_bytes(b)
    except OSError:
        return False


def ref_equal(a, b):
    """Остаточные .ref: игнорируем строку с датой создания."""
    def strip_date(p):
        txt = norm_bytes(p).decode("latin1")
        return "\n".join(l for l in txt.split("\n") if "This file was created at" not in l)
    try:
        return strip_date(a) == strip_date(b)
    except OSError:
        return False


def main():
    rows = []
    print("=" * 100)
    print("СВЕРКА ШАГОВ (эталон 2001 = reference_2001, колонки: файл -> шаги)")
    print("=" * 100)
    hdr = f"{'example':<16} {'file':<22} {'steps ours':>12} {'steps 2001':>12}  match"
    print(hdr)
    all_ok = True
    for ex in EXPS:
        name = SUFFIX[ex]
        for tag in ["", "16"]:
            for pre in ("r_", "s_"):
                for sfx in ("", "_2"):
                    fname = f"{pre}{name}{tag}{sfx}.txt"
                    p_ours = os.path.join(RES, name, fname)
                    p_ref = os.path.join(REF, name, fname)
                    if not os.path.exists(p_ref):
                        continue
                    ours = parse_txt(p_ours)
                    ref = parse_txt(p_ref)
                    o_steps, _ = trans_steps_time(ours)
                    r_steps, _ = trans_steps_time(ref)
                    ok = (o_steps == r_steps)
                    all_ok &= ok
                    print(f"{name:<16} {fname:<22} {str(o_steps):>12} {str(r_steps):>12}  {'OK' if ok else 'DIFF'}")
    print()
    print("=" * 100)
    print("СВЕРКА ВЫХОДОВ XML И ОСТАТКОВ .ref")
    print("=" * 100)
    for ex in EXPS:
        name = SUFFIX[ex]
        for path in sorted(glob.glob(os.path.join(REF, name, "*"))):
            base = os.path.basename(path)
            p_ours = os.path.join(RES, name, base)
            if base.endswith(".xml"):
                ok = xml_equal(p_ours, path)
                all_ok &= ok
                print(f"{name:<16} {base:<22} xml  {'OK' if ok else 'DIFF'}")
            elif base.endswith(".ref"):
                ok = ref_equal(p_ours, path)
                all_ok &= ok
                print(f"{name:<16} {base:<22} ref  {'OK' if ok else 'DIFF (кроме даты)'}")
    print()
    print("=" * 100)
    print("ТАБЛИЦА УСКОРЕНИЙ (по шагам трансформации)")
    print("=" * 100)
    print(f"{'example':<16} {'input':<7} {'orig steps':>12} {'res1 steps':>12} {'res2 steps':>12} {'Kstep(2)':>10} {'Kstep(1)':>10}")
    table = {}
    for ex in EXPS:
        name = SUFFIX[ex]
        for tag in ["", "16"]:
            r = parse_txt(os.path.join(RES, name, f"r_{name}{tag}.txt"))
            s1 = parse_txt(os.path.join(RES, name, f"s_{name}{tag}.txt"))
            s2 = parse_txt(os.path.join(RES, name, f"s_{name}{tag}_2.txt"))
            rs, _ = trans_steps_time(r)
            s1s, _ = trans_steps_time(s1)
            s2s, _ = trans_steps_time(s2)
            k2 = rs / s2s if s2s else float("inf")
            k1 = rs / s1s if s1s else float("inf")
            label = "16 P" if tag else "8 P"
            table[(name, tag)] = (rs, s1s, s2s, k2, k1)
            print(f"{name:<16} {label:<7} {rs:>12} {s1s:>12} {s2s:>12} {k2:>10.1f} {k1:>10.1f}")
    print()
    # Статья, Table 8 (16 клеток): orig / residual / StepSpeedup
    paper8 = {
        "TM": (1960210, 3195, 613),
        "TMPQ": (48789, 40, 1219),
        "TMDoublePQ": (1960475, 519, 3777),
        "TMNPQ": (49512, 58, 853),
        "TMNDoublePQ": (1988750, 1018, 1953),
    }
    print("ТАБЛИЦА 8 СТАТЬИ (16 клеток) против наших замеров (конвенция Gtime = transformation − parser):")
    print(f"{'example':<16} {'paper orig':>12} {'ours orig':>12} {'paper resid':>12} {'ours resid':>12} {'paper Kstep':>12} {'ours Kstep':>12}")
    for ex in EXPS:
        name = SUFFIX[ex]
        po, pr, pk = paper8[name]
        rs, s1s, s2s, k2, _ = table[(name, "16")]
        # конвенция Gtime.ref: вычитание строк 'parser xml'/'parse xml'
        def work(path):
            d = parse_txt(path)
            tr, _ = trans_steps_time(d)
            pr_ = d.get("parser xml", d.get("parse xml", (0, 0)))[0]
            return tr - pr_
        w_o = work(os.path.join(RES, name, f"r_{name}16.txt"))
        w_r = work(os.path.join(RES, name, f"s_{name}16_2.txt"))
        k = w_o / w_r
        ok = "OK" if (w_o == po and w_r == pr) else "DIFF"
        print(f"{name:<16} {po:>12} {w_o:>12} {pr:>12} {w_r:>12} {pk:>12} {k:>12.1f}  {ok}")

    print()
    print("ТАБЛИЦА 9 СТАТЬИ (время, сек) — по эталонным .txt 2001 года (конвенция Gtime):")
    paper9 = {
        "TM": (14.741, 0.070, "210"),
        "TMPQ": (0.350, 0.000, "inf"),
        "TMDoublePQ": (14.761, 0.000, "inf"),
        "TMNPQ": (0.300, 0.000, "inf"),
        "TMNDoublePQ": (13.830, 0.020, "691"),
    }
    print(f"{'example':<16} {'paper orig':>12} {'ref orig':>12} {'paper resid':>12} {'ref resid':>12} {'paper Ktime':>12} {'ref Ktime':>12}")
    for ex in EXPS:
        name = SUFFIX[ex]
        po, pr, pk = paper9[name]

        def work_t(path):
            d = parse_txt(path)
            _, tr = trans_steps_time(d)
            pr_ = d.get("parser xml", d.get("parse xml", (0, 0.0)))[1]
            return tr - pr_
        t_o = work_t(os.path.join(REF, name, f"r_{name}16.txt"))
        t_r = work_t(os.path.join(REF, name, f"s_{name}16_2.txt"))
        kt = f"{t_o / t_r:.0f}" if t_r > 0 else "inf"
        print(f"{name:<16} {po:>12} {t_o:>12.3f} {pr:>12} {t_r:>12.3f} {pk:>12} {kt:>12}")
    print()
    print("ИТОГ:", "ВСЁ СОВПАДАЕТ" if all_ok else "ЕСТЬ РАСХОЖДЕНИЯ")
    return 0 if all_ok else 1


if __name__ == "__main__":
    sys.exit(main())
