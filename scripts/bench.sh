#!/bin/sh
# Полная серия замеров для раздела 6. Запускать на зарядке, без другой нагрузки:
#   ./scripts/bench.sh
# Результат: results/bench.csv, затем графики results/fig_*.png (scripts/plots.py).
set -e
cd "$(dirname "$0")/.."
./build.sh
mkdir -p results
OUT=results/bench.csv
rm -f "$OUT"
APP=./bin/cryptoregime
T=1,2,3,4,5,6,7,8,9,10
R=5
{
  echo "# дата: $(date '+%Y-%m-%d %H:%M')"
  sysctl -n machdep.cpu.brand_string hw.perflevel0.physicalcpu hw.perflevel1.physicalcpu hw.memsize 2>/dev/null
  sw_vers -productVersion 2>/dev/null
  pmset -g batt 2>/dev/null | head -1
  clang++ --version | head -1
} > results/env.txt

# Три объёма данных, расписание static
$APP bench --symbols BTCUSDT --interval 1h --tlist $T --repeat $R --csv $OUT | tee results/bench_btc1h.txt
$APP bench --symbols BTCUSDT,ETHUSDT,SOLUSDT,BNBUSDT,XRPUSDT --interval 1h --tlist $T --repeat $R --csv $OUT | tee results/bench_all1h.txt
$APP bench --symbols BTCUSDT --interval 1m --tlist $T --repeat $R --csv $OUT | tee results/bench_btc1m.txt
# Сравнение расписаний на самом большом наборе
for S in dynamic guided; do
  $APP bench --symbols BTCUSDT --interval 1m --tlist $T --repeat $R --schedule $S --csv $OUT | tee results/bench_btc1m_$S.txt
done
~/.venvs/voenmeh-report/bin/python scripts/plots.py results/bench.csv results
echo "Готово: results/"
