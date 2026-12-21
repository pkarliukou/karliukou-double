# VERIFICATION — independent confirmation of the replication

> 🇷🇺 Русская версия: [VERIFICATION.ru.md](VERIFICATION.ru.md)

**Independent verification protocol.** Two tiers: **Tier A** (~5 min, no
legacy toolchain — byte-oracle checks against the 2001 references and the
2026 golden set) and **Tier B** (~40 min, full rebuild of the original
SCP4/Refal-5 toolchain from botik.ru and a from-scratch rerun of the 2001
experiments). Everything needed is public; no contact with the author is
required. Report template in §5.

This document is a protocol for **a second person on a second machine**.
All components are public: two GitHub repositories and distributions from
botik.ru. You do not need to correspond with the author. It corresponds to
item P1-7 of the stand's development plan.

> Note: judge scripts (`verify.sh`, `collect_stats.py`, `fam/matrix.py`)
> print their verdicts in Russian; expected strings are quoted verbatim
> below. All commands and file contents are language-neutral.

## 1. What is claimed

| # | Claim | Checked by |
|---|---|---|
| C1 | Table 8 of the 2002 paper reproduced to the digit: TMDoublePQ **1,960,475 / 519 / 3777.4**, all 10 step counts and all 5 Kstep values | Tier A + B |
| C2 | SCP4 residuals (first and second pass) are byte-identical to the 2001 references | Tier A + B |
| C3 | The residual growth formula **2·n² + 7** is exact for all sizes n = 2…2048 | Tier A |
| C4 | The 2026 stand (the `refal2c` generator, the 1000-pair golden set, the agent pipeline) is deterministic and reproducible | Tier A |
| C5 | The full original pipeline (5 families × 2 SCP4 passes) reruns on the 2000/2023 toolchain and yields the same numbers | **Tier B** |

## 2. Tier A — quick check (~5 minutes)

Requires: `python3` (stdlib), `gcc`, `git`. The SCP4/Refal-5 toolchain is
**not** required.

```sh
git clone https://github.com/pkarliukou/karliukou-double.git
git clone https://github.com/pkarliukou/karliukou-legacy-archive.git
cd karliukou-double

python3 bench/refal2c/mcp_selftest.py        # expected: 26/26 PASS
sh verify.sh                                 # expected: VERIFY OK
python3 bench/fam/matrix.py | tail -1        # expected: ИТОГ: ВСЁ СОШЛОСЬ ("TOTAL: EVERYTHING MATCHES")
python3 bench/pipeline.py --all | tail -1    # expected: ACCEPTED (12/12)

# golden set of 1000 pairs:
python3 bench/refal2c/refal2c.py result/TMDoublePQ/r_TMDoublePQ_2.ref \
    --entry Gmst1 --style content > /tmp/gen_r2.c
gcc -O2 -o /tmp/gen_r2 /tmp/gen_r2.c -lpthread
python3 bench/golden.py check --binary /tmp/gen_r2 \
    --manifest golden/manifest.jsonl         # expected: 1000 checked, 0 mismatches
```

The `karliukou-legacy-archive` clone **must sit next to** the stand:
`collect_stats.py` looks for `reference_2001` in the sibling directory.

**What Tier A proves:** all published artifacts are internally consistent
and byte-exact against the 2001 references and the golden set.
**What it does NOT prove:** rebuilding SCP4 itself from sources (that is
Tier B).

The same suite runs in CI on every push (badge in the README header).

## 3. Tier B — full replication (~40 minutes)

Validated end-to-end [date: 2026-12-18] on a clean machine: from downloading
the distributions to `VERIFY OK`. Requires: Linux x86_64, `gcc`, `make`,
`python3`, `git`, `unzip`, network access.

### 3.1 Toolchain (original distributions, publicly available)

| Component | URL | Version |
|---|---|---|
| Refal-5 (sources) | `http://www.botik.ru/pub/local/scp/refal5/ref5_231220.zip` | 20.12.2023 |
| SCP4 (sources) | `http://www.botik.ru/pub/local/scp/refal5/scp4_000925.zip` | 25.09.2000 |

### 3.2 Building Refal-5

```sh
unzip ref5_231220.zip && cd ref5_231220
cp makefile.lin makefile
# Port fix #3: gcc ≥ 14 turned the old type errors fatal:
make -j4 CC="gcc -Wno-implicit-function-declaration -Wno-implicit-int \
  -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-return-mismatch"
# Check: ./refgo with no arguments prints help
```

### 3.3 Building SCP4

```sh
unzip scp4_000925.zip -d scp4 && cd scp4
# Port fix #1 (SPEEDUP §2): CRLF → LF, otherwise refc 2023 rejects \r
grep -rlI $'\r' . | xargs -r sed -i 's/\r$//'

export PATH=../ref5/ref5_231220:$PATH     # refgo/refc from 3.2
refc install && refgo install linux        # generates wrappers and main_scp.ref
refc key && refc main_scp                 # dispatcher core

# Port fix #4 (found during this independent build): in the 2000 sources
# $EXTRN declarations contradict the file's own definitions — refc 2023
# rejects them (error 201), refc 2000 tolerated it. Remove 3 redundant
# lines (semantics unchanged: the functions are defined in the same file):
sed -i 's/^\$EXTRN Xxin, OutDir, InpDir;/$EXTRN OutDir, InpDir;/'        inref4.ref
sed -i 's/^\$EXTRN InrForm, NewFun, SaveExec;/$EXTRN InrForm, SaveExec;/' inref4.ref
sed -i 's/^\$EXTRN Drive, Scp4, Mu-Comp1;/$EXTRN Drive, Mu-Comp1;/'       scp4.ref

# Compile the components (per the link specs in main_scp.ref):
for m in inref4 difful4 diskout4 inform key warning \
         mst redund cgr54 scp4 access analyse basic comparet \
         drive final global reflib trace warning; do
  refc $m || echo "FAIL $m"
done
# tolower.ref does NOT compile (parser error) and is NOT needed: it appears
# in none of the Scp/Mst/Inref/Redund/Cgr54 specs.
```

