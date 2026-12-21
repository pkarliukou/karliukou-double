#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
scale_run.py — воспроизведение масштабирования «час → секунда»
(статья Karliukou&Nemytykh 2002, раздел 3.5.2).

Для машины TMDoublePQ (каждый P -> два Q) число шагов двойной интерпретации
растёт как n^4, а остатка — как n^2; отношение растёт как n^2.

Замеряет для n = 2..N:
  r_<n>  — двойная интерпретация (VT + TM.xsl-подобный TMDoublePQ.xsl),
  s1_<n> — остаток после первой суперкомпиляции,
  s2_<n> — остаток после второй (r_TMDoublePQ_2.ref),
плюс крупные n только для остатка. Проверяет совпадение выходов.
"""
import json
import os
import re
import subprocess
import sys
import time

BASE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(BASE, "out", "scale")
ENV = dict(os.environ)
# Тулчейн SCP4/Refal-5: env REF5_DIR/SCP4_DIR, по умолчанию $HOME/scp4_test/...
_TOOLCHAIN = os.pathsep.join([
    os.environ.get("REF5_DIR", os.path.join(os.path.expanduser("~"), "scp4_test", "ref5_231220")),
    os.environ.get("SCP4_DIR", os.path.join(os.path.expanduser("~"), "scp4_test", "scp4")),
])
ENV["PATH"] = _TOOLCHAIN + os.pathsep + ENV.get("PATH", "")
LINE = re.compile(r"\(\s*(\d+)\s*\)\s+([\d.]+)\s*-\s*(.*)")


def run(cmd, **kw):
    return subprocess.run(cmd, shell=True, cwd=BASE, env=ENV,
                          capture_output=True, text=True, **kw)


def parse_steps(path):
    d = {}
    for line in open(path):
        m = LINE.match(line.strip())
        if m:
            d[m.group(3).strip()] = int(m.group(1))
    return d


def refgo(cmdline, mem=None):
    """Запуск refgo с авто-увеличением лимита памяти. -> (wall, steps_dict)."""
    while True:
        suffix = f" -l{mem}" if mem else ""
        t0 = time.perf_counter()
        p = run(cmdline + suffix)
        wall = time.perf_counter() - t0
        if "Memory limit reached" in (p.stdout + p.stderr):
            mem = (mem or 32) * 2
            if mem > 2048:
                raise RuntimeError(f"memory limit {mem} too big")
            continue
        return wall, mem


def steps_from(txt_path):
    d = parse_steps(txt_path)
    return d


def main():
    os.makedirs(OUT, exist_ok=True)
    interp_ns = [2, 4, 8, 16, 32, 64]
    resid_ns = [2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048]
    if len(sys.argv) > 1:
        interp_ns = [int(x) for x in sys.argv[1].split(",")]

    # подготовка: r5_rab для TMDoublePQ, драйверы
    print("prepare: r5_rab (TMDoublePQ.xsl) ...")
    run("refgo inr/XsltRef5+inr/DtdRef5+inr/XmlRef5 examples/TMDoublePQ.xsl inr/r5_rab.ref examples/TM.dtd")
    run("cat inr/Gref.ref inr/VT.ref inr/r5_rab.ref > inr/xxx.ref && refc inr/xxx")
    run("cat inr/Gscp.ref result/TMDoublePQ/r_TMDoublePQ.ref > inr/xxx1.ref && refc inr/xxx1")
    run("cat inr/Gscp_2.ref result/TMDoublePQ/r_TMDoublePQ_2.ref > inr/xxx2.ref && refc inr/xxx2")

    results = {}

    def one(n, which):
        xml = f"examples/TMg{n}.xml"
        run(f"python3 gen_tape.py {n} {xml}")
        if which == "r":
            cmd = (f"refgo inr/xxx+inr/XmlRef5+inr/DtdRef5 examples/TM.dtd {xml} "
                   f"{OUT}/r_{n}.xml {OUT}/r_{n}.txt")
        elif which == "s1":
            cmd = (f"refgo inr/xxx1+inr/XmlRef5+inr/DtdRef5 examples/TM.dtd {xml} "
                   f"{OUT}/s1_{n}.xml {OUT}/s1_{n}.txt")
        else:
            cmd = (f"refgo inr/xxx2+inr/XmlRef5+inr/DtdRef5 examples/TM.dtd {xml} "
                   f"{OUT}/s2_{n}.xml {OUT}/s2_{n}.txt")
        wall, mem = refgo(cmd)
        st = steps_from(f"{OUT}/{which}_{n}.txt")
        return {"wall_s": round(wall, 3), "mem": mem,
                "steps_trans": st.get("transformation"),
                "steps_parse": st.get("parser xml", st.get("parse xml")),
                "steps_unp": st.get("unparser")}

    print("=== validation: gen(16) vs original TM16.xml ===")
    run("python3 gen_tape.py 16 examples/TMg16.xml")
    wall, _ = refgo("refgo inr/xxx+inr/XmlRef5+inr/DtdRef5 examples/TM.dtd examples/TMg16.xml "
                    f"{OUT}/r_val16.xml {OUT}/r_val16.txt")
    st = steps_from(f"{OUT}/r_val16.txt")
    ok = st.get("transformation") == 1966801
    print(f"gen(16) transformation steps = {st.get('transformation')} (ожидается 1966801) "
          f"-> {'OK' if ok else 'MISMATCH'}")

    for n in interp_ns:
        print(f"--- n={n} double interpretation ...")
        try:
            results.setdefault(str(n), {})["r"] = one(n, "r")
            print(f"    r: {results[str(n)]['r']}")
        except Exception as e:
            results.setdefault(str(n), {})["r_error"] = str(e)
            print(f"    r ERROR: {e}")
        json.dump(results, open(os.path.join(OUT, "scale_results.json"), "w"), indent=1)
    for n in interp_ns:
        print(f"--- n={n} residual s1 ...")
        try:
            results.setdefault(str(n), {})["s1"] = one(n, "s1")
            print(f"    s1: {results[str(n)]['s1']}")
        except Exception as e:
            results.setdefault(str(n), {})["s1_error"] = str(e)
            print(f"    s1 ERROR: {e}")
        json.dump(results, open(os.path.join(OUT, "scale_results.json"), "w"), indent=1)
    for n in resid_ns:
        print(f"--- n={n} residual s2 ...")
        try:
            results.setdefault(str(n), {})["s2"] = one(n, "s2")
            print(f"    s2: {results[str(n)]['s2']}")
        except Exception as e:
            results.setdefault(str(n), {})["s2_error"] = str(e)
            print(f"    s2 ERROR: {e}")
        json.dump(results, open(os.path.join(OUT, "scale_results.json"), "w"), indent=1)

    # корректность: r_{n}.xml == s2_{n}.xml
    print("=== correctness ===")
    for n in interp_ns:
        a, b = f"{OUT}/r_{n}.xml", f"{OUT}/s2_{n}.xml"
        same = open(a, "rb").read() == open(b, "rb").read()
        results[str(n)]["r_eq_s2"] = same
        print(f"n={n}: r == s2 : {same}")

    with open(os.path.join(OUT, "scale_results.json"), "w") as f:
        json.dump(results, f, indent=1)

    # таблица
    print()
    print(f"{'n':>6} {'r steps(trans)':>16} {'r wall':>8} {'s2 work':>12} {'s2 wall':>8} {'Kstep raw':>10}")
    for n in sorted(int(k) for k in results):
        d = results[str(n)]
        r = d.get("r")
        s2 = d.get("s2")
        s2work = (s2["steps_trans"] - s2["steps_parse"]) if s2 and s2.get("steps_trans") else None
        if r and s2 and s2.get("steps_trans"):
            kraw = r["steps_trans"] / s2["steps_trans"]
            print(f"{n:>6} {r['steps_trans']:>16} {r['wall_s']:>8} "
                  f"{str(s2work):>12} {s2['wall_s']:>8} {kraw:>10.1f}")
        elif s2:
            print(f"{n:>6} {'-':>16} {'-':>8} {str(s2work):>12} {s2['wall_s']:>8} {'-':>10}")
        else:
            print(f"{n:>6} {'(ошибка/нет)':>16}")
    print("\nwritten", os.path.join(OUT, "scale_results.json"))


if __name__ == "__main__":
    main()
