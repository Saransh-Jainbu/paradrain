#include "drain.hpp"

#include <omp.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <memory>
#include <stdexcept>

namespace pd {

// ============================================================ Subtree (faithful port)

Subtree::Subtree(const Corpus& c, const Params& p, int d0) : c_(c), p_(p), d0_(d0) {
  nodes_.emplace_back();
  log_.emplace_back();
}

// Reference: the routing loop of treeSearch(), restricted to this subtree.
int32_t Subtree::route(const uint32_t* seq, int L) const {
  int32_t p = 0;
  int cd = d0_;
  for (int i = d0_ - 1; i < L; ++i) {
    if (cd >= p_.D || cd > L) break;
    const auto& ch = nodes_[p].child;
    auto it = ch.find(seq[i]);
    if (it != ch.end()) {
      p = it->second;
    } else {
      auto w = ch.find(WILD);
      if (w == ch.end()) return -1;
      p = w->second;
    }
    ++cd;
  }
  return p;
}

bool Subtree::would_change(int32_t cid, const uint32_t* seq, int L) const {
  const uint32_t* t = clusters[cid].tmpl.data();
  for (int k = 0; k < L; ++k)
    if (t[k] != WILD && t[k] != seq[k]) return true;
  return false;
}

static inline void score(const uint32_t* t, const uint32_t* seq, int L, int& sim, int& par) {
  sim = 0; par = 0;
  for (int k = 0; k < L; ++k) {
    if (t[k] == WILD) ++par;
    else if (t[k] == seq[k]) ++sim;
  }
}

// Reference: fastMatch() over the cluster list of `node`.
Subtree::Found Subtree::match_leaf(int32_t node, const uint32_t* seq, int L) const {
  if (node < 0) return {-1, -1, false, 0, 0};
  const Node& n = nodes_[node];
  if (!n.is_leaf) return {node, -1, false, 0, 0};  // reference: fastMatch over an empty dict
  // All templates in a leaf have length L, so comparing simTokens (integers)
  // orders candidates exactly as comparing simTokens / L (floats).
  int32_t best = -1;
  int max_sim = -1, max_par = -1;
  for (int32_t cid : n.leaf) {
    int sim, par;
    score(clusters[cid].tmpl.data(), seq, L, sim, par);
    if (sim > max_sim || (sim == max_sim && par > max_par)) {
      max_sim = sim; max_par = par; best = cid;
    }
  }
  if (best < 0 || double(max_sim) / double(L) < p_.st) return {node, -1, false, 0, 0};
  return {node, best, would_change(best, seq, L), max_sim, max_par};
}

int32_t Subtree::new_child(int32_t parent, uint32_t key) {
  int32_t idx = int32_t(nodes_.size());
  nodes_.emplace_back();
  log_.emplace_back();
  nodes_[parent].child.emplace(key, idx);
  return idx;
}

// Reference: addSeqToPrefixTree(), restricted to this subtree.
void Subtree::add(int32_t cid, const uint32_t* seq, int L) {
  const int mc = p_.max_child;
  int32_t p = 0;
  int cd = d0_;
  for (int i = d0_ - 1; i < L; ++i) {
    if (cd >= p_.D || cd > L) {
      Node& n = nodes_[p];
      n.is_leaf = true;
      n.leaf.push_back(cid);
      clusters[cid].leaf = p;
      log_[p].emplace_back(++stamp_, cid);
      break;
    }
    uint32_t tok = seq[i];
    auto& ch = nodes_[p].child;
    auto it = ch.find(tok);
    if (it != ch.end()) {
      p = it->second;
    } else {
      auto w = ch.find(WILD);
      bool has_w = w != ch.end();
      int32_t wnode = has_w ? w->second : -1;
      int sz = int(ch.size());
      if (!c_.has_digit[tok]) {
        if (has_w) {
          p = (sz < mc) ? new_child(p, tok) : wnode;
        } else {
          if (sz + 1 < mc) p = new_child(p, tok);
          else if (sz + 1 == mc) p = new_child(p, WILD);
          else throw std::logic_error("unreachable: full node without wildcard child");
        }
      } else {
        p = has_w ? wnode : new_child(p, WILD);
      }
    }
    ++cd;
  }
}

// Reference: body of the main loop in parse().
void Subtree::apply(uint32_t line, const Found& f, uint32_t* slot) {
  const uint32_t* seq = c_.line(line);
  int L = c_.len(line);
  if (f.cluster < 0) {
    int32_t cid = int32_t(clusters.size());
    clusters.push_back(Cluster{std::vector<uint32_t>(seq, seq + L), -1});
    add(cid, seq, L);
    *slot = uint32_t(cid);
  } else {
    if (f.change) {
      auto& t = clusters[f.cluster].tmpl;
      for (int k = 0; k < L; ++k)
        if (t[k] != seq[k]) t[k] = WILD;
      int32_t leaf = clusters[f.cluster].leaf;
      log_[leaf].emplace_back(++stamp_, f.cluster);
    }
    *slot = uint32_t(f.cluster);
  }
}

void Subtree::run_serial(const uint32_t* lines, size_t n, uint32_t* line_cluster) {
  for (size_t j = 0; j < n; ++j) {
    uint32_t li = lines[j];
    apply(li, search(c_.line(li), c_.len(li)), &line_cluster[li]);
  }
}

// A speculative result f was computed against the state at stamp `since`.
// Bring it up to date. Returns false if it had to be recomputed from scratch.
//
// Routing depends only on the tree's internal nodes, so it is simply redone
// (at most D-1 hash lookups). If the line still lands in the same leaf, the
// only clusters whose score can differ from the snapshot are those appended to
// the leaf or whose template changed since `since` (the leaf log). All other
// clusters scored no better than the snapshot winner b, so the new winner is
// the best of {b} and the changed clusters, ordered as fastMatch does:
// higher sim, then higher par, then earlier in the leaf list (smaller id).
// If b itself changed we fall back to a full fastMatch.
bool Subtree::revalidate(Found& f, const uint32_t* seq, int L, uint64_t since) const {
  int32_t node = route(seq, L);
  if (node != f.node) { f = match_leaf(node, seq, L); return false; }
  if (node < 0 || !nodes_[node].is_leaf) return true;
  const auto& lg = log_[node];
  size_t k = lg.size();
  while (k > 0 && lg[k - 1].first > since) --k;
  if (k == lg.size()) return true;  // nothing changed in this leaf
  if (lg.size() - k > nodes_[node].leaf.size()) { f = match_leaf(node, seq, L); return false; }
  for (size_t j = k; j < lg.size(); ++j)
    if (lg[j].second == f.cluster) { f = match_leaf(node, seq, L); return false; }
  int32_t best = f.cluster;
  int bs = f.sim, bp = f.par;
  for (size_t j = k; j < lg.size(); ++j) {
    int32_t cid = lg[j].second;
    int s, pp;
    score(clusters[cid].tmpl.data(), seq, L, s, pp);
    if (double(s) / double(L) < p_.st) continue;  // cannot win (winner must reach st)
    if (best < 0 || s > bs || (s == bs && (pp > bp || (pp == bp && cid < best)))) {
      best = cid; bs = s; bp = pp;
    }
  }
  if (best != f.cluster) {
    f.cluster = best; f.sim = bs; f.par = bp;
    f.change = would_change(best, seq, L);
  }
  return true;
}

size_t Subtree::run_until_heavy(const uint32_t* lines, size_t n, uint32_t* line_cluster, size_t thr,
                                size_t min_rest) {
  size_t scanned = 0;
  for (size_t j = 0; j < n; ++j) {
    uint32_t li = lines[j];
    Found f = search(c_.line(li), c_.len(li));
    if (f.node >= 0 && nodes_[f.node].is_leaf) scanned += nodes_[f.node].leaf.size();
    apply(li, f, &line_cluster[li]);
    if ((j & 2047) == 2047) {
      if (scanned >= thr * 2048 && n - j - 1 >= min_rest) return j + 1;
      scanned = 0;
    }
  }
  return n;
}

void Subtree::run_speculative(const uint32_t* lines, size_t n, uint32_t* line_cluster, int threads,
                              SpecStats& st) {
  std::vector<Found> spec;
  double tpar = 0, tcom = 0;
  static const bool dbg = getenv("PD_DEBUG") != nullptr;
  size_t B = 256;
  size_t i = 0;
  while (i < n) {
    size_t e = std::min(n, i + B), m = e - i;
    uint64_t since = stamp_;
    spec.resize(m);
    double ta = now_sec();
    // Speculate: read-only matching against the current state.
static const bool small_chunk = getenv("PD_CHUNK") != nullptr;
    const int chunk = small_chunk ? int(std::max<size_t>(16, std::min<size_t>(256, m / (4 * size_t(threads))))) : 256;
#pragma omp parallel for schedule(dynamic, chunk) num_threads(threads)
    for (size_t j = 0; j < m; ++j) {
      uint32_t li = lines[i + j];
      spec[j] = search(c_.line(li), c_.len(li));
    }
    double tb = now_sec();
    tpar += tb - ta;
    // Commit in LineId order, patching results whose inputs changed.
    size_t redone = 0, patched = 0;
    for (size_t j = 0; j < m; ++j) {
      uint32_t li = lines[i + j];
      Found f = spec[j];
      if (stamp_ != since) {
        if (!revalidate(f, c_.line(li), c_.len(li), since)) ++redone;
        else if (f.cluster != spec[j].cluster || f.change != spec[j].change) ++patched;
      }
      apply(li, f, &line_cluster[li]);
    }
    tcom += now_sec() - tb;
    st.redone += redone;
    st.patched += patched;
    st.ok += m - redone - patched;
    if (redone * 20 < m) B = std::min<size_t>(B * 2, 1 << 16);
    else if (redone * 2 > m) B = std::max<size_t>(B / 2, 64);
    i = e;
  }
  if (dbg && tpar + tcom > 0.02)
    fprintf(stderr, "    spec n=%zu clusters=%zu par=%.3f commit=%.3f ok=%zu patched=%zu redone=%zu\n", n,
            clusters.size(), tpar, tcom, st.ok, st.patched, st.redone);
}

// ============================================================ serial driver

ParseResult parse_serial(const Corpus& c, const Params& p, Timings& tm) {
  double t0 = now_sec();
  size_t n = c.num_lines();
  ParseResult r;
  r.line_cluster.assign(n, 0);
  // Root of the reference tree: one child per message length.
  std::unordered_map<int, size_t> by_len;
  std::vector<std::unique_ptr<Subtree>> trees;
  std::vector<uint32_t> tree_of(n);
  for (size_t i = 0; i < n; ++i) {
    int L = c.len(i);
    auto it = by_len.find(L);
    size_t ti;
    if (it == by_len.end()) {
      ti = trees.size();
      by_len.emplace(L, ti);
      trees.push_back(std::make_unique<Subtree>(c, p, 1));
    } else {
      ti = it->second;
    }
    uint32_t li = uint32_t(i);
    trees[ti]->run_serial(&li, 1, r.line_cluster.data());
    tree_of[i] = uint32_t(ti);
  }
  std::vector<uint32_t> base(trees.size() + 1, 0);
  for (size_t t = 0; t < trees.size(); ++t) base[t + 1] = base[t] + uint32_t(trees[t]->clusters.size());
  r.clusters.reserve(base.back());
  for (auto& t : trees)
    for (auto& cl : t->clusters) r.clusters.push_back(std::move(cl));
  for (size_t i = 0; i < n; ++i) r.line_cluster[i] += base[tree_of[i]];
  tm.match = now_sec() - t0;
  return r;
}

// ============================================================ parallel driver

namespace {

struct Unit {
  uint32_t* lines;  // indices of lines in this unit, increasing LineId
  size_t n;
  int d0;           // layer of the subtree root
};

// Recursively split a unit by the token at the next tree layer whenever the
// reference would give every distinct token its own child at that node:
// no token has digits (they would be sent to "<*>"), no token is "<*>" itself,
// and there are at most max_child-1 distinct tokens (so no "<*>" child is ever
// created). Then routing at this node depends only on the token, independent
// of processing order, and sibling subtrees never interact.
void split_unit(const Corpus& c, const Params& p, Unit u, std::vector<uint32_t>& tmp,
                std::vector<Unit>& out) {
  for (;;) {
    int L = c.len(u.lines[0]);
    int cd = u.d0;
    if (cd >= p.D || cd > L || u.n < 2) { out.push_back(u); return; }
    int pos = cd - 1;
    std::unordered_map<uint32_t, uint32_t> idx;  // token -> bucket
    std::vector<size_t> cnt;
    bool ok = true;
    for (size_t j = 0; j < u.n; ++j) {
      uint32_t t = c.line(u.lines[j])[pos];
      auto it = idx.find(t);
      if (it == idx.end()) {
        if (t == WILD || c.has_digit[t] || int(idx.size()) + 1 > p.max_child - 1) { ok = false; break; }
        idx.emplace(t, uint32_t(cnt.size()));
        cnt.push_back(1);
      } else {
        ++cnt[it->second];
      }
    }
    if (!ok) { out.push_back(u); return; }
    if (cnt.size() == 1) { ++u.d0; continue; }  // single child: descend without reordering
    // Stable partition into buckets.
    std::vector<size_t> start(cnt.size() + 1, 0);
    for (size_t b = 0; b < cnt.size(); ++b) start[b + 1] = start[b] + cnt[b];
    tmp.resize(u.n);
    std::vector<size_t> pos_b(start.begin(), start.end() - 1);
    for (size_t j = 0; j < u.n; ++j) {
      uint32_t t = c.line(u.lines[j])[pos];
      tmp[pos_b[idx[t]]++] = u.lines[j];
    }
    std::memcpy(u.lines, tmp.data(), u.n * sizeof(uint32_t));
    for (size_t b = 0; b < cnt.size(); ++b)
      split_unit(c, p, Unit{u.lines + start[b], cnt[b], u.d0 + 1}, tmp, out);
    return;
  }
}

}  // namespace

ParseResult parse_parallel(const Corpus& c, const Params& p, const ParallelOptions& o, Timings& tm,
                           ParallelStats& st) {
  const int T = o.threads;
  const size_t n = c.num_lines();
  ParseResult r;
  r.line_cluster.assign(n, 0);
  if (n == 0) return r;

  // ---- 1. stable partition by message length (layer 1 of the tree)
  double t0 = now_sec();
  int maxL = 0;
#pragma omp parallel for reduction(max : maxL) num_threads(T)
  for (size_t i = 0; i < n; ++i) maxL = std::max(maxL, c.len(i));
  const size_t K = size_t(maxL) + 1;
  std::vector<uint32_t> order(n);
  std::vector<size_t> len_start(K + 1, 0);
  {
    std::vector<std::vector<size_t>> hist(T, std::vector<size_t>(K, 0));
#pragma omp parallel num_threads(T)
    {
      int t = omp_get_thread_num();
      size_t b = n * t / T, e = n * (t + 1) / T;
      auto& h = hist[t];
      for (size_t i = b; i < e; ++i) ++h[c.len(i)];
#pragma omp barrier
#pragma omp single
      {
        size_t acc = 0;
        for (size_t L = 0; L < K; ++L) {
          len_start[L] = acc;
          for (int tt = 0; tt < T; ++tt) { size_t v = hist[tt][L]; hist[tt][L] = acc; acc += v; }
        }
        len_start[K] = acc;
      }
      for (size_t i = b; i < e; ++i) order[h[c.len(i)]++] = uint32_t(i);
    }
  }
  std::vector<Unit> top;
  for (size_t L = 0; L < K; ++L)
    if (len_start[L + 1] > len_start[L])
      top.push_back(Unit{order.data() + len_start[L], len_start[L + 1] - len_start[L], 1});

  // ---- 2. exact token-level splitting
  std::vector<Unit> units;
  if (o.split_tokens) {
    std::sort(top.begin(), top.end(), [](const Unit& a, const Unit& b) { return a.n > b.n; });
    std::vector<std::vector<Unit>> part(T);
#pragma omp parallel num_threads(T)
    {
      std::vector<uint32_t> tmp;
      auto& mine = part[omp_get_thread_num()];
#pragma omp for schedule(dynamic, 1)
      for (size_t k = 0; k < top.size(); ++k) split_unit(c, p, top[k], tmp, mine);
    }
    for (auto& v : part) units.insert(units.end(), v.begin(), v.end());
  } else {
    units = top;
  }
  std::sort(units.begin(), units.end(), [](const Unit& a, const Unit& b) { return a.n > b.n; });
  tm.partition = now_sec() - t0;

  // ---- 3. match.
  // Units smaller than spec_min run serially, many at once. Every larger unit
  // runs speculatively with all threads, one unit at a time. (A unit's cost
  // depends on how many templates its leaves accumulate, which its line count
  // and even its prefix do not predict, so all non-trivial units speculate;
  // the per-unit overhead is a few parallel regions.) Exact in both cases.
  t0 = now_sec();
  const bool dbg = getenv("PD_DEBUG") != nullptr;
  const size_t U = units.size();
  st.groups = U;
  st.largest_group = U ? units[0].n : 0;
  std::vector<std::unique_ptr<Subtree>> trees(U);
  for (size_t k = 0; k < U; ++k) trees[k] = std::make_unique<Subtree>(c, p, units[k].d0);
  const bool spec = o.speculate && T > 1;
  size_t nbig = 0;  // units are sorted by size, descending
  if (spec)
    while (nbig < U && units[nbig].n >= o.spec_min) ++nbig;
  st.big_groups = nbig;
const char* adapt = getenv("PD_ADAPT");
  std::vector<size_t> done(U, 0);
  if (adapt && nbig) {
    const size_t thr = strtoul(adapt, nullptr, 10);
#pragma omp parallel for schedule(dynamic, 1) num_threads(T)
    for (size_t k = 0; k < U; ++k)
      done[k] = trees[k]->run_until_heavy(units[k].lines, units[k].n, r.line_cluster.data(), thr, o.spec_min);
  } else {
#pragma omp parallel for schedule(dynamic, 1) num_threads(T)
    for (size_t k = nbig; k < U; ++k)
      trees[k]->run_serial(units[k].lines, units[k].n, r.line_cluster.data());
  }
  if (dbg) fprintf(stderr, "  small units (%zu) %.3f s\n", U - nbig, now_sec() - t0);
  // Speculative units: `slots` of them run concurrently with T/slots threads
  // each, so that their serial commit phases overlap.
  const int slots = std::max(1, std::min<int>(getenv("PD_CAP") ? std::min(o.spec_slots, T) : o.spec_slots, int(nbig)));
  const int inner = std::max(1, T / slots);
  omp_set_max_active_levels(2);
  std::vector<Subtree::SpecStats> sstats(nbig);
#pragma omp parallel for schedule(dynamic, 1) num_threads(slots) if (slots > 1)
  for (size_t k = 0; k < nbig; ++k) {
    double ta = now_sec();
    if (units[k].n > done[k])
      trees[k]->run_speculative(units[k].lines + done[k], units[k].n - done[k], r.line_cluster.data(), inner, sstats[k]);
    if (dbg && now_sec() - ta > 0.02)
      fprintf(stderr, "  spec unit n=%zu L=%d clusters=%zu %.3f s\n", units[k].n, c.len(units[k].lines[0]),
              trees[k]->clusters.size(), now_sec() - ta);
  }
  for (auto& ss : sstats) { st.spec_ok += ss.ok; st.spec_patched += ss.patched; st.spec_redo += ss.redone; }
  if (dbg) fprintf(stderr, "  match phases done %.3f s\n", now_sec() - t0);

  if (getenv("PD_LOG")) {
    size_t e = 0, cl = 0;
    for (size_t k = 0; k < U; ++k) { e += trees[k]->log_entries(); cl += trees[k]->clusters.size(); }
    fprintf(stderr, "LOG entries=%zu clusters=%zu bytes=%zu\n", e, cl, e * sizeof(std::pair<uint64_t, int32_t>));
  }
  // ---- 4. merge cluster ids
  std::vector<size_t> base(units.size() + 1, 0);
  for (size_t k = 0; k < U; ++k) base[k + 1] = base[k] + trees[k]->clusters.size();
  r.clusters.resize(base.back());
#pragma omp parallel for schedule(dynamic, 1) num_threads(T)
  for (size_t k = 0; k < units.size(); ++k) {
    auto& cl = trees[k]->clusters;
    for (size_t j = 0; j < cl.size(); ++j) r.clusters[base[k] + j] = std::move(cl[j]);
    for (size_t j = 0; j < units[k].n; ++j) r.line_cluster[units[k].lines[j]] += uint32_t(base[k]);
  }
  tm.match = now_sec() - t0;
  return r;
}

ParseResult parse_stream(const Corpus& c, const Params& p, const ParallelOptions& o, size_t batch,
                         Timings& tm) {
  const size_t n = c.num_lines();
  const int T = o.threads;
  ParseResult r;
  r.line_cluster.assign(n, 0);
  double t0 = now_sec(), worst = 0;
  std::vector<std::unique_ptr<Subtree>> tree;   // indexed by length
  std::vector<std::vector<uint32_t>> group;     // this batch's lines per length
  std::vector<int> active;
  size_t nb = 0;
  for (size_t b = 0; b < n; b += batch, ++nb) {
    double ta = now_sec();
    const size_t e = std::min(n, b + batch);
    for (int L : active) group[L].clear();
    active.clear();
    for (size_t i = b; i < e; ++i) {
      size_t L = size_t(c.len(i));
      if (L >= group.size()) { group.resize(L + 1); tree.resize(L + 1); }
      if (group[L].empty()) active.push_back(int(L));
      group[L].push_back(uint32_t(i));
    }
    for (int L : active)
      if (!tree[L]) tree[L] = std::make_unique<Subtree>(c, p, 1);
#pragma omp parallel for schedule(dynamic, 1) num_threads(T) if (e - b >= 2048 && active.size() > 1)
    for (size_t k = 0; k < active.size(); ++k) {
      int L = active[k];
      if (group[L].size() < o.spec_min)
        tree[L]->run_serial(group[L].data(), group[L].size(), r.line_cluster.data());
    }
    for (int L : active)
      if (group[L].size() >= o.spec_min) {
        Subtree::SpecStats st;
        tree[L]->run_speculative(group[L].data(), group[L].size(), r.line_cluster.data(), T, st);
      }
    worst = std::max(worst, now_sec() - ta);
  }
  std::vector<uint32_t> base(tree.size() + 1, 0);
  for (size_t L = 0; L < tree.size(); ++L)
    base[L + 1] = base[L] + uint32_t(tree[L] ? tree[L]->clusters.size() : 0);
  r.clusters.resize(base.back());
  for (size_t L = 0; L < tree.size(); ++L)
    if (tree[L])
      for (size_t j = 0; j < tree[L]->clusters.size(); ++j) r.clusters[base[L] + j] = std::move(tree[L]->clusters[j]);
  for (size_t i = 0; i < n; ++i) r.line_cluster[i] += base[c.len(i)];
  tm.match = now_sec() - t0;
  fprintf(stderr, "STREAM batches=%zu match=%.3f worst_batch=%.4f\n", nb, tm.match, worst);
  return r;
}

// ============================================================ output

void write_templates(const Corpus& c, const ParseResult& r, const std::string& path, int threads) {
  std::vector<std::string> joined(r.clusters.size());
#pragma omp parallel for schedule(dynamic, 256) num_threads(threads)
  for (size_t k = 0; k < r.clusters.size(); ++k) {
    std::string s;
    const auto& t = r.clusters[k].tmpl;
    for (size_t i = 0; i < t.size(); ++i) {
      if (i) s.push_back(' ');
      s.append(c.id2str[t[i]]);
    }
    s.push_back('\n');
    joined[k] = std::move(s);
  }
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) throw std::runtime_error("cannot write " + path);
  size_t n = r.line_cluster.size();
  size_t chunks = std::max<size_t>(1, std::min<size_t>(n / 65536 + 1, 4096));
  const size_t step = (n + chunks - 1) / chunks;
  std::vector<std::string> buf(chunks);
#pragma omp parallel for schedule(dynamic, 1) num_threads(threads)
  for (size_t ch = 0; ch < chunks; ++ch) {
    size_t b = ch * step, e = std::min(n, b + step);
    std::string& s = buf[ch];
    for (size_t i = b; i < e; ++i) s.append(joined[r.line_cluster[i]]);
  }
  for (auto& s : buf) std::fwrite(s.data(), 1, s.size(), f);
  std::fclose(f);
}

}  // namespace pd
