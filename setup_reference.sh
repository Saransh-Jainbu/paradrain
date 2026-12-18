#!/usr/bin/env bash
# Clones the Loghub-2.0 repository (reference Python Drain + 2k samples) at the commit we used.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p third_party
[ -d third_party/loghub-2.0 ] || git clone https://github.com/logpai/loghub-2.0.git third_party/loghub-2.0
git -C third_party/loghub-2.0 checkout ac4aad2ea86f561e5a0acbc6587fa28b487259f9
echo "reference ready: third_party/loghub-2.0"
echo "Python needs: pip install pandas regex numpy  (used by the reference Drain)"
