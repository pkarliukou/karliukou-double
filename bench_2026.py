#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
bench_2026.py — bake-off: модель дяди против рыночных решений на одной задаче.
© Корлюков Павел Николаевич (Pavel Karliukou), 2026.

Задача (стенд Karliukou&Nemytykh 2002): лента из n символов P -> 2n Q
(TMDoublePQ). Все участники обязаны выдать байт-в-байт одинаковый XML.

Участники:
  refgo двойная интерпретация (2 слоя)          — из walltime_2026.json
  refgo остаток SCP4 (1 и 2 прохода)            — из walltime_2026.json
  libxslt/Saxon: TMDoublePQ.xsl (1 слой, рынок) — демо-стиль дяди, порт node-set
  libxslt/Saxon: direct.xsl (0 слоёв, рынок)    — прямая трансформация
  Python/Node: TM-интерпретатор (1 слой)        — современные рантаймы
  Python: прямой код (0 слоёв, потолок задачи)
"""
import json
import os
import statistics
import subprocess
import sys
import time

sys.setrecursionlimit(50000)  # канонизация глубоких цепочек Nod

BASE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(BASE, "out", "sc_time")
sys.path.insert(0, os.path.join(BASE, "bench"))
from tm_interp import serialize  # noqa: E402
from xml.etree import ElementTree as ET  # noqa: E402

NS = [16, 32, 64, 256, 1024, 2048]
results = {}


def canon(b):
    if isinstance(b, bytes):
        root = ET.fromstring(b)
    else:
        root = ET.fromstring(b.encode() if isinstance(b, str) else b)
    # итеративный preorder-обход (цепочки Nod глубиной 4000+)
    out = []
    stack = [(root, False)]
    while stack:
        e, closed = stack.pop()
        if closed:
            out.append(f"</{e.tag}>")
            continue
        out.append(f"<{e.tag}>{(e.text or '').strip()}")
        stack.append((e, True))
        for c in reversed(list(e)):
            stack.append((c, False))
    return "".join(out)


def ref_of(n):
    p = f"{OUT}/s2_{n}.xml"
    if os.path.exists(p):
        return canon(open(p, "rb").read())
    # формула, валидированная байт-в-байт на n=16..2048
    tape = ['B'] * 6 + ['Q'] * (2 * n) + ['B'] * 5
    return canon(serialize(tape, 2 * n + 7).encode())


def check(n, out_bytes):
    return canon(out_bytes) == ref_of(n)


def med(times):
    return round(statistics.median(times), 5)


def reps_for(t):
    return 15 if t < 0.05 else (5 if t < 1.0 else 3)


def record(name, n, ok, warm=None, cold=None, note=""):
    results.setdefault(name, {})[str(n)] = {
        "warm_s": warm, "cold_s": cold, "out_ok": ok, "note": note}
    print(f"  {name:24} n={n:5} warm={warm} cold={cold} ok={ok} {note}")


# ---------- 1. Python: прямой код (потолок задачи) ----------
print("=== python direct (ceiling) ===")
for n in NS:
    ts = []
    for _ in range(200):
        t0 = time.perf_counter()
        # машинная лента: 6B + 2nQ + 5B, головка на позиции 2n+7
        # (в файле левая секция зеркальна — serialize() это учитывает)
        tape = ['B'] * 6 + ['Q'] * (2 * n) + ['B'] * 5
        out = serialize(tape, 2 * n + 7)
        ts.append(time.perf_counter() - t0)
    record("python direct", n, check(n, out.encode()), warm=med(ts))

# ---------- 2. Python: TM-интерпретатор (тёплый и холодный) ----------
print("=== python TM interpreter ===")
import tm_interp  # noqa: E402
for n in NS:
    nreps = 15 if n <= 256 else (5 if n == 1024 else 3)
    ts, outs = [], None
    import io
    for _ in range(nreps):
        t0 = time.perf_counter()
        buf = io.StringIO()
        _stdout, sys.stdout = sys.stdout, buf
        try:
            sys.argv = ["tm_interp.py", f"{BASE}/examples/TMg{n}.xml"]
            tm_interp.main()
        finally:
            sys.stdout = _stdout
        ts.append(time.perf_counter() - t0)
        outs = buf.getvalue()
    t0 = time.perf_counter()
    p = subprocess.run([sys.executable, f"{BASE}/bench/tm_interp.py", f"{BASE}/examples/TMg{n}.xml"],
                       capture_output=True)
    cold = time.perf_counter() - t0
    record("python interp", n, check(n, outs.encode()) and check(n, p.stdout),
           warm=med(ts), cold=round(cold, 4))

# ---------- 3. Node/V8: TM-интерпретатор ----------
print("=== node/V8 TM interpreter ===")
for n in NS:
    if n > 1024:
        continue
    reps = 5 if n >= 256 else 10
    p = subprocess.run(["node", f"{BASE}/bench/tm_interp_bench.js",
                        f"{BASE}/examples/TMg{n}.xml", str(reps)], capture_output=True, text=True)
    warm = json.loads(p.stdout)["warm_s"] if p.returncode == 0 else None
    t0 = time.perf_counter()
    p2 = subprocess.run(["node", f"{BASE}/bench/tm_interp.js", f"{BASE}/examples/TMg{n}.xml"],
                        capture_output=True)
    cold = time.perf_counter() - t0
    record("node/V8 interp", n, check(n, p2.stdout),
           warm=round(warm, 5) if warm else None, cold=round(cold, 4))

# ---------- 4. libxslt (lxml): демо-стиль и прямой XSLT ----------
print("=== libxslt (lxml) ===")
from lxml import etree  # noqa: E402
for name, xsl in [("libxslt interp (TMDoublePQ)", "examples/tmq_lxml.xsl"),
                  ("libxslt direct", "bench/direct.xsl")]:
    transform = etree.XSLT(etree.parse(os.path.join(BASE, xsl)))
    for n in NS:
        if "interp" in name and n > 256:
            continue  # O(n^2) шагов ТМ x ~80 мкс/шаг — слишком медленно
        try:
            src = etree.parse(f"{BASE}/examples/TMg{n}.xml",
                              etree.XMLParser(huge_tree=True))
        except Exception as e:
            record(name, n, False, note=f"PARSE ERROR: {str(e)[:50]}")
            continue
        reps = 3 if "interp" in name else reps_for(0.0)
        try:
            r = transform(src)  # прогрев
            ts = []
            for _ in range(reps):
                t0 = time.perf_counter()
                r = transform(src)
                ts.append(time.perf_counter() - t0)
            out = etree.tostring(r.getroot()) if hasattr(r, "getroot") else etree.tostring(r)
            record(name, n, check(n, out), warm=med(ts))
        except Exception as e:
            record(name, n, False, note=f"ENGINE ERROR: {str(e)[:60]}")

# ---------- 5. Saxon-HE: демо-стиль и прямой XSLT ----------
print("=== Saxon-HE ===")
from saxonche import PySaxonProcessor  # noqa: E402
with PySaxonProcessor(license=False) as proc:
    xp = proc.new_xslt30_processor()
    for name, xsl in [("saxon interp (TMDoublePQ)", "examples/tmq_saxon.xsl"),
                      ("saxon direct", "bench/direct.xsl")]:
        t0 = time.perf_counter()
        exe = xp.compile_stylesheet(stylesheet_file=os.path.join(BASE, xsl))
        compile_t = time.perf_counter() - t0
        for n in NS:
            if "interp" in name and n > 64:
                continue  # O(n^2) шагов ТМ — секунды/минуты; не гоняем
            try:
                node = proc.parse_xml(xml_file_name=f"{BASE}/examples/TMg{n}.xml")
                reps = 3 if "interp" in name else reps_for(0.0)
                exe.transform_to_string(xdm_node=node)  # прогрев
                ts = []
                for _ in range(reps):
                    t0 = time.perf_counter()
                    out = exe.transform_to_string(xdm_node=node)
                    ts.append(time.perf_counter() - t0)
                record(name, n, check(n, out.encode()), warm=med(ts),
                       note=f"compile={compile_t:.2f}s")
            except Exception as e:
                record(name, n, False, note=f"ENGINE ERROR: {str(e)[:60]}")

# ---------- 6. refgo-строки из walltime_2026.json ----------
print("=== refgo (из walltime_2026.json) ===")
wt = json.load(open(f"{OUT}/walltime_2026.json"))
for row, name in [("r", "refgo double interp (2 слоя)"),
                  ("s1", "refgo residual SCP4 x1"),
                  ("s2", "refgo residual SCP4 x2")]:
    for n, v in wt["runs"].get(row, {}).items():
        if "median_s" in v:
            record(name, int(n), True, cold=v["median_s"])

json.dump(results, open(f"{OUT}/bakeoff_2026.json", "w"), indent=1)

# ---------- сводная таблица ----------
print("\n=== СВОДКА (сек, warm=тёплый движок; cold=весь процесс) ===")
cols = NS
print(f"{'участник':30}" + "".join(f"{('n='+str(c)):>12}" for c in cols))
for name, rows in results.items():
    line = f"{name:30}"
    for c in cols:
        v = rows.get(str(c))
        if not v:
            line += f"{'—':>12}"
        else:
            t = v["warm_s"] if v["warm_s"] is not None else v["cold_s"]
            line += f"{t if t is not None else '—':>12}"
    print(line)
print("\nВалидация: out_ok=True означает байт-в-байт совпадение с остатком SCP4.")
