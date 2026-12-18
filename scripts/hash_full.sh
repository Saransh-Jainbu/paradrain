#!/usr/bin/env bash
# Compute SHA-256 of ParaDrain's per-line template output on the full datasets.
# Usage: hash_full.sh <mode-args...>   e.g.  hash_full.sh --mode serial
#                                            hash_full.sh --threads 20
# Prints: dataset <TAB> lines <TAB> clusters <TAB> sha256
set -u
cd "$(dirname "$0")/.."
for d in ${DATASETS:-Linux Proxifier Apache Zookeeper Mac Hadoop HealthApp OpenStack HPC OpenSSH BGL HDFS Thunderbird}; do
  f=data/$d/${d}_full.log
  [ -f "$f" ] || continue
  tmp=$(mktemp)
  stats=$(build/paradrain --config configs/$d.conf --input "$f" --json "$@" --out >(sha256sum | cut -d' ' -f1 > "$tmp"))
  wait
  sleep 0.2
  python3 -c "import json,sys; d=json.loads(sys.argv[1]); print(f\"$d\t{d['lines']}\t{d['clusters']}\t$(cat $tmp)\")" "$stats"
  rm -f "$tmp"
done
