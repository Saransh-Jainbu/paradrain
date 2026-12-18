"""Per case: matching wall time and, for the slowest speculative unit, speculate vs commit time
(from the engine's PD_DEBUG timers). Median of 3 runs."""
import json, os, re, statistics, subprocess
CASES = [("Linux", "0.9"), ("Proxifier", "0.9"), ("Zookeeper", "0.9"), ("Hadoop", "0.9"),
         ("OpenSSH", "0.8"), ("OpenStack", "0.8"), ("OpenStack", "0.9"), ("OpenSSH", "0.9")]
env = dict(os.environ, PD_DEBUG="1")
with open("results/tau_commit_split.tsv", "w") as out:
    out.write("dataset\ttau\tmatch\tunit_wall\tspeculate\tcommit\tunit_lines\n")
    for ds, st in CASES:
        rows = []
        for rep in range(3):
            p = subprocess.run(["build/paradrain", "--config", "exp_tau/configs/%s_%s.conf" % (ds, st), "--input",
                                "data/%s/%s_full.log" % (ds, ds), "--threads", "20", "--json"], env=env,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True, check=True)
            match = json.loads(p.stdout)["match"]
            units = [(float(a) + float(b), float(a), float(b), int(n)) for n, a, b in
                     re.findall(r"spec n=(\d+) clusters=\d+ par=([\d.]+) commit=([\d.]+)", p.stderr)]
            if units:
                w, a, b, n = max(units)
                rows.append((match, w, a, b, n))
        if not rows:
            print(ds, st, "no unit above the 20 ms print threshold"); continue
        m = [statistics.median(r[i] for r in rows) for i in range(5)]
        out.write("%s\t%s\t%.3f\t%.3f\t%.3f\t%.3f\t%d\n" % (ds, st, *m)); out.flush()
        print("%-10s %s match=%.3f unit=%.3f (%.0f%% of match) speculate=%.3f commit=%.3f commit/match=%.0f%%" %
              (ds, st, m[0], m[1], 100 * m[1] / m[0], m[2], m[3], 100 * m[3] / m[0]), flush=True)
