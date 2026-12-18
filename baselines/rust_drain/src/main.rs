//! Single-threaded Rust Drain baselines on the same input and preprocessing as ParaDrain:
//! header regex -> Content, masking regexes -> "<*>", then train every line.
//! Usage: rust_drain_baseline <drain3|logdrain|none> <config> <log> [--out templates.txt]
//! A "-pcre2" suffix (none-pcre2, drain3-pcre2) preprocesses with PCRE2 + JIT, the
//! engine ParaDrain uses, instead of the `regex` crate.
//! "none" stops after preprocessing. Time covers reading, preprocessing and training;
//! writing --out is excluded.
use std::io::{BufWriter, Write};
use std::time::Instant;

use regex::Regex;

struct Cfg {
    sources: (String, Vec<String>),
    format: Regex,
    rex: Vec<Regex>,
    depth: usize,
    st: f64,
    max_child: usize,
}

fn load(path: &str) -> Cfg {
    let (mut format, mut rex, mut depth, mut st, mut max_child) = (None, Vec::new(), 4, 0.5, 100);
    let mut sources = (String::new(), Vec::new());
    for line in std::fs::read_to_string(path).expect("config").lines() {
        let Some((k, v)) = line.split_once('\t') else { continue };
        match k {
            "format_regex" => {
                sources.0 = v.to_string();
                format = Some(Regex::new(v).expect("header regex"));
            }
            "rex" => {
                sources.1.push(v.to_string());
                rex.push(Regex::new(v).expect("masking regex"));
            }
            "depth" => depth = v.parse().unwrap(),
            "st" => st = v.parse().unwrap(),
            "max_child" => max_child = v.parse().unwrap(),
            _ => {}
        }
    }
    Cfg { sources, format: format.expect("format_regex"), rex, depth, st, max_child }
}

/// Calls `f` with the masked Content of every line that matches the header regex.
fn for_each_message(cfg: &Cfg, data: &str, mut f: impl FnMut(&str)) {
    let mut loc = cfg.format.capture_locations();
    let content = cfg
        .format
        .capture_names()
        .position(|n| n == Some("Content"))
        .expect("Content group");
    let mut buf = String::new();
    for raw in data.lines() {
        let line = raw.trim();
        if cfg.format.captures_read(&mut loc, line).is_none() {
            continue;
        }
        let Some((s, e)) = loc.get(content) else { continue };
        buf.clear();
        buf.push_str(&line[s..e]);
        for r in &cfg.rex {
            if let std::borrow::Cow::Owned(new) = r.replace_all(&buf, "<*>") {
                buf = new;
            }
        }
        f(&buf);
    }
}

fn pcre(pattern: &str) -> pcre2::bytes::Regex {
    pcre2::bytes::RegexBuilder::new()
        .utf(true)
        .ucp(true)
        .jit_if_available(true)
        .max_jit_stack_size(Some(8 << 20))
        .build(pattern)
        .expect("pcre2 pattern")
}

/// Same contract as `for_each_message`, with PCRE2 doing the regex work.
fn for_each_message_pcre2(cfg: &Cfg, data: &str, mut f: impl FnMut(&str)) {
    let format = pcre(&cfg.sources.0);
    let rex: Vec<_> = cfg.sources.1.iter().map(|p| pcre(p)).collect();
    let content = format
        .capture_names()
        .iter()
        .position(|n| n.as_deref() == Some("Content"))
        .expect("Content group");
    let mut loc = format.capture_locations();
    let (mut buf, mut next) = (String::new(), String::new());
    for raw in data.lines() {
        let line = raw.trim();
        if !matches!(format.captures_read(&mut loc, line.as_bytes()), Ok(Some(_))) {
            continue;
        }
        let Some((s, e)) = loc.get(content) else { continue };
        buf.clear();
        buf.push_str(&line[s..e]);
        for r in &rex {
            let mut last = 0;
            for m in r.find_iter(buf.as_bytes()) {
                let Ok(m) = m else { break };
                if last == 0 {
                    next.clear();
                }
                next.push_str(&buf[last..m.start()]);
                next.push_str("<*>");
                last = m.end();
            }
            if last > 0 {
                next.push_str(&buf[last..]);
                std::mem::swap(&mut buf, &mut next);
            }
        }
        f(&buf);
    }
}

fn write_out(path: &str, ids: &[u64], mut template: impl FnMut(u64) -> String) {
    let mut cache = std::collections::HashMap::new();
    let mut w = BufWriter::new(std::fs::File::create(path).expect("out"));
    for &id in ids {
        let t = cache.entry(id).or_insert_with(|| template(id));
        writeln!(w, "{t}").unwrap();
    }
}

fn main() {
    let a: Vec<String> = std::env::args().collect();
    let (lib, cfg, log) = (a[1].as_str(), load(&a[2]), &a[3]);
    let out = a.iter().position(|x| x == "--out").map(|i| a[i + 1].clone());
    let keep = out.is_some();

    let t0 = Instant::now();
    let bytes = std::fs::read(log).expect("log");
    let data = String::from_utf8_lossy(&bytes);
    let (mut lines, mut ids) = (0usize, Vec::<u64>::new());
    let name = lib;
    let (lib, use_pcre2) = match lib.strip_suffix("-pcre2") {
        Some(l) => (l, true),
        None => (lib, false),
    };
    let each = |f: &mut dyn FnMut(&str)| {
        if use_pcre2 {
            for_each_message_pcre2(&cfg, &data, f)
        } else {
            for_each_message(&cfg, &data, f)
        }
    };
    let report = |lines: usize, clusters: usize| {
        println!(
            "{{\"lib\":\"{name}\",\"lines\":{lines},\"clusters\":{clusters},\"total\":{:.6}}}",
            t0.elapsed().as_secs_f64()
        );
    };
    match lib {
        "none" => {
            let mut sink = 0usize;
            each(&mut |m| {
                lines += 1;
                sink += m.len();
            });
            report(lines, std::hint::black_box(sink).min(0));
        }
        "drain3" => {
            // Same tree depth as the benchmark settings: depth - 3 leading tokens route a line.
            let mut d = drain3::Drain::new(drain3::Config {
                depth: cfg.depth,
                sim_threshold: cfg.st,
                max_children: cfg.max_child,
                ..drain3::Config::default()
            })
            .expect("drain3 config");
            each(&mut |m| {
                lines += 1;
                let r = d.train(m);
                if keep {
                    ids.push(r.cluster_id.get());
                }
            });
            report(lines, d.len());
            if let Some(p) = out {
                write_out(&p, &ids, |id| {
                    d.cluster(drain3::ClusterId::new(id).unwrap()).unwrap().template().to_string()
                });
            }
        }
        "logdrain" => {
            // logdrain routes on depth - 2 tokens, hence depth - 1. No per-leaf eviction.
            let d = logdrain::Miner::builder()
                .depth(cfg.depth - 1)
                .sim_threshold(cfg.st)
                .max_clusters_per_leaf(usize::MAX >> 1)
                .build()
                .expect("logdrain config");
            each(&mut |m| {
                lines += 1;
                let r = d.add(m);
                if keep {
                    ids.push(r.cluster_id);
                }
            });
            report(lines, d.len());
            if let Some(p) = out {
                write_out(&p, &ids, |id| d.cluster(id).unwrap().template().to_string());
            }
        }
        _ => panic!("unknown library {lib}"),
    }
}
