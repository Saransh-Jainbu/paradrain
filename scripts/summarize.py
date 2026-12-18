#!/usr/bin/env python3
"""Summarize results/bench.jsonl + ref/full_ref.tsv into results/summary.md and figures.

Times: medians over repetitions. "compute" excludes mmap of the input and output
writing; "total" includes the mmap. Comparisons against Python use total (the
Python timing includes reading the file).
"""
import argparse
import collections
import json
import os
import statistics

import matplotlib
matplotlib.use("Agg")
matplotlib.rcParams["pdf.fonttype"] = 42  # embed TrueType, not Type 3
import matplotlib.pyplot as plt  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RES = os.path.join(ROOT, "results")

# Validated categorical palette (light): blue, orange, aqua, yellow.
# Aqua/yellow are below 3:1 on the surface, so every series also gets a marker
# shape and a direct label.
SERIES = ["#2a78d6", "#eb6834", "#1baf7a", "#eda100"]
MARKERS = ["o", "s", "^", "D"]
INK, INK2, GRID, SURFACE = "#0b0b0b", "#52514e", "#e4e3df", "#fcfcfb"

ORDER = ["Linux", "Proxifier", "Apache", "Zookeeper", "Mac", "Hadoop", "HealthApp", "OpenStack", "HPC",
         "OpenSSH", "BGL", "HDFS", "Thunderbird", "Spark"]
BIG = ["OpenSSH", "BGL", "HDFS", "Thunderbird"]
THREADS = [1, 2, 4, 6, 8, 12, 16, 20]
TAG = ""
HW = "Intel i7-12700H laptop (6P+8E cores, 20 threads), 16 GB RAM"


def load(bench_file):
    runs = collections.defaultdict(list)
    meta = {}
    with open(bench_file) as f:
        for line in f:
            d = json.loads(line)
            runs[(d["dataset"], d["label"])].append(d)
            meta[d["dataset"]] = (d["lines"], d["clusters"])
    med = {k: {m: statistics.median(r[m] for r in v) for m in
               ("compute", "total", "split", "preprocess", "partition", "match", "read")}
           for k, v in runs.items()}
    py = {}
    with open(os.path.join(ROOT, "ref", "full_ref.tsv")) as f:
        for line in f:
            p = line.rstrip("\n").split("\t")
            if len(p) >= 5:
                py[p[0]] = float(p[3])
    return med, meta, py


def style(ax):
    ax.set_facecolor(SURFACE)
    for s in ("top", "right"):
        ax.spines[s].set_visible(False)
    for s in ("left", "bottom"):
        ax.spines[s].set_color(GRID)
    ax.tick_params(colors=INK2, labelsize=8)
    plt.rcParams["font.size"] = 8
    ax.grid(axis="y", color=GRID, linewidth=0.6)
    ax.set_axisbelow(True)


