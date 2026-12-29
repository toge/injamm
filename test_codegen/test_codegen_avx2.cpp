/**
 * @file test_codegen_avx2.cpp
 * @brief AVX2 有効ビルドでの 1 パス upper/lower 変換・HTML エスケープ境界テスト
 *
 * @details `codegen_copy_cased` / `codegen_copy_cased_until_escape` /
 *          `codegen_append_cased` の AVX2 32B ループと 16B テール、32B 境界付近の
 *          エスケープ位置をスカラー参照実装と突き合わせる。
 */

#include <injamm/codegen_helpers.hpp>

#if !defined(__AVX2__)
#error "test_codegen_avx2 must be compiled with -mavx2 / /arch:AVX2"
#endif

#include <cstddef>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, std::string const& what) {
  if (!ok) {
    std::cerr << "FAIL: " << what << "\n";
    ++failures;
  }
}

template <bool Upper>
char ref_case(char c) noexcept {
  if constexpr (Upper) {
    if (c >= 'a' && c <= 'z') return static_cast<char>(c - 32);
  } else {
    if (c >= 'A' && c <= 'Z') return static_cast<char>(c + 32);
  }
  return c;
}

template <bool Upper>
std::string ref_cased(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s) out.push_back(ref_case<Upper>(c));
  return out;
}

std::string ref_escaped(std::string_view s) {
  std::string out;
  out.reserve(s.size() + 16);
  for (char c : s) {
    switch (c) {
    case '&':  out += "&amp;"; break;
    case '<':  out += "&lt;"; break;
    case '>':  out += "&gt;"; break;
    case '"':  out += "&quot;"; break;
    case '\'': out += "&#x27;"; break;
    default:   out.push_back(c); break;
    }
  }
  return out;
}

std::string make_mixed(std::size_t n) {
  static constexpr unsigned char pattern[] = {'a', 'Z', '0', '9', '!', '@', '{', '}', '[', ']', '~', '<', '>',
                                              '&', '"', '\'', ' ', '\t', 0x80, 0xE3, 0xFF, 'm', 'N'};
  std::string s;
  s.resize(n);
  for (std::size_t i = 0; i < n; ++i) s[i] = static_cast<char>(pattern[i % (sizeof(pattern) / sizeof(pattern[0]))]);
  return s;
}

std::string make_safe(std::size_t n) {
  static constexpr char pattern[] = {'a', 'Z', '0', '9', '!', '@', '{', '}', '[', ']', '~', ' ', '\t', 'm', 'N'};
  std::string s;
  s.resize(n);
  for (std::size_t i = 0; i < n; ++i) s[i] = pattern[i % (sizeof(pattern) / sizeof(pattern[0]))];
  return s;
}

template <bool Upper>
void test_copy_cased() {
  static constexpr std::size_t lengths[] = {0,  1,  7,  15, 16, 17, 31, 32, 33, 47, 48, 49,
                                            63, 64, 65, 95, 96, 97, 127, 128, 129, 255, 256, 257};
  for (std::size_t n : lengths) {
    std::string const     src = make_mixed(n);
    std::string const     exp = ref_cased<Upper>(src);
    std::vector<char>     dst(n + 64, '\x7f');
    codegen_copy_cased<Upper>(src.data(), dst.data() + 32, n);
    check(std::string_view{dst.data() + 32, n} == std::string_view{exp}, "copy_cased len=" + std::to_string(n));
    check(dst[31] == '\x7f', "copy_cased left sentinel len=" + std::to_string(n));
    check(dst[32 + n] == '\x7f', "copy_cased right sentinel len=" + std::to_string(n));
  }
}

