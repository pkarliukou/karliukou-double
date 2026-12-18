#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
batch.py — пакетная обработка семейства входов через конвейер стенда.
© Корлюков Павел Николаевич (Pavel Karliukou), 2026.

Конвейер на каждый вход: генерация C (refal2c) → сборка (gcc) → прогон →
байт-сверка с эталоном (bench/tm_interp.py) → (опц.) --bench.

Использование:
  python3 bench/batch.py --inputs 'examples/TMg*.xml' \
      --ref result/TMDoublePQ/r_TMDoublePQ_2.ref --entry Gmst1 --style content
  python3 bench/batch.py --inputs 'golden/inputs/*.xml' --ref … --bench 20
  python3 bench/batch.py --inputs 'examples/TMg*.xml' --ref … --report out.json

Выход: строка-сводка на каждый вход (OK/FAIL, байты, время), итоговая строка
JSON; код возврата 0 = все байт-в-байт, 1 = есть расхождение, 2 = ошибка
конвейера.
"""
import argparse
import glob
import json
import os
import re
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
REFAL2C = os.path.join(HERE, "refal2c", "refal2c.py")
ORACLE = os.path.join(HERE, "tm_interp.py")


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--inputs", required=True, help="glob входов, напр. 'examples/TMg*.xml'")
    ap.add_argument("--ref", required=True, help=".ref остаток")
    ap.add_argument("--entry", default=None)
    ap.add_argument("--style", default="content", choices=["doc", "content"])
    ap.add_argument("--generic", action="store_true", help="дескрипторный кодогенератор")
    ap.add_argument("--bench", type=int, default=0, help="повторов --bench на вход (0 = выкл)")
    ap.add_argument("--report", default=None, help="куда записать JSON-отчёт")
    ap.add_argument("--cc", default="gcc", help="компилятор")
    ap.add_argument("--cflags", default="-O2")
    a = ap.parse_args()

    inputs = sorted(glob.glob(a.inputs))
    if not inputs:
        print("нет входов по маске %r" % a.inputs, file=sys.stderr)
        sys.exit(2)

    # 1. генерация C
    cmd = [sys.executable, REFAL2C, a.ref, "--style", a.style]
    if a.entry:
        cmd += ["--entry", a.entry]
    if a.generic:
        cmd += ["--generic"]
    r = run(cmd)
    if r.returncode != 0:
        print("refal2c: %s" % r.stderr.strip(), file=sys.stderr)
        sys.exit(2)

    tmp = tempfile.mkdtemp(prefix="batch_")
    src = os.path.join(tmp, "gen.c")
    binp = os.path.join(tmp, "gen")
    with open(src, "w") as f:
        f.write(r.stdout)

    # 2. сборка
    t0 = time.perf_counter()
    r = run([a.cc, a.cflags, "-o", binp, src, "-lpthread"])
    if r.returncode != 0:
        print("сборка: %s" % r.stderr.strip(), file=sys.stderr)
        sys.exit(2)
    build_s = time.perf_counter() - t0

    # 3. прогон + сверка
    report = {"ref": a.ref, "style": a.style, "generic": a.generic,
              "build_s": round(build_s, 3), "inputs": []}
    nfail = 0
    for ip in inputs:
        r = run([binp, ip])
        oracle = run([sys.executable, ORACLE, ip])
        ok = (r.returncode == 0 and r.stdout == oracle.stdout)
        row = {"input": os.path.basename(ip), "ok": ok,
               "out_bytes": len(r.stdout)}
        if not ok:
            nfail += 1
            row["err"] = (r.stderr or "")[:200]
        if a.bench:
            rb = run([binp, ip, "--bench", str(a.bench)])
            m = re.search(r"median~([\d.]+) us\s+best ([\d.]+) us", rb.stderr)
            if m:
                row["median_us"] = float(m.group(1))
                row["best_us"] = float(m.group(2))
        report["inputs"].append(row)
        print("%-28s %s  %8d б" % (row["input"], "OK  " if ok else "FAIL",
                                   row["out_bytes"]))
        sys.stdout.flush()

    report["total"] = len(inputs)
    report["failed"] = nfail
    print(json.dumps(report, ensure_ascii=False))
    if a.report:
        with open(a.report, "w") as f:
            json.dump(report, f, ensure_ascii=False, indent=1)
    sys.exit(1 if nfail else 0)


if __name__ == "__main__":
    main()
