"""Графики и сводная таблица по results/bench.csv: python plots.py bench.csv outdir"""
import csv
import statistics as st
import sys
from collections import defaultdict
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt

src, out = Path(sys.argv[1]), Path(sys.argv[2])
plt.rcParams.update({"font.family": "Times New Roman", "font.size": 13, "figure.dpi": 150})

rows = list(csv.DictReader(open(src, encoding="utf-8")))
g = defaultdict(list)  # (dataset, schedule, mode, threads) -> [t_total]
gk = defaultdict(list)
npts = {}
for r in rows:
    key = (r["dataset"], r["schedule"], r["mode"], int(r["threads"]))
    g[key].append(float(r["t_total"]))
    gk[key].append(float(r["t_kmeans"]))
    npts[r["dataset"]] = int(r["n"])

datasets = list(dict.fromkeys(r["dataset"] for r in rows))
names = {"BTCUSDT 1h": "BTC, 1 ч", "BTCUSDT+ETHUSDT+SOLUSDT+BNBUSDT+XRPUSDT 1h": "5 монет, 1 ч",
         "BTCUSDT 1m": "BTC, 1 мин"}


def series(ds, sched):
    seq = g[(ds, sched, "seq", 1)] or g[(ds, "static", "seq", 1)]
    t_seq = st.mean(seq)
    th = sorted(t for (d, s, m, t) in g if d == ds and s == sched and m == "omp")
    tm = [st.mean(g[(ds, sched, "omp", t)]) for t in th]
    sd = [st.stdev(g[(ds, sched, "omp", t)]) if len(g[(ds, sched, "omp", t)]) > 1 else 0 for t in th]
    return t_seq, st.stdev(seq) if len(seq) > 1 else 0, th, tm, sd


# Сводная таблица для записки
with open(out / "summary.csv", "w", encoding="utf-8") as f:
    f.write("dataset;schedule;n;mode;threads;T_ms;sd_ms;Tkm_ms;S;E\n")
    for ds in datasets:
        for sched in ["static", "dynamic", "guided"]:
            if not any(k[0] == ds and k[1] == sched for k in g):
                continue
            t_seq, sd_seq, th, tm, sd = series(ds, sched)
            if sched == "static":
                f.write(f"{ds};{sched};{npts[ds]};seq;1;{t_seq*1e3:.1f};{sd_seq*1e3:.1f};"
                        f"{st.mean(gk[(ds, sched, 'seq', 1)])*1e3:.1f};1.000;1.000\n")
            for t, m, s in zip(th, tm, sd):
                f.write(f"{ds};{sched};{npts[ds]};omp;{t};{m*1e3:.1f};{s*1e3:.1f};"
                        f"{st.mean(gk[(ds, sched, 'omp', t)])*1e3:.1f};{t_seq/m:.3f};{t_seq/m/t:.3f}\n")

marks = ["o", "s", "^"]
# Время выполнения (static)
fig, ax = plt.subplots(figsize=(8, 4.8))
for i, ds in enumerate(datasets):
    t_seq, _, th, tm, sd = series(ds, "static")
    ax.errorbar(th, [x * 1e3 for x in tm], yerr=[x * 1e3 for x in sd], marker=marks[i], capsize=3,
                label=f"{names.get(ds, ds)} (посл. {t_seq*1e3:.0f} мс)")
ax.set_xlabel("Число потоков")
ax.set_ylabel("Время, мс")
ax.set_yscale("log")
ax.set_xticks(range(1, 11))
ax.grid(alpha=0.3)
ax.legend()
fig.tight_layout()
fig.savefig(out / "fig_time.png")

# Ускорение и эффективность
for kind in ["speedup", "eff"]:
    fig, ax = plt.subplots(figsize=(8, 4.8))
    for i, ds in enumerate(datasets):
        t_seq, _, th, tm, _ = series(ds, "static")
        y = [t_seq / m for m in tm] if kind == "speedup" else [t_seq / m / t for t, m in zip(th, tm)]
        ax.plot(th, y, marker=marks[i], label=names.get(ds, ds))
    if kind == "speedup":
        ax.plot(range(1, 11), range(1, 11), "k--", lw=0.8, label="линейное ускорение")
        ax.set_ylabel("Ускорение S")
    else:
        ax.set_ylabel("Эффективность E")
        ax.set_ylim(0, 1.1)
    ax.axvline(4.5, color="gray", lw=0.8, ls=":")
    ax.set_xlabel("Число потоков")
    ax.set_xticks(range(1, 11))
    ax.grid(alpha=0.3)
    ax.legend()
    fig.tight_layout()
    fig.savefig(out / f"fig_{kind}.png")

# Сравнение расписаний на наибольшем наборе
big = max(datasets, key=lambda d: npts[d])
fig, ax = plt.subplots(figsize=(8, 4.8))
for i, sched in enumerate(["static", "dynamic", "guided"]):
    if not any(k[0] == big and k[1] == sched for k in g):
        continue
    t_seq, _, th, tm, _ = series(big, sched)
    ax.plot(th, [t_seq / m for m in tm], marker=marks[i], label=f"schedule({sched})")
ax.set_xlabel("Число потоков")
ax.set_ylabel("Ускорение S")
ax.set_xticks(range(1, 11))
ax.grid(alpha=0.3)
ax.legend()
fig.tight_layout()
fig.savefig(out / "fig_schedule.png")
print("графики сохранены в", out)
