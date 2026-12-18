// Drain log template mining: faithful serial port of the Loghub-2.0 reference
// (logparser/Drain/Drain.py) and the exact parallel ParaDrain engine.
#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "corpus.hpp"

namespace pd {

struct Params {
  int D;           // reference self.depth = depth - 2
  double st;
  int max_child;
  static Params from(const Config& c) { return {c.depth - 2, c.st, c.max_child}; }
};

struct Cluster {
  std::vector<uint32_t> tmpl;
  int32_t leaf = -1;
};

struct ParseResult {
  std::vector<Cluster> clusters;        // all clusters (global ids)
  std::vector<uint32_t> line_cluster;   // per parsed line -> cluster id
};

// One Drain prefix subtree, rooted at a node of layer d0 (layer 1 = length node).
// Running it over the lines that reach that node, in LineId order, reproduces
// exactly what the reference does inside that subtree.
class Subtree {
 public:
  Subtree(const Corpus& c, const Params& p, int d0);

  // Serially process lines (indices into corpus, increasing LineId order).
  void run_serial(const uint32_t* lines, size_t n, uint32_t* line_cluster);
  // Same result, but matching for batches of lines is computed speculatively in
  // parallel and committed in order (exact: invalidated results are recomputed).
  struct SpecStats { size_t ok = 0, patched = 0, redone = 0; };
  void run_speculative(const uint32_t* lines, size_t n, uint32_t* line_cluster, int threads,
                       SpecStats& st);

  std::vector<Cluster> clusters;
  // Serial processing until the leaves visited become large (>= thr templates on
  // average over a 2048-line window); returns the number of lines processed.
  size_t run_until_heavy(const uint32_t* lines, size_t n, uint32_t* line_cluster, size_t thr, size_t min_rest);
  size_t log_entries() const { size_t s = 0; for (auto& v : log_) s += v.size(); return s; }

 private:
  struct Node {
    std::unordered_map<uint32_t, int32_t> child;
    std::vector<int32_t> leaf;   // cluster ids (reference: childD turned into a list)
    bool is_leaf = false;
  };
  // node: node reached by routing (-1 = routing failed); cluster: matched
  // cluster or -1; change: matching would rewrite the template; sim/par:
  // score of the matched cluster.
  struct Found { int32_t node; int32_t cluster; bool change; int sim; int par; };

  int32_t route(const uint32_t* seq, int L) const;
  Found match_leaf(int32_t node, const uint32_t* seq, int L) const;
  Found search(const uint32_t* seq, int L) const { return match_leaf(route(seq, L), seq, L); }
  bool would_change(int32_t cid, const uint32_t* seq, int L) const;
  void add(int32_t cid, const uint32_t* seq, int L);
  int32_t new_child(int32_t parent, uint32_t key);
  void apply(uint32_t line, const Found& f, uint32_t* line_cluster_slot);
  // Re-validate a speculative result against changes made since `since`.
  bool revalidate(Found& f, const uint32_t* seq, int L, uint64_t since) const;

  const Corpus& c_;
  Params p_;
  int d0_;
  std::vector<Node> nodes_;
  // Per node: (stamp, cluster) for every cluster appended to the leaf or whose
  // template changed. Stamps increase monotonically within the subtree.
  std::vector<std::vector<std::pair<uint64_t, int32_t>>> log_;
  uint64_t stamp_ = 0;
};

ParseResult parse_serial(const Corpus& c, const Params& p, Timings& t);

struct ParallelOptions {
  int threads = 1;
  bool split_tokens = true;   // split length groups by leading tokens when provably exact
  bool speculate = true;      // speculative intra-group matching for large groups
  double big_fraction = 0.5;  // (unused, kept for CLI compatibility)
  size_t spec_min = 4096;     // units with at least this many lines run speculatively
  int spec_slots = 4;         // speculative units processed concurrently
};

struct ParallelStats {
  size_t groups = 0, big_groups = 0, largest_group = 0, spec_ok = 0, spec_patched = 0, spec_redo = 0;
};

ParseResult parse_parallel(const Corpus& c, const Params& p, const ParallelOptions& o, Timings& t,
                           ParallelStats& st);

// Streaming prototype: lines arrive in micro-batches of `batch` lines; one tree per message
// length persists across batches (Lemma 1), and large groups use speculation (Lemma 3).
// Preprocessing is done up front; only matching is driven batch by batch.
ParseResult parse_stream(const Corpus& c, const Params& p, const ParallelOptions& o, size_t batch,
                         Timings& t);

// Writes one template per parsed line (reference output format).
void write_templates(const Corpus& c, const ParseResult& r, const std::string& path, int threads);

}  // namespace pd
