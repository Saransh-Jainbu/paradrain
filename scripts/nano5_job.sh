#!/bin/bash
#SBATCH --job-name=paradrain
#SBATCH --account=YOUR_ACCOUNT
#SBATCH --partition=dev
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --cpus-per-task=36
#SBATCH --gpus-per-node=3
#SBATCH --mem=96G
#SBATCH --time=00:40:00
#SBATCH --output=results/nano5-%j.out
#SBATCH --error=results/nano5-%j.err
#
# ParaDrain on an NCHC Nano5 node (2x Xeon Platinum 8480+). CPU-only workload;
# GPUs are requested only because dev allows at most 12 CPUs per GPU.
set -u
cd "$HOME/paradrain"
module load gcc/11.5.0
# No OMP_PLACES/OMP_PROC_BIND: Slurm hands out a non-contiguous core set, and
# with places=cores libgomp bound every thread to the same core (job 507002).
unset OMP_PLACES OMP_PROC_BIND
NT=${SLURM_CPUS_PER_TASK:-36}

echo "node: $(hostname)  cpus: $NT  start: $(date)"
lscpu | grep -E "Model name|Socket|NUMA node[0-9]"
taskset -pc $$
python3 --version

# 1. unpack log files only (skip the large *_structured.csv files)
cd data
for z in *.zip; do
  d=${z%.zip}
  [ -s "$d/${d}_full.log" ] || unzip -o -q "$z" "$d/${d}_full.log"
done
cd ..
du -sh data/*/ | sort -h

# 2. exactness: parallel output hash vs reference Python Drain hashes (ref/full_ref.tsv);
#    Spark has no Python reference, so compare parallel against the serial C++ port.
[ -s results/nano5_hash_par.tsv ] || scripts/hash_full.sh --threads "$NT" > results/nano5_hash_par.tsv
grep -q Spark results/nano5_hash_par.tsv || DATASETS=Spark scripts/hash_full.sh --threads "$NT" >> results/nano5_hash_par.tsv
[ -s results/nano5_hash_spark_serial.tsv ] || DATASETS=Spark scripts/hash_full.sh --mode serial > results/nano5_hash_spark_serial.tsv
join -t$'\t' <(cut -f1,5 ref/full_ref.tsv | grep -v DONE | sort) <(cut -f1,4 results/nano5_hash_par.tsv | sort) \
  | awk -F'\t' '{print $1, ($2==$3 ? "EXACT" : "MISMATCH")}'
paste <(cut -f4 results/nano5_hash_spark_serial.tsv) <(grep Spark results/nano5_hash_par.tsv | cut -f4) \
  | awk '{print "Spark serial-vs-parallel", ($1==$2 ? "SAME" : "DIFF")}'

# 3. sanity check: threads must actually run in parallel
for t in 1 $NT; do
  build/paradrain --config configs/BGL.conf --input data/BGL/BGL_full.log --threads $t | sed -n 2p
done

# 4. benchmarks
TL="1,2,4,8,12,16,24,32,$NT"
python3 scripts/bench.py --exp serial,scaling,ablation --datasets OpenSSH,BGL,HDFS,Thunderbird,Spark \
  --reps 3 --threads-list "$TL" --abl-threads "$NT" --out results/nano5_bench.jsonl
python3 scripts/bench.py --exp serial,scaling \
  --datasets Linux,Proxifier,Apache,Zookeeper,Mac,Hadoop,HealthApp,OpenStack,HPC \
  --reps 3 --threads-list "$NT" --out results/nano5_bench.jsonl

echo "done: $(date)"
