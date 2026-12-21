#!/usr/bin/env python3
# -*- coding: utf-8 -*-
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
"""
mcp_server.py — MCP-сервер (stdio, JSON-RPC 2.0) для стенда refal2c.
© Корлюков Павел Николаевич (Pavel Karliukou), 2026.

Оборачивает agent_tool.py как инструменты LLM-агента: генератор C из
остатков SCP4, сборка, прогон, байт-верификация с золотыми эталонами
(СУДЬЯ), замеры с кВт·ч/млн. Без внешних зависимостей (только stdlib).

Подключение у агента (Claude Code / Cursor / Copilot Studio / Claude Desktop):

    {
      "mcpServers": {
        "karliukou-refal2c": {
          "command": "python3",
          "args": ["/path/to/karliukou_double/bench/refal2c/mcp_server.py"]
        }
      }
    }

Запуск вручную (смоук):  printf '%s\n' '<json-rpc>' ... | python3 mcp_server.py
"""
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import agent_tool as at  # noqa: E402

SERVER_INFO = {"name": "karliukou-refal2c", "version": "1.0"}
PROTOCOL_FALLBACK = "2025-06-18"
SUPPORTED_PROTOCOLS = ("2025-06-18", "2025-03-26", "2024-11-05")

# ------------------------------------------------------------------ схемы

TOOLS = [
    {
        "name": "generate_c",
        "description": "Скомпилировать остаток SCP4 (.ref) в C-исходник через генератор "
                       "refal2c. r_TMDoublePQ_2.ref: --entry Gmst1 --style content; "
                       "r_TMDoublePQ.ref: --style doc (entry VT указывается автоматически).",
        "inputSchema": {
            "type": "object",
            "properties": {
                "ref": {"type": "string", "description": "путь к .ref (от корня репо)"},
                "out": {"type": "string", "description": "куда записать .c"},
                "entry": {"type": "string", "description": "имя входной функции (опц.)"},
                "style": {"type": "string", "enum": ["content", "doc"], "default": "content"},
                "input": {"type": "string", "enum": ["xml", "none", "term"], "default": "xml",
                          "description": "режим входа refal2c: xml (по умолчанию), none, term"},
            },
            "required": ["ref", "out"],
        },
        "fn": lambda a: at.generate(a["ref"], a["out"], a.get("entry"),
                                  a.get("style", "content"), a.get("input", "xml")),
    },
    {
        "name": "build_c",
        "description": "Собрать C-исходник в бинарь (gcc -O2 -lpthread).",
        "inputSchema": {
            "type": "object",
            "properties": {
                "src": {"type": "string", "description": "путь к .c"},
                "out": {"type": "string", "description": "путь к бинарю"},
                "cc": {"type": "string", "default": "gcc"},
                "cflags": {"type": "string", "default": "-O2"},
            },
            "required": ["src", "out"],
        },
        "fn": lambda a: at.build(a["src"], a["out"], a.get("cc", "gcc"), a.get("cflags", "-O2")),
    },
    {
        "name": "run_binary",
        "description": "Один прогон бинаря на входе examples/TMg<n>.xml. Возвращает "
                       "байты/SHA-256/голову и хвост вывода; --full — вывод целиком (<=64 КБ).",
        "inputSchema": {
            "type": "object",
            "properties": {
                "bin": {"type": "string"},
                "input": {"type": "string", "description": "входной XML, напр. examples/TMg64.xml"},
                "save": {"type": "string", "description": "сохранить вывод в файл"},
                "timeout": {"type": "integer", "default": 300},
                "full": {"type": "boolean", "default": False},
            },
            "required": ["bin", "input"],
        },
        "fn": lambda a: at.run(a["bin"], a["input"], a.get("save"),
                               a.get("timeout", 300), bool(a.get("full"))),
    },
    {
        "name": "verify_binary",
        "description": "СУДЬЯ: байт-сверка вывода бинаря с золотыми эталонами "
                       "out/sc_time/s2_<n>.xml на размерах n. По умолчанию критерий "
                       "stripped (хвостовой пробел не важен); strict=true — байт-в-байт. "
                       "НЕ ПРИНИМАТЬ код, который не проходит verify.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "bin": {"type": "string"},
                "sizes": {"type": "string", "default": "16,32,64,256,1024,2048",
                          "description": "список n через запятую"},
                "golden_dir": {"type": "string", "default": "out/sc_time"},
                "strict": {"type": "boolean", "default": False},
                "timeout": {"type": "integer", "default": 300},
            },
            "required": ["bin"],
        },
        "fn": lambda a: at.verify(a["bin"], a.get("sizes", "16,32,64,256,1024,2048"),
                                  a.get("golden_dir"), bool(a.get("strict")),
                                  a.get("timeout", 300)),
    },
    {
        "name": "bench_binary",
        "description": "Замеры cold/warm и кВт·ч на миллион трансформаций "
                       "(модель BAKEOFF §7б: E=P*t_us/3.6e6, P=25 Вт/ядро по умолчанию).",
        "inputSchema": {
            "type": "object",
            "properties": {
                "bin": {"type": "string"},
                "sizes": {"type": "string", "default": "16,32,64,256"},
                "reps": {"type": "integer", "default": 5},
                "power": {"type": "number", "default": 25.0},
                "timeout": {"type": "integer", "default": 600},
            },
            "required": ["bin"],
        },
        "fn": lambda a: at.bench(a["bin"], a.get("sizes", "16,32,64,256"),
                                 a.get("reps", 5), a.get("power", 25.0),
                                 a.get("timeout", 600)),
    },
    {
        "name": "oracle_output",
        "description": "Эталонный вывод для n: золотой файл s2_<n>.xml; regen=true — "
                       "перегенерация верховным эталоном bench/tm_interp.py и сверка с золотым.",
        "inputSchema": {
            "type": "object",
            "properties": {
                "n": {"type": "integer", "description": "размер (16, 32, 64, 256, 1024, 2048)"},
                "regen": {"type": "boolean", "default": False},
                "save": {"type": "string"},
            },
            "required": ["n"],
        },
        "fn": lambda a: at.oracle(int(a["n"]), None, bool(a.get("regen")), a.get("save")),
    },
    {
        "name": "status",
        "description": "Диагностика стенда: репо, генератор, эталоны, gcc, бинари.",
        "inputSchema": {"type": "object", "properties": {}},
        "fn": lambda a: at.status(),
    },
]

