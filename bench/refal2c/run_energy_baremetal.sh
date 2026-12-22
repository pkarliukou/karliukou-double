#!/bin/sh
# run_energy_baremetal.sh — точные RAPL-замеры энергии (U2) одной командой.
#
# Требования: bare metal (не VM), читаемый /sys/class/powercap/intel-rapl:0.
# На VM скрипт ГРОМКО ОТКАЗЫВАЕТСЯ (exit 2) — никаких модельных цифр под
# видом замеров. Переопределения: REPS=5, SIZES="16 64 256 1024",
# OUT=out/energy/energy_rapl.json
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$REPO"
REPS="${REPS:-5}"
SIZES="${SIZES:-16 64 256 1024}"
OUT="${OUT:-out/energy/energy_rapl.json}"

RAPL=/sys/class/powercap/intel-rapl:0/energy_uj
if [ ! -r "$RAPL" ]; then
  echo "run_energy_baremetal: RAPL недоступен ($RAPL не читается)." >&2
  echo "Вы в VM? powercap в гостя не пробрасывается (проверено: KVM, без sudo MSR закрыт)." >&2
  echo "Запустите этот скрипт на bare metal x86 с доступом к RAPL — цифры будут настоящие." >&2
  echo "Для модельной оценки в VM используйте energy_bench.py напрямую (mode=model)." >&2
  exit 2
fi

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT INT TERM

# gen_r2/gen_r1: C — из репозитория если есть, иначе регенерация (E3-путь)
gen_c() {  # $1=ref $2=extra-args $3=out.c
  if [ ! -f "$3" ]; then
    python3 bench/refal2c/refal2c.py "$1" $2 > "$3"
  fi
}
SRC2=bench/refal2c/gen_r2.c; [ -f "$SRC2" ] || { SRC2="$WORK/gen_r2.c"; gen_c result/TMDoublePQ/r_TMDoublePQ_2.ref "--entry Gmst1 --style content" "$SRC2"; }
SRC1=bench/refal2c/gen_r1.c; [ -f "$SRC1" ] || { SRC1="$WORK/gen_r1.c"; gen_c result/TMDoublePQ/r_TMDoublePQ.ref "--style doc" "$SRC1"; }
gcc -O2 -o "$WORK/gen_r2" "$SRC2" -lpthread
gcc -O2 -o "$WORK/gen_r1" "$SRC1" -lpthread

mkdir -p "$(dirname "$OUT")"
i=0
for n in $SIZES; do
  i=$((i + 1))
  inp="examples/TMg$n.xml"
  [ -f "$inp" ] || python3 gen_tape.py "$n" "$inp"
  python3 bench/refal2c/energy_bench.py --binary "$WORK/gen_r2" --input "$inp" \
      --reps "$REPS" > "$WORK/run_$i.json"
done
python3 bench/refal2c/energy_bench.py --binary "$WORK/gen_r2" --input examples/TMg64.xml \
    --baseline-binary "$WORK/gen_r1" --reps "$REPS" > "$WORK/run_cmp.json"

python3 - "$OUT" "$WORK" <<'PY'
import glob, json, sys
out, work = sys.argv[1], sys.argv[2]
results = []
for p in sorted(glob.glob(work + "/run_*.json")):
    results.append(json.load(open(p)))
assert all(r["mode"] == "rapl" for r in results), "не RAPL-режим — замер недействителен"
json.dump({"results": results}, open(out, "w"), ensure_ascii=False, indent=1)
print(f"{'n':>6} {'median_s':>9} {'J_pkg':>8} {'J_incr':>8}  mode")
for r in results:
    runs = r["runs"]
    print(f"{r['input'].split('TMg')[-1].split('.')[0]:>6} {runs['median_s']:>9} "
          f"{runs['median_joules_pkg']:>8} {str(runs['median_joules_incremental']):>8}  {r['mode']}")
cmp_r = [r for r in results if "energy_ratio_baseline_over_binary" in r]
if cmp_r:
    print(f"gen_r1/gen_r2 energy ratio @n=64: x{cmp_r[0]['energy_ratio_baseline_over_binary']}")
print("записано:", out)
PY