template <bool Upper>
void test_until_escape() {
  static constexpr std::size_t lengths[] = {0, 1, 7, 15, 16, 17, 31, 32, 33, 47, 48, 49, 63, 64, 65, 66};
  static constexpr char        escapes[] = {'&', '<', '>', '"', '\''};
  for (std::size_t n : lengths) {
    std::string const safe = make_safe(n);
    {
      std::vector<char> dst(n + 64, '\x7f');
      std::size_t const esc = codegen_copy_cased_until_escape<Upper>(safe.data(), dst.data() + 32, n);
      check(esc == n, "until_escape no escape len=" + std::to_string(n));
      check(std::string_view{dst.data() + 32, n} == std::string_view{ref_cased<Upper>(safe)},
            "until_escape no escape text len=" + std::to_string(n));
      check(dst[31] == '\x7f' && dst[32 + n] == '\x7f', "until_escape sentinel len=" + std::to_string(n));
    }
    for (std::size_t pos : {std::size_t{0}, std::size_t{1}, std::size_t{15}, std::size_t{16}, std::size_t{17},
                            std::size_t{30}, std::size_t{31}, std::size_t{32}, std::size_t{33}, std::size_t{34},
                            std::size_t{47}, std::size_t{48}, std::size_t{49}, n > 0 ? n - 1 : 0, n}) {
      if (pos >= n) continue;
      char const esc_char = escapes[(pos + n) % (sizeof(escapes) / sizeof(escapes[0]))];
      std::string src     = safe;
      src[pos]            = esc_char;
      std::vector<char> dst(n + 64, '\x7f');
      std::size_t const esc = codegen_copy_cased_until_escape<Upper>(src.data(), dst.data() + 32, n);
      check(esc == pos, "until_escape return pos=" + std::to_string(pos) + " len=" + std::to_string(n));
      check(std::string_view{dst.data() + 32, esc} ==
                std::string_view{ref_cased<Upper>(std::string_view{src}.substr(0, pos))},
            "until_escape prefix pos=" + std::to_string(pos) + " len=" + std::to_string(n));
      check(dst[31] == '\x7f' && dst[32 + n] == '\x7f',
            "until_escape escaped sentinel pos=" + std::to_string(pos) + " len=" + std::to_string(n));
    }
  }
}

template <bool Upper>
void test_append_cased() {
  static constexpr std::size_t lengths[] = {0,  1,  15, 16, 17, 31, 32, 33, 47, 48, 49,
                                            63, 64, 65, 127, 255, 256, 257, 300};
  for (std::size_t n : lengths) {
    std::string const mixed = make_mixed(n);
    for (bool raw : {false, true}) {
      std::string out = "PRE";
      if (raw) {
        codegen_append_cased<Upper, true>(out, std::string_view{mixed});
        check(out == "PRE" + ref_cased<Upper>(mixed), "append raw len=" + std::to_string(n));
      } else {
        codegen_append_cased<Upper, false>(out, std::string_view{mixed});
        check(out == "PRE" + ref_escaped(ref_cased<Upper>(mixed)), "append escaped len=" + std::to_string(n));
      }
    }
  }
  if constexpr (Upper) {
    for (std::size_t pos : {std::size_t{0}, std::size_t{1}, std::size_t{15}, std::size_t{16}, std::size_t{17},
                            std::size_t{30}, std::size_t{31}, std::size_t{32}, std::size_t{33}, std::size_t{34},
                            std::size_t{47}, std::size_t{48}, std::size_t{63}, std::size_t{64}, std::size_t{65},
                            std::size_t{255}, std::size_t{256}, std::size_t{257}}) {
      std::string src = make_safe(300);
      src[pos]        = '<';
      std::string out = "PRE";
      codegen_append_cased<true, false>(out, src);
      check(out == "PRE" + ref_escaped(ref_cased<true>(src)), "append escape boundary pos=" + std::to_string(pos));
    }
  }
}

}  // namespace

int main() {
  test_copy_cased<true>();
  test_copy_cased<false>();
  test_until_escape<true>();
  test_until_escape<false>();
  test_append_cased<true>();
  test_append_cased<false>();
  if (failures == 0) {
    std::cout << "codegen avx2 1-pass cased boundaries: all checks passed\n";
    return 0;
  }
  std::cerr << "codegen avx2 1-pass cased boundaries: " << failures << " checks failed\n";
  return 1;
}