def fig_scaling(med):
    threads = THREADS
    # Printed single-column width (3.33 in); all text >= 8 pt (PPoPP rule).
    fig, ax = plt.subplots(figsize=(3.33, 2.9), dpi=200)
    fig.patch.set_facecolor(SURFACE)
    style(ax)
    ends = []
    for i, ds in enumerate(BIG):
        base = med.get((ds, "serial"))
        # End-to-end ("total"), the same definition as the paper's Table 1.
        pts = [(t, base["total"] / med[(ds, f"par-t{t}")]["total"]) for t in threads
               if base and (ds, f"par-t{t}") in med]
        if not pts:
            continue
        xs, ys = zip(*pts)
        ax.plot(xs, ys, color=SERIES[i], linewidth=2, marker=MARKERS[i], markersize=5,
                markeredgecolor=SURFACE, markeredgewidth=1.2, label=ds)
        ends.append([ys[-1], ys[-1], f"{ds} {ys[-1]:.1f}x"])
    # Direct end labels, nudged apart vertically so they never collide.
    ends.sort(key=lambda e: e[0])
    for k in range(1, len(ends)):
        ends[k][1] = max(ends[k][1], ends[k - 1][1] + 0.075 * max(e[0] for e in ends))
    for y, ylab, text in ends:
        ax.annotate(text, (threads[-1], y), xytext=(threads[-1] * 1.04, ylab), textcoords="data", fontsize=8,
                    color=INK, va="center")
    ax.set_xlabel("OpenMP threads", color=INK2, fontsize=8)
    ax.set_ylabel("Speedup over serial C++", color=INK2, fontsize=8)
    ax.set_xticks([t for t in threads if t == 1 or t >= 16 and t % 16 == 0] if threads[-1] > 32
                  else [t for t in threads if t in (1, 4, 8, 12, 16, 20, 24, 32, 36)])
    ax.set_xlim(0, threads[-1] * 1.62)
    ax.set_ylim(0, None)
    ax.legend(frameon=False, fontsize=8, loc="upper center", bbox_to_anchor=(0.5, -0.22), ncol=2,
              handlelength=1.6, columnspacing=1.0)
    fig.tight_layout()
    for ext in ("pdf", "png"):
        fig.savefig(os.path.join(RES, f"fig_scaling{TAG}.{ext}"), facecolor=SURFACE)
    plt.close(fig)


def fig_breakdown(med):
    phases = [("split", "Line split"), ("preprocess", "Preprocess"), ("partition", "Partition"),
              ("match", "Match")]
    # Printed two-column width (7 in); all text >= 8 pt.
    fig, axes = plt.subplots(1, len(BIG), figsize=(7.0, 2.1), dpi=200)
    fig.patch.set_facecolor(SURFACE)
    for ax, ds in zip(axes, BIG):
        style(ax)
        ax.grid(axis="y", visible=False)
        ax.grid(axis="x", color=GRID, linewidth=0.6)
        rows = [("Serial", med.get((ds, "serial"))), (f"{THREADS[-1]} thr", med.get((ds, f"par-t{THREADS[-1]}")))]
        for y, (name, m) in enumerate(rows):
            if not m:
                continue
            left = 0.0
            for i, (key, _) in enumerate(phases):
                w = m[key]
                ax.barh(y, w, left=left, height=0.55, color=SERIES[i], edgecolor=SURFACE, linewidth=1)
                left += w
            ax.annotate(f"{left:.2f}s", (left, y), xytext=(3, 0), textcoords="offset points", fontsize=8,
                        color=INK, va="center")
        ax.set_yticks([0, 1])
        ax.set_yticklabels([r[0] for r in rows], fontsize=8, color=INK2)
        ax.invert_yaxis()
        ax.set_title(ds, fontsize=9, color=INK)
        ax.set_xlabel("seconds", color=INK2, fontsize=8)
        ax.set_xlim(0, ax.get_xlim()[1] * 1.45)
    handles = [plt.Rectangle((0, 0), 1, 1, color=SERIES[i]) for i in range(len(phases))]
    fig.legend(handles, [p[1] for p in phases], loc="lower center", ncol=4, frameon=False, fontsize=8)
    fig.tight_layout(rect=(0, 0.12, 1, 1))
    for ext in ("pdf", "png"):
        fig.savefig(os.path.join(RES, f"fig_breakdown{TAG}.{ext}"), facecolor=SURFACE)
    plt.close(fig)


def fmt(x, nd=2):
    return "-" if x is None else f"{x:.{nd}f}"


