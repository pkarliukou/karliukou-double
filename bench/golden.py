#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
golden.py — golden-набор ≥1000 пар (вход, эталонный выход) для конвейера стенда.
© Корлюков Павел Николаевич (Pavel Karliukou), 2026.

Пара k детерминированно восстанавливается из семени k: вход — документ TMg с
лентой в безопасном семействе (левая часть {B,Q}, символ {P,Q,B}, правая
{P,Q,B}; все инструкции TMDoublePQ определены), выход — эталон
bench/tm_interp.py. В манифесте хранятся только SHA-256 (вход восстанавливаем).

Использование:
  python3 bench/golden.py gen --count 1000 --manifest golden/manifest.jsonl
  python3 bench/golden.py check --binary /path/gen_r2 --manifest golden/manifest.jsonl
  python3 bench/golden.py check --binary /path/gen_r2 --manifest golden/manifest.jsonl --shards 4 --shard 0
"""
import argparse
import hashlib
import json
import os
import random
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
ORACLE = os.path.join(HERE, "tm_interp.py")

# Формат стенда: инструкции ВЛОЖЕНЫ друг в друга (5 открывает, 5 закрывает) —
# так их видит разбор cgr54 (e.101 в Gmst1 поглощает вложенные инструкции).
INSTR = """\
<Instruction CurrState="start"    CurrSymb="B" NextSymb="B" NextState="stop"     Movement="right">
<Instruction CurrState="start"    CurrSymb="Q" NextSymb="Q" NextState="start"    Movement="right">
<Instruction CurrState="start"    CurrSymb="P" NextSymb="Q" NextState="moveleft" Movement="left" >
<Instruction CurrState="moveleft" CurrSymb="Q" NextSymb="Q" NextState="moveleft" Movement="left" >
<Instruction CurrState="moveleft" CurrSymb="B" NextSymb="Q" NextState="start"   Movement="right">
</Instruction>
</Instruction>
</Instruction>
</Instruction>
</Instruction>

