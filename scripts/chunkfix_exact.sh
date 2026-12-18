#!/usr/bin/env bash
# Exactness check for the smaller-chunk speculation variant (paper Sec. 3.3).
# Runs exp_chunkfix/build/paradrain at each thread count, hashes the per-line
# template output, and compares it with the reference digest in
# results/verify_exact.tsv (the serial C++ port, itself checked against Python).
# Usage: scripts/chunkfix_exact.sh > results/chunkfix_exact.tsv
# Prints: dataset <TAB> threads <TAB> EXACT|DIFF <TAB> sha256
set -u
cd "$(dirname "$0")/.."
BIN=exp_chunkfix/build/paradrain
[ -x "$BIN" ] || { echo "build $BIN first (cmake -S exp_chunkfix -B exp_chunkfix/build)" >&2; exit 1; }
for d in ${DATASETS:-OpenSSH BGL HDFS Thunderbird}; do
  f=data/$d/${d}_full.log
  [ -f "$f" ] || { echo "missing $f" >&2; continue; }
  ref=$(awk -F'\t' -v d="$d" '$1==d && $2=="--mode serial" {print $4}' results/verify_exact.tsv)
  [ -n "$ref" ] || { echo "no reference digest for $d" >&2; continue; }
  for T in ${THREADS:-2 4 8 16 20}; do
    # Hash only the --out stream; stdout carries timing lines (same method as hash_full.sh).
    tmp=$(mktemp)
    "$BIN" --config configs/$d.conf --input "$f" --threads "$T" --json \
      --out >(sha256sum | cut -d' ' -f1 > "$tmp") > /dev/null
    wait
    sleep 0.2
    sha=$(cat "$tmp"); rm -f "$tmp"
    [ "$sha" = "$ref" ] && st=EXACT || st=DIFF
    printf '%s\t%s\t%s\t%s\n' "$d" "$T" "$st" "$sha"
  done
done
