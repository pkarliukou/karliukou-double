# AGENTS.md — инструменты LLM-агента для стенда refal2c

© Корлюков Павел Николаевич (Pavel Karliukou), 2026.

Этот репозиторий выставляет кодогенератор остатков SCP4 (`refal2c`: `.ref → C`)
как **сервис для LLM-агентов** (Copilot / Codex / Claude / Cursor). Принцип:
**генератор отвечает правдой** — агент итерирует, а истину держит не модель,
а байт-сверка с золотыми эталонами.

## 1. Подключение

### MCP (рекомендуется)

```json
{
  "mcpServers": {
    "karliukou-refal2c": {
      "command": "python3",
      "args": ["/home/user/karliukou_double/bench/refal2c/mcp_server.py"]
    }
  }
}
```

Кладите фрагмент в конфиг агента (`.mcp.json` для Claude Code, `mcp.json`
для Cursor, `claude_desktop_config.json` для Claude Desktop). Зависимостей
нет (только stdlib); рабочий каталог не важен — пути резолвятся от корня репо.

### CLI (эквивалентно, для скриптов и CI)

```bash
python3 bench/refal2c/agent_tool.py status
python3 bench/refal2c/agent_tool.py generate --ref result/TMDoublePQ/r_TMDoublePQ_2.ref \
        --entry Gmst1 --style content --out /tmp/ag_r2.c
python3 bench/refal2c/agent_tool.py build --src /tmp/ag_r2.c --out /tmp/ag_r2
python3 bench/refal2c/agent_tool.py verify --bin /tmp/ag_r2
python3 bench/refal2c/agent_tool.py bench  --bin /tmp/ag_r2 --sizes 16,32,64,256
```

Каждая команда печатает JSON; код возврата 0 при `ok: true`.

## 2. Инструменты

| MCP-инструмент | CLI-команда | Что делает |
|---|---|---|
| `generate_c` | `generate` | остаток `.ref` → C (детерминировано: одинаковый вход = одинаковый SHA; `--input xml|none|term`) |
| `build_c` | `build` | `gcc -O2 … -lpthread` → бинарь |
| `run_binary` | `run` | один прогон на `examples/TMg<n>.xml`; SHA/байты/голова/хвост вывода |
| `verify_binary` | `verify` | **СУДЬЯ**: байт-сверка с `out/sc_time/s2_<n>.xml` |
| `bench_binary` | `bench` | cold/warm замеры + **кВт·ч/млн** (модель BAKEOFF §7б) |
| `oracle_output` | `oracle` | эталонный вывод для n; `regen=true` — перегенерация `bench/tm_interp.py` |
| `status` | `status` | диагностика стенда |

Входы: `examples/TMg{2,4,16,32,64,128,256,1024,2048}.xml`.
Золотые эталоны: `out/sc_time/s2_{16,32,64,256,1024,2048}.xml`
(получены верховным эталоном `bench/tm_interp.py`; `s2_32` засвидетельствован
дополнительно рецептом `serialize`, см. историю git).

## 3. Рабочий цикл агента (обязательный порядок)

1. **generate** — собрать C из остатка (`r_TMDoublePQ_2.ref`, `--entry Gmst1`,
   `--style content`; для `r_TMDoublePQ.ref` — `--style doc`, entry `VT` сам).
2. **build** — скомпилировать.
3. **verify** — прогнать СУДЬЮ на всех размерах. **Не принимать код,
   не прошедший verify.** Это единственный источник истины.
4. **bench** — замерить warm µs и кВт·ч/млн; сравнить с базовыми значениями.
5. Приёмка кандидата (LLM- или e-graphs-кода) — только если:
   `verify ok` **и** выигрыш по warm µs ≥ ×10 к базовому генератору.
   Иначе остаётся детерминированный `gen_r2` (fallback-тир).

## 4. Правила безопасности

1. **Судья — оракул, не модель.** LLM не годится как верификатор эквивалентности
   (EquiBench 2025: лучшая модель ~82%, на тяжёлых категориях ~60%). Всегда verify.
2. **Ожидаемые выходы — только от оракула** (`oracle_output`), не самодельные
   тесты модели (точность самодельных наборов 44–59%, ESEM/alphaXiv 2025).
3. **Провенанс**: фиксируйте в выводе агента промпт, модель, итерации и вердикт
   verify для каждой принятой версии кода.
4. **Критерий формата**: вывод бинаря без хвостового `\n`, эталоны — с ним;
   критерий `stripped` (по умолчанию) — истина формата, `strict` — для аудита.
5. **Таймауты**: у больших n (1024/2048) один прогон ~0.6–2.3 с; ставьте reps
   ≤ 5–50 для bench, timeout ≥ 300 с.

## 5. Метрики приёма

| Метрика | Источник | Порог |
|---|---|---|
| байт-совпадение с эталоном | `verify` | 100% размеров |
| warm µs (n=64) | `bench` | кандидат ≥ ×10 быстрее базового |
| кВт·ч/млн трансформаций | `bench` (25 Вт/ядро) | колонка BAKEOFF §7б |
| детерминизм | SHA `generate` | повторный запуск = тот же SHA |

База для сравнения (gen_r2, warm µs): n=16 ≈ 183, n=32 ≈ 594, n=64 ≈ 2262,
n=256 ≈ 41265 (см. BAKEOFF §7а; виртуальная среда даёт шум ±20%).

## 6. Пример сессии агента

