// ParaDrain command-line driver.
//
//   paradrain --config C.conf --input file.log [--mode serial|parallel] [--threads N]
//             [--out templates.txt] [--no-split] [--no-spec] [--big-fraction F] [--json]
#include <omp.h>

#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>

#include "config.hpp"
#include "corpus.hpp"
#include "drain.hpp"

using namespace pd;

int main(int argc, char** argv) {
  // libgomp reads OMP_WAIT_POLICY at load time. Spin-waiting threads stall the
  // short speculative batches badly when all 20 hardware threads are in use and
  // anything else runs on the laptop, so default to passive and re-exec once.
  if (!getenv("OMP_WAIT_POLICY")) {
    setenv("OMP_WAIT_POLICY", "passive", 1);
    execv("/proc/self/exe", argv);  // only returns on failure; then continue as is
  }
  std::string conf, input, out, mode = "parallel";
  ParallelOptions po;
  po.threads = omp_get_max_threads();
  bool json = false;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    auto next = [&]() -> std::string {
      if (i + 1 >= argc) throw std::runtime_error("missing value for " + a);
      return argv[++i];
    };
    if (a == "--config") conf = next();
    else if (a == "--input") input = next();
    else if (a == "--out") out = next();
    else if (a == "--mode") mode = next();
    else if (a == "--threads") po.threads = std::stoi(next());
    else if (a == "--no-split") po.split_tokens = false;
    else if (a == "--no-spec") po.speculate = false;
    else if (a == "--big-fraction") po.big_fraction = std::stod(next());
    else if (a == "--spec-min") po.spec_min = std::stoul(next());
    else if (a == "--spec-slots") po.spec_slots = std::stoi(next());
    else if (a == "--json") json = true;
    else throw std::runtime_error("unknown argument " + a);
  }
  if (conf.empty() || input.empty()) {
    fprintf(stderr, "usage: paradrain --config C.conf --input file.log [--mode serial|parallel] "
                    "[--threads N] [--out file] [--no-split] [--no-spec] [--json]\n");
    return 2;
  }
  bool serial = mode == "serial";
  if (serial) po.threads = 1;

  Config cfg = Config::load(conf);
  Params prm = Params::from(cfg);
  Timings tm;

  double t_start = now_sec();
  MappedFile mf(input);
  tm.read = now_sec() - t_start;

  Corpus corpus = build_corpus(mf.data, mf.size, cfg, po.threads, tm);
  if (getenv("PD_PREONLY")) { printf("{\"preprocess\":%.6f,\"split\":%.6f}\n", tm.preprocess, tm.split); return 0; }
  ParallelStats ps;
  const char* stream = getenv("PD_STREAM");
  ParseResult res = serial ? parse_serial(corpus, prm, tm)
                    : stream ? parse_stream(corpus, prm, po, strtoul(stream, nullptr, 10), tm)
                             : parse_parallel(corpus, prm, po, tm, ps);
  double total = now_sec() - t_start;

  if (!out.empty()) {
    double t0 = now_sec();
    write_templates(corpus, res, out, po.threads);
    tm.output = now_sec() - t0;
  }

  double compute = tm.split + tm.preprocess + tm.partition + tm.match;
  if (json) {
    printf("{\"mode\":\"%s\",\"threads\":%d,\"lines\":%zu,\"raw_lines\":%zu,\"tokens\":%zu,"
           "\"clusters\":%zu,\"read\":%.6f,\"split\":%.6f,\"preprocess\":%.6f,\"partition\":%.6f,"
           "\"match\":%.6f,\"compute\":%.6f,\"total\":%.6f,\"output\":%.6f,\"groups\":%zu,"
           "\"big_groups\":%zu,\"largest_group\":%zu,\"spec_ok\":%zu,\"spec_patched\":%zu,\"spec_redo\":%zu,\"vocab\":%zu}\n",
           mode.c_str(), po.threads, corpus.num_lines(), corpus.raw_lines, corpus.tok.size(),
           res.clusters.size(), tm.read, tm.split, tm.preprocess, tm.partition, tm.match, compute, total,
           tm.output, ps.groups, ps.big_groups, ps.largest_group, ps.spec_ok, ps.spec_patched, ps.spec_redo,
           corpus.id2str.size());
  } else {
    printf("mode=%s threads=%d lines=%zu (raw %zu) tokens=%zu clusters=%zu\n", mode.c_str(), po.threads,
           corpus.num_lines(), corpus.raw_lines, corpus.tok.size(), res.clusters.size());
    printf("time: read=%.3f split=%.3f preprocess=%.3f partition=%.3f match=%.3f | compute=%.3f s "
           "(%.2f M lines/s) | output=%.3f\n",
           tm.read, tm.split, tm.preprocess, tm.partition, tm.match, compute,
           compute > 0 ? corpus.num_lines() / compute / 1e6 : 0.0, tm.output);
    if (!serial)
      printf("groups=%zu big=%zu largest=%zu spec_ok=%zu patched=%zu redo=%zu vocab=%zu\n", ps.groups,
             ps.big_groups, ps.largest_group, ps.spec_ok, ps.spec_patched, ps.spec_redo, corpus.id2str.size());
  }
  return 0;
}
