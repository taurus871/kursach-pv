# CryptoRegimes

**English** · [Русский](README.ru.md)

Market regime clustering for cryptocurrencies with k-means, written in C++17 and parallelized with OpenMP.

The program reads historical Binance candles, computes five rolling-window features of price behaviour and splits the market into regimes: uptrend, downtrend, sideways and high volatility. Feature extraction, standardization and k-means iterations run in parallel, and the result is **bit-for-bit identical** to the sequential version for any number of threads.

Course project for "Fundamentals of Parallel Computing", BSTU "VOENMEH", 2026.

## Highlights

- **Up to 4.59× speedup** on 10 threads (Apple M4, 4 performance + 6 efficiency cores), 525k points.
- **Deterministic.** Instead of `reduction`, partial sums are kept for 512 fixed blocks and added up in block order. The order of additions does not depend on the thread count, so labels and centroids match the sequential version exactly. Every run checks this with a hash of the labels.
- **Lock-free.** Each thread writes only to its own blocks: no mutexes, no `atomic`, no `critical`.
- **Parallel k-means++ too**: distances D(x) and their sums are computed over the same blocks.
- **Offline HTML report**: price chart coloured by regime, feature scatter plot, regime shares, centroid table. SVG is embedded in the page.

## Features

Computed for each candle over a window of W previous candles (W = 24 for hourly, 60 for minute data), then converted to z-scores.

| Feature | What it captures |
|---|---|
| `ret` – log return over the window | direction and size of the move |
| `vol` – std. dev. of one-step returns | dispersion of price changes |
| `range` – mean (H − L) / C | intra-candle amplitude |
| `vratio` – ln(volume over W / volume over 4W) | trading activity relative to background |
| `eff` – \|ΔC\| / Σ\|ΔCᵢ\| | directionality (1 = trend, 0 = chop) |

## Results

BTCUSDT regimes, hourly candles, 2021–2025, k = 4:

| Regime | Share | ret, % | vol, % | eff |
|---|---|---|---|---|
| Sideways | 56.3 % | 0.09 | 0.385 | 0.12 |
| Uptrend | 18.5 % | 4.12 | 0.622 | 0.38 |
| Downtrend | 17.5 % | −3.36 | 0.586 | 0.34 |
| High volatility | 7.7 % | −1.88 | 1.297 | 0.16 |

Full computation time (features + standardization + k-means), mean of 5 runs:

| Dataset | Points | Sequential | 4 threads | 10 threads | Speedup |
|---|---|---|---|---|---|
| BTCUSDT 1h | 43,714 | 18.7 ms | 5.8 ms | 6.1 ms | 3.42× (8 thr.) |
| 5 coins 1h | 218,570 | 70.3 ms | 21.0 ms | 16.8 ms | 4.17× |
| BTCUSDT 1m, static | 525,360 | 662.2 ms | 214.9 ms | 161.9 ms | 4.09× |
| BTCUSDT 1m, guided | 525,360 | 662.2 ms | 204.4 ms | 143.1 ms | **4.59×** |

Up to four threads only the performance cores are used and efficiency stays at 0.8–0.95. From the fifth thread the efficiency cores join in: with `static` a thread on an E-core becomes the bottleneck and time even goes up. The `guided` schedule hands out blocks dynamically and smooths out the difference. Full data is in [`results/summary.csv`](results/summary.csv), plots in `results/fig_*.png`.

## Build

Requires a C++17 compiler with OpenMP.

```sh
brew install libomp   # macOS only
./build.sh            # macOS: clang++ + libomp, Linux: g++ -fopenmp
```

The binary is written to `bin/cryptoregime`.

## Data

Uses the public archive at [data.binance.vision](https://data.binance.vision), no account needed. The program looks for monthly CSV files in `data/binance/csv` named like `BTCUSDT-1h-2021-01.csv`. Example download of hourly candles:

```sh
mkdir -p data/binance/csv && cd data/binance/csv
for s in BTCUSDT ETHUSDT SOLUSDT BNBUSDT XRPUSDT; do
  for y in 2021 2022 2023 2024 2025; do
    for m in 01 02 03 04 05 06 07 08 09 10 11 12; do
      f=$s-1h-$y-$m.zip
      curl -sfO https://data.binance.vision/data/spot/monthly/klines/$s/1h/$f && unzip -oq $f && rm $f
    done
  done
done
```

For minute candles replace `1h` with `1m`. Binance's timestamp format (milliseconds before 2025, microseconds from 2025) is detected automatically. Malformed rows are dropped and gaps in the series are counted.

## Usage

With no arguments an interactive menu opens: data selection, parameters, clustering, choosing k, benchmarks, report.

```sh
./bin/cryptoregime
```

Batch mode:

```sh
# clustering + HTML report and label CSV in out/
./bin/cryptoregime run --symbols BTCUSDT --interval 1h --k 4 --threads 10

# choosing k: inertia and silhouette for k = 2..8
./bin/cryptoregime elbow --symbols BTCUSDT,ETHUSDT,SOLUSDT,BNBUSDT,XRPUSDT --interval 1h

# benchmark series to CSV
./bin/cryptoregime bench --symbols BTCUSDT --interval 1m --tlist 1,2,4,8,10 --repeat 5 --schedule guided --csv results/bench.csv

# full benchmark run from the course project, with plots
./scripts/bench.sh
```

Main options: `--symbols`, `--interval`, `--k`, `--window`, `--threads`, `--schedule static|dynamic|guided`, `--chunk`, `--repeat`, `--tlist`, `--kmin`/`--kmax`, `--data` (CSV directory), `--out`, `--csv`.

## Layout

```
src/
  common.hpp     block partitioning, run_blocks, timer
  candles.cpp    reading and validating Binance CSV
  features.cpp   features and standardization
  kmeans.cpp     k-means++, Lloyd iterations, silhouette
  report.cpp     regime naming, HTML report, label CSV
  main.cpp       menu and run / elbow / bench / report commands
scripts/         benchmarks, plots, diagrams
results/         raw measurements, summary, plots
report/          course project report in Russian (md, docx, pdf)
```

The full report with theory, experiment methodology and discussion of results (in Russian): [`report/kursach.pdf`](report/kursach.pdf).
