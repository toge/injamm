/**
 * @file test_codegen_avx2.cpp
 * @brief AVX2 有効ビルドでの 1 パス upper/lower 変換・HTML エスケープ境界テスト
 *
 * @details `codegen_copy_cased` / `codegen_copy_cased_until_escape` /
 *          `codegen_append_cased` の AVX2 32B ループと 16B テール、32B 境界付近の
 *          エスケープ位置をスカラー参照実装と突き合わせる。
 */

#include <injamm/codegen_helpers.hpp>
#include <injamm/ct_exec.hpp>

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
    if (c >= 'a' && c <= 'z')
      return static_cast<char>(c - 32);
  } else {
    if (c >= 'A' && c <= 'Z')
      return static_cast<char>(c + 32);
  }
  return c;
}

template <bool Upper>
std::string ref_cased(std::string_view s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s)
    out.push_back(ref_case<Upper>(c));
  return out;
}

std::string ref_escaped(std::string_view s) {
  std::string out;
  out.reserve(s.size() + 16);
  for (char c : s) {
    switch (c) {
    case '&':
      out += "&amp;";
      break;
    case '<':
      out += "&lt;";
      break;
    case '>':
      out += "&gt;";
      break;
    case '"':
      out += "&quot;";
      break;
    case '\'':
      out += "&#x27;";
      break;
    default:
      out.push_back(c);
      break;
    }
  }
  return out;
}

std::string make_mixed(std::size_t n) {
  static constexpr unsigned char pattern[] = {'a', 'Z', '0', '9', '!', '@', '{', '}', '[', ']', '~', '<', '>', '&', '"', '\'', ' ', '\t', 0x80, 0xE3, 0xFF, 'm', 'N'};
  std::string                    s;
  s.resize(n);
  for (std::size_t i = 0; i < n; ++i)
    s[i] = static_cast<char>(pattern[i % (sizeof(pattern) / sizeof(pattern[0]))]);
  return s;
}

std::string make_safe(std::size_t n) {
  static constexpr unsigned char pattern[] = {'a', 'Z', '0', '9', '!', '@', '{', '}', '[', ']', '~', ' ', '\t', 0x80, 0xE3, 0xFF, 'm', 'N'};
  std::string                    s;
  s.resize(n);
  for (std::size_t i = 0; i < n; ++i)
    s[i] = static_cast<char>(pattern[i % (sizeof(pattern) / sizeof(pattern[0]))]);
  return s;
}

bool check_guard(std::vector<char> const& dst, std::size_t n) {
  for (std::size_t i = 0; i < 32; ++i) {
    if (dst[i] != '\x7f' || dst[32 + n + i] != '\x7f')
      return false;
  }
  return true;
}

template <bool Upper>
void test_copy_cased() {
  static constexpr std::size_t lengths[] = {0, 1, 7, 15, 16, 17, 31, 32, 33, 47, 48, 49, 63, 64, 65, 95, 96, 97, 127, 128, 129, 255, 256, 257};
  for (std::size_t n : lengths) {
    std::string const src = make_mixed(n);
    std::string const exp = ref_cased<Upper>(src);
    std::vector<char> dst(n + 64, '\x7f');
    codegen_copy_cased<Upper>(src.data(), dst.data() + 32, n);
    check(std::string_view{dst.data() + 32, n} == std::string_view{exp}, "copy_cased len=" + std::to_string(n));
    check(check_guard(dst, n), "copy_cased guard len=" + std::to_string(n));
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
      check(std::string_view{dst.data() + 32, n} == std::string_view{ref_cased<Upper>(safe)}, "until_escape no escape text len=" + std::to_string(n));
      check(check_guard(dst, n), "until_escape guard len=" + std::to_string(n));
    }
    for (std::size_t pos : {std::size_t{0}, std::size_t{1}, std::size_t{15}, std::size_t{16}, std::size_t{17}, std::size_t{30}, std::size_t{31}, std::size_t{32}, std::size_t{33}, std::size_t{34},
                            std::size_t{47}, std::size_t{48}, std::size_t{49}, std::size_t{63}, std::size_t{64}, n > 0 ? n - 1 : 0, n}) {
      if (pos >= n)
        continue;
      for (char esc_char : escapes) {
        std::string src = safe;
        src[pos]        = esc_char;
        std::vector<char> dst(n + 64, '\x7f');
        std::size_t const esc = codegen_copy_cased_until_escape<Upper>(src.data(), dst.data() + 32, n);
        check(esc == pos, "until_escape return pos=" + std::to_string(pos) + " len=" + std::to_string(n));
        check(std::string_view{dst.data() + 32, esc} == std::string_view{ref_cased<Upper>(std::string_view{src}.substr(0, pos))},
              "until_escape prefix pos=" + std::to_string(pos) + " len=" + std::to_string(n));
        check(check_guard(dst, n), "until_escape escaped guard pos=" + std::to_string(pos) + " len=" + std::to_string(n));
      }
    }
  }
}

