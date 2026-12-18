#!/usr/bin/env python3
"""Generate ParaDrain config files from the Loghub-2.0 Drain benchmark settings.

The header regex is generated with the reference implementation's own
generate_logformat_regex(), so the C++ side matches exactly the same pattern.

Config format (one directive per line, tab separated):
    format_regex<TAB><pattern>
    rex<TAB><pattern>          (zero or more, applied in order)
    depth<TAB><int>
    st<TAB><float literal>
    max_child<TAB><int>
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
BENCH = os.path.join(ROOT, "third_party", "loghub-2.0", "benchmark")
sys.path.insert(0, BENCH)

from old_benchmark.Drain_benchmark import benchmark_settings  # noqa: E402
from logparser.Drain.Drain import LogParser  # noqa: E402


def main():
    out_dir = os.path.join(ROOT, "configs")
    os.makedirs(out_dir, exist_ok=True)
    for name, s in benchmark_settings.items():
        parser = LogParser(log_format=s["log_format"], rex=s["regex"],
                           depth=s["depth"], st=s["st"])
        _, regex = parser.generate_logformat_regex(s["log_format"])
        lines = [f"format_regex\t{regex.pattern}"]
        lines += [f"rex\t{r}" for r in s["regex"]]
        lines += [f"depth\t{s['depth']}", f"st\t{repr(float(s['st']))}",
                  f"max_child\t{parser.maxChild}"]
        path = os.path.join(out_dir, f"{name}.conf")
        with open(path, "w") as f:
            f.write("\n".join(lines) + "\n")
        print("wrote", path)


if __name__ == "__main__":
    main()
