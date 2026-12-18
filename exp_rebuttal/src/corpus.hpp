// Corpus construction: read log file, split lines like Python's universal-newline
// readlines(), extract the Content field with the header regex, apply masking
// regexes, tokenize with str.split(), and intern tokens to integer ids.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "config.hpp"

namespace pd {

constexpr uint32_t WILD = 0;  // token id of "<*>"

struct Timings {
  double read = 0, split = 0, preprocess = 0, partition = 0, match = 0, output = 0;
};

class TokenStore;  // owns token strings

struct Corpus {
  std::vector<uint32_t> tok;               // all token ids, line after line
  std::vector<uint64_t> off;               // line i = tok[off[i] .. off[i+1])
  std::vector<std::string_view> id2str;    // token id -> text
  std::vector<uint8_t> has_digit;          // token id -> Python hasNumbers()
  size_t raw_lines = 0;                    // lines in file (before header filtering)
  size_t bad_lines = 0;                    // lines rejected by the header regex
  std::shared_ptr<TokenStore> store;

  size_t num_lines() const { return off.empty() ? 0 : off.size() - 1; }
  const uint32_t* line(size_t i) const { return tok.data() + off[i]; }
  int len(size_t i) const { return int(off[i + 1] - off[i]); }
};

// threads == 1 selects the purely serial code path (no locks, no OpenMP).
Corpus build_corpus(const char* data, size_t size, const Config& cfg, int threads, Timings& t);

struct MappedFile {
  const char* data = nullptr;
  size_t size = 0;
  explicit MappedFile(const std::string& path);
  ~MappedFile();
  MappedFile(const MappedFile&) = delete;
  MappedFile& operator=(const MappedFile&) = delete;
};

double now_sec();

}  // namespace pd
