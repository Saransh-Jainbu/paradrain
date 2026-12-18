# Rust Drain baselines (drain3 0.4.0, logdrain 0.3.2)

Build (rustc 1.100; needs system libpcre2-8):

    RUSTFLAGS="-C target-cpu=native" cargo build --release

Check output against the reference: `scripts/rust_agree.sh` (regex-crate preprocessing).
Time against ParaDrain: `python3 scripts/rust_bench.py` (writes results/rust_bench.jsonl).
Modes: drain3-pcre2 (the one reported in the paper), drain3, logdrain, none, none-pcre2.