template <bool Upper>
void test_append_cased() {
  static constexpr std::size_t lengths[] = {0, 1, 15, 16, 17, 31, 32, 33, 47, 48, 49, 63, 64, 65, 127, 255, 256, 257, 300};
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
  for (std::size_t pos : {std::size_t{0}, std::size_t{1}, std::size_t{15}, std::size_t{16}, std::size_t{17}, std::size_t{30}, std::size_t{31}, std::size_t{32}, std::size_t{33}, std::size_t{34},
                          std::size_t{47}, std::size_t{48}, std::size_t{63}, std::size_t{64}, std::size_t{65}, std::size_t{255}, std::size_t{256}, std::size_t{257}}) {
    std::string src = make_safe(300);
    src[pos]        = '<';
    std::string out = "PRE";
    codegen_append_cased<Upper, false>(out, src);
    check(out == "PRE" + ref_escaped(ref_cased<Upper>(src)), "append escape boundary pos=" + std::to_string(pos));
  }
}

template <bool Upper>
void test_alias_cases() {
  {
    std::string out = make_mixed(300);
    out.shrink_to_fit();
    std::string const orig = out;
    codegen_append_cased<Upper, true>(out, out);
    check(out == orig + ref_cased<Upper>(orig), "alias self raw");
  }
  {
    std::string       out  = "aaaaaaa<bbbbbbb";
    std::string const orig = out;
    codegen_append_cased<Upper, true>(out, out);
    check(out == orig + ref_cased<Upper>(orig), "alias sso raw");
  }
  {
    std::string out = make_mixed(128);
    out.shrink_to_fit();
    std::string const orig = out;
    codegen_append_cased<Upper, true>(out, out);
    check(out == orig + ref_cased<Upper>(orig), "alias heap raw <=256");
  }
  {
    std::string out = make_mixed(200);
    out.shrink_to_fit();
    std::string const orig   = out;
    std::string_view  view   = std::string_view{out}.substr(5, 128);
    std::string const target = std::string{std::string_view{orig}.substr(5, 128)};
    codegen_append_cased<Upper, true>(out, view);
    check(out == orig + ref_cased<Upper>(target), "alias string_view raw <=256");
  }
  {
    std::string out = make_mixed(300);
    out.shrink_to_fit();
    std::string const orig = out;
    codegen_append_cased<Upper, false>(out, out);
    check(out == orig + ref_escaped(ref_cased<Upper>(orig)), "alias self escaped");
  }
  {
    std::string out = make_mixed(400);
    out.shrink_to_fit();
    std::string const orig   = out;
    std::string_view  view   = std::string_view{out}.substr(5, 300);
    std::string const target = std::string{std::string_view{orig}.substr(5, 300)};
    codegen_append_cased<Upper, false>(out, view);
    check(out == orig + ref_escaped(ref_cased<Upper>(target)), "alias string_view escaped");
  }
  {
    std::string out = make_mixed(300);
    out.shrink_to_fit();
    std::string const orig = out;
    char const*       ptr  = out.c_str();
    codegen_append_cased<Upper, true>(out, ptr);
    check(out == orig + ref_cased<Upper>(orig), "alias cstr raw");
  }
  {
    std::string       out  = "aaaaaaa<bbbbbbb";
    std::string const orig = out;
    codegen_append_cased<Upper, false>(out, out);
    check(out == orig + ref_escaped(ref_cased<Upper>(orig)), "alias sso escaped");
  }
  {
    std::string out = std::string(40, 'a') + "<" + std::string(59, 'b');
    out.shrink_to_fit();
    std::string const orig = out;
    codegen_append_cased<Upper, false>(out, out);
    check(out == orig + ref_escaped(ref_cased<Upper>(orig)), "alias heap escaped");
  }
  {
    std::string out = std::string(10, 'a') + "<" + std::string(20, 'b') + std::string(69, 'c');
    out.shrink_to_fit();
    std::string const orig   = out;
    std::string_view  view   = std::string_view{out}.substr(5, 40);
    std::string const target = std::string{std::string_view{orig}.substr(5, 40)};
    codegen_append_cased<Upper, false>(out, view);
    check(out == orig + ref_escaped(ref_cased<Upper>(target)), "alias short string_view escaped");
  }
  {
    std::string       out  = "<" + std::string(20, 'a');
    std::string const orig = out;
    codegen_append_cased<Upper, false>(out, out);
    check(out == orig + ref_escaped(ref_cased<Upper>(orig)), "alias leading escape");
  }
}

