#define PCRE2_CODE_UNIT_WIDTH 8
#include "corpus.hpp"

#include <fcntl.h>
#include <pcre2.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <omp.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <unordered_map>

#include "text.hpp"

namespace pd {

double now_sec() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}

MappedFile::MappedFile(const std::string& path) {
  int fd = ::open(path.c_str(), O_RDONLY);
  if (fd < 0) throw std::runtime_error("cannot open " + path);
  struct stat st;
  fstat(fd, &st);
  size = size_t(st.st_size);
  if (size) {
    void* p = mmap(nullptr, size, PROT_READ, MAP_PRIVATE | MAP_POPULATE, fd, 0);
    if (p == MAP_FAILED) { ::close(fd); throw std::runtime_error("mmap failed"); }
    madvise(p, size, MADV_SEQUENTIAL);
    data = static_cast<const char*>(p);
  }
  ::close(fd);
}

MappedFile::~MappedFile() {
  if (data) munmap(const_cast<char*>(data), size);
}

// ---------------------------------------------------------------- token store
class TokenStore {
 public:
  static constexpr int kShards = 256;
  struct Shard {
    std::mutex mu;
    std::unordered_map<std::string_view, uint32_t> map;
    std::deque<std::string> strings;  // stable storage for keys
    std::vector<std::pair<uint32_t, std::string_view>> added;
  };
  TokenStore() : shards_(kShards) { intern_locked("<*>"); }

  // Thread-safe intern.
  uint32_t intern_locked(std::string_view s) { return intern_locked(s, std::hash<std::string_view>{}(s)); }
  // Thread-safe intern with a precomputed hash; also returns the stable copy.
  uint32_t intern_locked(std::string_view s, size_t h, std::string_view* stable_out = nullptr) {
    Shard& sh = shards_[h % kShards];
    std::lock_guard<std::mutex> g(sh.mu);
    uint32_t id = insert(sh, s);
    if (stable_out) *stable_out = sh.map.find(s)->first;
    return id;
  }
  // Single-threaded intern (no locking).
  uint32_t intern_serial(std::string_view s) {
    size_t h = std::hash<std::string_view>{}(s);
    return insert(shards_[h % kShards], s);
  }
  // Look up the stable copy of an already interned string (caller holds no lock;
  // only valid after the token was interned, used to key thread-local caches).
  std::string_view stable(std::string_view s) {
    size_t h = std::hash<std::string_view>{}(s);
    Shard& sh = shards_[h % kShards];
    std::lock_guard<std::mutex> g(sh.mu);
    return sh.map.find(s)->first;
  }
  uint32_t size() const { return next_.load(); }

  void finalize(Corpus& c) {
    uint32_t n = size();
    c.id2str.assign(n, {});
    c.has_digit.assign(n, 0);
    for (auto& sh : shards_)
      for (auto& [id, sv] : sh.added) c.id2str[id] = sv;
    for (uint32_t i = 0; i < n; ++i) c.has_digit[i] = py_has_numbers(c.id2str[i]);
  }

 private:
  uint32_t insert(Shard& sh, std::string_view s) {
    auto it = sh.map.find(s);
    if (it != sh.map.end()) return it->second;
    sh.strings.emplace_back(s);
    std::string_view key(sh.strings.back());
    uint32_t id = next_.fetch_add(1, std::memory_order_relaxed);
    sh.map.emplace(key, id);
    sh.added.emplace_back(id, key);
    return id;
  }
  std::vector<Shard> shards_;
  std::atomic<uint32_t> next_{0};
};

// ---------------------------------------------------------------- regex engine
struct CompiledRegexes {
  pcre2_code* header = nullptr;
  std::vector<pcre2_code*> rex;
  uint32_t content_group = 0;

  static pcre2_code* compile(const std::string& pat) {
    int err; PCRE2_SIZE off;
    pcre2_code* c = pcre2_compile(reinterpret_cast<PCRE2_SPTR>(pat.c_str()), PCRE2_ZERO_TERMINATED,
                                  PCRE2_UTF | PCRE2_UCP | PCRE2_MATCH_INVALID_UTF, &err, &off, nullptr);
    if (!c) {
      PCRE2_UCHAR buf[256];
      pcre2_get_error_message(err, buf, sizeof buf);
      throw std::runtime_error("regex compile error in '" + pat + "': " + reinterpret_cast<char*>(buf));
    }
    pcre2_jit_compile(c, PCRE2_JIT_COMPLETE);
    return c;
  }
  explicit CompiledRegexes(const Config& cfg) {
    header = compile(cfg.format_regex);
    for (auto& r : cfg.rex) rex.push_back(compile(r));
    int g = pcre2_substring_number_from_name(header, reinterpret_cast<PCRE2_SPTR>("Content"));
    if (g <= 0) throw std::runtime_error("format regex has no Content group");
    content_group = uint32_t(g);
  }
  ~CompiledRegexes() {
    pcre2_code_free(header);
    for (auto* r : rex) pcre2_code_free(r);
  }
};

