# VERIFICATION — независимое подтверждение воспроизведения

> 🇬🇧 English version: [VERIFICATION.md](VERIFICATION.md) — основной файл протокола.


> EN: **Independent verification protocol.** Two tiers: **Tier A** (~5 min, no
> legacy toolchain — byte-oracle checks against the 2001 references and the
> 2026 golden set) and **Tier B** (~40 min, full rebuild of the original
> SCP4/Refal-5 toolchain from botik.ru and a from-scratch rerun of the 2001
> experiments). Everything needed is public; no contact with the author is
> required. Report template in §5.

Этот документ — протокол для **второго человека на второй машине**. Все
компоненты публичны: два репозитория GitHub и дистрибутивы с botik.ru.
С автором переписываться не нужно. Соответствует P1-п.7 плана развития стенда.

## 1. Что утверждается (claims)

| # | Утверждение | Проверяется |
|---|---|---|
| C1 | Таблица 8 статьи 2002 воспроизведена до цифры: TMDoublePQ **1 960 475 / 519 / 3777.4**, все 10 чисел шагов и все 5 Kstep | Tier A + B |
| C2 | Остатки SCP4 (первый и второй проход) байт-в-байт совпадают с эталоном 2001 г. | Tier A + B |
| C3 | Формула роста остатка **2·n² + 7** точна на всех размерах n = 2…2048 | Tier A |
| C4 | Стенд 2026 (генератор `refal2c`, golden 1000 пар, конвейер агента) детерминирован и воспроизводим | Tier A |
| C5 | Полный конвейер дяди (5 семейств × 2 прохода SCP4) пере-запускается на оригинальном тулчейне 2000/2023 гг. и даёт те же числа | **Tier B** |

## 2. Tier A — быстрая проверка (~5 минут)

Требуется: `python3` (stdlib), `gcc`, `git`. Тулчейн SCP4/Refal-5 **не нужен**.

```sh
git clone https://github.com/pkarliukou/karliukou-double.git
git clone https://github.com/pkarliukou/karliukou-legacy-archive.git
cd karliukou-double

python3 bench/refal2c/mcp_selftest.py        # ожидается: 26/26 PASS
sh verify.sh                                 # ожидается: VERIFY OK
python3 bench/fam/matrix.py | tail -1        # ожидается: ИТОГ: ВСЁ СОШЛОСЬ
python3 bench/pipeline.py --all | tail -1    # ожидается: ACCEPTED (12/12)

# golden-набор 1000 пар:
python3 bench/refal2c/refal2c.py result/TMDoublePQ/r_TMDoublePQ_2.ref \
    --entry Gmst1 --style content > /tmp/gen_r2.c
gcc -O2 -o /tmp/gen_r2 /tmp/gen_r2.c -lpthread
python3 bench/golden.py check --binary /tmp/gen_r2 \
    --manifest golden/manifest.jsonl         # ожидается: проверено 1000, расхождений 0
```

Клон `karliukou-legacy-archive` **обязателен** рядом: `collect_stats.py`
ищет `reference_2001` в соседнем каталоге.

**Что доказывает Tier A:** все опубликованные артефакты внутренне
непротиворечивы и байт-точны относительно эталонов 2001 г. и golden-набора.
**Что НЕ доказывает:** пересборку самого SCP4 из исходников (это Tier B).

Тот же набор гоняется в CI на каждый push (бейдж в шапке README).

## 3. Tier B — полное воспроизведение (~40 минут)

Проверено end-to-end [дата: 2026-12-18] на чистой машине: от скачивания
дистрибутивов до `VERIFY OK`. Требуется: Linux x86_64, `gcc`, `make`,
`python3`, `git`, `unzip`, сеть.

### 3.1 Тулчейн (оригинальные дистрибутивы, доступны)

