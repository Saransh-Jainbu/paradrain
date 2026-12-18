#!/usr/bin/env python3
"""Sample core clock frequencies while ParaDrain runs pinned to chosen CPUs (i7-12700H:
logical 0-11 = 6 P-cores x 2, 12-19 = E-cores). Reads scaling_cur_freq (no root needed).
Writes results/freq_probe.tsv. This shows clock speeds only, not package power."""
import json, statistics, subprocess, time

DS = "HDFS"
CASES = [("serial, 1 P-core", "0", ["--mode", "serial"]),
         ("2 threads, P-cores", "0,2", ["--threads", "2"]),
         ("6 threads, P-cores", "0,2,4,6,8,10", ["--threads", "6"]),
         ("8 threads, E-cores", "12-19", ["--threads", "8"]),
         ("20 threads, all", "0-19", ["--threads", "20"])]

def cpus(spec):
    out = []
    for part in spec.split(","):
        a, _, b = part.partition("-")
        out += range(int(a), int(b or a) + 1)
    return out

def freq(c):
    with open("/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq" % c) as f:
        return int(f.read()) / 1e6

rows = []
for name, spec, args in CASES:
    p_s, e_s, pre = [], [], []
    for rep in range(3):
        time.sleep(15)  # let the package cool and recover its turbo budget
        proc = subprocess.Popen(["taskset", "-c", spec, "build/paradrain", "--config", "configs/%s.conf" % DS,
                                 "--input", "data/%s/%s_full.log" % (DS, DS), "--json"] + args,
                                stdout=subprocess.PIPE, universal_newlines=True)
        t0 = time.time()
        while proc.poll() is None:
            if time.time() - t0 > 0.4:  # skip start-up
                s = {c: freq(c) for c in cpus(spec)}
                p = [v for c, v in s.items() if c < 12]
                e = [v for c, v in s.items() if c >= 12]
                if p: p_s.append(statistics.mean(p))
                if e: e_s.append(statistics.mean(e))
            time.sleep(0.05)
        pre.append(json.loads(proc.stdout.read())["preprocess"])
    row = (name, statistics.median(p_s) if p_s else 0, statistics.median(e_s) if e_s else 0,
           statistics.median(pre), len(p_s) + len(e_s))
    rows.append(row)
    print("%-20s P=%.2f GHz  E=%.2f GHz  preprocess=%.3f s  samples=%d" % row, flush=True)

with open("results/freq_probe.tsv", "w") as f:
    for r in rows:
        f.write("%s\t%.3f\t%.3f\t%.4f\t%d\n" % r)
