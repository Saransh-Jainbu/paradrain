#!/usr/bin/env bash
# Downloads the full Loghub-2.0 datasets from Zenodo (record 8275861, several GB) and unpacks
# them to data/<Name>/<Name>_full.log. Run it yourself: it needs network access and disk space.
# If the file names inside the Zenodo record differ from <Name>.zip, download them by hand from
# https://zenodo.org/records/8275861 and unzip so that data/<Name>/<Name>_full.log exists.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p data
for d in Apache BGL Hadoop HDFS HealthApp HPC Linux Mac OpenSSH OpenStack Proxifier Spark Thunderbird Zookeeper; do
  [ -f data/$d/${d}_full.log ] && continue
  curl -L -o data/$d.zip "https://zenodo.org/records/8275861/files/$d.zip?download=1"
  unzip -o -q data/$d.zip -d data/
done
ls data/*/*_full.log
