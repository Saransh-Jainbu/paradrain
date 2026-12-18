import json, os, re, subprocess, statistics
B = "exp_rebuttal/build/paradrain"
def run(ds, env, extra, tau=None):
    cfg = "exp_tau/configs/%s_%s.conf" % (ds, tau) if tau else "configs/%s.conf" % ds
    p = subprocess.run([B, "--config", cfg, "--input", "data/%s/%s_full.log" % (ds, ds), "--json"] + extra,
        env=dict(os.environ, OMP_WAIT_POLICY="passive", **env), stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True, check=True)
    d = json.loads(p.stdout)
    m = re.search(r"worst_batch=([\d.]+)", p.stderr); d["worst"] = float(m.group(1)) if m else None
    return d
med = lambda v, k: statistics.median(x[k] for x in v)
out = open("results/rebuttal_stream.jsonl", "w")
for ds in ("OpenSSH", "BGL", "HDFS", "Thunderbird"):
    cases = [("serial", {}, ["--mode", "serial"])] + [("s%d" % n, {"PD_STREAM": str(n)}, ["--threads", "20"]) for n in (1000, 10000, 100000)]
    r = {k: [] for k, _, _ in cases}
    for rep in range(3):
        for k, env, extra in cases:
            d = run(ds, env, extra); d.update(dataset=ds, variant=k, rep=rep); out.write(json.dumps(d) + "\n"); r[k].append(d)
    print(ds, "lines=%d" % r["serial"][0]["lines"], " | ".join("%s match=%.3f worst=%s" % (k, med(r[k], "match"),
          ("%.1fms" % (1000 * med(r[k], "worst"))) if k != "serial" else "-") for k, _, _ in cases), flush=True)
for ds, tau in (("OpenSSH", None), ("BGL", None), ("Thunderbird", None), ("Linux", "0.9"), ("Hadoop", "0.9")):
    r = {t: [] for t in ("16", "32", "64")}
    for rep in range(3):
        for t in r:
            r[t].append(run(ds, {"PD_ADAPT": t}, ["--threads", "20"], tau))
    print("thr", ds, tau or "default", " | ".join("%s match=%.3f" % (t, med(r[t], "match")) for t in r), flush=True)
