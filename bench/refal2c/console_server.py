#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""console_server.py — веб-консоль поверх agent_tool / tier3 / energy_bench.

Только стандартная библиотека. Отдаёт console.html и JSON API:
  GET  /                — консоль (bench/refal2c/console.html)
  GET  /api/status      — agent_tool.status() + tier3.status() + git HEAD
  GET  /api/tier3       — журнал tier3-iterations (tier3.status())
  POST /api/op          — {op: generate|verify|bench|oracle|run, ...}
                          (валидация как в CLI: пустые sizes -> ok:false;
                           неверные типы -> код -32602 в стиле MCP)
  POST /api/energy      — {n, reps}: energy_bench по остатку gen_r2
                          (регенерация gen_r2.c при отсутствии — E3-путь)

Запуск:  python3 console_server.py [--host 127.0.0.1] [--port 8765]
По умолчанию слушает только localhost. Для контейнерного превью нужен
--host 0.0.0.0; аутентификации нет — не публикуйте наружу как есть.
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import agent_tool as at          # noqa: E402
import energy_bench as eb        # noqa: E402
import tier3 as t3               # noqa: E402

WORK = os.path.join(tempfile.gettempdir(), "karliukou-console")
os.makedirs(WORK, exist_ok=True)
_BASE_BIN = None


def ensure_base():
    """Бинарь остатка gen_r2: при отсутствии gen_r2.c — регенерация (E3)."""
    global _BASE_BIN
    if _BASE_BIN and os.path.exists(_BASE_BIN):
        return _BASE_BIN
    src = os.path.join(HERE, "gen_r2.c")
    if not os.path.exists(src):
        gen = at.generate(os.path.join(at.REPO, "result", "TMDoublePQ", "r_TMDoublePQ_2.ref"),
                          os.path.join(WORK, "gen_r2.c"), entry="Gmst1",
                          style="content", input_mode="xml")
        if not gen.get("ok"):
            raise RuntimeError(f"регенерация gen_r2.c не удалась: {gen}")
        src = os.path.join(WORK, "gen_r2.c")
    _BASE_BIN = os.path.join(WORK, "gen_r2")
    b = at.build(src, _BASE_BIN)
    if not b.get("ok"):
        raise RuntimeError(f"сборка базы не удалась: {b.get('stderr', '')[-500:]}")
    return _BASE_BIN


def _sizes(params):
    """Валидация sizes как в MCP-слое: не-список -> -32602, пустой -> guard."""
    s = params.get("sizes", [64])
    if not isinstance(s, list) or not all(isinstance(x, int) for x in s):
        return None, {"jsonrpc": "2.0", "id": params.get("id", 1),
                      "error": {"code": -32602, "message": "Invalid params: sizes must be array of integers"}}
    if not s:
        return None, {"ok": False, "command": "verify", "error": "empty_sizes",
                      "message": "sizes must be non-empty (was: [])", "exit": 1, "results": []}
    return s[:6], None


def handle_op(p):
    op = p.get("op")
    if op == "generate":
        mode = p.get("input_mode", "xml")
        return at.generate(os.path.join(at.REPO, "result", "TMDoublePQ", "r_TMDoublePQ_2.ref"),
                           os.path.join(WORK, "console_gen.c"),
                           entry=p.get("entry", "Gmst1"), style="content", input_mode=mode)
    if op in ("verify", "bench"):
        sizes, err = _sizes(p)
        if err is not None:
            return err
        if op == "verify":
            return at.verify(ensure_base(), sizes)
        reps = p.get("reps", 3)
        if not isinstance(reps, int) or reps < 1 or reps > 20:
            return {"ok": False, "command": "bench", "error": "reps must be int 1..20", "results": []}
        return at.bench(ensure_base(), sizes, reps)
    if op == "oracle":
        n = p.get("n", 999999)
        if not isinstance(n, int):
            return {"jsonrpc": "2.0", "id": p.get("id", 1),
                    "error": {"code": -32602, "message": "Invalid params: n must be integer"}}
        return at.oracle(n)
    if op == "run":
        if p.get("binary") == "missing":
            return at.run(os.path.join(WORK, "no_such_binary"), at._input_path(int(p.get("n", 64))))
        return at.run(ensure_base(), at._input_path(int(p.get("n", 64))))
    return {"ok": False, "error": f"unknown op {op!r}"}


def handle_energy(p):
    n = p.get("n", 1024)
    reps = p.get("reps", 3)
    if n not in at.DEFAULT_SIZES:
        return {"ok": False, "error": f"n must be one of {at.DEFAULT_SIZES}"}
    if not isinstance(reps, int) or reps < 1 or reps > 10:
        return {"ok": False, "error": "reps must be int 1..10"}
    meter = eb.Meter(at.DEFAULT_POWER_W)
    runs = eb.measure_binary(ensure_base(), at._input_path(n), reps, meter)
    out = {"ok": runs["ok"], "command": "energy", "mode": meter.mode, "n": n,
           "reps": reps, "median_s": runs["median_s"],
           "median_joules_pkg": runs["median_joules_pkg"],
           "median_joules_incremental": runs["median_joules_incremental"],
           "idle_w": runs["idle_w"], "runs": runs["runs"]}
    if meter.mode == "model":
        out["warning"] = "VM без RAPL: энергия — модель wall×25 Вт, не замер"
    return out


def handle_status():
    head = None
    try:
        head = subprocess.run(["git", "-C", at.REPO, "rev-parse", "--short", "HEAD"],
                              capture_output=True, text=True, timeout=10).stdout.strip()
    except Exception:
        pass
    return {"ok": True, "agent": at.status(), "tier3": t3.status(), "git_head": head}


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def _send(self, code, body, ctype="application/json; charset=utf-8"):
        data = body if isinstance(body, bytes) else body.encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def _json(self, code, obj):
        self._send(code, json.dumps(obj, ensure_ascii=False))

    def do_GET(self):
        if self.path in ("/", "/index.html"):
            p = os.path.join(HERE, "console.html")
            with open(p, "rb") as f:
                self._send(200, f.read(), "text/html; charset=utf-8")
        elif self.path == "/api/status":
            self._json(200, handle_status())
        elif self.path == "/api/tier3":
            self._json(200, t3.status())
        else:
            self._json(404, {"ok": False, "error": "not found: " + self.path})

    def do_POST(self):
        try:
            n = int(self.headers.get("Content-Length", "0"))
            p = json.loads(self.rfile.read(n).decode("utf-8")) if n else {}
        except Exception as e:
            return self._json(400, {"ok": False, "error": f"bad json: {e}"})
        try:
            if self.path == "/api/op":
                self._json(200, handle_op(p))
            elif self.path == "/api/energy":
                self._json(200, handle_energy(p))
            else:
                self._json(404, {"ok": False, "error": "not found: " + self.path})
        except Exception as e:  # честный JSON вместо трейсбека — как в CLI
            self._json(200, {"ok": False, "error": str(e), "exit": 1})


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=8765)
    a = ap.parse_args()
    srv = ThreadingHTTPServer((a.host, a.port), Handler)
    print(f"Karliukou console: http://{a.host}:{a.port}/  (Ctrl-C — стоп)", flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
