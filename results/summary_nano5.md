# ParaDrain benchmark summary

Hardware: Nano5 node, 2x Intel Xeon Platinum 8480+ (36 cores allocated: 18 per socket). Medians of 3 runs.

## End-to-end on Loghub-2.0 (all output identical to reference Python Drain)

| Dataset | Lines | Templates | Python (s) | Serial C++ (s) | ParaDrain 36 thr (s) | vs Python | vs serial C++ | M lines/s |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Linux | 23,921 | 2,183 | 0.31 | 0.024 | 0.030 | 10x | 0.8x | 0.8 |
| Proxifier | 21,320 | 57 | 0.48 | 0.034 | 0.021 | 23x | 1.6x | 1.0 |
| Apache | 51,978 | 29 | 0.40 | 0.036 | 0.016 | 25x | 2.2x | 3.2 |
| Zookeeper | 74,273 | 172 | 0.66 | 0.061 | 0.021 | 31x | 2.9x | 3.5 |
| Mac | 100,314 | 16,482 | 2.06 | 0.135 | 0.039 | 53x | 3.5x | 2.6 |
| Hadoop | 179,993 | 458 | 1.83 | 0.176 | 0.041 | 44x | 4.3x | 4.4 |
| HealthApp | 212,394 | 29,019 | 0.81 | 0.138 | 0.058 | 14x | 2.4x | 3.7 |
| OpenStack | 207,632 | 7,221 | 18.29 | 0.695 | 0.124 | 148x | 5.6x | 1.7 |
| HPC | 429,988 | 189,304 | 4.55 | 0.209 | 0.052 | 87x | 4.0x | 8.2 |
| OpenSSH | 638,947 | 40 | 10.10 | 0.723 | 0.074 | 136x | 9.7x | 8.6 |
| BGL | 4,631,261 | 865 | 65.64 | 3.971 | 0.378 | 173x | 10.5x | 12.2 |
| HDFS | 11,167,740 | 46 | 178.34 | 13.720 | 0.866 | 206x | 15.8x | 12.9 |
| Thunderbird | 16,601,745 | 50,186 | 572.12 | 19.219 | 1.357 | 422x | 14.2x | 12.2 |
| Spark | 16,075,117 | 259 | - | 14.395 | 1.847 | -x | 7.8x | 8.7 |
| **All** | 34,341,506 | | 855.6 | 39.14 | 3.08 | **278x** | **12.7x** | 11.2 |

## Strong scaling (compute time, s; speedup vs serial C++ in parentheses)

| Dataset | serial | t=1 | t=2 | t=4 | t=8 | t=12 | t=16 | t=24 | t=32 | t=36 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| OpenSSH | 0.719 | 0.719 (1.0x) | 0.385 (1.9x) | 0.212 (3.4x) | 0.120 (6.0x) | 0.089 (8.0x) | 0.081 (8.9x) | 0.075 (9.6x) | 0.076 (9.5x) | 0.070 (10.2x) |
| BGL | 3.951 | 3.920 (1.0x) | 2.498 (1.6x) | 1.173 (3.4x) | 0.670 (5.9x) | 0.488 (8.1x) | 0.403 (9.8x) | 0.439 (9.0x) | 0.455 (8.7x) | 0.355 (11.1x) |
| HDFS | 13.617 | 13.616 (1.0x) | 6.985 (1.9x) | 3.812 (3.6x) | 2.034 (6.7x) | 1.428 (9.5x) | 1.205 (11.3x) | 0.945 (14.4x) | 0.885 (15.4x) | 0.754 (18.1x) |
| Thunderbird | 19.012 | 18.819 (1.0x) | 10.941 (1.7x) | 6.461 (2.9x) | 3.440 (5.5x) | 2.391 (8.0x) | 1.868 (10.2x) | 1.500 (12.7x) | 1.331 (14.3x) | 1.230 (15.5x) |

## Core-type affinity (taskset; compute time, s)

| Dataset | P6 | P12 | E8 | P6+E8 | all20 |
|---|---:|---:|---:|---:|---:|
| OpenSSH | - | - | - | - | - |
| BGL | - | - | - | - | - |
| HDFS | - | - | - | - | - |
| Thunderbird | - | - | - | - | - |

P6 = one thread per P-core; P12 = P-cores with hyperthreads; E8 = E-cores only.

## Ablation at 36 threads (match phase / compute, s)

| Dataset | full | no-spec | no-split | length-only |
|---|---:|---:|---:|---:|
| OpenSSH | 0.017 / 0.073 | 0.003 / 0.057 | 0.014 / 0.099 | 0.005 / 0.056 |
| BGL | 0.053 / 0.340 | 0.040 / 0.333 | 0.048 / 0.330 | 0.040 / 0.329 |
| HDFS | 0.063 / 0.758 | 0.061 / 0.766 | 0.070 / 0.720 | 0.063 / 0.705 |
| Thunderbird | 0.350 / 1.215 | 0.989 / 1.883 | 0.353 / 1.212 | 0.988 / 1.856 |

no-spec: large groups are matched serially (one thread each). no-split: only the exact length partition. length-only: neither.

