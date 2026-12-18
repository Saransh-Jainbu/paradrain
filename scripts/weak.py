#!/usr/bin/env python3
"""Weak scaling: PER lines of raw log per thread, so T threads parse the first T*PER lines.
For each T, time the parallel engine with T threads and the serial port on the same input.
Usage: weak.py <threads,comma,separated> <out.jsonl> <tmpdir>   (Python 3.6 compatible)"""
import itertools, json, os, subprocess, sys

PER = 300000
threads = [int(x) for x in sys.argv[1].split(",")]
out_path, tmp = sys.argv[2], sys.argv[3]
os.makedirs(tmp, exist_ok=True)
with open(out_path, "w") as out:
    for ds in ("HDFS", "Thunderbird"):
        for T in threads:
            sub = os.path.join(tmp, "%s_%d.log" % (ds, T))
            with open("data/%s/%s_full.log" % (ds, ds), "rb") as src, open(sub, "wb") as dst:
                dst.writelines(itertools.islice(src, T * PER))
            base = ["build/paradrain", "--config", "configs/%s.conf" % ds, "--input", sub, "--json"]
            for rep in range(3):
                for label, extra in (("serial", ["--mode", "serial"]), ("par", ["--threads", str(T)])):
                    d = json.loads(subprocess.run(base + extra, stdout=subprocess.PIPE, universal_newlines=True,
                                                  check=True).stdout)
                    d.update(dataset=ds, T=T, label=label, rep=rep)
                    out.write(json.dumps(d) + "\n")
                    out.flush()
            os.remove(sub)
            print("done", ds, T, flush=True)
