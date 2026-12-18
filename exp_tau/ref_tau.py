"""Run the reference Python Drain with an overridden similarity threshold."""
import os, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import ref_drain_stream as r
ds, log, st = sys.argv[1], sys.argv[2], float(sys.argv[3])
r.benchmark_settings[ds] = dict(r.benchmark_settings[ds], st=st)
n, k, sec, digest = r.run(ds, log)
print("%s\t%s\t%d\t%d\t%.2f\t%s" % (ds, sys.argv[3], n, k, sec, digest), flush=True)
