#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
tier3.py — «третий тир»: LLM-кандидат прямого кода поверх остатка SCP4.
© Корлюков Павел Николаевич (Pavel Karliukou), 2026.

Петля generate → check → repair (максимум 8 итераций):
  generate — LLM пишет прямой код по контекст-паку tier3/context.md;
  check    — сборка + СУДЬЯ (байт-сверка с золотыми эталонами) + замеры;
  repair   — LLM правит код по вердикту; финал — ACCEPTED/REJECTED.

Критерии приёмки (строго):
  1) verify: 100% размеров (16,32,64,256,1024,2048) проходят байт-сверку
     (критерий stripped — истина формата эталонов; strict-результат в аудите);
  2) геометрическое среднее ускорения warm µs к свежесобранному gen_r2.c
     на n=64,256,1024,2048 — не ниже ×10.

Каждая итерация журналируется в tier3/log.jsonl (провенанс: SHA кода,
модель-генератор, вердикты, замеры). Сборка и замеры — через agent_tool.
"""
import argparse
import datetime
import hashlib
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import agent_tool as at  # noqa: E402

TIER3 = os.path.join(HERE, "tier3")
WORK = os.path.join(TIER3, "work")
LOG = os.path.join(TIER3, "log.jsonl")
CONTEXT = os.path.join(TIER3, "context.md")
MAX_ITERS = 8
ACCEPT_SPEEDUP = 10.0
VERIFY_SIZES = [16, 32, 64, 256, 1024, 2048]
BENCH_SIZES = [16, 32, 64, 256, 1024, 2048]
SPEEDUP_SIZES = [64, 256, 1024, 2048]
BASE_SRC = os.path.join(HERE, "gen_r2.c")  # детерминированная база сравнения


def _sha_file(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def _load_log():
    if not os.path.exists(LOG):
        return []
    with open(LOG) as f:
        return [json.loads(line) for line in f if line.strip()]


def _geo(speedups):
    vals = [speedups[s] for s in SPEEDUP_SIZES if speedups.get(s)]
    if len(vals) != len(SPEEDUP_SIZES):
        return None
    return math.exp(sum(math.log(v) for v in vals) / len(vals))


def init():
    for d in (TIER3, WORK, os.path.join(TIER3, "candidates")):
        os.makedirs(d, exist_ok=True)
    return {"ok": True, "command": "init", "tier3": TIER3, "context": CONTEXT,
            "log": LOG, "max_iterations": MAX_ITERS,
            "acceptance": {"verify": "6/6 размеров (stripped)",
                           "speedup": f"геом. среднее >= x{ACCEPT_SPEEDUP:g} к gen_r2"}}


def submit(src, note="", model="LLM (указать в --note)", reps=5):
    log = _load_log()
    it = len(log) + 1
    if it > MAX_ITERS:
        return {"ok": False, "command": "submit",
                "error": f"исчерпан лимит итераций ({MAX_ITERS})",
                "hint": "новый цикл — с новым контекстом; см. tier3/log.jsonl"}
    src = at._p(src)
    entry = {"iteration": it, "ts": datetime.datetime.now().isoformat(timespec="seconds"),
             "src": src, "src_sha256": _sha_file(src), "note": note, "model": model}

    # 1. сборка кандидата
    b = at.build(src, os.path.join(WORK, "cand"))
    entry["build_ok"] = b["ok"]
    if not b["ok"]:
        entry.update(verdict="REJECTED", reasons=["сборка не удалась"], build_stderr=b.get("stderr", "")[-2000:])
        return _finish(entry)

    # 2. СУДЬЯ
    v = at.verify(os.path.join(WORK, "cand"), VERIFY_SIZES, None, False)
    entry["verify"] = {
        "ok": v["ok"], "criterion": v["criterion"],
        "passes": [r["n"] for r in v["results"] if r.get("pass")],
        "fails": [r["n"] for r in v["results"] if not r.get("pass")],
        "strict_all": all(r.get("strict_ok") for r in v["results"]),
        "detail": v["results"],
    }

    # 3. замеры кандидата и базы (одна среда, честное сравнение)
    bb = at.build(BASE_SRC, os.path.join(WORK, "base_r2"))
    bc = at.bench(os.path.join(WORK, "cand"), BENCH_SIZES, reps, at.DEFAULT_POWER_W)
    bl = at.bench(os.path.join(WORK, "base_r2"), BENCH_SIZES, reps, at.DEFAULT_POWER_W)
    entry["bench_candidate"] = bc["results"]
    entry["bench_baseline"] = bl["results"]

    cw = {r["n"]: r.get("warm_us") for r in bc["results"]}
    bw = {r["n"]: r.get("warm_us") for r in bl["results"]}
    speedups = {s: round(bw[s] / cw[s], 2) for s in SPEEDUP_SIZES
                if cw.get(s) and bw.get(s)}
    entry["speedups"] = speedups
    entry["geo_speedup"] = _geo(speedups)

    # 4. вердикт
    reasons = []
    if not v["ok"]:
        reasons.append(f"verify: {len(entry['verify']['passes'])}/{len(VERIFY_SIZES)} размеров")
    if entry["geo_speedup"] is None:
        reasons.append("ускорение не измерено")
    elif entry["geo_speedup"] < ACCEPT_SPEEDUP:
        reasons.append(f"ускорение x{entry['geo_speedup']:.1f} < x{ACCEPT_SPEEDUP:g}")
    entry["verdict"] = "ACCEPTED" if not reasons else "REJECTED"
    entry["reasons"] = reasons
    return _finish(entry)


def _finish(entry):
    with open(LOG, "a") as f:
        f.write(json.dumps(entry, ensure_ascii=False) + "\n")
    out = {"ok": entry["verdict"] == "ACCEPTED", "command": "submit", "entry": entry}
    return out


def status():
    log = _load_log()
    rows = []
    for e in log:
        rows.append({
            "iteration": e["iteration"], "verdict": e["verdict"],
            "verify": f"{len(e.get('verify', {}).get('passes', []))}/{len(VERIFY_SIZES)}",
            "geo_speedup": e.get("geo_speedup"),
            "speedups": e.get("speedups"),
            "note": e.get("note", "")[:60],
            "reasons": e.get("reasons"),
        })
    return {"ok": True, "command": "status", "iterations_used": len(log),
            "iterations_left": MAX_ITERS - len(log), "rows": rows,
            "last_verdict": log[-1]["verdict"] if log else None}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("init", help="подготовить tier3/ и показать контекст-пак")
    s = sub.add_parser("submit", help="итерация: собрать, сверить, замерить, вердикт")
    s.add_argument("--src", required=True, help="C-файл кандидата")
    s.add_argument("--note", default="", help="что менялось в этой итерации")
    s.add_argument("--model", default="LLM (Arena agent)", help="кто генерировал код")
    s.add_argument("--reps", type=int, default=5)
    sub.add_parser("status", help="журнал итераций")

    a = ap.parse_args()
    if a.cmd == "init":
        res = init()
    elif a.cmd == "submit":
        res = submit(a.src, a.note, a.model, a.reps)
    else:
        res = status()
    print(json.dumps(res, ensure_ascii=False, indent=1))
    sys.exit(0 if res.get("ok") else 1)


if __name__ == "__main__":
    main()
