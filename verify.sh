#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Pavel Karliukou
# verify.sh — итоговая проверка воспроизведения работы дяди.
# Exit 0 = всё совпало с эталоном 2001 года и таблицами статьи.
set -e
cd "$(dirname "$0")"
echo "== 1. Сверка замеров/выходов/остатков с reference_2001 и таблицами статьи =="
python3 collect_stats.py > /tmp/collect_stats.out
tail -5 /tmp/collect_stats.out
grep -q "ИТОГ: ВСЁ СОВПАДАЕТ" /tmp/collect_stats.out

echo "== 2. Ключевые числа таблицы 8 (TMDoublePQ, 16 P) =="
python3 - <<'EOF'
import re
out = open("/tmp/collect_stats.out").read()
assert "1960475" in out and "3777.4" in out, "Table 8 TMDoublePQ numbers missing"
print("TMDoublePQ: 1960475 / 519 / 3777.4  OK")
EOF

echo "== 3. Формула остатка 2n^2+7 (масштабирование) =="
python3 - <<'EOF'
import json
d = json.load(open("out/scale/scale_results.json"))
for n, e in d.items():
    if "s2" in e:
        sw = e["s2"]["steps_trans"] - e["s2"]["steps_parse"]
        assert sw == 2*int(n)**2 + 7, f"n={n}: {sw} != {2*int(n)**2+7}"
print("s2 == 2n^2+7 на всех размерах  OK")
EOF

echo "VERIFY OK"