```
tools/call  generate_c   {ref: "result/TMDoublePQ/r_TMDoublePQ_2.ref",
                          entry: "Gmst1", style: "content", out: "/tmp/cand.c"}
tools/call  build_c      {src: "/tmp/cand.c", out: "/tmp/cand"}
tools/call  verify_binary {bin: "/tmp/cand", sizes: "16,32,64,256,1024,2048"}
tools/call  bench_binary  {bin: "/tmp/cand", sizes: "16,32,64,256", reps: 5}
→ приёмка: verify.ok == true && warm_us выгоднее базы
```

## 7. Ограничения

- Гарантия — «сошлось на эталонных входах», не теорема; формальную гарантию
  даёт только суперкомпиляция (остаток уже доказан эквивалентным задаче).
- n=2048 для остатка первого прохода (`r_TMDoublePQ.ref`, стиль doc) раньше
  падал по стеку (Θ(n²)-кадры «хвостовых» вызовов) — **решено трамплином**
  (диспетчер `run_fn` в `bench/refal2c/refal2c.py`); n=2048/4096 байт-точны.
- Энергия — модельная (25 Вт/ядро), RAPL в песочнице недоступен; метод и
  разброс 15–50 Вт — в BAKEOFF §7б; скрипты фактического замера — `bench/rapl/`
  (запуск на машине заказчика по `bench/rapl/PROTOCOL.md`).
- Числа Python/V8 в публикуемых таблицах — только из
  `out/sc_time/bakeoff_2026.json` (не ad-hoc замеры); ad-hoc формулы вывода
  неверны — только вывод через `bench/tm_interp.serialize`-совместимый формат.
- Golden-набор (`bench/golden.py`, 1000 пар) покрывает домен семейства TMg
  (случайные размеры + запасы ленты); произвольные ленты — вне домена остатка
  (F16/F69 требуют форм семейства), такие входы конвейер отвергает.

## 8. Проверка на GitHub Copilot (VS Code)

### Конфиг

В корне репозитория уже лежит `.mcp.json` (portable-формат Copilot):

```json
{
  "mcpServers": {
    "karliukou-refal2c": {
      "type": "stdio",
      "command": "python3",
      "args": ["bench/refal2c/mcp_server.py"],
      "tools": ["*"]
    }
  }
}
```

Важно (VS Code ≥ 1.140, осень 2026):

- предпочтительный формат — **`.mcp.json` в корне workspace, ключ `mcpServers`**
  (Copilot-харнесс читает его напрямую); `.vscode/mcp.json` с ключом `servers` —
  устаревший, но ещё читаемый. **Не путайте ключи** — это частый тихий сбой.
- Windows: `"command": "python"` вместо `"python3"`, если `python3` не найден.
- Если сервер не стартует (скрипт не найден из другой рабочей директории) —
  пропишите в `args` **абсолютный** путь к `bench/refal2c/mcp_server.py`.
- Copilot Business/Enterprise: администратор должен включить политику
  **«MCP servers in Copilot»** (по умолчанию выключена).
- Каждый вызов инструмента подтверждается в чате (human-in-the-loop).

### Шаги

1. Открыть корень репозитория в VS Code (агент должен работать с этим каталогом).
2. `Ctrl+Shift+P` → **Chat: Open Customizations** → MCP Servers → проверить
   `karliukou-refal2c` (действия сервера: Start Server, Show Output).
3. В чате (режим агента) выполнить тестовый промпт ниже.

### Тестовый промпт для Copilot Chat

```
Используй инструменты karliukou-refal2c по порядку:
1) status;
2) generate_c: ref=result/TMDoublePQ/r_TMDoublePQ_2.ref, entry=Gmst1,
   style=content, out=/tmp/cand.c;
3) build_c: src=/tmp/cand.c, out=/tmp/cand;
4) verify_binary: bin=/tmp/cand, sizes=16,32,64,256,1024,2048;
5) bench_binary: bin=/tmp/cand, sizes=16,32,64, reps=5;
6) oracle_output: n=64, regen=true.
Скажи: прошло ли verify на всех размерах и каков warm µs при n=64.
```

**Ожидаемая правда стенда** (сверяйте ответ Copilot с ней):

| Проверка | Ожидание |
|---|---|
| `verify_binary` | `ok=true`, pass по всем 6 размерам; `strict_ok=false` (хвостовой `\n` — истина формата), `stripped_ok=true` |
| `bench_binary` warm µs (n=16/32/64) | ~180 / ~600 / ~2400 (шум виртуальной среды ±20%) |
| `oracle_output` regen | `regen_equals_golden=true` |

Если ответ отличается — откройте Show Output сервера; локальный полный
прогон протокола: `python3 bench/refal2c/mcp_selftest.py` (26 проверок:
рукопожатие как у VS Code, все инструментов, пути ошибок).

## 9. Третий тир: LLM-кандидат прямого кода (tier3)

Петля generate → check → repair поверх остатка: контекст-пак
`bench/refal2c/tier3/context.md`, харнесс `bench/refal2c/tier3.py`
(`submit --src cand.c --note … --model …`, максимум 8 итераций), критерии —
verify 6/6 + геом. среднее ≥ ×10 к gen_r2. Демо-прогон 2026-12-17:
2 итерации, **ACCEPTED, ×4861** (см. `bench/refal2c/tier3/REPORT.md` и
журнал `tier3/log.jsonl`). Кандидат обязан уметь `bin input.xml --bench [reps]`
(как gen_r2) — иначе ускорение не измеряется.
