# ParaDrain benchmark summary

Hardware: Nano5 full node, 96 cores. Medians of 3 runs.

## End-to-end on Loghub-2.0 (all output identical to reference Python Drain)

| Dataset | Lines | Templates | Python (s) | Serial C++ (s) | ParaDrain 96 thr (s) | vs Python | vs serial C++ | M lines/s |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| OpenSSH | 638,947 | 40 | 10.10 | 0.708 | 0.138 | 73x | 5.1x | 4.6 |
| BGL | 4,631,261 | 865 | 65.64 | 3.975 | 0.475 | 138x | 8.4x | 9.7 |
| HDFS | 11,167,740 | 46 | 178.34 | 13.698 | 0.703 | 254x | 19.5x | 15.9 |
| Thunderbird | 16,601,745 | 50,186 | 572.12 | 19.287 | 1.108 | 516x | 17.4x | 15.0 |
| Spark | 16,075,117 | 259 | - | 14.031 | 1.791 | -x | 7.8x | 9.0 |
| **All** | 33,039,693 | | 826.2 | 37.67 | 2.42 | **341x** | **15.5x** | 13.6 |

## Strong scaling (compute time, s; speedup vs serial C++ in parentheses)

| Dataset | serial | t=1 | t=2 | t=4 | t=8 | t=16 | t=24 | t=32 | t=48 | t=64 | t=80 | t=96 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| OpenSSH | 0.702 | 0.706 (1.0x) | 0.385 (1.8x) | 0.209 (3.4x) | 0.118 (6.0x) | 0.074 (9.5x) | 0.064 (10.9x) | 0.062 (11.4x) | 0.069 (10.1x) | 0.087 (8.1x) | 0.109 (6.4x) | 0.133 (5.3x) |
| BGL | 3.932 | 3.903 (1.0x) | 2.061 (1.9x) | 1.246 (3.2x) | 0.668 (5.9x) | 0.397 (9.9x) | 0.316 (12.4x) | 0.285 (13.8x) | 0.285 (13.8x) | 0.337 (11.7x) | 0.379 (10.4x) | 0.434 (9.1x) |
| HDFS | 13.600 | 13.591 (1.0x) | 7.112 (1.9x) | 4.216 (3.2x) | 2.176 (6.3x) | 1.116 (12.2x) | 0.828 (16.4x) | 0.702 (19.4x) | 0.611 (22.3x) | 0.611 (22.2x) | 0.599 (22.7x) | 0.630 (21.6x) |
| Thunderbird | 19.077 | 18.611 (1.0x) | 9.431 (2.0x) | 6.239 (3.1x) | 3.320 (5.7x) | 1.864 (10.2x) | 1.395 (13.7x) | 1.163 (16.4x) | 0.988 (19.3x) | 0.973 (19.6x) | 0.959 (19.9x) | 0.983 (19.4x) |

## Core-type affinity (taskset; compute time, s)

| Dataset | P6 | P12 | E8 | P6+E8 | all20 |
|---|---:|---:|---:|---:|---:|
| OpenSSH | - | - | - | - | - |
| BGL | - | - | - | - | - |
| HDFS | - | - | - | - | - |
| Thunderbird | - | - | - | - | - |

P6 = one thread per P-core; P12 = P-cores with hyperthreads; E8 = E-cores only.

## Ablation at 96 threads (match phase / compute, s)

| Dataset | full | no-spec | no-split | length-only |
|---|---:|---:|---:|---:|
| OpenSSH | 0.061 / 0.123 | 0.003 / 0.058 | 0.044 / 0.101 | 0.006 / 0.061 |
| BGL | 0.179 / 0.426 | 0.040 / 0.286 | 0.157 / 0.403 | 0.040 / 0.285 |
| HDFS | 0.171 / 0.621 | 0.058 / 0.522 | 0.167 / 0.569 | 0.061 / 0.448 |
| Thunderbird | 0.395 / 0.992 | 0.993 / 1.599 | 0.396 / 0.980 | 0.994 / 1.567 |

no-spec: large groups are matched serially (one thread each). no-split: only the exact length partition. length-only: neither.

