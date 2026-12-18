#!/usr/bin/env bash
# Share of lines on which each Rust library ends with the same template as ParaDrain
# serial (= the reference Python Drain). Columns: dataset, lib, ref lines, ref
# templates, lib lines, lib templates, % identical lines.
set -u
cd "$(dirname "$0")/.."
BIN=baselines/rust_drain/target/release/rust_drain_baseline
tmp=$(mktemp -d)
for d in Linux Proxifier Apache Zookeeper Mac Hadoop HealthApp OpenStack HPC OpenSSH BGL HDFS Thunderbird Spark; do
  ref=$(build/paradrain --config configs/$d.conf --input data/$d/${d}_full.log --mode serial --json --out $tmp/ref.txt)
  for lib in drain3 logdrain; do
    res=$(timeout 3600 $BIN $lib configs/$d.conf data/$d/${d}_full.log --out $tmp/lib.txt) || { echo "$d $lib FAILED"; continue; }
    same=$(LC_ALL=C awk -v f="$tmp/lib.txt" '{ if ((getline o < f) > 0 && o "" == $0 "") s++ } END { printf "%.2f", NR ? 100*s/NR : 0 }' $tmp/ref.txt)
    python3 -c "import json,sys; r=json.loads(sys.argv[1]); l=json.loads(sys.argv[2]); print('$d','$lib',r['lines'],r['clusters'],l['lines'],l['clusters'],'$same',sep='\t')" "$ref" "$res"
  done
done
rm -rf "$tmp"
