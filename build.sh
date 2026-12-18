#!/usr/bin/env bash
# Builds ParaDrain (build/paradrain). With --all it also builds the experimental
# engines used for the rebuttal experiments (exp_rebuttal/build, exp_chunkfix/build).
set -euo pipefail
cd "$(dirname "$0")"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
if [ "${1:-}" = "--all" ]; then
  for d in exp_rebuttal exp_chunkfix; do
    cmake -S $d -B $d/build -DCMAKE_BUILD_TYPE=Release
    cmake --build $d/build -j"$(nproc)"
  done
fi
echo "built: build/paradrain"
