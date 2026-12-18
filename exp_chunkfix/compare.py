import json, statistics, subprocess, collections
r = collections.defaultdict(list)
DS = ["OpenSSH", "BGL", "HDFS", "Thunderbird"]
with open("results/chunkfix_compare.jsonl", "w") as f:
    for ds in DS:
        for rep in range(3):
            for T in (2, 4, 8, 16, 20):
                for name, bin_, extra in (("old", "build/paradrain", []), ("new", "exp_chunkfix/build/paradrain", []),
                                          ("nospec", "build/paradrain", ["--no-spec"])):
                    cmd = [bin_, "--config", "configs/%s.conf" % ds, "--input", "data/%s/%s_full.log" % (ds, ds),
                           "--json", "--threads", str(T)] + extra
                    d = json.loads(subprocess.run(cmd, stdout=subprocess.PIPE, universal_newlines=True, check=True).stdout)
                    d.update(dataset=ds, variant=name, T=T, rep=rep)
                    f.write(json.dumps(d) + "\n")
                    r[(ds, T, name)].append(d)
        for T in (2, 4, 8, 16, 20):
            m = lambda n, k: statistics.median(x[k] for x in r[(ds, T, n)])
            print("%-12s T=%-2d match old %.3f new %.3f nospec %.3f | total old %.3f new %.3f (%+.1f%%)" % (
                ds, T, m("old", "match"), m("new", "match"), m("nospec", "match"), m("old", "total"), m("new", "total"),
                100 * (m("new", "total") / m("old", "total") - 1)), flush=True)
