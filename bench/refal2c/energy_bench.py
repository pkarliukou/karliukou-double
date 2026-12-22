#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""energy_bench.py — энергия на прогон: RAPL-замер на bare metal, модель в VM.

Режимы:
  rapl  — есть /sys/class/powercap/intel-rapl:0 (bare metal): энергия пакета
          (и DRAM-домена, если доступен) измеряется счётчиками; сообщается
          полная энергия и инкрементальная (минус idle-фон, замеряется
          на «sleep 2» до прогонов).
  model — RAPL недоступен (VM/контейнер, где powercap не пробрасывается):
          E = wall_s × --power (по умолчанию 25 Вт — одно загруженное ядро,
          модель BAKEOFF §7б). Результат НЕ является замером и помечается
          mode="model" с предупреждением в выводе.

Использование:
  python3 energy_bench.py --binary gen_r2 --input ../../examples/TMg1024.xml \\
      --reps 5 [--baseline-binary gen_r1] [--power 25]
"""
import argparse
import json
import os
import statistics
import subprocess
import sys
import time

RAPL_PKG = "/sys/class/powercap/intel-rapl:0/energy_uj"
RAPL_PKG_MAX = "/sys/class/powercap/intel-rapl:0/max_energy_range_uj"
MODEL_POWER_W = 25.0


def _read_int(path):
    try:
        with open(path) as f:
            return int(f.read().strip())
    except (OSError, ValueError):
        return None


def _dram_path():
    base = "/sys/class/powercap/intel-rapl:0"
    try:
        for name in os.listdir(base):
            if name.startswith("intel-rapl:0:") and name.endswith(":1"):
                p = os.path.join(base, name, "energy_uj")
                if os.path.exists(p):
                    return p
    except OSError:
        pass
    return None


def delta_joules(e0, e1, max_range_uj):
    """Джоули между двумя чтениями energy_uj с учётом переполнения счётчика."""
    d = e1 - e0
    if d < 0 and max_range_uj:
        d += max_range_uj
    return d / 1e6


class Meter:
    """Источник энергии: RAPL-счётчики или модель wall×power."""

    def __init__(self, model_power_w=MODEL_POWER_W):
        self.model_power_w = float(model_power_w)
        self.pkg_max = _read_int(RAPL_PKG_MAX)
        self.dram_path = _dram_path()
        self.dram_max = _read_int(os.path.join(os.path.dirname(self.dram_path), "max_energy_range_uj")) if self.dram_path else None
        self.mode = "rapl" if os.path.exists(RAPL_PKG) else "model"

    def _readings(self):
        return (_read_int(RAPL_PKG),
                _read_int(self.dram_path) if self.dram_path else None)

    def measure(self, cmd, timeout=600):
        """Один прогон команды -> {seconds, joules_pkg, joules_dram, returncode}."""
        p0, d0 = self._readings() if self.mode == "rapl" else (None, None)
        t0 = time.perf_counter()
        r = subprocess.run(cmd, capture_output=True, timeout=timeout)
        dt = time.perf_counter() - t0
        if self.mode == "rapl":
            p1, d1 = self._readings()
            return {"seconds": dt, "returncode": r.returncode,
                    "joules_pkg": delta_joules(p0, p1, self.pkg_max),
                    "joules_dram": delta_joules(d0, d1, self.dram_max) if (d0 is not None and d1 is not None) else None}
        return {"seconds": dt, "returncode": r.returncode,
                "joules_pkg": dt * self.model_power_w, "joules_dram": None}

    def idle_power_w(self, seconds=2.0):
        """Фоновая мощность в покое (только RAPL); в model-режиме — None."""
        if self.mode != "rapl":
            return None
        m = self.measure(["sleep", str(seconds)], timeout=30)
        return m["joules_pkg"] / seconds


def measure_binary(binary, inp, reps, meter):
    """reps прогонов [binary, input] -> медианы времени/энергии."""
    idle_w = meter.idle_power_w()
    runs = []
    for _ in range(int(reps)):
        m = meter.measure([binary, inp])
        incr = None
        if idle_w is not None:
            incr = m["joules_pkg"] - idle_w * m["seconds"]
        runs.append({"seconds": round(m["seconds"], 4),
                     "joules_pkg": round(m["joules_pkg"], 3),
                     "joules_incremental": round(incr, 3) if incr is not None else None,
                     "joules_dram": round(m["joules_dram"], 3) if m["joules_dram"] is not None else None,
                     "returncode": m["returncode"]})
    ok = all(r["returncode"] == 0 for r in runs)
    js = [r["joules_pkg"] for r in runs]
    ss = [r["seconds"] for r in runs]
    out = {"ok": ok, "reps": len(runs), "runs": runs,
           "median_s": round(statistics.median(ss), 4) if ss else None,
           "median_joules_pkg": round(statistics.median(js), 3) if js else None,
           "idle_w": round(idle_w, 2) if idle_w is not None else None}
    incrs = [r["joules_incremental"] for r in runs if r["joules_incremental"] is not None]
    out["median_joules_incremental"] = round(statistics.median(incrs), 3) if incrs else None
    return out


def _cpu_model():
    try:
        with open("/proc/cpuinfo") as f:
            for line in f:
                if line.startswith("model name"):
                    return line.split(":", 1)[1].strip()
    except OSError:
        pass
    return None


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--binary", required=True, help="бинарь под замер")
    ap.add_argument("--input", required=True, help="входной файл (аргумент бинаря)")
    ap.add_argument("--baseline-binary", default=None, help="второй бинарь для сравнения энергии")
    ap.add_argument("--reps", type=int, default=5)
    ap.add_argument("--power", type=float, default=MODEL_POWER_W, help="Вт для model-режима (VM)")
    a = ap.parse_args(argv)

    meter = Meter(a.power)
    res = {"ok": True, "command": "energy_bench", "mode": meter.mode,
           "cpu": _cpu_model(), "binary": a.binary, "input": a.input, "reps": a.reps}
    if meter.mode == "model":
        res["warning"] = ("RAPL недоступен (VM/контейнер): энергия — модель "
                          f"wall×{a.power:g} Вт, НЕ замер. На bare metal будет mode=rapl.")
    res["runs"] = measure_binary(a.binary, a.input, a.reps, meter)
    if a.baseline_binary:
        res["baseline"] = measure_binary(a.baseline_binary, a.input, a.reps, meter)
        jb, jc = res["baseline"]["median_joules_pkg"], res["runs"]["median_joules_pkg"]
        if jb and jc:
            res["energy_ratio_baseline_over_binary"] = round(jb / jc, 3)
    res["ok"] = bool(res["runs"]["ok"] and (not a.baseline_binary or res["baseline"]["ok"]))
    res["mode"] = meter.mode
    print(json.dumps(res, ensure_ascii=False, indent=1))
    return 0 if res["ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