_BY_NAME = {t["name"]: t for t in TOOLS}


def _validate_args(tool, args):
    """Минимальная проверка аргументов по inputSchema: обязательные поля,
    типы и enum присутствующих. Возвращает текст ошибки или None."""
    schema = tool["inputSchema"]
    props = schema.get("properties", {})
    for k in schema.get("required", []):
        if k not in args:
            return f"нет обязательного аргумента: {k}"
    for k, v in args.items():
        spec = props.get(k)
        if not spec:
            continue  # неизвестные поля игнорируем (мягкая совместимость)
        typ = spec.get("type")
        if typ == "string" and not isinstance(v, str):
            return f"аргумент {k}: ожидается строка, получено {type(v).__name__}"
        if typ == "integer" and (not isinstance(v, int) or isinstance(v, bool)):
            return f"аргумент {k}: ожидается целое число, получено {type(v).__name__}"
        if typ == "number" and (not isinstance(v, (int, float)) or isinstance(v, bool)):
            return f"аргумент {k}: ожидается число, получено {type(v).__name__}"
        if typ == "boolean" and not isinstance(v, bool):
            return f"аргумент {k}: ожидается boolean, получено {type(v).__name__}"
        if "enum" in spec and v not in spec["enum"]:
            return f"аргумент {k}: допустимые значения {spec['enum']}, получено {v!r}"
    return None


# ------------------------------------------------------------------ JSON-RPC

def _reply(id_, result=None, error=None):
    msg = {"jsonrpc": "2.0", "id": id_}
    if error is not None:
        msg["error"] = error
    else:
        msg["result"] = result
    return msg


def _handle(msg):
    """Обработка одного JSON-RPC-сообщения; None — уведомление без ответа."""
    method, id_ = msg.get("method"), msg.get("id")
    if method is None:  # ответ сервера нам — игнорируем
        return None
    if id_ is None:  # уведомление
        return None

    if method == "initialize":
        client_ver = (msg.get("params") or {}).get("protocolVersion")
        return _reply(id_, {
            "protocolVersion": client_ver if client_ver in SUPPORTED_PROTOCOLS else PROTOCOL_FALLBACK,
            "capabilities": {"tools": {}},
            "serverInfo": SERVER_INFO,
        })
    if method == "ping":
        return _reply(id_, {})
    # клиенты (VS Code/Copilot) часто щупают эти методы — отвечаем мягко
    if method == "logging/setLevel":
        return _reply(id_, {})
    if method == "resources/list":
        return _reply(id_, {"resources": []})
    if method == "resources/templates/list":
        return _reply(id_, {"resourceTemplates": []})
    if method == "prompts/list":
        return _reply(id_, {"prompts": []})
    if method == "tools/list":
        return _reply(id_, {"tools": [
            {"name": t["name"], "description": t["description"], "inputSchema": t["inputSchema"]}
            for t in TOOLS
        ]})
    if method == "tools/call":
        params = msg.get("params") or {}
        name, args = params.get("name"), params.get("arguments") or {}
        tool = _BY_NAME.get(name)
        if tool is None:
            return _reply(id_, error={"code": -32602, "message": f"нет инструмента: {name}"})
        if not isinstance(args, dict):
            return _reply(id_, error={"code": -32602, "message": "arguments должен быть объектом"})
        verr = _validate_args(tool, args)
        if verr is not None:
            return _reply(id_, error={"code": -32602, "message": verr})
        try:
            res = tool["fn"](args)
            text = json.dumps(res, ensure_ascii=False, indent=1)
            return _reply(id_, {"content": [{"type": "text", "text": text}],
                                "isError": not res.get("ok", False)})
        except Exception as e:  # noqa: BLE001 — агенту нужен диагноз, а не трейсбек
            return _reply(id_, {"content": [{"type": "text",
                                             "text": json.dumps({"ok": False, "error": repr(e)},
                                                                ensure_ascii=False)}],
                                "isError": True})

    return _reply(id_, error={"code": -32601, "message": f"неизвестный метод: {method}"})


def main():
    for line in sys.stdin:
        line = line.strip()
        if not line:
            continue
        try:
            msg = json.loads(line)
        except json.JSONDecodeError as e:
            print(json.dumps(_reply(None, error={"code": -32700, "message": f"parse error: {e}"})))
            sys.stdout.flush()
            continue
        msgs = msg if isinstance(msg, list) else [msg]
        for m in msgs:
            out = _handle(m)
            if out is not None:
                print(json.dumps(out, ensure_ascii=False))
                sys.stdout.flush()


if __name__ == "__main__":
    main()
