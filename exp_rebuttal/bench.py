import json, os, subprocess, statistics, collections
B = "exp_rebuttal/build/paradrain"
def cfg(ds, tau=None):
    return "exp_tau/configs/%s_%s.conf" % (ds, tau) if tau else "configs/%s.conf" % ds
def run(ds, tau, T, env, extra):
    e = dict(os.environ, OMP_WAIT_POLICY="passive", **env)
    return json.loads(subprocess.run([B, "--config", cfg(ds, tau), "--input", "data/%s/%s_full.log" % (ds, ds),
        "--threads", str(T), "--json"] + extra, env=e, stdout=subprocess.PIPE, universal_newlines=True, check=True).stdout)
out = open("results/rebuttal_bench.jsonl", "w")
def study(name, cases, variants, reps=3):
    for ds, tau, T in cases:
        r = collections.defaultdict(list)
        for rep in range(reps):
            for v, env, extra in variants:
                d = run(ds, tau, T, env, extra); d.update(study=name, dataset=ds, tau=tau, T=T, variant=v, rep=rep)
                out.write(json.dumps(d) + "\n"); out.flush(); r[v].append(d)
        print(name, ds, tau or "default", "T=%d" % T, " | ".join("%s match=%.3f total=%.3f" % (v,
              statistics.median(x["match"] for x in r[v]), statistics.median(x["total"] for x in r[v])) for v, _, _ in variants), flush=True)
A = [("full", {}, []), ("nospec", {}, ["--no-spec"]), ("adapt", {"PD_ADAPT": "32"}, [])]
study("adapt", [(d, None, 20) for d in ("OpenSSH", "BGL", "HDFS", "Thunderbird")], A)
study("adapt", [("Linux", "0.9", 20), ("Hadoop", "0.9", 20), ("OpenSSH", "0.8", 20)], A)
study("split2", [(d, None, 2) for d in ("OpenSSH", "BGL", "HDFS", "Thunderbird")],
      [("base", {}, []), ("chunk", {"PD_CHUNK": "1"}, []), ("cap", {"PD_CAP": "1"}, []), ("both", {"PD_CHUNK": "1", "PD_CAP": "1"}, [])])
study("split20", [(d, None, 20) for d in ("OpenSSH", "BGL", "HDFS", "Thunderbird")], [("base", {}, []), ("chunk", {"PD_CHUNK": "1"}, [])])