def main():
    global BIG, THREADS, TAG, HW
    ap = argparse.ArgumentParser()
    ap.add_argument("--bench", default=os.path.join(RES, "bench.jsonl"))
    ap.add_argument("--tag", default="")
    ap.add_argument("--threads", default="1,2,4,6,8,12,16,20")
    ap.add_argument("--big", default="OpenSSH,BGL,HDFS,Thunderbird")
    ap.add_argument("--hw", default=HW)
    a = ap.parse_args()
    BIG, THREADS, TAG, HW = a.big.split(","), [int(x) for x in a.threads.split(",")], a.tag, a.hw
    med, meta, py = load(a.bench)
    T = THREADS[-1]
    out = []
    out.append("# ParaDrain benchmark summary\n")
    out.append(f"Hardware: {HW}. Medians of 3 runs.\n")
    out.append("## End-to-end on Loghub-2.0 (all output identical to reference Python Drain)\n")
    out.append(f"| Dataset | Lines | Templates | Python (s) | Serial C++ (s) | ParaDrain {T} thr (s) "
               "| vs Python | vs serial C++ | M lines/s |")
    out.append("|---|---:|---:|---:|---:|---:|---:|---:|---:|")
    tot = collections.Counter()
    for ds in ORDER:
        if ds not in meta:
            continue
        lines, clusters = meta[ds]
        s = med.get((ds, "serial"), {}).get("total")
        p = med.get((ds, f"par-t{T}"), {}).get("total")
        pyt = py.get(ds)
        out.append(f"| {ds} | {lines:,} | {clusters:,} | {fmt(pyt)} | {fmt(s, 3)} | {fmt(p, 3)} | "
                   f"{fmt(pyt / p if pyt and p else None, 0)}x | {fmt(s / p if s and p else None, 1)}x | "
                   f"{fmt(lines / p / 1e6 if p else None, 1)} |")
        if pyt and s and p:
            tot["lines"] += lines; tot["py"] += pyt; tot["s"] += s; tot["p"] += p
    if tot["p"]:
        out.append(f"| **All** | {tot['lines']:,} | | {tot['py']:.1f} | {tot['s']:.2f} | {tot['p']:.2f} | "
                   f"**{tot['py'] / tot['p']:.0f}x** | **{tot['s'] / tot['p']:.1f}x** | "
                   f"{tot['lines'] / tot['p'] / 1e6:.1f} |")

    out.append("\n## Strong scaling (compute time, s; speedup vs serial C++ in parentheses)\n")
    threads = THREADS
    out.append("| Dataset | serial | " + " | ".join(f"t={t}" for t in threads) + " |")
    out.append("|---|---:|" + "---:|" * len(threads))
    for ds in BIG:
        base = med.get((ds, "serial"), {}).get("compute")
        cells = []
        for t in threads:
            v = med.get((ds, f"par-t{t}"), {}).get("compute")
            cells.append(f"{fmt(v, 3)} ({fmt(base / v if base and v else None, 1)}x)")
        out.append(f"| {ds} | {fmt(base, 3)} | " + " | ".join(cells) + " |")

    out.append("\n## Core-type affinity (taskset; compute time, s)\n")
    aff = ["P6", "P12", "E8", "P6+E8", "all20"]
    out.append("| Dataset | " + " | ".join(aff) + " |")
    out.append("|---|" + "---:|" * len(aff))
    for ds in BIG:
        out.append(f"| {ds} | " + " | ".join(fmt(med.get((ds, f'aff-{a}'), {}).get('compute'), 3) for a in aff)
                   + " |")
    out.append("\nP6 = one thread per P-core; P12 = P-cores with hyperthreads; E8 = E-cores only.\n")

    out.append(f"## Ablation at {T} threads (match phase / compute, s)\n")
    abl = ["full", "no-spec", "no-split", "length-only"]
    out.append("| Dataset | " + " | ".join(abl) + " |")
    out.append("|---|" + "---:|" * len(abl))
    for ds in BIG:
        out.append(f"| {ds} | " + " | ".join(
            f"{fmt(med.get((ds, f'abl-{a}'), {}).get('match'), 3)} / "
            f"{fmt(med.get((ds, f'abl-{a}'), {}).get('compute'), 3)}" for a in abl) + " |")
    out.append("\nno-spec: large groups are matched serially (one thread each). no-split: only the exact "
               "length partition. length-only: neither.\n")

    with open(os.path.join(RES, f"summary{TAG}.md"), "w") as f:
        f.write("\n".join(out) + "\n")
    fig_scaling(med)
    fig_breakdown(med)
    print("\n".join(out))


if __name__ == "__main__":
    main()