// Per-thread matching state.
class LineProcessor {
 public:
  explicit LineProcessor(const CompiledRegexes& re) : re_(re) {
    jit_ = pcre2_jit_stack_create(64 * 1024, 8 * 1024 * 1024, nullptr);
    mctx_ = pcre2_match_context_create(nullptr);
    pcre2_jit_stack_assign(mctx_, nullptr, jit_);
    hmd_ = pcre2_match_data_create_from_pattern(re.header, nullptr);
    for (auto* r : re.rex) rmd_.push_back(pcre2_match_data_create_from_pattern(r, nullptr));
  }
  ~LineProcessor() {
    pcre2_match_data_free(hmd_);
    for (auto* m : rmd_) pcre2_match_data_free(m);
    pcre2_match_context_free(mctx_);
    pcre2_jit_stack_free(jit_);
  }

  // Returns false if the header regex rejects the line. On success, `content`
  // holds the masked content (valid until the next call).
  bool process(std::string_view raw, std::string_view& content) {
    std::string_view line = py_strip(raw);
    int rc = pcre2_match(re_.header, reinterpret_cast<PCRE2_SPTR>(line.data()), line.size(), 0, 0, hmd_, mctx_);
    if (rc < 0) {
      if (rc != PCRE2_ERROR_NOMATCH) ++errors;
      return false;
    }
    PCRE2_SIZE* ov = pcre2_get_ovector_pointer(hmd_);
    PCRE2_SIZE b = ov[2 * re_.content_group], e = ov[2 * re_.content_group + 1];
    if (b == PCRE2_UNSET) return false;
    cur_.assign(line.data() + b, e - b);
    for (size_t k = 0; k < re_.rex.size(); ++k) substitute(k);
    content = cur_;
    return true;
  }
  size_t errors = 0;

 private:
  void substitute(size_t k) {
    static const PCRE2_SPTR kRep = reinterpret_cast<PCRE2_SPTR>("<*>");
    // Fast path: skip the copy when nothing matches.
    int rc = pcre2_match(re_.rex[k], reinterpret_cast<PCRE2_SPTR>(cur_.data()), cur_.size(), 0, 0, rmd_[k], mctx_);
    if (rc < 0) { if (rc != PCRE2_ERROR_NOMATCH) ++errors; return; }
    if (out_.size() < cur_.size() * 2 + 64) out_.resize(cur_.size() * 2 + 64);
    for (;;) {
      PCRE2_SIZE outlen = out_.size();
      rc = pcre2_substitute(re_.rex[k], reinterpret_cast<PCRE2_SPTR>(cur_.data()), cur_.size(), 0,
                            PCRE2_SUBSTITUTE_GLOBAL | PCRE2_SUBSTITUTE_OVERFLOW_LENGTH, rmd_[k], mctx_, kRep, 3,
                            reinterpret_cast<PCRE2_UCHAR*>(out_.data()), &outlen);
      if (rc == PCRE2_ERROR_NOMEMORY) { out_.resize(outlen + 1); continue; }
      if (rc < 0) { ++errors; return; }
      cur_.assign(out_.data(), outlen);
      return;
    }
  }
  const CompiledRegexes& re_;
  pcre2_jit_stack* jit_;
  pcre2_match_context* mctx_;
  pcre2_match_data* hmd_;
  std::vector<pcre2_match_data*> rmd_;
  std::string cur_, out_;
};

// ---------------------------------------------------------------- line splitting
// A position p > 0 starts a line if the previous byte ends a line under Python's
// universal newlines: '\n', or '\r' not followed by '\n'.
static inline bool is_line_start(const char* d, size_t size, size_t p) {
  char c = d[p - 1];
  return c == '\n' || (c == '\r' && (p >= size || d[p] != '\n'));
}

// Line starts p in [b, e) (p > 0). memchr fast path when the range has no '\r'.
static void scan_starts(const char* d, size_t size, size_t b, size_t e, std::vector<uint64_t>& v) {
  if (b == 0) b = 1;
  if (b >= e) return;
  if (!std::memchr(d + b - 1, '\r', e - b + 1)) {
    const char* q = d + b - 1;
    const char* end = d + e - 1;  // a '\n' at index p-1 starts a line at p
    while (q < end) {
      const char* nl = static_cast<const char*>(std::memchr(q, '\n', size_t(end - q)));
      if (!nl) break;
      v.push_back(uint64_t(nl - d) + 1);
      q = nl + 1;
    }
    return;
  }
  for (size_t p = b; p < e; ++p) {
    char c = d[p - 1];
    if ((c == '\n' || c == '\r') && is_line_start(d, size, p)) v.push_back(p);
  }
}

static std::vector<uint64_t> split_lines(const char* d, size_t size, int threads) {
  std::vector<uint64_t> starts;
  if (size == 0) return starts;
  if (threads <= 1) {
    starts.reserve(size / 64);
    starts.push_back(0);
    scan_starts(d, size, 1, size, starts);
  } else {
    std::vector<std::vector<uint64_t>> part(threads);
#pragma omp parallel num_threads(threads)
    {
      int t = omp_get_thread_num();
      size_t b = size * t / threads, e = size * (t + 1) / threads;
      part[t].reserve((e - b) / 64);
      scan_starts(d, size, b, e, part[t]);
    }
    size_t total = 1;
    for (auto& v : part) total += v.size();
    starts.reserve(total + 1);
    starts.push_back(0);
    for (auto& v : part) starts.insert(starts.end(), v.begin(), v.end());
  }
  starts.push_back(size);  // sentinel: end of last line
  return starts;
}

