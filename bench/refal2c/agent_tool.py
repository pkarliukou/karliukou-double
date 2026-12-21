#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
agent_tool.py — CLI-бэкенд инструментов LLM-агента для стенда refal2c.
© Корлюков Павел Николаевич (Pavel Karliukou), 2026.

Агентский конвейер «генератор отвечает правдой»:

    generate  — .ref -> C  (обёртка над refal2c.py)
    build     — C -> бинарь (gcc -O2 -lpthread)
    run       — один прогон бинаря на входе TMg<n>.xml
    verify    — байт-сверка вывода с золотыми эталонами s2_<n>.xml (СУДЬЯ)
    bench     — warm/cold замеры + кВт·ч на миллион трансформаций
    oracle    — эталонный вывод (золотой файл или перегенерация tm_interp.py)
    status    — проверка окружения и артефактов

Каждая команда печатает JSON в stdout (ensure_ascii=False).
Код возврата: 0 при ok=true, 1 — иначе. Пути могут быть относительными
от корня репозитория (karliukou_double/).

Использование агентом:
    python3 bench/refal2c/agent_tool.py <команда> [--флаги]
См. также bench/refal2c/mcp_server.py (MCP-обёртка) и AGENTS.md.
"""
import argparse
import hashlib
import json
import math
import os
import re
import shutil
import subprocess
import sys
import time

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
REFAL2C = os.path.join(REPO, "bench", "refal2c", "refal2c.py")
TM_INTERP = os.path.join(REPO, "bench", "tm_interp.py")

DEFAULT_SIZES = [16, 32, 64, 256, 1024, 2048]
DEFAULT_POWER_W = 25.0  # Вт: одно загруженное ядро x86 + доля памяти (модель BAKEOFF §7б)


# ---------------------------------------------------------------- утилиты

def _p(path):
    """Абсолютный путь: абсолютный остаётся, относительный — от корня репо."""
    if os.path.isabs(path):
        return path
    cand = os.path.join(REPO, path)
    return cand if os.path.exists(cand) or not os.path.exists(path) else os.path.abspath(path)


def _sha(data):
    return hashlib.sha256(data).hexdigest()


def _first_diff(a, b):
    """Смещение первого различия байтов; None, если один — префикс другого."""
    n = min(len(a), len(b))
    for i in range(n):
        if a[i] != b[i]:
            return i
    return None if len(a) == len(b) else n


def _run(cmd, timeout=300, input_bytes=None):
    """Запуск подпроцесса; возвращает (код, stdout-байты, stderr-текст)."""
    try:
        pr = subprocess.run(cmd, input=input_bytes, stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, timeout=timeout)
        return pr.returncode, pr.stdout, pr.stderr.decode("utf-8", "replace")
    except subprocess.TimeoutExpired:
        return -9, b"", f"TIMEOUT: превышен лимит {timeout} с"
    except OSError as e:
        return 127, b"", f"{type(e).__name__}: {e}"


def _sizes(s):
    return [int(x) for x in str(s).replace(" ", "").split(",") if x]


def _input_path(n):
    return os.path.join(REPO, "examples", f"TMg{n}.xml")


def _golden_path(n, golden_dir):
    return os.path.join(golden_dir, f"s2_{n}.xml")


# ---------------------------------------------------------------- команды

def generate(ref, out, entry=None, style="content", input_mode="xml"):
    """.ref -> C через refal2c.py; записывает исходник в out."""
    if input_mode not in ("xml", "none", "term"):
        return {"ok": False, "command": "generate",
                "error": f"--input должен быть xml, none или term, получено {input_mode!r}"}
    ref, out = _p(ref), _p(out)
    cmd = [sys.executable, REFAL2C, ref, "--style", style]
    if entry:
        cmd += ["--entry", entry]
    if input_mode != "xml":
        cmd += ["--input", input_mode]
    code, data, err = _run(cmd, timeout=120)
    if code != 0 or not data:
        return {"ok": False, "command": "generate", "stderr": err[-2000:],
                "hint": "проверьте синтаксис .ref и имя --entry"}
    os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
    with open(out, "wb") as f:
        f.write(data)
    return {"ok": True, "command": "generate", "input": input_mode, "out": out,
            "bytes": len(data), "lines": data.decode("utf-8", "replace").count("\n"),
            "sha256": _sha(data), "stderr_tail": err[-500:]}


def build(src, out, cc="gcc", cflags="-O2"):
    """C -> бинарь. Флаги по умолчанию как в эталонной сборке + -lpthread."""
    src, out = _p(src), _p(out)
    cmd = [cc] + cflags.split() + ["-o", out, src, "-lpthread"]
    code, _, err = _run(cmd, timeout=180)
    if code != 0:
        return {"ok": False, "command": "build", "compile_command": " ".join(cmd),
                "stderr": err[-4000:]}
    return {"ok": True, "command": "build", "bin": out,
            "compile_command": " ".join(cmd), "size_bytes": os.path.getsize(out),
            "stderr_tail": err[-500:]}


def run(bin, input, save=None, timeout=300, full=False):
    """Один прогон <bin> <input>; вывод — метаданные (+ --full: целиком до 64 КБ)."""
    bin, inp = _p(bin), _p(input)
    code, data, err = _run([bin, inp], timeout=timeout)
    res = {"ok": code == 0, "command": "run", "returncode": code,
           "input": inp, "bytes": len(data), "sha256": _sha(data) if data else None,
           "stderr_tail": err[-500:]}
    if data:
        text = data.decode("utf-8", "replace")
        res["head"] = text[:200]
        res["tail"] = text[-200:]
        if full and len(data) <= 65536:
            res["output"] = text
    if save:
        save = _p(save)
        os.makedirs(os.path.dirname(save) or ".", exist_ok=True)
        with open(save, "wb") as f:
            f.write(data)
        res["saved_to"] = save
    return res


def verify(bin, sizes=DEFAULT_SIZES, golden_dir=None, strict=False, timeout=300):
    """Байт-сверка вывода с золотыми эталонами. СУДЬЯ — этот инструмент.

    strict=False (по умолчанию): эталон и вывод сверяются после .strip()
    (истина формата: хвостовой перевод строки не важен).
    strict=True: требуется байт-в-байт равенство.
    ok = все размеры проходят по выбранному критерию; строгий результат
    (strict_ok) всегда показывается для аудита.
    """
    bin = _p(bin)
    golden_dir = golden_dir or os.path.join(REPO, "out", "sc_time")
    golden_dir = _p(golden_dir)
    size_list = sizes if isinstance(sizes, list) else _sizes(sizes)
    if not size_list:
        return {"ok": False, "command": "verify",
                "criterion": "strict" if strict else "stripped",
                "binary": bin, "golden_dir": golden_dir,
                "error": "пустой список размеров: проверка не выполнена",
                "results": []}
    results, allok = [], True
    for n in size_list:
        inp, gold_p = _input_path(n), _golden_path(n, golden_dir)
        if not os.path.exists(inp) or not os.path.exists(gold_p):
            results.append({"n": n, "pass": False, "error": "нет входа или эталона"})
            allok = False
            continue
        code, out, err = _run([bin, inp], timeout=timeout)
        gold = open(gold_p, "rb").read()
        strict_ok = out == gold
        stripped_ok = out.strip() == gold.strip()
        ok = strict_ok if strict else stripped_ok
        allok = allok and ok and code == 0
        results.append({
            "n": n, "pass": ok, "returncode": code,
            "strict_ok": strict_ok, "stripped_ok": stripped_ok,
            "out_bytes": len(out), "golden_bytes": len(gold),
            "out_sha256": _sha(out) if out else None,
            "golden_sha256": _sha(gold),
            "first_diff": _first_diff(out, gold),
            "stderr_tail": err[-300:],
        })
    return {"ok": allok, "command": "verify", "criterion": "strict" if strict else "stripped",
            "binary": bin, "golden_dir": golden_dir, "results": results}


def bench(bin, sizes=DEFAULT_SIZES, reps=5, power=DEFAULT_POWER_W, timeout=600):
    """Замеры: cold (процесс целиком) и warm (in-process --bench), кВт·ч/млн.

    Модель энергии — как в BAKEOFF §7б: E(кВт·ч/млн) = P × t_us / 3.6e6,
    где t_us — warm-время одной трансформации в микросекундах; совпадение:
    миллион трансформаций длится ровно t_us секунд машинного времени.
    """
    bin = _p(bin)
    size_list = sizes if isinstance(sizes, list) else _sizes(sizes)
    if not size_list:
        return {"ok": False, "command": "bench", "binary": bin, "power_w": power,
                "error": "пустой список размеров: замер не выполнен", "results": []}
    try:
        reps = int(reps)
    except (TypeError, ValueError):
        return {"ok": False, "command": "bench", "binary": bin, "power_w": power,
                "error": f"reps должен быть целым >= 1, получено {reps!r}", "results": []}
    if reps < 1:
        return {"ok": False, "command": "bench", "binary": bin, "power_w": power,
                "error": f"reps должен быть >= 1, получено {reps!r}", "results": []}
    per = []
    for n in size_list:
        inp = _input_path(n)
        if not os.path.exists(inp):
            per.append({"n": n, "error": "нет входа"})
            continue
        t0 = time.monotonic()
        code, _, err = _run([bin, inp], timeout=timeout)
        cold_ms = (time.monotonic() - t0) * 1e3
        if code != 0:
            per.append({"n": n, "error": f"returncode {code}", "stderr_tail": err[-300:]})
            continue
        _t0 = time.monotonic()
        _, _, berr = _run([bin, inp, "--bench", str(reps)], timeout=timeout)
        bench_lo_s = time.monotonic() - _t0
        m = re.search(r"median~([\d.]+) us\s+best ([\d.]+) us", berr)
        if not m:
            per.append({"n": n, "cold_ms": round(cold_ms, 2),
                        "error": "не удалось разобрать --bench", "stderr_tail": berr[-300:]})
            continue
        warm_us, best_us = float(m.group(1)), float(m.group(2))
        entry = {
            "n": n, "cold_ms": round(cold_ms, 2), "reps": reps,
            "warm_us": warm_us, "best_us": best_us,
            "kwh_per_million": float(power) * warm_us / 3.6e6,
            "machine_time_per_million_s": warm_us,
        }
        # Кросс-чек самоотчёта --bench: внешняя маржинальная цена репа (slope)
        # по двум внешним прогонам bench-режима — старт процесса сокращается.
        # Ловит бинарь, печатающий фейковые median~ при реальной работе.
        delta = int(max(5, min(1000, math.ceil(30000.0 / max(warm_us, 1.0)))))
        _t0 = time.monotonic()
        code_hi, _, _ = _run([bin, inp, "--bench", str(reps + delta)], timeout=timeout)
        bench_hi_s = time.monotonic() - _t0
        if code_hi == 0:
            slope_us = (bench_hi_s - bench_lo_s) * 1e6 / delta
            entry["bench_external_us"] = round(slope_us, 1)
            entry["bench_check"] = "ok"
            # Нарушение — только одностороннее: внешняя цена репа существенно
            # ВЫШЕ заявленной. Обратное (slope < warm) — норма: reported —
            # среднее по первым репам с прогревочным первым проходом
            # (фолты страниц арены), slope — установившееся состояние.
            if slope_us - warm_us > max(0.35 * warm_us, 25.0):
                entry["bench_check"] = "inconsistent"
                entry["error"] = ("bench self-report inconsistent: reported "
                                  f"median~{warm_us} us, external slope "
                                  f"{slope_us:.1f} us/rep")
        else:
            entry["bench_check"] = "unavailable"
        per.append(entry)
    return {"ok": all("error" not in r for r in per), "command": "bench",
            "binary": bin, "power_w": power,
            "energy_model": "BAKEOFF §7б: E=P*t_us/3.6e6",
            "results": per}


def oracle(n, golden_dir=None, regen=False, save=None):
    """Эталонный вывод для n: золотой файл s2_<n>.xml или перегенерация.

    regen=True — прогнать bench/tm_interp.py (верховный эталон) и сверить
    с золотым файлом; полезно для калибровки самих эталонов.
    """
    golden_dir = golden_dir or os.path.join(REPO, "out", "sc_time")
    golden_dir = _p(golden_dir)
    inp, gold_p = _input_path(int(n)), _golden_path(int(n), golden_dir)
    gold = open(gold_p, "rb").read() if os.path.exists(gold_p) else None
    res = {"ok": True, "command": "oracle", "n": int(n), "input": inp,
           "golden": gold_p if gold is not None else None,
           "golden_bytes": len(gold) if gold is not None else None,
           "golden_sha256": _sha(gold) if gold is not None else None}
    if gold is None and not regen:
        res["ok"] = False
        res["error"] = "нет золотого эталона"
    if regen:
        code, data, err = _run([sys.executable, TM_INTERP, inp], timeout=300)
        res["regen_ok"] = code == 0
        res["regen_bytes"] = len(data)
        res["regen_sha256"] = _sha(data) if data else None
        res["regen_equals_golden"] = (data.strip() == gold.strip()) if gold is not None else None
        res["stderr_tail"] = err[-300:]
        res["ok"] = code == 0
        if save and code == 0:
            save = _p(save)
            with open(save, "wb") as f:
                f.write(data)
            res["saved_to"] = save
    return res


def status():
    """Диагностика: что на месте и готово ли окружение."""
    checks = {
        "repo": REPO,
        "refal2c_py": os.path.exists(REFAL2C),
        "tm_interp_py": os.path.exists(TM_INTERP),
        "gcc": shutil.which("gcc"),
        "input_TMg16": os.path.exists(_input_path(16)),
        "input_TMg2048": os.path.exists(_input_path(2048)),
        "golden_s2_16": os.path.exists(_golden_path(16, os.path.join(REPO, "out", "sc_time"))),
        "golden_s2_2048": os.path.exists(_golden_path(2048, os.path.join(REPO, "out", "sc_time"))),
    }
    for name in ("gen_r1", "gen_r2"):
        p = os.path.join(REPO, "bench", "refal2c", name)
        checks[name + "_binary"] = os.path.exists(p)
    ok = all(v for k, v in checks.items() if k != "repo" and not k.endswith("_binary"))
    return {"ok": ok, "command": "status", "checks": checks,
            "hint": "сборка эталона: generate (r_TMDoublePQ_2.ref, Gmst1, content) -> build"}


# ---------------------------------------------------------------- CLI

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    g = sub.add_parser("generate", help=".ref -> C")
    g.add_argument("--ref", required=True); g.add_argument("--out", required=True)
    g.add_argument("--entry", default=None); g.add_argument("--style", default="content",
                                                           choices=["content", "doc"])
    g.add_argument("--input", default="xml", choices=["xml", "none", "term"], dest="input_mode")

    b = sub.add_parser("build", help="C -> бинарь")
    b.add_argument("--src", required=True); b.add_argument("--out", required=True)
    b.add_argument("--cc", default="gcc"); b.add_argument("--cflags", default="-O2")

    r = sub.add_parser("run", help="один прогон")
    r.add_argument("--bin", required=True); r.add_argument("--input", required=True)
    r.add_argument("--save", default=None); r.add_argument("--timeout", type=int, default=300)
    r.add_argument("--full", action="store_true", help="включить вывод целиком (<=64 КБ)")

    v = sub.add_parser("verify", help="байт-сверка с золотыми эталонами (СУДЬЯ)")
    v.add_argument("--bin", required=True)
    v.add_argument("--sizes", default="16,32,64,256,1024,2048")
    v.add_argument("--golden-dir", default=None)
    v.add_argument("--strict", action="store_true", help="требовать байт-в-байт")
    v.add_argument("--timeout", type=int, default=300)

    bm = sub.add_parser("bench", help="cold/warm замеры + кВт·ч/млн")
    bm.add_argument("--bin", required=True)
    bm.add_argument("--sizes", default="16,32,64,256")
    bm.add_argument("--reps", type=int, default=5)
    bm.add_argument("--power", type=float, default=DEFAULT_POWER_W)
    bm.add_argument("--timeout", type=int, default=600)

    o = sub.add_parser("oracle", help="эталонный вывод для n")
    o.add_argument("--n", type=int, required=True)
    o.add_argument("--golden-dir", default=None)
    o.add_argument("--regen", action="store_true", help="перегенерировать через tm_interp.py")
    o.add_argument("--save", default=None)

    sub.add_parser("status", help="диагностика окружения")

    a = ap.parse_args()
    if a.cmd == "generate":
        res = generate(a.ref, a.out, a.entry, a.style, a.input_mode)
    elif a.cmd == "build":
        res = build(a.src, a.out, a.cc, a.cflags)
    elif a.cmd == "run":
        res = run(a.bin, a.input, a.save, a.timeout, a.full)
    elif a.cmd == "verify":
        res = verify(a.bin, a.sizes, a.golden_dir, a.strict, a.timeout)
    elif a.cmd == "bench":
        res = bench(a.bin, a.sizes, a.reps, a.power, a.timeout)
    elif a.cmd == "oracle":
        res = oracle(a.n, a.golden_dir, a.regen, a.save)
    else:
        res = status()

    print(json.dumps(res, ensure_ascii=False, indent=1))
    sys.exit(0 if res.get("ok") else 1)


if __name__ == "__main__":
    main()
