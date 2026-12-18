#!/usr/bin/env bash
# Exactness of the rebuttal-phase variants (exp_rebuttal/build/paradrain) on all 14 datasets:
# adaptive speculation (PD_ADAPT = 16, 32, 64) and the streaming prototype (PD_STREAM = 1000, 100000),
# 20 threads. Compares the SHA-256 of the per-line templates with the Python reference digests
# in ref/full_ref.tsv and ref/spark_ref.tsv. Prints: dataset <TAB> variant <TAB> EXACT|DIFF <TAB> sha256
set -u
cd "$(dirname "$0")/.."
BIN=${BIN:-exp_rebuttal/build/paradrain}
declare -A REF
while IFS=$'\t' read -r d _ _ _ h; do REF[$d]=$h; done < <(cat ref/full_ref.tsv ref/spark_ref.tsv | grep -v '^DONE')
for d in Linux Proxifier Apache Zookeeper Mac Hadoop HealthApp OpenStack HPC OpenSSH BGL HDFS Thunderbird Spark; do
  f=data/$d/${d}_full.log
  [ -f "$f" ] || { echo "$d missing"; continue; }
  for v in adapt16 adapt32 adapt64 stream1000 stream100000; do
    case $v in adapt*) env="PD_ADAPT=${v#adapt}";; stream*) env="PD_STREAM=${v#stream}";; esac
    tmp=$(mktemp)
    env $env OMP_WAIT_POLICY=passive $BIN --config configs/$d.conf --input "$f" --threads 20 --json \
        --out >(sha256sum | cut -d' ' -f1 > "$tmp") > /dev/null 2>&1
    wait; sleep 0.3
    h=$(cat "$tmp"); rm -f "$tmp"
    [ "$h" = "${REF[$d]}" ] && r=EXACT || r=DIFF
    printf '%s\t%s\t%s\t%s\n' "$d" "$v" "$r" "$h"
  done
done
