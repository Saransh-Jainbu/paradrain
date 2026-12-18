#!/usr/bin/env bash
# Exactness check on the Loghub-2.0 2k samples: serial and parallel C++ output
# must be byte-identical to the reference Python Drain output in ref/.
set -u
cd "$(dirname "$0")/.."
BIN=build/paradrain
DATA=third_party/loghub-2.0/2k_dataset
mkdir -p out
fail=0
for d in Apache BGL Hadoop HDFS HealthApp HPC Linux Mac OpenSSH OpenStack Proxifier Spark Thunderbird Zookeeper; do
  for mode in serial parallel; do
    $BIN --config configs/$d.conf --input $DATA/$d/${d}_2k.log --mode $mode --threads 8 \
         --out out/${d}_2k.$mode.txt > /dev/null || { echo "$d $mode: RUN FAILED"; fail=1; continue; }
    if cmp -s out/${d}_2k.$mode.txt ref/${d}_2k.txt; then
      printf "%-12s %-8s OK\n" "$d" "$mode"
    else
      printf "%-12s %-8s MISMATCH (%s differing lines)\n" "$d" "$mode" \
        "$(diff <(cat -n out/${d}_2k.$mode.txt) <(cat -n ref/${d}_2k.txt) | grep -c '^<')"
      fail=1
    fi
  done
done
exit $fail
