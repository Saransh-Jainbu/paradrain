import json, subprocess, hashlib, statistics, collections, time
CASES = [("Hadoop", "0.9"), ("Proxifier", "0.9"), ("Linux", "0.9"), ("Zookeeper", "0.9"),
         ("OpenStack", "0.8"), ("OpenSSH", "0.8"), ("OpenStack", "0.9"), ("OpenSSH", "0.9")]
VAR = [("serial", ["--mode", "serial"]), ("full", ["--threads", "20"]), ("no-spec", ["--threads", "20", "--no-spec"]),
       ("no-split", ["--threads", "20", "--no-split"]), ("neither", ["--threads", "20", "--no-split", "--no-spec"])]
out = open("results/tau_bench.jsonl", "w")
for ds, st in CASES:
    base = ["build/paradrain", "--config", "exp_tau/configs/%s_%s.conf" % (ds, st), "--input",
            "data/%s/%s_full.log" % (ds, ds), "--json"]
    reps = 1 if (ds, st) == ("OpenSSH", "0.9") else 3
    runs = collections.defaultdict(list); digest = {}
    for rep in range(reps):
        for name, a in VAR:
            extra = []
            if rep == 0:
                extra = ["--out", "exp_tau/out.txt"]
            d = json.loads(subprocess.run(base + a + extra, stdout=subprocess.PIPE, universal_newlines=True, check=True).stdout)
            if rep == 0:
                h = hashlib.sha256()
                with open("exp_tau/out.txt", "rb") as f:
                    for b in iter(lambda: f.read(1 << 20), b""):
                        h.update(b)
                digest[name] = h.hexdigest()
            d.update(dataset=ds, st=st, variant=name, rep=rep)
            out.write(json.dumps(d) + "\n"); out.flush()
            runs[name].append(d)
    med = lambda n, k: statistics.median(x[k] for x in runs[n])
    exact = len(set(digest.values())) == 1
    f = runs["full"][0]
    print("%-10s %s exact=%s clusters=%d | " % (ds, st, exact, f["clusters"]) +
          " ".join("%s m=%.3f t=%.3f" % (n, med(n, "match"), med(n, "total")) for n, _ in VAR) +
          " | spec ok/patched/redo %s/%s/%s" % (f.get("spec_ok"), f.get("spec_patched"), f.get("spec_redo")), flush=True)
