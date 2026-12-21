#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
walltime_2026.py — реалистичные замеры wall-clock на современном железе (2026).
© Корлюков Павел Николаевич (Pavel Karliukou).

Что меряем (всё на одном рантайме refgo 2023, один поток):
  floor — старт процесса + парсинг/анпарсинг (s2 при n=2, много повторов);
  r     — двойная интерпретация IntXSLT∘IntTM∘P (inr/xxx);
  s1    — остаток после 1-й суперкомпиляции (inr/xxx1);
  s2    — остаток после 2-й суперкомпиляции (inr/xxx2);
  sc1/sc2 — одноразовая стоимость суперкомпиляции (inref4/scp4/redund/cgr54).

Повторы нужны, чтобы перебить шум старта процесса (~10 мс) на быстрых прогонах.
Результат: out/sc_time/walltime_2026.json + таблица в stdout.
"""
import json
import os
import re
import statistics
import subprocess
import sys
import time

BASE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(BASE, "out", "sc_time")
ENV = dict(os.environ)
# Тулчейн SCP4/Refal-5: env REF5_DIR/SCP4_DIR, по умолчанию $HOME/scp4_test/...
_TOOLCHAIN = os.pathsep.join([
    os.environ.get("REF5_DIR", os.path.join(os.path.expanduser("~"), "scp4_test", "ref5_231220")),
    os.environ.get("SCP4_DIR", os.path.join(os.path.expanduser("~"), "scp4_test", "scp4")),
])
ENV["PATH"] = _TOOLCHAIN + os.pathsep + ENV.get("PATH", "")


def sh(cmd):
    return subprocess.run(cmd, shell=True, cwd=BASE, env=ENV,
                          capture_output=True, text=True)


def probe_mem(base_cmd):
    """Подобрать -l (view field refgo): пробный прогон с удвоением лимита."""
    mem = None
    while True:
        p = sh(base_cmd + (f" -l{mem}" if mem else ""))
        out = p.stdout + p.stderr
        if p.returncode == 0 and "view field" not in out and "Memory limit" not in out:
            return mem
        mem = (mem or 16) * 2
        if mem > 2048:
            return None


def timed(base_cmd, reps):
    """Медиана wall-clock по reps прогонам; -l подбирается пробой."""
    mem = probe_mem(base_cmd)
    cmd = base_cmd + (f" -l{mem}" if mem else "")
    times = []
    for _ in range(reps):
        t0 = time.perf_counter()
        p = sh(cmd)
        times.append(time.perf_counter() - t0)
        if p.returncode != 0:
            return {"error": (p.stdout + p.stderr)[-200:], "reps_done": len(times)}
    return {"reps": reps, "mem": mem,
            "median_s": round(statistics.median(times), 4),
            "min_s": round(min(times), 4),
            "all_s": [round(t, 3) for t in times]}


def cpu_model():
    try:
        for line in open("/proc/cpuinfo"):
            if line.startswith("model name"):
                return line.split(":", 1)[1].strip()
    except OSError:
        pass
    return "unknown"


def main():
    os.makedirs(OUT, exist_ok=True)

    # --- подготовка (как в scale_run.py): драйверы r / s1 / s2 ---
    print("prepare ...")
    sh("refgo inr/XsltRef5+inr/DtdRef5+inr/XmlRef5 examples/TMDoublePQ.xsl inr/r5_rab.ref examples/TM.dtd")
    sh("cat inr/Gref.ref inr/VT.ref inr/r5_rab.ref > inr/xxx.ref && refc inr/xxx")
    sh("cat inr/Gscp.ref result/TMDoublePQ/r_TMDoublePQ.ref > inr/xxx1.ref && refc inr/xxx1")
    sh("cat inr/Gscp_2.ref result/TMDoublePQ/r_TMDoublePQ_2.ref > inr/xxx2.ref && refc inr/xxx2")
    for n in (2, 16, 32, 64, 256, 1024, 2048):
        sh(f"python3 gen_tape.py {n} examples/TMg{n}.xml")

    res = {"cpu": cpu_model(), "date": time.strftime("%Y-%m-%d %H:%M:%S")}

    def run(which, n, reps):
        drv = {"r": "inr/xxx", "s1": "inr/xxx1", "s2": "inr/xxx2"}[which]
        cmd = (f"refgo {drv}+inr/XmlRef5+inr/DtdRef5 examples/TM.dtd examples/TMg{n}.xml "
               f"{OUT}/{which}_{n}.xml {OUT}/{which}_{n}.txt")
        res.setdefault("runs", {}).setdefault(which, {})[str(n)] = timed(cmd, reps)
        print(f"  {which} n={n}: {res['runs'][which][str(n)]}")

    print("=== floor (старт процесса) ===")
    run("s2", 2, 15)

    print("=== r: двойная интерпретация ===")
    run("r", 16, 5)
    run("r", 32, 5)
    run("r", 64, 3)

    print("=== s1: остаток после 1-й суперкомпиляции ===")
    run("s1", 16, 5)
    run("s1", 64, 8)

    print("=== s2: остаток после 2-й суперкомпиляции ===")
    run("s2", 16, 10)
    run("s2", 64, 15)
    run("s2", 256, 8)
    run("s2", 1024, 4)
    run("s2", 2048, 3)

    print("=== одноразовая стоимость суперкомпиляции (SCP4) ===")
    sc = {}
    sc["A_gen_interpreter"] = timed(
        "refgo inr/XsltRef5+inr/DtdRef5+inr/XmlRef5 examples/TMDoublePQ.xsl inr/r5_rab.ref examples/TM.dtd", 3)
    sh("cat inr/VT.ref inr/r5_rab.ref > inr/xxx.ref")
    sc["B_inref4"] = timed("inref4 xxx", 3)
    sc["C_scp4"] = timed("scp4 xxx", 3)
    sc["D_redund"] = timed("redund", 3)
    sc["E_cgr54"] = timed(f"cgr54 {OUT}/r_TMDoublePQ_new.ref", 3)
    res["supercompilation"] = sc
    for k, v in sc.items():
        print(f"  {k}: {v}")

    json.dump(res, open(os.path.join(OUT, "walltime_2026.json"), "w"), indent=1)

    # --- таблица ---
    print("\n=== ИТОГО (медиана, сек) ===")
    fl = res["runs"]["s2"]["2"]["median_s"]
    print(f"старт/шум процесса (floor): {fl}")
    for which in ("r", "s1", "s2"):
        for n, v in sorted(res["runs"].get(which, {}).items(), key=lambda kv: int(kv[0])):
            if "median_s" in v:
                net = v["median_s"] - fl
                print(f"{which:2} n={n:5}: wall={v['median_s']:8.3f}  без старта={net:8.3f}")
    r64 = res["runs"].get("r", {}).get("64", {}).get("median_s")
    s264 = res["runs"].get("s2", {}).get("64", {}).get("median_s")
    if r64 and s264:
        print(f"\nratio r/s2 при n=64: {r64 / s264:.0f}x (сырой)")
        print(f"ratio r/s2 при n=64: {(r64 - fl) / (s264 - fl):.0f}x (без старта)")
    sc_total = sum(v.get("median_s", 0) for v in sc.values())
    print(f"стоимость суперкомпиляции (сумма фаз): {sc_total:.3f} c")
    if r64 and s264:
        print(f"окупаемость при n=64 (сохранение {r64 - s264:.3f} c/прогон): "
              f"{sc_total / (r64 - s264):.1f} прогонов")


if __name__ == "__main__":
    main()
