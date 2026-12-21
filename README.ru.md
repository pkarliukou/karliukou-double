# karliukou-double

[![CI](https://github.com/pkarliukou/karliukou-double/actions/workflows/ci.yml/badge.svg)](https://github.com/pkarliukou/karliukou-double/actions/workflows/ci.yml)

> 🇬🇧 English version: [README.md](README.md) — основной файл репозитория.


**Воспроизведение суперкомпиляции двойной интерпретации + инструменты верифицированной кодогенерации (2026)**

> EN: Replication of *«Supercompilation of Double Interpretation. (How One Hour of
> the Machine's Time Can Be Turned to One Second)»* (Karliukou & Nemytykh, 2002),
> brought to engineering: a residual→C code generator, a byte-oracle verification
> harness with an energy column, an LLM-candidate acceptance loop (tier3), and an
> MCP server so coding agents can use it all. © Pavel Karliukou, 2026.
> Code: **Apache-2.0** · research docs: **CC BY 4.0** — see `LICENSE` / `NOTICE`.

## История (2 минуты)

Статья 2002 г. показала: суперкомпиляция двойной интерпретации превращает
**«час машинного времени в секунду»** (×3777 шагов абстрактной машины).
Этот стенд воспроизводит результат до цифры и доводит его до инженерии:
остатки SCP4 компилируются в C, сверяются байт-в-байт с эталоном, замеряются
в **кВт·ч на миллион трансформаций**, а кандидаты «прямого кода» (в т.ч. от LLM)
проходят строгую приёмку в петле generate → check → repair.

## Результаты (измерено на этом стенде)

| Показатель | Значение |
|---|---|
| Шаги: остаток vs двойная интерпретация | **×3777** (Т8 — сходится с публикацией 2002 г.) |
| Wall-clock: остаток vs двойная интерпретация | **×1063** (n=64) |
| Генератор `refal2c` (`.ref → C`) | детерминирован (SHA), байт-сверка **6/6** (n=16…2048) |
| Tier-3: LLM-кандидат прямого кода | **ACCEPTED ×4861** к базе (2 итерации; порог приёмки ×10) |
| Энергия слоя | 95 → 0.09 кВт·ч/млн трансформаций («час→секунда» по кВт·ч) |

> **Сноска к ×4861:** ускорение к базовому генератору (Refal-5, 83 мс на
> трансформацию), **не** к ручному C-коду; ручному C соответствуют ×100–500 —
> см. `BAKEOFF.md` (§1) и `REALISTIC_FIGURES.md`.

## Структура

- `bench/` — эталонная машина Тьюринга (`tm_interp.py`), C-прототипы (`resid_c/`),
  генератор `refal2c/` (`.ref → C`, см. его README), `tier3/` (петля приёмки
  LLM-кандидатов), `agent_tool.py` + `mcp_server.py` (инструменты LLM-агентов)
- `examples/` — входы `TMg<n>.xml` (задача «P → QQ»)
- `out/sc_time/` — золотые эталоны вывода `s2_*.xml`, замеры `bakeoff_2026.json`
- `result/TMDoublePQ/` — остатки SCP4 (`r_TMDoublePQ*.ref`)
- документы: `BAKEOFF.md` (сравнение с рынком + энергоколонка),
  `REALISTIC_FIGURES.md` (честные цифры), `SPEEDUP_3600.md` («час→секунда»),
  `VERIFICATION.ru.md` (протокол независимого подтверждения: Tier A ~5 мин,
  Tier B — полная пересборка тулчейна ~40 мин; EN-версия — `VERIFICATION.md`),
  `AGENTS.md` (инструменты агентов, Copilot/MCP),
  `RELATED_WORKS_2000_2005.md`
  (бизнес- и outreach-документы — в приватном репозитории, по запросу)
- расширенные доказательства: [`golden-tests`](https://github.com/pkarliukou/golden-tests)
  — фиксированные приёмочные протоколы за пределами `VERIFICATION.md`
  (XSLT 90/90, сьют Lox 265 скриптов ×3, DSL-генераторы, замеры ститчинга)

## Быстрый старт

```bash
python3 bench/refal2c/agent_tool.py status
python3 bench/refal2c/agent_tool.py generate \
    --ref result/TMDoublePQ/r_TMDoublePQ_2.ref --entry Gmst1 --style content --out /tmp/r2.c
python3 bench/refal2c/agent_tool.py build   --src /tmp/r2.c --out /tmp/r2
python3 bench/refal2c/agent_tool.py verify  --bin /tmp/r2          # СУДЬЯ: байт-сверка 6/6
python3 bench/refal2c/agent_tool.py bench   --bin /tmp/r2 --sizes 16,32,64,256
python3 bench/refal2c/mcp_selftest.py                              # MCP-сеанс «как у Copilot»: 26/26
python3 bench/refal2c/tier3.py submit --src bench/refal2c/tier3/candidates/cand_v2.c --note demo
```

Для LLM-агентов (GitHub Copilot, Cursor, Claude Code): сервер уже описан в
`.mcp.json` — инструкции в `AGENTS.md`.

## Атрибуция

Исходная работа: **Karliukou, Nemytykh (2002)**, «Supercompilation of Double
Interpretation. (How One Hour of the Machine's Time Can Be Turned to One Second)».
Примеры машин и стили XSLT — из архива авторов. Дистрибутив SCP4, библиотеки
Refal5 и прочие исходные материалы — в репозитории `karliukou-legacy-archive`
и остаются под правами их правообладателей. Стенд, инструменты и документы
2026 г. — © П.Н. Корлюков.

## Лицензия

Двухслойная лицензия (полный текст Apache — в `LICENSE`, границы областей —
в `LICENSE-POLICY.md`, атрибуция — в `NOTICE`):

- **Код стенда** (`bench/`, `.mcp.json`, скрипты, `.ref`-генератор) —
  **Apache License 2.0**: свободное использование, изменение и
  распространение, включая коммерческое, при сохранении уведомлений;
  включает патентную грантность.
- **Исследовательские документы** (`README.md`, `BAKEOFF.md`,
  `REALISTIC_FIGURES.md`, `SPEEDUP_3600.md`, `AGENTS.md`,
  `RELATED_WORKS_2000_2005.md`) — **CC BY 4.0**
  (<https://creativecommons.org/licenses/by/4.0/>): свободное
  использование при указании авторства.
- **Легаси-материалы** (дистрибутив SCP4, библиотеки Рефал-5,
  демо-исходники 2001 г., остатки `r_*.ref`, таблицы статьи 2002 г.) —
  под правами их правообладателей и **не покрываются** лицензиями выше
  (см. область C в `LICENSE-POLICY.md` и `NOTICE`).

Коммерческая поддержка, пилоты и эксклюзивные соглашения — по отдельному
договору: через GitHub Issues данного репозитория.
