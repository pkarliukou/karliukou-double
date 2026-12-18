#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
rapl_measure.py — замер энергии команды через RAPL (Intel/AMD).
© Корлюков Павел Николаевич (Pavel Karliukou), 2026.

Использование:
  python3 bench/rapl/rapl_measure.py --reps 5 -- ./gen_r2 examples/TMg64.xml --bench 20
  python3 bench/rapl/rapl_measure.py --reps 5 --model-only --time-us 580

Вывод: одна строка JSON — энергия прогона (Дж), средняя мощность (Вт),
пересчёт на миллион трансформаций (кВт·ч/млн) по формуле BAKEOFF §7б:
  E(кВт·ч/млн) = P(Вт) × t_us(мкс) / 3.6e6

Источники энергии (по убыванию достоверности):
  1. /sys/class/powercap/intel-rapl:*/energy_uj  (нужны права чтения MSR);
  2. perf stat -e power/energy-pkg/ (perf ≥ 5.x, ядро с powercap);
  3. --model-only: модель 25 Вт/ядро (разброс 15–50 Вт, множитель ×0.6–2.0).

В песочнице RAPL недоступен — скрипт готов для запуска на реальной машине;
см. PROTOCOL.md.
"""
import argparse
import glob
import json
import os
import re
import subprocess
import sys
import time

MODEL_W = 25.0   # Вт на загруженное ядро (модель; BAKEOFF §7б)


def read_rapl_uj():
    """Суммарная энергия по всем доменам RAPL (микроджоули) или None."""
    total = 0
    found = False
    for d in sorted(glob.glob("/sys/class/powercap/intel-rapl:*")):
        if ":" not in os.path.basename(d):
            continue                      # только поддомены
        try:
            with open(os.path.join(d, "energy_uj")) as f:
                total += int(f.read())
            found = True
        except (OSError, ValueError):
            return None                   # нет доступа — считать нельзя
    return total if found else None


def perf_energy_uj(cmd):
    """Замер через perf power/energy-pkg/ (нужен perf и поддержка ядром)."""
    try:
        out = subprocess.run(
            ["perf", "stat", "-a", "-e", "power/energy-pkg/"] + cmd,
            capture_output=True, text=True, check=False)
    except FileNotFoundError:
        return None
    m = re.search(r"([\d.]+)\s+Joules\s+power/energy-pkg/", out.stderr)
    return float(m.group(1)) * 1e6 if m else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--reps", type=int, default=5, help="повторов (по умолчанию 5)")
    ap.add_argument("--t-us", type=float, default=None,
                    help="warm-время одной трансформации, мкс (для кВт·ч/млн)")
    ap.add_argument("--model-only", action="store_true",
                    help="не пытаться читать RAPL, считать моделью 25 Вт")
    ap.add_argument("cmd", nargs=argparse.REMAINDER,
                    help="команда после --")
    a = ap.parse_args()
    cmd = a.cmd[1:] if a.cmd and a.cmd[0] == "--" else a.cmd

    if a.model_only or not cmd:
        if not a.t_us:
            print("нужен --t-us (warm-время трансформации, мкс)", file=sys.stderr)
            sys.exit(1)
        e = MODEL_W * a.t_us / 3.6e6
        print(json.dumps({"source": "model-25W", "t_us": a.t_us,
                          "kwh_per_mln": e}, ensure_ascii=False))
        return

    energies = []
    for r in range(a.reps):
        uj0 = read_rapl_uj()
        if uj0 is not None:
            t0 = time.perf_counter()
            rc = subprocess.run(cmd, stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL).returncode
            dt = time.perf_counter() - t0
            uj1 = read_rapl_uj()
            if rc != 0:
                print("команда завершилась с кодом %d" % rc, file=sys.stderr)
                sys.exit(1)
            duj = (uj1 - uj0) if uj1 >= uj0 else None   # переполнение счётчика
        else:
            duj = perf_energy_uj(cmd)
            dt = None
            if duj is None:
                print("RAPL недоступен (нет powercap/perf). Используйте "
                      "--model-only --t-us … на этой машине или запустите "
                      "на машине с RAPL; см. PROTOCOL.md.", file=sys.stderr)
                sys.exit(2)
        if duj is not None:
            energies.append((duj, dt))

    n = len(energies)
    mean_j = sum(e for e, _ in energies) / n / 1e6
    mean_s = (sum(t for _, t in energies if t) / sum(1 for _, t in energies if t)
              if any(t for _, t in energies) else None)
    p_w = mean_j / mean_s if mean_s else None
    res = {"source": "rapl", "reps": n, "mean_j": mean_j}
    if p_w:
        res["mean_w"] = p_w
    if a.t_us:
        res["t_us"] = a.t_us
        res["kwh_per_mln"] = (p_w or MODEL_W) * a.t_us / 3.6e6
    print(json.dumps(res, ensure_ascii=False))


if __name__ == "__main__":
    main()
