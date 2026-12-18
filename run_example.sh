#!/usr/bin/env bash
# Quick check (about a minute, needs ./setup_reference.sh first): parses the 2k sample of
# every dataset with the serial and parallel engines and compares both with the reference
# output in ref/. Prints OK or DIFF for each. Then parses one 2k sample as a demo.
set -euo pipefail
cd "$(dirname "$0")"
[ -x build/paradrain ] || ./build.sh
bash scripts/check_2k.sh
build/paradrain --config configs/HDFS.conf --input third_party/loghub-2.0/2k_dataset/HDFS/HDFS_2k.log \
    --threads 4 --out out/HDFS_2k_templates.txt
echo "per-line templates written to out/HDFS_2k_templates.txt"
