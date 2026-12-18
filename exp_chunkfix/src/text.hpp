// Text helpers that reproduce Python 3 str semantics used by reference Drain:
//   str.strip() / str.split()  -> Unicode whitespace as defined by str.isspace()
//   any(ch.isdigit() for ch in token) -> Unicode Numeric_Type in {Decimal, Digit}
// Input is UTF-8 bytes.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace pd {

inline uint32_t utf8_decode(const unsigned char* s, size_t n, size_t i, int& len) {
  unsigned char b = s[i];
  if (b < 0x80) { len = 1; return b; }
  int need; uint32_t cp;
  if ((b & 0xE0) == 0xC0) { need = 1; cp = b & 0x1F; }
  else if ((b & 0xF0) == 0xE0) { need = 2; cp = b & 0x0F; }
  else if ((b & 0xF8) == 0xF0) { need = 3; cp = b & 0x07; }
  else { len = 1; return 0xFFFD; }
  for (int k = 1; k <= need; ++k) {
    if (i + k >= n) { len = 1; return 0xFFFD; }
    unsigned char c = s[i + k];
    if ((c & 0xC0) != 0x80) { len = 1; return 0xFFFD; }
    cp = (cp << 6) | (c & 0x3F);
  }
  len = need + 1;
  return cp;
}

// Python str.isspace() for code points >= 0x80.
inline bool py_isspace_nonascii(uint32_t c) {
  return c == 0x85 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) ||
         c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}

inline bool ascii_space(unsigned char b) {
  return b == ' ' || (b >= 9 && b <= 13) || (b >= 0x1C && b <= 0x1F);
}

// Length in bytes of the whitespace character starting at s[i], or 0.
inline int ws_len_fwd(const unsigned char* s, size_t n, size_t i) {
  unsigned char b = s[i];
  if (b < 0x80) return ascii_space(b) ? 1 : 0;
  int len; uint32_t c = utf8_decode(s, n, i, len);
  return py_isspace_nonascii(c) ? len : 0;
}

// Length in bytes of the whitespace character ending right before s[end], or 0.
inline int ws_len_back(const unsigned char* s, size_t end) {
  unsigned char b = s[end - 1];
  if (b < 0x80) return ascii_space(b) ? 1 : 0;
  size_t j = end - 1;
  while (j > 0 && (s[j] & 0xC0) == 0x80 && end - j < 4) --j;
  int len; uint32_t c = utf8_decode(s, end, j, len);
  return (j + len == end && py_isspace_nonascii(c)) ? len : 0;
}

// Python str.strip() with no arguments.
inline std::string_view py_strip(std::string_view v) {
  auto* s = reinterpret_cast<const unsigned char*>(v.data());
  size_t b = 0, e = v.size();
  while (b < e) { int k = ws_len_fwd(s, e, b); if (!k) break; b += k; }
  while (e > b) { int k = ws_len_back(s, e); if (!k) break; e -= k; }
  return v.substr(b, e - b);
}

// Calls f(token) for each token of Python's str.split() (no arguments).
template <class F>
inline void py_split(std::string_view v, F&& f) {
  auto* s = reinterpret_cast<const unsigned char*>(v.data());
  size_t n = v.size(), i = 0;
  while (i < n) {
    int k;
    while (i < n && (k = ws_len_fwd(s, n, i))) i += k;
    if (i >= n) break;
    size_t start = i;
    while (i < n) {
      if (s[i] < 0x80) { if (ascii_space(s[i])) break; ++i; continue; }
      k = ws_len_fwd(s, n, i);
      if (k) break;
      int len; utf8_decode(s, n, i, len); i += len;
    }
    f(v.substr(start, i - start));
  }
}

// Python str.isdigit() for code points >= 0x80 (Decimal + Digit numeric types,
// covering the scripts that plausibly appear in system logs).
inline bool py_isdigit_nonascii(uint32_t c) {
  static const uint32_t R[][2] = {
      {0x00B2, 0x00B3}, {0x00B9, 0x00B9}, {0x0660, 0x0669}, {0x06F0, 0x06F9},
      {0x07C0, 0x07C9}, {0x0966, 0x096F}, {0x09E6, 0x09EF}, {0x0A66, 0x0A6F},
      {0x0AE6, 0x0AEF}, {0x0B66, 0x0B6F}, {0x0BE6, 0x0BEF}, {0x0C66, 0x0C6F},
      {0x0CE6, 0x0CEF}, {0x0D66, 0x0D6F}, {0x0DE6, 0x0DEF}, {0x0E50, 0x0E59},
      {0x0ED0, 0x0ED9}, {0x0F20, 0x0F29}, {0x1040, 0x1049}, {0x1090, 0x1099},
      {0x1369, 0x1371}, {0x17E0, 0x17E9}, {0x1810, 0x1819}, {0x19DA, 0x19DA},
      {0x2070, 0x2070}, {0x2074, 0x2079}, {0x2080, 0x2089}, {0x2460, 0x2468},
      {0x2474, 0x247C}, {0x2488, 0x2490}, {0x24EA, 0x24EA}, {0x24F5, 0x24FD},
      {0x24FF, 0x24FF}, {0x2776, 0x277E}, {0x2780, 0x2788}, {0x278A, 0x2792},
      {0xFF10, 0xFF19}};
  for (auto& r : R) if (c >= r[0] && c <= r[1]) return true;
  return false;
}

inline bool py_has_numbers(std::string_view v) {
  auto* s = reinterpret_cast<const unsigned char*>(v.data());
  size_t n = v.size();
  for (size_t i = 0; i < n;) {
    if (s[i] < 0x80) { if (s[i] >= '0' && s[i] <= '9') return true; ++i; continue; }
    int len; uint32_t c = utf8_decode(s, n, i, len);
    if (py_isdigit_nonascii(c)) return true;
    i += len;
  }
  return false;
}

}  // namespace pd
