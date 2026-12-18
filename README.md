# ParaDrain: exact parallel Drain log parsing

Code for the paper **"ParaDrain: Exact Parallel Log Template Mining on Multicore CPUs"**
(Saransh Jain, Anousha Singh; NTU Parallel Programming 2026, course conference, team 39).

ParaDrain is a shared-memory parallel implementation of the Drain log parser (He et al.,
ICWS 2017). For every line of all 14 Loghub-2.0 datasets (50.4M lines) its per-line template
is byte-identical to the reference Python Drain of Loghub-2.0.

## Quick start

```bash
sudo apt install g++ cmake libpcre2-dev python3 python3-pip git   # Ubuntu 22.04
pip install pandas regex numpy                                    # reference Drain only
./build.sh                  # builds build/paradrain
./setup_reference.sh        # clones Loghub-2.0 (reference Drain + 2k samples), pinned commit
./run_example.sh            # parses the 2k samples, checks exactness against ref/
```

`build.sh --all` also builds the experimental engines (`exp_rebuttal/`, `exp_chunkfix/`).

## Run

```bash
build/paradrain --config configs/HDFS.conf --input data/HDFS/HDFS_full.log --threads 20 --out templates.txt
```

Options: `--mode serial` (faithful serial C++ port, the baseline), `--threads N`,
`--no-split` (no token splitting), `--no-spec` (no speculation), `--spec-slots K`,
`--json` (machine-readable timings). `OMP_WAIT_POLICY` defaults to `passive`
(set by re-executing the binary). Do not set `OMP_PLACES` on clusters with
non-contiguous core allocation (see the paper, Sec. 3.4).

## Hardware and environment used for the paper

| | Laptop | Server |
|---|---|---|
| CPU | Intel Core i7-12700H, 6 P-cores (2 threads each) + 8 E-cores = 20 threads | 2 x Intel Xeon Platinum 8480+ (56 cores per socket); jobs used 36 or 96 cores of the 112 |
| RAM | 16 GB | shared cluster node (Slurm jobs, 72 to 192 GB requested) |
| OS | Ubuntu 22.04.5, Linux 6.8 | cluster node (Slurm) |
| Compiler | g++ 11.4.0 | g++ 11.5 |
| Build | CMake 3.22, `-O3 -march=native`, OpenMP | same |
| Regex | PCRE2 10.39 with JIT (`libpcre2-dev`) | same library |
| Python | 3.10.12 (reference Drain) | not used for timing |
| Rust | drain3 0.4.0, logdrain 0.3.2, rustc as in the paper, `target-cpu=native`, LTO | same |

All times in the paper are medians of 3 runs, end to end including memory-mapping the input and
excluding writing the output. `-march=native` means the binary must be built on the machine
that runs it. Timings depend on core binding, NUMA placement (one socket was 14 to 24% faster
than two) and, on the laptop, clock-speed reduction.

## Datasets

Full Loghub-2.0 datasets (Zenodo record 8275861, 50.4M lines in total) go to
`data/<Name>/<Name>_full.log`. `./get_data.sh` downloads them (several GB; run it yourself).
The 2k samples come with the Loghub-2.0 clone from `./setup_reference.sh`.
`python3 scripts/gen_configs.py` regenerates `configs/*.conf` (Drain parameters and regexes from
the Loghub-2.0 benchmark; the header regex comes from the reference code itself).

## Reproducing the paper

