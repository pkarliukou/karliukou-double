#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
# hour_run.sh — прямой замер «час → секунда»: двойная интерпретация TMDoublePQ
# на больших лентах (n = 128..1024 P). Результаты пишутся по мере готовности.
# Репозиторий — каталог скрипта; тулчейн — env (REF5_DIR/SCP4_DIR),
# по умолчанию раскладка автора под $HOME/scp4_test.
REPO=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$REPO" || exit 1
export PATH="${REF5_DIR:-$HOME/scp4_test/ref5_231220}:${SCP4_DIR:-$HOME/scp4_test/scp4}:$PATH"
LOG=out/scale/hour_run.log
echo "start $(date)" > $LOG
for n in 128 256 512 1024; do
  python3 gen_tape.py $n examples/TMg$n.xml
  done_mem=""
  for mem in 4096 8192 16384 32768; do
    echo "n=$n try -l$mem $(date)" >> $LOG
    t0=$(date +%s)
    refgo inr/xxx+inr/XmlRef5+inr/DtdRef5 examples/TM.dtd examples/TMg$n.xml \
        out/scale/r_$n.xml out/scale/r_$n.txt -l$mem > out/scale/r_$n.log 2>&1
    t1=$(date +%s)
    if grep -q "Memory limit reached" out/scale/r_$n.log; then
      echo "  memory limit at -l$mem" >> $LOG
      continue
    fi
    steps=$(sed -n 's/.*( \([0-9]*\) ).*transformation/\1/p' out/scale/r_$n.txt)
    echo "n=$n mem=$mem wall_s=$((t1-t0)) steps=$steps $(date)" >> $LOG
    done_mem=1
    break
  done
  [ -z "$done_mem" ] && echo "n=$n FAILED (memory)" >> $LOG
done
echo "finish $(date)" >> $LOG
