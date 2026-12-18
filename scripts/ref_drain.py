#!/usr/bin/env python3
"""Run the reference Python Drain (Loghub-2.0) and dump one template per parsed line.

Usage: ref_drain.py <Dataset> <log_file> <out_templates.txt>

The output file has one line per successfully parsed log line (LineId order):
the final EventTemplate of that line. This is the ground truth for exactness
checks of the C++ implementations.
"""
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
BENCH = os.path.join(ROOT, "third_party", "loghub-2.0", "benchmark")
sys.path.insert(0, BENCH)

from old_benchmark.Drain_benchmark import benchmark_settings  # noqa: E402
from logparser.Drain.Drain import LogParser  # noqa: E402


class DumpParser(LogParser):
    """Same algorithm; replaces CSV output with a plain per-line template dump."""

    def outputResult(self, logClustL):
        n = self.df_log.shape[0]
        templates = [None] * n
        for c in logClustL:
            t = " ".join(c.logTemplate)
            for lid in c.logIDL:
                templates[lid - 1] = t
        with open(self.dump_path, "w", encoding="utf-8") as f:
            for t in templates:
                f.write(t + "\n")
        self.num_clusters = len(logClustL)

    def parse(self, logName):  # quieter progress output than upstream
        import builtins
        real_print = builtins.print
        builtins.print = lambda *a, **k: None
        try:
            super().parse(logName)
        finally:
            builtins.print = real_print


def main():
    dataset, log_file, out_path = sys.argv[1:4]
    s = benchmark_settings[dataset]
    p = DumpParser(log_format=s["log_format"], indir=os.path.dirname(os.path.abspath(log_file)),
                   outdir="/tmp", depth=s["depth"], st=s["st"], rex=s["regex"], keep_para=False)
    p.dump_path = out_path
    t0 = time.time()
    p.parse(os.path.basename(log_file))
    dt = time.time() - t0
    print(f"{dataset}\tlines={p.df_log.shape[0]}\tclusters={p.num_clusters}\tseconds={dt:.2f}")


if __name__ == "__main__":
    main()