| What | How | Output |
|---|---|---|
| Exactness on 2k samples | `scripts/check_2k.sh` (needs `ref/`, or recreate with `scripts/ref_drain.py`) | OK per dataset and mode |
| Exactness on full datasets | `scripts/ref_drain_stream.py <Name> <log>` (reference SHA-256), `scripts/hash_full.sh` (ParaDrain SHA-256) | `results/verify_exact*.tsv`, `ref/full_ref.tsv` |
| End-to-end, scaling, ablation (laptop) | `python3 scripts/bench.py`, then `python3 scripts/summarize.py` | `results/bench.jsonl`, `results/summary.md`, `results/fig_*.pdf` |
| Server runs (Slurm) | `sbatch scripts/nano5_full.sh` (96 cores), `nano5_same36.sh`, `nano5_rust36.sh`, `nano5_weak.sh` | `results/nano5/*.jsonl` |
| Clock-speed probe (laptop) | `python3 scripts/freq_probe.py` | `results/freq_probe.tsv` |
| Weak scaling | `scripts/weak.py`, `scripts/nano5_weak.sh` | `results/nano5/nano5weak.jsonl`, `results/weak_laptop.jsonl` |
| Rust drain3 comparison | `cd baselines/rust_drain && cargo build --release` (see its README), `scripts/rust_agree.sh`, `python3 scripts/rust_bench.py` | `results/rust_bench.jsonl`, `results/nano5/nano5rust_*` |
| Strict-threshold runs | `exp_tau/` (`bench_tau.py`, `ref_tau.py`, `commit_split.py`) | `results/tau_*` |
| Rebuttal: adaptive speculation, slot cap vs chunk size, streaming | build `exp_rebuttal/`, run `exp_rebuttal/bench.py`, `bench2.py`, `results/rebuttal_bench.py`, `results/rebuttal_stream.py` | `results/rebuttal_*.jsonl` |
| Exactness of adaptive speculation and streaming (14 datasets x 5 variants = 70 runs) | build `exp_rebuttal/`, `scripts/rebuttal_exact.sh` | `results/rebuttal_exact.tsv` |
| Chunk-size variant exactness | build `exp_chunkfix/`, `scripts/chunkfix_exact.sh` | `results/chunkfix_exact.tsv` |

The Slurm scripts are examples from one cluster: replace `--account=YOUR_ACCOUNT`, the partition
and the GPU line with your own, since the cluster we used limits the cores per job by GPU count.

### Experimental engine (`exp_rebuttal/`)

A copy of the engine with environment switches, used only for the rebuttal experiments:
`PD_ADAPT=<templates per leaf>` (adaptive speculation; the paper's setting is 32), `PD_CHUNK`,
`PD_CAP` (slot cap and chunk size), `PD_LOG`, `PD_STREAM=<batch>` (streaming prototype:
matching only, preprocessing is done up front). These are prototypes: tuned on these datasets
and measured on the laptop only. The main engine in `src/` is the one used for the paper's tables.

### Exactness records

Files in `results/` named `verify_exact*.tsv`, `rebuttal_exact.tsv`, `chunkfix_exact.tsv`, `rust_drain3_exact.tsv`
and `tau_python_check.tsv` list dataset, configuration, `EXACT`/`DIFF` and the SHA-256 of the
per-line template output. A run is `EXACT` when its digest equals the reference digest.
Identical output means the same template for every line; cluster numbers are not compared.

## How it works (short)

1. **Parallel preprocessing**: memory-mapped input, parallel line split, header and masking
   regexes (PCRE2 JIT), tokenization with `str.split()` semantics, token interning.
2. **Exact partition**: lines are grouped by token count (length subtrees never interact);
   a group is split by its token only when provably order-independent (Lemma 2).
3. **Speculative batch matching**: for large groups, threads match batches against a snapshot,
   then commit in input order, checking only the templates in a per-leaf change log.

## Layout

```
src/            engine (main.cpp, corpus.cpp, drain.cpp, text.hpp, config.hpp)
configs/        per-dataset Drain parameters and regexes
scripts/        verification, benchmarking, figures, Slurm examples
ref/            reference outputs and SHA-256 digests
results/        raw benchmark and exactness records used in the paper
exp_*/          experimental engines and scripts (rebuttal and ablation)
baselines/      Rust drain3 / logdrain harness
```

## Citing

ParaDrain is a course conference paper (NTU Parallel Programming 2026, team 39), not a
published journal or conference paper. If you use the code, please cite it as in
`CITATION.cff` (GitHub shows a "Cite this repository" button), for example:

> Saransh Jain and Anousha Singh. ParaDrain: Exact Parallel Log Template Mining on
> Multicore CPUs. NTU Parallel Programming 2026 course project, 2026.

## License

Apache License 2.0 (see `LICENSE`). Redistributions must keep the copyright notice and the
`NOTICE` file. Third-party components (PCRE2, the Rust crates, Loghub-2.0 code and datasets) are
not included and keep their own licenses; see `NOTICE`.
