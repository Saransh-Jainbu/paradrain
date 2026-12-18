# ParaDrain benchmark summary

Hardware: Intel i7-12700H laptop (6P+8E cores, 20 threads), 16 GB RAM. Medians of 3 runs.

## End-to-end on Loghub-2.0 (all output identical to reference Python Drain)

| Dataset | Lines | Templates | Python (s) | Serial C++ (s) | ParaDrain 20 thr (s) | vs Python | vs serial C++ | M lines/s |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Linux | 23,921 | 2,183 | 0.31 | 0.018 | 0.017 | 18x | 1.1x | 1.4 |
| Proxifier | 21,320 | 57 | 0.48 | 0.029 | 0.016 | 30x | 1.8x | 1.3 |
| Apache | 51,978 | 29 | 0.40 | 0.026 | 0.013 | 30x | 1.9x | 3.9 |
| Zookeeper | 74,273 | 172 | 0.66 | 0.042 | 0.019 | 34x | 2.2x | 3.9 |
| Mac | 100,314 | 16,482 | 2.06 | 0.096 | 0.037 | 55x | 2.6x | 2.7 |
| Hadoop | 179,993 | 458 | 1.83 | 0.119 | 0.037 | 50x | 3.2x | 4.9 |
| HealthApp | 212,394 | 29,019 | 0.81 | 0.092 | 0.051 | 16x | 1.8x | 4.2 |
| OpenStack | 207,632 | 7,221 | 18.29 | 0.475 | 0.187 | 98x | 2.5x | 1.1 |
| HPC | 429,988 | 189,304 | 4.55 | 0.153 | 0.062 | 73x | 2.5x | 6.9 |
| OpenSSH | 638,947 | 40 | 10.10 | 0.536 | 0.150 | 67x | 3.6x | 4.3 |
| BGL | 4,631,261 | 865 | 65.64 | 2.603 | 0.787 | 83x | 3.3x | 5.9 |
| HDFS | 11,167,740 | 46 | 178.34 | 9.736 | 2.464 | 72x | 4.0x | 4.5 |
| Thunderbird | 16,601,745 | 50,186 | 572.12 | 13.599 | 3.469 | 165x | 3.9x | 4.8 |
| **All** | 34,341,506 | | 855.6 | 27.52 | 7.31 | **117x** | **3.8x** | 4.7 |

## Strong scaling (compute time, s; speedup vs serial C++ in parentheses)

| Dataset | serial | t=1 | t=2 | t=4 | t=6 | t=8 | t=12 | t=16 | t=20 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| OpenSSH | 0.533 | 0.524 (1.0x) | 0.304 (1.8x) | 0.208 (2.6x) | 0.175 (3.0x) | 0.170 (3.1x) | 0.156 (3.4x) | 0.144 (3.7x) | 0.145 (3.7x) |
| BGL | 2.576 | 2.710 (1.0x) | 1.630 (1.6x) | 1.143 (2.3x) | 0.988 (2.6x) | 0.880 (2.9x) | 0.756 (3.4x) | 0.730 (3.5x) | 0.749 (3.4x) |
| HDFS | 9.691 | 9.506 (1.0x) | 5.673 (1.7x) | 3.898 (2.5x) | 3.230 (3.0x) | 2.887 (3.4x) | 2.470 (3.9x) | 2.349 (4.1x) | 2.388 (4.1x) |
| Thunderbird | 13.526 | 13.222 (1.0x) | 7.798 (1.7x) | 5.728 (2.4x) | 4.925 (2.7x) | 4.199 (3.2x) | 3.618 (3.7x) | 3.378 (4.0x) | 3.365 (4.0x) |

## Core-type affinity (taskset; compute time, s)

| Dataset | P6 | P12 | E8 | P6+E8 | all20 |
|---|---:|---:|---:|---:|---:|
| OpenSSH | 0.180 | 0.179 | 0.181 | 0.132 | 0.144 |
| BGL | 0.984 | 1.029 | 0.946 | 0.720 | 0.756 |
| HDFS | 3.219 | 3.326 | 3.059 | 2.295 | 2.360 |
| Thunderbird | 4.890 | 4.521 | 4.795 | 3.417 | 3.441 |

P6 = one thread per P-core; P12 = P-cores with hyperthreads; E8 = E-cores only.

## Ablation at 20 threads (match phase / compute, s)

| Dataset | full | no-spec | no-split | length-only |
|---|---:|---:|---:|---:|
| OpenSSH | 0.015 / 0.148 | 0.006 / 0.139 | 0.013 / 0.138 | 0.011 / 0.141 |
| BGL | 0.048 / 0.774 | 0.053 / 0.752 | 0.045 / 0.739 | 0.053 / 0.746 |
| HDFS | 0.054 / 2.368 | 0.072 / 2.381 | 0.063 / 2.309 | 0.075 / 2.325 |
| Thunderbird | 0.546 / 3.511 | 0.878 / 3.854 | 0.568 / 3.481 | 0.852 / 3.671 |

no-spec: large groups are matched serially (one thread each). no-split: only the exact length partition. length-only: neither.

