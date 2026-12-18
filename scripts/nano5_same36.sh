#!/bin/bash
#SBATCH --job-name=paradrain-same36
#SBATCH --account=YOUR_ACCOUNT
#SBATCH --partition=dev
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --cpus-per-task=36
#SBATCH --gpus-per-node=3
#SBATCH --mem=72G
#SBATCH --time=00:30:00
#SBATCH --output=results/nano5same36-%j.out
#SBATCH --error=results/nano5same36-%j.err
#
# Every 36-core number in the paper from ONE job: end-to-end serial / 36 threads / drain3 (all 14),
# then strong scaling and the ablation on the four large datasets.
# CPU-only; 3 GPUs are requested only because dev allows <= 12 CPUs per GPU.
set -u
cd "$HOME/paradrain"
module load gcc/11.5.0
unset OMP_PLACES OMP_PROC_BIND
echo "node: $(hostname)  start: $(date)"
taskset -pc $$
lscpu | grep -E "NUMA node[0-9]"
RUST=baselines/rust_drain/target/release/rust_drain_baseline
[ -x $RUST ] || { echo "rust binary missing"; exit 1; }

echo "== end-to-end, interleaved repetitions"
python3 - <<'PY'
import json, subprocess
DS = "Linux Proxifier Apache Zookeeper Mac Hadoop HealthApp OpenStack HPC OpenSSH BGL HDFS Thunderbird Spark".split()
RUST = "baselines/rust_drain/target/release/rust_drain_baseline"
with open("results/nano5same36_e2e.jsonl", "w") as f:
    for ds in DS:
        cfg, log = "configs/%s.conf" % ds, "data/%s/%s_full.log" % (ds, ds)
        ours = ["build/paradrain", "--config", cfg, "--input", log, "--json"]
        for rep in range(3):
            for label, cmd in (("serial", ours + ["--mode", "serial"]), ("par-t36", ours + ["--threads", "36"]),
                               ("drain3-pcre2", [RUST, "drain3-pcre2", cfg, log]),
                               ("pre-pcre2", [RUST, "none-pcre2", cfg, log])):
                d = json.loads(subprocess.run(cmd, stdout=subprocess.PIPE, universal_newlines=True, check=True).stdout)
                d.update(dataset=ds, label=label, rep=rep)
                f.write(json.dumps(d) + "\n"); f.flush()
        print("timed", ds, flush=True)
PY

echo "== scaling and ablation"
rm -f results/nano5same36_scaling.jsonl
python3 scripts/bench.py --exp serial,scaling,ablation --datasets OpenSSH,BGL,HDFS,Thunderbird --reps 3 \
  --threads-list "1,2,4,8,12,16,24,32,36" --abl-threads 36 --out results/nano5same36_scaling.jsonl
echo "done: $(date)"
