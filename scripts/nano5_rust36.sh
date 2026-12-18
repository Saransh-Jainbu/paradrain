#!/bin/bash
#SBATCH --job-name=paradrain-rust
#SBATCH --account=YOUR_ACCOUNT
#SBATCH --partition=dev
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --cpus-per-task=36
#SBATCH --gpus-per-node=3
#SBATCH --mem=72G
#SBATCH --time=00:18:00
#SBATCH --output=results/nano5rust-%j.out
#SBATCH --error=results/nano5rust-%j.err
#
# Rust drain3 (PCRE2 preprocessing) vs ParaDrain on 36 cores of a Nano5 node, plus peak memory.
# CPU-only; 3 GPUs are requested only because dev allows <= 12 CPUs per GPU.
set -u
cd "$HOME/paradrain"
module load gcc/11.5.0
unset OMP_PLACES OMP_PROC_BIND
export RUSTUP_HOME="$PWD/deps/rust/rustup" CARGO_HOME="$PWD/deps/rust/cargo"
export PATH="$CARGO_HOME/bin:$PATH"
export PKG_CONFIG_PATH="$PWD/deps/pcre2/lib/pkgconfig" PCRE2_SYS_STATIC=1
echo "node: $(hostname)  start: $(date)"; rustc --version; pkg-config --modversion libpcre2-8
(cd baselines/rust_drain && RUSTFLAGS="-C target-cpu=native" cargo build --release --offline 2>&1 | tail -5)
BIN=baselines/rust_drain/target/release/rust_drain_baseline
[ -x $BIN ] || { echo "BUILD FAILED"; exit 1; }
DS="Linux Proxifier Apache Zookeeper Mac Hadoop HealthApp OpenStack HPC OpenSSH BGL HDFS Thunderbird Spark"

echo "== peak memory (KiB) and timing, then output check"
python3 - <<'PY'
import json, os, subprocess, hashlib
DS = ("Linux Proxifier Apache Zookeeper Mac Hadoop HealthApp OpenStack HPC OpenSSH BGL HDFS Thunderbird Spark").split()
RUST = "baselines/rust_drain/target/release/rust_drain_baseline"
want = {}
for f in ("ref/full_ref.tsv", "ref/spark_ref.tsv"):
    for line in open(f):
        p = line.rstrip("\n").split("\t")
        if len(p) >= 5:
            want[p[0]] = p[4]

def cmds(ds):
    cfg, log = "configs/%s.conf" % ds, "data/%s/%s_full.log" % (ds, ds)
    ours = ["build/paradrain", "--config", cfg, "--input", log, "--json"]
    out = [("serial", ours + ["--mode", "serial"])]
    out += [("par-t%d" % t, ours + ["--threads", str(t)]) for t in (36,)]
    out += [("drain3-pcre2", [RUST, "drain3-pcre2", cfg, log]), ("pre-pcre2", [RUST, "none-pcre2", cfg, log])]
    return out

# timing first (interleaved repetitions, so that drift affects all systems equally)
with open("results/nano5rust_bench.jsonl", "w") as f:
    for ds in DS:
        for rep in range(3):
            for label, cmd in cmds(ds):
                res = subprocess.run(cmd, stdout=subprocess.PIPE, universal_newlines=True, check=True)
                d = json.loads(res.stdout)
                d.update(dataset=ds, label=label, rep=rep)
                f.write(json.dumps(d) + "\n"); f.flush()
        print("timed", ds, flush=True)

# peak resident memory, one run each
with open("results/nano5rust_mem.tsv", "w") as f:
    for ds in DS:
        for label, cmd in cmds(ds):
            if label not in ("serial", "par-t36", "drain3-pcre2"):
                continue
            res = subprocess.run(["/usr/bin/time", "-f", "%M"] + cmd, stdout=subprocess.DEVNULL,
                                 stderr=subprocess.PIPE, universal_newlines=True, check=True)
            kib = int(res.stderr.strip().split("\n")[-1])
            f.write("%s\t%s\t%d\n" % (ds, label, kib)); f.flush()
            print("mem", ds, label, kib, flush=True)
PY

echo "== drain3 output vs Python reference"
for d in $DS; do
  tmp=$(mktemp)
  $BIN drain3-pcre2 configs/$d.conf data/$d/${d}_full.log --out >(sha256sum | cut -d' ' -f1 > $tmp) > /dev/null
  wait; sleep 0.5
  want=$(cat ref/full_ref.tsv ref/spark_ref.tsv | awk -F'\t' -v d=$d '$1==d{print $5}')
  echo "$d $([ "$(cat $tmp)" = "$want" ] && echo SHA-EQUAL || echo differs)"; rm -f $tmp
done | tee results/nano5rust_exact.txt
echo "done: $(date)"