<State>start</State>
"""


def chain(cells):
    out, ln = [], 0
    for c in cells:
        out.append("<Nod><Cell>%s</Cell>" % c)
        ln += 1
        if ln % 3 == 0:
            out.append("\n")
    return "".join(out)


def closes(k):
    parts = []
    for i in range(k):
        parts.append("</Nod>")
        if (i + 1) % 8 == 0:
            parts.append("\n")
    return "".join(parts)


def gen_input(seed):
    """Детерминированный вход по семени В СЕМЕЙСТВЕ TMg (домен остатка
    сертифицирован на нём): LeftTape = (n+6+d) B, Symbol=P,
    RightTape = (n-1) P + (5+d2) B; n, d, d2 — из семени."""
    rng = random.Random(seed * 7919 + 104729)
    if seed % 50 == 0:                       # каждый 50-й — крупный
        n = rng.randint(128, 512)
    else:
        n = rng.randint(2, 120)
    d, d2 = rng.randint(0, 10), rng.randint(0, 10)
    left = ["B"] * (n + 6 + d)
    right = ["P"] * (n - 1) + ["B"] * (5 + d2)
    sym = "P"
    doc = ('<?xml version="1.0"?>\n<!DOCTYPE Go SYSTEM "TM.dtd">\n<Go>\n'
           + INSTR
           + "<LeftTape>\n" + chain(left) + "\n" + closes(len(left)) + "\n</LeftTape>\n"
           + "<Symbol>%s</Symbol>\n" % sym
           + "<RightTape>\n" + chain(right) + "\n" + closes(len(right)) + "\n</RightTape>\n"
           + "</Go>")
    return doc


def sha(s):
    return hashlib.sha256(s.encode()).hexdigest()[:16]


def oracle_out(doc):
    with tempfile.NamedTemporaryFile("w", suffix=".xml", delete=False) as f:
        f.write(doc)
        path = f.name
    try:
        r = subprocess.run([sys.executable, ORACLE, path],
                           capture_output=True, text=True, check=True)
        return r.stdout
    finally:
        os.unlink(path)


def cmd_gen(a):
    os.makedirs(os.path.dirname(os.path.abspath(a.manifest)), exist_ok=True)
    # фильтр домена: ручная транслитерация-спецификация (bench/resid_c) должна
    # сойтись с эталоном tm_interp байт-в-байт; тогда пара достоверна
    tmp = tempfile.mkdtemp(prefix="golden_")
    hand = os.path.join(tmp, "residual")
    r = subprocess.run(["gcc", "-O2", "-o", hand,
                        os.path.join(HERE, "resid_c", "residual.c")],
                       capture_output=True, text=True)
    if r.returncode != 0:
        print("сборка resid_c: %s" % r.stderr, file=sys.stderr)
        sys.exit(2)
    inp_path = os.path.join(tmp, "in.xml")
    nskip = 0
    with open(a.manifest, "w") as f:
        for k in range(a.count):
            for att in range(50):
                seed = k + att * 1000003
                doc = gen_input(seed)
                with open(inp_path, "w") as g:
                    g.write(doc)
                try:
                    out = oracle_out(doc)
                except subprocess.CalledProcessError:
                    continue
                hr = subprocess.run([hand, inp_path],
                                    capture_output=True, text=True)
                if hr.returncode != 0 or hr.stdout != out:
                    continue                      # вне домена остатка
                f.write(json.dumps({"seed": seed, "sha_in": sha(doc),
                                    "sha_out": sha(out),
                                    "out_bytes": len(out)}) + "\n")
                break
            else:
                nskip += 1
                f.write(json.dumps({"seed": None, "sha_in": "x",
                                    "sha_out": "x", "out_bytes": 0}) + "\n")
    print("сгенерировано %d пар (вне домена: %d) -> %s"
          % (a.count - nskip, nskip, a.manifest))


def cmd_check(a):
    rows = [json.loads(ln) for ln in open(a.manifest)]
    if a.shards:
        rows = [r for i, r in enumerate(rows) if i % a.shards == a.shard]
    nfail = nskip = 0
    tmp = tempfile.NamedTemporaryFile("w", suffix=".xml", delete=False)
    tmp.close()
    for r in rows:
        if r.get("seed") is None:
            continue
        doc = gen_input(r["seed"])
        if sha(doc) != r["sha_in"]:
            print("seed %d: вход не воспроизводится" % r["seed"])
            nfail += 1
            continue
        with open(tmp.name, "w") as f:
            f.write(doc)
        run = subprocess.run([a.binary, tmp.name],
                             capture_output=True, text=True)
        if run.returncode != 0:
            print("seed %d: бинарь упал (rc=%d)" % (r["seed"], run.returncode))
            nfail += 1
            continue
        if sha(run.stdout) != r["sha_out"]:
            print("seed %d: выход НЕ совпал с эталоном" % r["seed"])
            nfail += 1
        else:
            nskip += 1
    os.unlink(tmp.name)
    print("проверено %d, расхождений %d" % (len(rows), nfail))
    sys.exit(1 if nfail else 0)


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    g = sub.add_parser("gen")
    g.add_argument("--count", type=int, default=1000)
    g.add_argument("--manifest", default=os.path.join(REPO, "golden", "manifest.jsonl"))
    g.set_defaults(fn=cmd_gen)
    c = sub.add_parser("check")
    c.add_argument("--binary", required=True)
    c.add_argument("--manifest", default=os.path.join(REPO, "golden", "manifest.jsonl"))
    c.add_argument("--shards", type=int, default=1)
    c.add_argument("--shard", type=int, default=0)
    c.set_defaults(fn=cmd_check)
    a = ap.parse_args()
    a.fn(a)


if __name__ == "__main__":
    main()
