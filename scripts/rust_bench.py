#!/usr/bin/env python3
"""Time ParaDrain (serial and 20 threads) and the Rust baselines back to back.
Appends one JSON object per run to results/rust_bench.jsonl. Runs are interleaved
(one repetition of every system, then the next) so that drift affects all equally."""
import json
import os
import subprocess

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RUST = os.path.join(ROOT, "baselines/rust_drain/target/release/rust_drain_baseline")
OURS = os.path.join(ROOT, "build/paradrain")
DATASETS = ["Linux", "Proxifier", "Apache", "Zookeeper", "Mac", "Hadoop", "HealthApp", "OpenStack", "HPC",
            "OpenSSH", "BGL", "HDFS", "Thunderbird", "Spark"]

with open(os.path.join(ROOT, "results/rust_bench.jsonl"), "w") as out:
    for ds in DATASETS:
        cfg, log = "%s/configs/%s.conf" % (ROOT, ds), "%s/data/%s/%s_full.log" % (ROOT, ds, ds)
        base = [OURS, "--config", cfg, "--input", log, "--json"]
        systems = [("serial", base + ["--mode", "serial"]), ("par-t20", base + ["--threads", "20"]),
                   ("drain3", [RUST, "drain3", cfg, log]), ("logdrain", [RUST, "logdrain", cfg, log]),
                   ("rust-pre", [RUST, "none", cfg, log]),
                   ("drain3-pcre2", [RUST, "drain3-pcre2", cfg, log]), ("pre-pcre2", [RUST, "none-pcre2", cfg, log])]
        for rep in range(3):
            for label, cmd in systems:
                res = subprocess.run(cmd, stdout=subprocess.PIPE, universal_newlines=True, check=True)
                d = json.loads(res.stdout)
                d.update(dataset=ds, label=label, rep=rep)
                out.write(json.dumps(d) + "\n")
                out.flush()
                print(ds, label, rep, round(d["total"], 3), flush=True)
