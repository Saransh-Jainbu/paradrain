#!/bin/bash
#SBATCH --job-name=paradrain-weak
#SBATCH --account=YOUR_ACCOUNT
#SBATCH --partition=dev
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --cpus-per-task=36
#SBATCH --gpus-per-node=3
#SBATCH --mem=72G
#SBATCH --time=00:15:00
#SBATCH --output=results/nano5weak-%j.out
#SBATCH --error=results/nano5weak-%j.err
# Weak scaling on 36 cores. CPU-only; 3 GPUs only because dev allows <= 12 CPUs per GPU.
set -u
cd "$HOME/paradrain"
module load gcc/11.5.0
unset OMP_PLACES OMP_PROC_BIND
echo "node: $(hostname)  start: $(date)"; taskset -pc $$
python3 scripts/weak.py 1,2,4,8,12,16,24,32,36 results/nano5weak.jsonl results/weaktmp
rm -rf results/weaktmp
echo "done: $(date)"