| Компонент | URL | Версия |
|---|---|---|
| Refal-5 (исходники) | `http://www.botik.ru/pub/local/scp/refal5/ref5_231220.zip` | 20.12.2023 |
| SCP4 (исходники) | `http://www.botik.ru/pub/local/scp/refal5/scp4_000925.zip` | 25.09.2000 |

### 3.2 Сборка Refal-5

```sh
unzip ref5_231220.zip && cd ref5_231220
cp makefile.lin makefile
# Порт-фикс №3: gcc ≥ 14 сделал старые ошибки типов fatal:
make -j4 CC="gcc -Wno-implicit-function-declaration -Wno-implicit-int \
  -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-return-mismatch"
# Проверка: ./refgo без аргументов печатает справку
```

### 3.3 Сборка SCP4

```sh
unzip scp4_000925.zip -d scp4 && cd scp4
# Порт-фикс №1 (SPEEDUP §2): CRLF → LF, иначе refc 2023 отвергает \r
grep -rlI $'\r' . | xargs -r sed -i 's/\r$//'

export PATH=../ref5/ref5_231220:$PATH     # refgo/refc из 3.2
refc install && refgo install linux        # генерирует обёртки и main_scp.ref
refc key && refc main_scp                 # ядро диспетчера

# Порт-фикс №4 (обнаружен при независимой сборке): в источниках 2000 г.
# $EXTRN-декларации противоречат собственным определениям — refc 2023
# отклоняет (error 201), refc 2000 прощал. Убираем 3 избыточные строки
# (семантика не меняется: функции определены в том же файле):
sed -i 's/^\$EXTRN Xxin, OutDir, InpDir;/$EXTRN OutDir, InpDir;/'        inref4.ref
sed -i 's/^\$EXTRN InrForm, NewFun, SaveExec;/$EXTRN InrForm, SaveExec;/' inref4.ref
sed -i 's/^\$EXTRN Drive, Scp4, Mu-Comp1;/$EXTRN Drive, Mu-Comp1;/'       scp4.ref

# Компиляция компонентов (по линковочным спекам main_scp.ref):
for m in inref4 difful4 diskout4 inform key warning \
         mst redund cgr54 scp4 access analyse basic comparet \
         drive final global reflib trace warning; do
  refc $m || echo "FAIL $m"
done
# tolower.ref НЕ компилируется (парсер-ошибка) и НЕ нужен: его нет
# ни в одной спеке Scp/Mst/Inref/Redund/Cgr54.
```

### 3.4 Сборка стенда (merged-layout: стенд + архив)

```sh
git clone https://github.com/pkarliukou/karliukou-double.git
git clone https://github.com/pkarliukou/karliukou-legacy-archive.git
cd karliukou-double
# скрипты дяди и интерпретаторы — из архива (лежат там после разделения репо):
cp ../karliukou-legacy-archive/vt_scp.sh ../karliukou-legacy-archive/vt_16.sh \
   ../karliukou-legacy-archive/vt_scp_all.sh ../karliukou-legacy-archive/vt_16_all.sh .
cp -r ../karliukou-legacy-archive/inr .

# Порт-фикс №2 (SPEEDUP §2): -l32 → -l64 для 64-битного refgo
sed -i 's/ -l32$/ -l64/' vt_scp.sh

# Компиляция демо-интерпретаторов (аналог refcall.bat, который Windows-only):
for m in DtdRef5 XmlRef5 XsltRef5; do refc inr/$m; done
```

`examples/` (стили XSLT, DTD, ленты) и `result/` (эталонные результаты) уже
входят в `karliukou-double`; `reference_2001` находится автоматически как
соседний репозиторий.

### 3.5 Прогон и судьи

```sh
export PATH=~/path/to/ref5_231220:~/path/to/scp4:$PATH
sh vt_scp_all.sh        # 5 семейств × 2 прохода SCP4; ~2 минуты
sh vt_16_all.sh         # контрольные прогоны n=16; ~3 секунды
python3 collect_stats.py | tail -3    # ожидается: ИТОГ: ВСЁ СОВПАДАЕТ
sh verify.sh                           # ожидается: VERIFY OK
```

