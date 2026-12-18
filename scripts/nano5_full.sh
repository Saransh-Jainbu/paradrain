#!/bin/bash
#SBATCH --job-name=paradrain-full
#SBATCH --account=YOUR_ACCOUNT
#SBATCH --partition=dev
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --cpus-per-task=96
#SBATCH --gpus-per-node=8
#SBATCH --mem=192G
#SBATCH --time=01:00:00
#SBATCH --output=results/nano5full-%j.out
#SBATCH --error=results/nano5full-%j.err
#
# Full-node ParaDrain scaling on Nano5 (2x Xeon Platinum 8480+, 56 cores/socket).
# CPU-only workload; 8 GPUs are requested only because dev allows <= 12 CPUs per GPU.
set -u
cd "$HOME/paradrain"
module load gcc/11.5.0
unset OMP_PLACES OMP_PROC_BIND
NT=${SLURM_CPUS_PER_TASK:-96}
OUT=results/nano5full_bench.jsonl

echo "node: $(hostname)  cpus: $NT  start: $(date)"
lscpu | grep -E "Model name|Socket|NUMA node[0-9]"
taskset -pc $$
which numactl && numactl --hardware | head -4

# 1. sanity: threads must actually run in parallel, and output must stay exact
for t in 1 $NT; do
  build/paradrain --config configs/BGL.conf --input data/BGL/BGL_full.log --threads $t | sed -n 2p
done
DATASETS="BGL HDFS Thunderbird" scripts/hash_full.sh --threads "$NT" > results/nano5full_hash.tsv
join -t$'\t' <(cut -f1,5 ref/full_ref.tsv | grep -v DONE | sort) <(cut -f1,4 results/nano5full_hash.tsv | sort) \
  | awk -F'\t' '{print $1, ($2==$3 ? "EXACT" : "MISMATCH")}'

# 2. strong scaling to the full allocation
python3 scripts/bench.py --exp serial,scaling,ablation --datasets OpenSSH,BGL,HDFS,Thunderbird,Spark \
  --reps 3 --threads-list "1,2,4,8,16,24,32,48,64,80,$NT" --abl-threads "$NT" --out $OUT

# 3. NUMA: 48 threads on one socket (local memory) vs. spread over both sockets
if command -v numactl > /dev/null; then
  python3 - <<'EOF'
import json, subprocess, os
ROOT = os.getcwd()
alloc = sorted(os.sched_getaffinity(0))
s0 = [c for c in alloc if c < 56]
s1 = [c for c in alloc if c >= 56]
k = min(48, len(s0))
half = k // 2
variants = {
    "numa-1socket": (s0[:k], ["numactl", "--membind=0"]),
    "numa-2socket": (s0[:half] + s1[:k - half], ["numactl", "--interleave=all"]),
}
with open("results/nano5full_bench.jsonl", "a") as out:
    for ds in ["BGL", "HDFS", "Thunderbird"]:
        for label, (cpus, pre) in variants.items():
            for r in range(3):
                cmd = pre + ["taskset", "-c", ",".join(map(str, cpus)), "build/paradrain", "--config",
                             f"configs/{ds}.conf", "--input", f"data/{ds}/{ds}_full.log", "--json",
                             "--threads", str(len(cpus))]
                res = subprocess.run(cmd, stdout=subprocess.PIPE, universal_newlines=True, check=True)
                d = json.loads(res.stdout)
                d.update(dataset=ds, label=label, rep=r, args=" ".join(cmd[:3]), cpus=",".join(map(str, cpus)))
                out.write(json.dumps(d) + "\n"); out.flush()
                print(ds, label, r, round(d["compute"], 3), flush=True)
EOF
fi

echo "done: $(date)"