// ---------------------------------------------------------------- corpus build
Corpus build_corpus(const char* data, size_t size, const Config& cfg, int threads, Timings& tm) {
  Corpus c;
  c.store = std::make_shared<TokenStore>();
  TokenStore& store = *c.store;
  CompiledRegexes re(cfg);

  double t0 = now_sec();
  std::vector<uint64_t> starts = split_lines(data, size, threads);
  size_t nraw = starts.empty() ? 0 : starts.size() - 1;
  c.raw_lines = nraw;
  tm.split = now_sec() - t0;

  t0 = now_sec();
  size_t errors = 0;
  if (threads <= 1) {
    LineProcessor lp(re);
    c.off.reserve(nraw + 1);
    c.off.push_back(0);
    c.tok.reserve(nraw * 12);
    std::string_view content;
    for (size_t i = 0; i < nraw; ++i) {
      std::string_view raw(data + starts[i], starts[i + 1] - starts[i]);
      if (!lp.process(raw, content)) { ++c.bad_lines; continue; }
      py_split(content, [&](std::string_view t) { c.tok.push_back(store.intern_serial(t)); });
      c.off.push_back(c.tok.size());
    }
    errors = lp.errors;
  } else {
    // Blocks of consecutive raw lines; dynamic scheduling balances P/E cores.
    size_t nblocks = std::min<size_t>(std::max<size_t>(nraw / 2048, 1), size_t(threads) * 64);
    struct Block { std::vector<uint32_t> tok; std::vector<uint32_t> cnt; size_t bad = 0; };
    std::vector<Block> blocks(nblocks);
    std::atomic<size_t> err_total{0};
#pragma omp parallel num_threads(threads)
    {
      LineProcessor lp(re);
      // Small direct-mapped cache (fits in L2). A full per-thread map of the
      // vocabulary (up to ~400K distinct tokens) thrashes the shared L3.
      struct Slot { size_t h; const char* p; uint32_t len; uint32_t id; };
      constexpr size_t kSlots = 1 << 15;
      std::vector<Slot> cache(kSlots, Slot{0, nullptr, 0, 0});
      std::string_view content;
#pragma omp for schedule(dynamic, 1)
      for (size_t bi = 0; bi < nblocks; ++bi) {
        size_t lb = nraw * bi / nblocks, le = nraw * (bi + 1) / nblocks;
        Block& B = blocks[bi];
        B.cnt.reserve(le - lb);
        B.tok.reserve((le - lb) * 12);
        for (size_t i = lb; i < le; ++i) {
          std::string_view raw(data + starts[i], starts[i + 1] - starts[i]);
          if (!lp.process(raw, content)) { ++B.bad; continue; }
          size_t before = B.tok.size();
          py_split(content, [&](std::string_view t) {
            size_t h = std::hash<std::string_view>{}(t);
            Slot& sl = cache[(h ^ (h >> 17)) & (kSlots - 1)];
            if (sl.p && sl.h == h && sl.len == t.size() && std::memcmp(sl.p, t.data(), t.size()) == 0) {
              B.tok.push_back(sl.id);
              return;
            }
            std::string_view stable;
            uint32_t id = store.intern_locked(t, h, &stable);
            sl = Slot{h, stable.data(), uint32_t(stable.size()), id};
            B.tok.push_back(id);
          });
          B.cnt.push_back(uint32_t(B.tok.size() - before));
        }
      }
      err_total += lp.errors;
    }
    errors = err_total;
    // Concatenate blocks in order.
    std::vector<size_t> line_base(nblocks + 1, 0), tok_base(nblocks + 1, 0);
    for (size_t bi = 0; bi < nblocks; ++bi) {
      line_base[bi + 1] = line_base[bi] + blocks[bi].cnt.size();
      tok_base[bi + 1] = tok_base[bi] + blocks[bi].tok.size();
      c.bad_lines += blocks[bi].bad;
    }
    size_t nl = line_base[nblocks];
    c.off.resize(nl + 1);
    c.tok.resize(tok_base[nblocks]);
    c.off[nl] = tok_base[nblocks];
#pragma omp parallel for schedule(dynamic, 1) num_threads(threads)
    for (size_t bi = 0; bi < nblocks; ++bi) {
      Block& B = blocks[bi];
      std::memcpy(c.tok.data() + tok_base[bi], B.tok.data(), B.tok.size() * sizeof(uint32_t));
      uint64_t o = tok_base[bi];
      size_t l = line_base[bi];
      for (uint32_t n : B.cnt) { c.off[l++] = o; o += n; }
      std::vector<uint32_t>().swap(B.tok);
    }
  }
  if (errors) fprintf(stderr, "warning: %zu regex engine errors (lines treated as non-matching)\n", errors);
  store.finalize(c);
  tm.preprocess = now_sec() - t0;
  return c;
}

}  // namespace pd