### 3.6 Ожидаемые результаты (эталон)

| Проверка | Ожидание |
|---|---|
| `vt_scp_all.sh` | exit 0, «done TMNDoublePQ», 25 отметок стадий |
| `collect_stats.py` — Таблица 8 | TM `1960210/3195/613.5`, TMPQ `48789/40/1219.7`, **TMDoublePQ `1960475/519/3777.4`**, TMNPQ `49512/58/853.7`, TMNDoublePQ `1988750/1018/1953.6` |
| `collect_stats.py` — итог | `ИТОГ: ВСЁ СОВПАДАЕТ` |
| `verify.sh` | `VERIFY OK` (exit 0): эталон 2001 + Т8 + 2n²+7 |

**Ожидаемый «шум» в `git status`:** `.txt`-журналы (тайминги отличаются от
машины к машине) и строки `* This file was created at …` в остатках `.ref`.
Это нормально — судья `collect_stats.py` сравнивает **шаги и байты выходов**,
а не тайминги. Шаги обязаны совпасть точно.

### 3.7 Сводка портов (все документированы, ни один не меняет шаги)

| № | Что | Где |
|---|---|---|
| 1 | CRLF → LF в исходниках SCP4 | SPEEDUP_3600 §2 |
| 2 | `-l32` → `-l64` в `vt_scp.sh` | SPEEDUP_3600 §2 |
| 3 | Флаги `CC` для gcc ≥ 14 при сборке Refal-5 | этот файл, §3.2 |
| 4 | Три избыточные `$EXTRN`-строки в `inref4.ref`/`scp4.ref` | этот файл, §3.3 |

Порты 3–4 — следствие возраста дистрибутива (2000 г.) и свежего компилятора
(2023 г.); оба относятся к стадии **сборки тулчейна**, к результатам
суперкомпиляции не относятся (шаги Рефала в них не участвуют).

## 4. Границы утверждений (честно)

- **Wall-clock** (×1063 и др.) — свойство конкретного железа; воспроизводится
  порядок величин, не цифра. Плановые числа — `REALISTIC_FIGURES.md`.
- **Энергия (кВт·ч)** — модельная оценка (25 Вт/ядро); фактический замер —
  протокол `bench/rapl/PROTOCOL.md` на машине с RAPL.
- **Tier A без Tier B** не доказывает подлинность тулчейна — только
  согласованность артефактов. Утверждение C5 требует Tier B.
- Остатки `r_*.ref` — область C лицензии (права правообладателей);
  верификация их байт-точности правами не затрагивается.

## 5. Отчёт независимого верификатора

Откройте GitHub Issue в `pkarliukou/karliukou-double` с заголовком
`Independent verification: <имя/ник>, <YYYY-MM-DD>` и телом:

```markdown
## Уровень
- [ ] Tier A  - [ ] Tier B

## Машина
ОС / архитектура / CPU / RAM:

## Результаты
| Проверка | Ожидание | Факт |
|---|---|---|
| mcp_selftest | 26/26 | |
| verify.sh (A) | VERIFY OK | |
| fam/matrix | ВСЁ СОШЛОСЬ | |
| golden 1000 | 0 расхождений | |
| pipeline | 12/12 | |
| collect_stats (B) | ВСЁ СОВПАДАЕТ | |
| Т8 TMDoublePQ (B) | 1960475/519/3777.4 | |

## Отклонения (если были)
Порт-фикс №___: <описание>

## Вердикт
- [ ] Подтверждено  - [ ] Есть расхождения (приложить журналы)
```

Подтверждённые отчёты добавляются в список ниже (по согласованию автора).

## 6. Журнал подтверждений

| Дата | Кто | Уровень | Машина | Вердикт |
|---|---|---|---|---|
| 2026-12-18 | стенс-операция (подготовка протокола) | A + B | Linux x86_64, 2 vCPU | подтверждено (эталон протокола) |
