#!/usr/bin/env bash
# Exactness on the full datasets: every mode/flag/thread combination must give the
# SHA-256 of the reference Python Drain (ref/full_ref.tsv). One line per run.
set -u
cd "$(dirname "$0")/.."
refs=$(cat ref/full_ref.tsv ref/spark_ref.tsv 2>/dev/null)
datasets=${DATASETS:-Linux Proxifier Apache Zookeeper Mac Hadoop HealthApp OpenStack HPC OpenSSH BGL HDFS Thunderbird}
configs=("--mode serial" "--threads 6" "--threads 20" "--threads 36" "--threads 96"
         "--threads 20 --no-split" "--threads 20 --no-spec" "--threads 20 --no-split --no-spec"
         "--threads 20 --spec-min 1")
for c in "${configs[@]}"; do
  for d in $datasets; do
    want=$(printf '%s\n' "$refs" | awk -F'\t' -v d="$d" '$1==d {print $5}')
    got=$(DATASETS=$d scripts/hash_full.sh $c | cut -f4)
    [ -n "$want" ] && [ "$got" = "$want" ] && r=EXACT || r=MISMATCH
    printf '%s\t%s\t%s\t%s\n' "$d" "$c" "$r" "$got"
  done
done
