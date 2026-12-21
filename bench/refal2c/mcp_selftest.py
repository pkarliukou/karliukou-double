#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
mcp_selftest.py — полный сеанс MCP-клиента «как у GitHub Copilot».
© Корлюков Павел Николаевич (Pavel Karliukou), 2026.

Проверяет mcp_server.py ровно теми запросами, которые шлёт VS Code/Copilot:
рукопожатие initialize (clientInfo «Visual Studio Code»), notifications/initialized,
tools/list, щупанье logging/resources/prompts, ping, рабочий конвейер
generate_c → build_c → verify_binary → bench_binary → oracle_output,
пути ошибок (неизвестный инструмент/метод), тишина на уведомлениях.

Сервер запускается АБСОЛЮТНЫМ путём из чужого каталога — как сделает Copilot.

Запуск:  python3 bench/refal2c/mcp_selftest.py
Вывод: таблица PASS/FAIL; код возврата 0 — все проверки прошли.
"""
import json
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
SERVER = os.path.join(HERE, "mcp_server.py")
REPO = os.path.dirname(os.path.dirname(HERE))

checks = []


def check(name, cond, detail=""):
    checks.append((name, bool(cond), detail))
    print(f"[{'PASS' if cond else 'FAIL'}] {name}" + (f" — {detail}" if detail and not cond else ""))


def main():
    proc = subprocess.Popen([sys.executable, SERVER], stdin=subprocess.PIPE,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE, cwd="/tmp")
    try:
        def send(msg):
            proc.stdin.write((json.dumps(msg) + "\n").encode())
            proc.stdin.flush()

        def rpc(id_, method, params=None):
            m = {"jsonrpc": "2.0", "id": id_, "method": method}
            if params is not None:
                m["params"] = params
            send(m)
            line = proc.stdout.readline()
            return json.loads(line) if line else None

        def notify(method, params=None):
            m = {"jsonrpc": "2.0", "method": method}
            if params is not None:
                m["params"] = params
            send(m)

        # 1. рукопожатие — как у VS Code
        r = rpc(1, "initialize", {"protocolVersion": "2025-03-26", "capabilities": {},
                                  "clientInfo": {"name": "Visual Studio Code", "version": "1.102.0"}})
        res = (r or {}).get("result", {})
        check("initialize: serverInfo", res.get("serverInfo", {}).get("name") == "karliukou-refal2c")
        check("initialize: protocolVersion echo", res.get("protocolVersion") == "2025-03-26",
              str(res.get("protocolVersion")))
        check("initialize: capabilities.tools", "tools" in res.get("capabilities", {}))
        r = rpc(16, "initialize", {"protocolVersion": "2999-01-01", "capabilities": {},
                                   "clientInfo": {"name": "probe", "version": "0"}})
        check("initialize: неподдерживаемая версия -> fallback",
              (r or {}).get("result", {}).get("protocolVersion") == "2025-06-18",
              str((r or {}).get("result", {}).get("protocolVersion")))
        notify("notifications/initialized")

        # 2. tools/list
        r = rpc(2, "tools/list")
        tools = (r or {}).get("result", {}).get("tools", [])
        names = {t["name"] for t in tools}
        expect = {"generate_c", "build_c", "run_binary", "verify_binary",
                  "bench_binary", "oracle_output", "status"}
        check("tools/list: 7 инструментов", names == expect, str(sorted(names)))
        check("tools/list: у всех inputSchema", all(t.get("inputSchema", {}).get("type") == "object" for t in tools))

        # 3. щупанья, которые делают клиенты
        r = rpc(3, "logging/setLevel", {"level": "info"})
        check("logging/setLevel: мягко", r is not None and "error" not in r)
        r = rpc(4, "resources/list")
        check("resources/list: пусто без ошибки", (r or {}).get("result") == {"resources": []})
        r = rpc(5, "prompts/list")
        check("prompts/list: пусто без ошибки", (r or {}).get("result") == {"prompts": []})
        r = rpc(6, "ping")
        check("ping", (r or {}).get("result") == {})

        # 4. уведомление без id → ответа быть не должно (следующая строка = ответ на ping)
        notify("notifications/cancelled", {"requestId": "x"})
        r = rpc(7, "ping")
        check("уведомления без ответа", (r or {}).get("id") == 7)

        # 5. tools/call: статус
        r = rpc(8, "tools/call", {"name": "status", "arguments": {}})
        body = json.loads(r["result"]["content"][0]["text"])
        check("tools/call status: ok", body.get("ok") is True and not r["result"].get("isError"))

        # 6. рабочий конвейер: generate → build → verify → bench → oracle
        tmp = "/tmp/mcp_selftest_r2.c"
        r = rpc(9, "tools/call", {"name": "generate_c", "arguments": {
            "ref": "result/TMDoublePQ/r_TMDoublePQ_2.ref", "entry": "Gmst1",
            "style": "content", "out": tmp}})
        body = json.loads(r["result"]["content"][0]["text"])
        check("generate_c: ok", body.get("ok") is True, json.dumps(body)[:200])

        r = rpc(10, "tools/call", {"name": "build_c", "arguments": {
            "src": tmp, "out": "/tmp/mcp_selftest_r2"}})
        body = json.loads(r["result"]["content"][0]["text"])
        check("build_c: ok", body.get("ok") is True, json.dumps(body)[:200])

        r = rpc(11, "tools/call", {"name": "verify_binary", "arguments": {
            "bin": "/tmp/mcp_selftest_r2", "sizes": "16,32,64"}})
        body = json.loads(r["result"]["content"][0]["text"])
        passes = [x.get("pass") for x in body.get("results", [])]
        check("verify_binary: 3/3 pass", body.get("ok") is True and passes == [True, True, True],
              str(passes))

        r = rpc(12, "tools/call", {"name": "bench_binary", "arguments": {
            "bin": "/tmp/mcp_selftest_r2", "sizes": "16,32", "reps": 3}})
        body = json.loads(r["result"]["content"][0]["text"])
        b = body.get("results", [])
        check("bench_binary: warm + кВт·ч + кросс-чек", body.get("ok") is True and
              all("warm_us" in x and "kwh_per_million" in x
                  and x.get("bench_check") == "ok" for x in b), json.dumps(b)[:200])

        r = rpc(13, "tools/call", {"name": "oracle_output", "arguments": {
            "n": 64, "regen": True}})
        body = json.loads(r["result"]["content"][0]["text"])
        check("oracle_output: regen == golden", body.get("regen_equals_golden") is True,
              json.dumps(body)[:200])

        # 7b. vacuous-ok запрещён, --input term в generate, битый JSON
        r = rpc(17, "tools/call", {"name": "verify_binary", "arguments": {
            "bin": "/tmp/mcp_selftest_r2", "sizes": ""}})
        body = json.loads(r["result"]["content"][0]["text"])
        check("verify_binary sizes='': ok=False", body.get("ok") is False)

        r = rpc(18, "tools/call", {"name": "bench_binary", "arguments": {
            "bin": "/tmp/mcp_selftest_r2", "sizes": ""}})
        body = json.loads(r["result"]["content"][0]["text"])
        check("bench_binary sizes='': ok=False", body.get("ok") is False)

        r = rpc(19, "tools/call", {"name": "oracle_output", "arguments": {"n": 999999}})
        body = json.loads(r["result"]["content"][0]["text"])
        check("oracle_output нет эталона: ok=False", body.get("ok") is False)

        r = rpc(20, "tools/call", {"name": "run_binary", "arguments": {
            "bin": "/nonexistent/bin", "input": "examples/TMg16.xml"}})
        body = json.loads(r["result"]["content"][0]["text"])
        check("run_binary нет бинаря: isError", body.get("ok") is False
              and bool(r["result"].get("isError")))

        with open("/tmp/mcp_selftest_in.ref", "w") as f:
            f.write("$ENTRY Go {\n  (prog (e.x)) = <Fadd e.x #1>;\n}\n")
        r = rpc(21, "tools/call", {"name": "generate_c", "arguments": {
            "ref": "/tmp/mcp_selftest_in.ref", "out": "/tmp/mcp_selftest_in.c",
            "input": "term"}})
        body = json.loads(r["result"]["content"][0]["text"])
        check("generate_c --input term: ok", body.get("ok") is True, json.dumps(body)[:200])

        r = rpc(22, "tools/call", {"name": "generate_c", "arguments": {
            "ref": "/tmp/mcp_selftest_in.ref", "out": "/tmp/mcp_selftest_in.c",
            "input": "bogus"}})
        check("generate_c --input bogus: -32602",
              (r or {}).get("error", {}).get("code") == -32602)

        proc.stdin.write(b"{broken json\n"); proc.stdin.flush()
        r = json.loads(proc.stdout.readline())
        check("parse error: -32700", r.get("error", {}).get("code") == -32700
              and r.get("id") is None)

        # 7. пути ошибок
        r = rpc(14, "tools/call", {"name": "no_such_tool", "arguments": {}})
        check("нет инструмента: ошибка -32602", (r or {}).get("error", {}).get("code") == -32602)
        r = rpc(15, "no/such/method")
        check("нет метода: ошибка -32601", (r or {}).get("error", {}).get("code") == -32601)
    finally:
        proc.stdin.close()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()

    failed = [c for c in checks if not c[1]]
    print(f"\nИтог: {len(checks) - len(failed)}/{len(checks)} PASS")
    if failed:
        print("Провалы:", ", ".join(c[0] for c in failed))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