template <bool Upper>
void test_ct_append_case() {
  static constexpr std::size_t lengths[] = {0, 1, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129, 255, 256, 257};
  for (std::size_t n : lengths) {
    std::string const src = make_mixed(n);
    std::string       raw = "PRE:";
    injamm::detail::ct_append_case_raw<Upper>(raw, src);
    check(raw == "PRE:" + ref_cased<Upper>(src), "ct_append_case_raw len=" + std::to_string(n));

    std::string esc = "PRE:";
    injamm::detail::ct_append_case_escaped<Upper>(esc, src);
    check(esc == "PRE:" + ref_escaped(ref_cased<Upper>(src)), "ct_append_case_escaped len=" + std::to_string(n));

    std::string const safe = make_safe(n);
    std::string       esc_safe = "PRE:";
    injamm::detail::ct_append_case_escaped<Upper>(esc_safe, safe);
    check(esc_safe == "PRE:" + ref_cased<Upper>(safe), "ct_append_case_escaped safe len=" + std::to_string(n));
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
  test_alias_cases<true>();
  test_alias_cases<false>();
  test_ct_append_case<true>();
  test_ct_append_case<false>();
  {
    std::string all(256, '\0');
    for (int i = 0; i < 256; ++i) all[static_cast<std::size_t>(i)] = static_cast<char>(i);
    for (bool upper : {true, false}) {
      std::string out(256, '\0');
      if (upper) injamm::detail::simd_case_range<true>(all.data(), out.data(), all.size());
      else injamm::detail::simd_case_range<false>(all.data(), out.data(), all.size());
      for (int i = 0; i < 256; ++i) {
        auto const c  = static_cast<unsigned char>(i);
        char const exp = upper ? ((c >= 'a' && c <= 'z') ? static_cast<char>(c - 32) : static_cast<char>(c))
                               : ((c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : static_cast<char>(c));
        if (out[static_cast<std::size_t>(i)] != exp) {
          check(false, std::string("all 256 case upper=") + (upper ? "1" : "0") + " byte=" + std::to_string(i));
          break;
        }
      }
    }
    std::string escaped;
    std::string escaped_scalar;
    if (!injamm::detail::html_escape_into(escaped, all) ||
        !injamm::detail::html_escape_scalar(escaped_scalar, all) || escaped != escaped_scalar) {
      check(false, "all 256 HTML escape mismatch");
    }
  }
  if (failures == 0) {
    std::cout << "codegen avx2 1-pass cased boundaries: all checks passed\n";
    return 0;
  }
  std::cerr << "codegen avx2 1-pass cased boundaries: " << failures << " checks failed\n";
  return 1;
}
