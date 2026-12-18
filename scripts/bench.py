#!/usr/bin/env python3
"""ParaDrain benchmark driver. Appends one JSON object per run to results/bench.jsonl.

Experiments (select with --exp, default all):
  serial    serial C++ baseline
  scaling   parallel engine, thread counts 1..20 (OS scheduling)
  affinity  P-cores only / E-cores only / all, pinned with taskset
  ablation  20 threads: full, --no-spec, --no-split, length-only
"""
import argparse
import json
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "build", "paradrain")
ALL = ["Linux", "Proxifier", "Apache", "Zookeeper", "Mac", "Hadoop", "HealthApp", "OpenStack", "HPC",
       "OpenSSH", "BGL", "HDFS", "Thunderbird"]

# i7-12700H: logical CPUs 0-11 = 6 P-cores x 2 hyperthreads, 12-19 = 8 E-cores.
AFFINITY = {
    "P6": ("0,2,4,6,8,10", 6),     # one thread per P-core
    "P12": ("0-11", 12),           # P-cores incl. hyperthreads
    "E8": ("12-19", 8),            # E-cores only
    "P6+E8": ("0,2,4,6,8,10,12-19", 14),
    "all20": ("0-19", 20),
}


def run(dataset, args, label, reps, out, cpus=None):
    cmd = [BIN, "--config", f"{ROOT}/configs/{dataset}.conf", "--input",
           f"{ROOT}/data/{dataset}/{dataset}_full.log", "--json"] + args
    if cpus:
        cmd = ["taskset", "-c", cpus] + cmd
    for r in range(reps):
        # Python 3.6 compatible (no capture_output/text): Nano5 compute nodes run 3.6.
        res = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True, check=True)
        d = json.loads(res.stdout)
        d.update(dataset=dataset, label=label, rep=r, args=" ".join(args), cpus=cpus or "")
        out.write(json.dumps(d) + "\n")
        out.flush()
        print(f"{dataset:12s} {label:18s} rep{r} compute={d['compute']:.3f}s "
              f"pre={d['preprocess']:.3f} match={d['match']:.3f}", flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exp", default="serial,scaling,affinity,ablation")
    ap.add_argument("--datasets", default=",".join(ALL))
    ap.add_argument("--reps", type=int, default=3)
    ap.add_argument("--out", default=f"{ROOT}/results/bench.jsonl")
    ap.add_argument("--threads-list", default="1,2,4,6,8,12,16,20")
    ap.add_argument("--abl-threads", type=int, default=20)
    a = ap.parse_args()
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    exps = a.exp.split(",")
    with open(a.out, "a") as out:
        for ds in a.datasets.split(","):
            if not os.path.exists(f"{ROOT}/data/{ds}/{ds}_full.log"):
                print("skip", ds, file=sys.stderr)
                continue
            if "serial" in exps:
                run(ds, ["--mode", "serial"], "serial", a.reps, out)
            if "scaling" in exps:
                for t in [int(x) for x in a.threads_list.split(",")]:
                    run(ds, ["--threads", str(t)], f"par-t{t}", a.reps, out)
            if "affinity" in exps:
                for name, (cpus, t) in AFFINITY.items():
                    run(ds, ["--threads", str(t)], f"aff-{name}", a.reps, out, cpus=cpus)
            if "ablation" in exps:
                for name, extra in [("full", []), ("no-spec", ["--no-spec"]), ("no-split", ["--no-split"]),
                                    ("length-only", ["--no-split", "--no-spec"])]:
                    run(ds, ["--threads", str(a.abl_threads)] + extra, f"abl-{name}", a.reps, out)


if __name__ == "__main__":
    main()
