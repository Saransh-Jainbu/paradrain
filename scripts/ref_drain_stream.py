#!/usr/bin/env python3
"""Memory-lean runner for the reference Python Drain (Loghub-2.0 logparser).

The Drain algorithm itself is the reference code, called unchanged:
treeSearch, addSeqToPrefixTree, fastMatch, getTemplate, preprocess and the
header regex from generate_logformat_regex. Only I/O differs from upstream
LogParser.parse(): lines are streamed instead of loaded into a pandas
DataFrame (same filtering logic as log_to_dataframe), and instead of writing
CSVs we emit the SHA-256 of the per-line template stream
("<template>\\n" for every parsed line, in LineId order). That is exactly the
byte stream ParaDrain writes with --out, so equal digests mean identical output.

Usage: ref_drain_stream.py <Dataset> <log_file>
Prints: dataset, lines, clusters, parse seconds, sha256
"""
import array
import hashlib
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
BENCH = os.path.join(ROOT, "third_party", "loghub-2.0", "benchmark")
sys.path.insert(0, BENCH)

from old_benchmark.Drain_benchmark import benchmark_settings  # noqa: E402
from logparser.Drain.Drain import LogParser, Logcluster, Node  # noqa: E402


def run(dataset, log_file):
    s = benchmark_settings[dataset]
    p = LogParser(log_format=s["log_format"], depth=s["depth"], st=s["st"], rex=s["regex"], keep_para=False)
    headers, regex = p.generate_logformat_regex(s["log_format"])

    rootNode = Node()
    logCluL = []
    cluster_index = {}            # id(cluster) -> index in logCluL
    line_cluster = array.array("I")

    t0 = time.time()
    with open(log_file, "r") as fin:
        for line in fin:  # same lines as fin.readlines() (universal newlines)
            # --- log_to_dataframe() filtering, verbatim semantics
            try:
                match = regex.search(line.strip())
                message = [match.group(header) for header in headers]
            except Exception:
                continue
            content = message[headers.index("Content")]
            # --- parse() loop body, verbatim
            logmessageL = p.preprocess(content).strip().split()
            matchCluster = p.treeSearch(rootNode, logmessageL)
            if matchCluster is None:
                newCluster = Logcluster(logTemplate=logmessageL, logIDL=None)
                cluster_index[id(newCluster)] = len(logCluL)
                logCluL.append(newCluster)
                p.addSeqToPrefixTree(rootNode, newCluster)
                line_cluster.append(len(logCluL) - 1)
            else:
                newTemplate = p.getTemplate(logmessageL, matchCluster.logTemplate)
                if " ".join(newTemplate) != " ".join(matchCluster.logTemplate):
                    matchCluster.logTemplate = newTemplate
                line_cluster.append(cluster_index[id(matchCluster)])
    parse_sec = time.time() - t0

    rendered = [(" ".join(c.logTemplate) + "\n").encode("utf-8") for c in logCluL]
    h = hashlib.sha256()
    buf = []
    for ci in line_cluster:
        buf.append(rendered[ci])
        if len(buf) >= 65536:
            h.update(b"".join(buf))
            buf.clear()
    h.update(b"".join(buf))
    return len(line_cluster), len(logCluL), parse_sec, h.hexdigest()


def main():
    dataset, log_file = sys.argv[1:3]
    n, k, sec, digest = run(dataset, log_file)
    print(f"{dataset}\t{n}\t{k}\t{sec:.2f}\t{digest}", flush=True)


if __name__ == "__main__":
    main()