### 3.4 Building the stand (merged layout: stand + archive)

```sh
git clone https://github.com/pkarliukou/karliukou-double.git
git clone https://github.com/pkarliukou/karliukou-legacy-archive.git
cd karliukou-double
# uncle's scripts and interpreters — from the archive (they live there
# after the repositories were split):
cp ../karliukou-legacy-archive/vt_scp.sh ../karliukou-legacy-archive/vt_16.sh \
   ../karliukou-legacy-archive/vt_scp_all.sh ../karliukou-legacy-archive/vt_16_all.sh .
cp -r ../karliukou-legacy-archive/inr .

# Port fix #2 (SPEEDUP §2): -l32 → -l64 for 64-bit refgo
sed -i 's/ -l32$/ -l64/' vt_scp.sh

# Build the demo interpreters (analog of refcall.bat, which is Windows-only):
for m in DtdRef5 XmlRef5 XsltRef5; do refc inr/$m; done
```

`examples/` (XSLT styles, DTDs, tapes) and `result/` (reference outputs) are
already part of `karliukou-double`; `reference_2001` is found automatically
as the sibling repository.

### 3.5 Run and judges

```sh
export PATH=~/path/to/ref5_231220:~/path/to/scp4:$PATH
sh vt_scp_all.sh        # 5 families × 2 SCP4 passes; ~2 minutes
sh vt_16_all.sh         # control runs n=16; ~3 seconds
python3 collect_stats.py | tail -3    # expected: ИТОГ: ВСЁ СОВПАДАЕТ ("TOTAL: ALL MATCH")
sh verify.sh                           # expected: VERIFY OK
```

### 3.6 Expected results (reference)

| Check | Expectation |
|---|---|
| `vt_scp_all.sh` | exit 0, `done TMNDoublePQ`, 25 stage marks |
| `collect_stats.py` — Table 8 | TM `1960210/3195/613.5`, TMPQ `48789/40/1219.7`, **TMDoublePQ `1960475/519/3777.4`**, TMNPQ `49512/58/853.7`, TMNDoublePQ `1988750/1018/1953.6` |
| `collect_stats.py` — total | `ИТОГ: ВСЁ СОВПАДАЕТ` |
| `verify.sh` | `VERIFY OK` (exit 0): 2001 references + Table 8 + 2n²+7 |

**Expected "noise" in `git status`:** `.txt` logs (timings differ machine to
machine) and `* This file was created at …` lines inside `.ref` residuals.
This is normal — the judge `collect_stats.py` compares **step counts and
output bytes**, not timings. Steps must match exactly.

### 3.7 Summary of port fixes (all documented; none change the steps)

| # | What | Where |
|---|---|---|
| 1 | CRLF → LF in the SCP4 sources | SPEEDUP_3600 §2 |
| 2 | `-l32` → `-l64` in `vt_scp.sh` | SPEEDUP_3600 §2 |
| 3 | `CC` flags for gcc ≥ 14 when building Refal-5 | this file, §3.2 |
| 4 | Three redundant `$EXTRN` lines in `inref4.ref`/`scp4.ref` | this file, §3.3 |

Fixes 3–4 are consequences of the distribution's age (2000) meeting a fresh
compiler (2023); both belong to the **toolchain build** stage and do not
affect supercompilation results (no Refal steps are involved in them).

## 4. Boundaries of the claims (honest)

- **Wall-clock** (×1063 etc.) is a property of specific hardware; what
  reproduces is the order of magnitude, not the digit. Planning numbers:
  `REALISTIC_FIGURES.md`.
- **Energy (kWh)** is a model estimate (25 W/core); actual measurement
  follows `bench/rapl/PROTOCOL.md` on a machine with RAPL.
- **Tier A without Tier B** does not prove toolchain authenticity — only
  artifact consistency. Claim C5 requires Tier B.
- The `r_*.ref` residuals are area C of the license (rights of their
  holders); verifying their byte-exactness does not touch those rights.

## 5. Independent verifier's report

Open a GitHub Issue in `pkarliukou/karliukou-double` with the title
`Independent verification: <name/handle>, <YYYY-MM-DD>` and the body:

```markdown
## Tier
- [ ] Tier A  - [ ] Tier B

## Machine
OS / arch / CPU / RAM:

## Results
| Check | Expected | Actual |
|---|---|---|
| mcp_selftest | 26/26 | |
| verify.sh (A) | VERIFY OK | |
| fam/matrix | ИТОГ: ВСЁ СОШЛОСЬ | |
| golden 1000 | 0 mismatches | |
| pipeline | 12/12 | |
| collect_stats (B) | ИТОГ: ВСЁ СОВПАДАЕТ | |
| Table 8 TMDoublePQ (B) | 1960475/519/3777.4 | |

## Deviations (if any)
Port fix #___: <description>

## Verdict
- [ ] Confirmed  - [ ] Discrepancies found (attach logs)
```

Confirmed reports are added to the list below (with the author's consent).

## 6. Confirmation log

| Date | Who | Tier | Machine | Verdict |
|---|---|---|---|---|
| 2026-12-18 | stand operation (protocol preparation) | A + B | Linux x86_64, 2 vCPU | confirmed (reference run of the protocol) |
