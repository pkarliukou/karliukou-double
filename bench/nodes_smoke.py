#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""Дымовой бюджет аллокаций генератора (nodes) на входе rand_201s.

Бинарь (собранный шага Golden из того же генератора) гоняется с
REFAL2C_STATS=1; счётчик nodes детерминирован (число mk-аллокаций),
поэтому assert стабилен: регрессия fusion/B1 видна сразу
(без fusion — 487483, бюджет 210000; эталон exp18 (EXTRA=8) — 202331).

Использование:
  python3 bench/nodes_smoke.py --binary <bin> [--input <xml>] [--budget N]
"""
import argparse
import os
import re
import subprocess
import sys

BUDGET = 210000


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser()
    ap.add_argument("--binary", required=True)
    ap.add_argument("--input", default=os.path.join(here, "nodes", "rand_201s.xml"))
    ap.add_argument("--budget", type=int, default=BUDGET)
    args = ap.parse_args()
    env = dict(os.environ, REFAL2C_STATS="1")
    r = subprocess.run([args.binary, args.input],
                       capture_output=True, text=True, env=env)
    if r.returncode != 0:
        print("nodes_smoke: бинарь завершился с rc=%d" % r.returncode, file=sys.stderr)
        return 1
    m = re.search(r"nodes=(\d+)", r.stderr)
    if not m:
        print("nodes_smoke: нет nodes= в stderr: %r" % r.stderr[:200], file=sys.stderr)
        return 1
    nodes = int(m.group(1))
    print("nodes_smoke: nodes=%d бюджет=%d" % (nodes, args.budget))
    if nodes > args.budget:
        print("nodes_smoke: ПРЕВЫШЕН БЮДЖЕТ (%d > %d)" % (nodes, args.budget))
        return 1
    print("nodes_smoke: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
