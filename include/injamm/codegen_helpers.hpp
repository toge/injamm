#pragma once
#ifndef INJAMM_CODEGEN_HELPERS_HPP
#define INJAMM_CODEGEN_HELPERS_HPP

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <concepts>
#include <cstdio>
#include <cstring>
#include <functional>
#include <injamm/bytecode_fwd.hpp>
#include <injamm/compare_ops.hpp>
#if !defined(INJAMM_CODEGEN_HAS_GLAZE)
#if !defined(INJAMM_CODEGEN_NO_GLAZE) && __has_include(<glaze/glaze.hpp>)
#define INJAMM_CODEGEN_HAS_GLAZE 1
#else
#define INJAMM_CODEGEN_HAS_GLAZE 0
#endif
#endif
#if !defined(INJAMM_NO_ENUM_REGISTRY) && !__has_include(<enchantum/enchantum.hpp>)
#define INJAMM_NO_ENUM_REGISTRY 1
#endif
#include <injamm/enum_io.hpp>
#include <injamm/int_filter_math.hpp>
#if INJAMM_CODEGEN_HAS_GLAZE
#include <injamm/glz_dispatch.hpp>
#endif
#include <injamm/types.hpp>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#if !INJAMM_CODEGEN_HAS_GLAZE && __has_include(<format>)
#include <format>
#endif

#if !INJAMM_CODEGEN_HAS_GLAZE
namespace injamm::detail {

template <class T>
struct is_std_optional : std::false_type {};
template <class T>
struct is_std_optional<std::optional<T>> : std::true_type {};
template <class T>
inline constexpr bool is_std_optional_v = is_std_optional<std::remove_cvref_t<T>>::value;

} // namespace injamm::detail
#endif

#ifndef INJAMM_CODEGEN_DISABLE_SIMD
#include <injamm/escape.hpp>
#include <injamm/detail/simd_case.hpp>
#endif

#ifndef INJAMM_CODEGEN_DISABLE_SIMD
template <class Buffer>
inline void html_escape_append(Buffer& out, std::string_view sv) {
  injamm::detail::html_escape_into(out, sv);
}
#else
template <class Buffer>
inline void html_escape_append(Buffer& out, std::string_view sv) {
  std::size_t pos = 0;
  while (pos < sv.size()) {
    auto const esc = sv.find_first_of("&<>\"'", pos);
    if (esc == std::string_view::npos) {
      out.append(sv.data() + pos, sv.size() - pos);
      return;
    }
    if (esc > pos) out.append(sv.data() + pos, esc - pos);
    switch (sv[esc]) {
      case '&':  out.append("&amp;", 5);  break;
      case '<':  out.append("&lt;", 4);   break;
      case '>':  out.append("&gt;", 4);   break;
      case '"':  out.append("&quot;", 6); break;
      case '\'': out.append("&#x27;", 6); break;
      default:   break;
    }
    pos = esc + 1;
  }
}
#endif

template <class Buffer, typename N>
inline void append_number(Buffer& out, N n) {
  using U = std::remove_cvref_t<N>;
  char buf[64];
  if constexpr (std::floating_point<U>) {
#if INJAMM_CODEGEN_HAS_GLAZE
    if constexpr (std::same_as<U, float> || std::same_as<U, double>) {
      static_assert(sizeof(buf) >= ::glz::zmij::double_buffer_size);
      auto const* const end = ::glz::to_chars(buf, n);
      out.append(buf, static_cast<std::size_t>(end - buf));
    } else
#endif
    {
#if defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
      auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), n);
      if (ec == std::errc{}) {
        out.append(buf, static_cast<std::size_t>(ptr - buf));
        return;
      }
#endif
      int len = std::snprintf(buf, sizeof(buf), "%.17g", static_cast<double>(n));
      if (len > 0) {
        out.append(buf, static_cast<std::size_t>(len));
      }
    }
  } else {
    auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), n);
    if (ec == std::errc{}) {
      out.append(buf, static_cast<std::size_t>(ptr - buf));
    }
  }
}

inline void filter_title(std::string& s) {
  bool new_word = true;
  for (auto& c : s) {
    if (c == ' ' || c == '\t') {
      new_word = true;
    } else if (new_word && c >= 'a' && c <= 'z') {
      c -= 32;
      new_word = false;
    } else {
      new_word = false;
    }
  }
}

/** @brief RFC 3986 の unreserved 以外を %XX 大文字16進へ（VM filters.hpp と同一規則） */
inline void filter_urlencode(std::string& s) {
  auto const is_unreserved = [](unsigned char uc) noexcept {
    return (uc >= 'A' && uc <= 'Z') || (uc >= 'a' && uc <= 'z') || (uc >= '0' && uc <= '9') ||
           uc == '-' || uc == '_' || uc == '.' || uc == '~';
  };
  std::size_t i = 0;
  while (i < s.size() && is_unreserved(static_cast<unsigned char>(s[i]))) ++i;
  if (i == s.size()) return;
  std::string result;
  result.reserve(s.size() + s.size() / 4);
  result.append(s.data(), i);
  constexpr char hex[] = "0123456789ABCDEF";
  for (; i < s.size(); ++i) {
    char const c  = s[i];
    auto const uc = static_cast<unsigned char>(c);
    if (is_unreserved(uc)) {
      result.push_back(c);
    } else {
      result.push_back('%');
      result.push_back(hex[uc >> 4]);
      result.push_back(hex[uc & 0x0F]);
    }
  }
  s = std::move(result);
}

inline void filter_left(std::string& s, int n) {
  if (n <= 0) return;
  if (n > injamm::detail::max_string_pad_width) n = injamm::detail::max_string_pad_width;
  if (static_cast<int>(s.size()) < n)
    s.insert(0, static_cast<std::size_t>(n) - s.size(), ' ');
}

inline void filter_right(std::string& s, int n) {
  if (n <= 0) return;
  if (n > injamm::detail::max_string_pad_width) n = injamm::detail::max_string_pad_width;
  if (static_cast<int>(s.size()) < n)
    s.append(static_cast<std::size_t>(n) - s.size(), ' ');
}

inline void filter_center(std::string& s, int n) {
  if (n <= 0) return;
  if (n > injamm::detail::max_string_pad_width) n = injamm::detail::max_string_pad_width;
  if (static_cast<int>(s.size()) < n) {
    auto pad = static_cast<std::size_t>(n) - s.size();
    auto left = pad / 2;
    s.reserve(static_cast<std::size_t>(n));
    s.insert(0, left, ' ');
    s.append(pad - left, ' ');
  }
}

inline void filter_replace(std::string& s, std::string_view old_str, std::string_view new_str) {
  if (old_str.empty()) {
    // VM (filters.hpp) と同一: 引数なし replace は全 '\n' を ' ' に置換
    for (auto& c : s) {
      if (c == '\n') c = ' ';
    }
    return;
  }
  auto found = s.find(old_str);
  if (found == std::string::npos) return;
  std::string result;
  result.reserve(s.size());
  std::size_t pos = 0;
  while (found != std::string::npos) {
    result.append(s, pos, found - pos);
    result.append(new_str);
    pos   = found + old_str.size();
    found = s.find(old_str, pos);
  }
  result.append(s, pos, std::string::npos);
  s = std::move(result);
}

inline void filter_default(std::string& s, std::string_view def) {
  if (s.empty()) s = def;
}

inline void filter_indent(std::string& s, int n) {
  if (n <= 0 || s.empty()) return;
  auto const first_nl = s.find('\n');
  if (first_nl == std::string::npos) return;
  constexpr int max_indent = 1000;
  if (n > max_indent) n = max_indent;
  auto const width = static_cast<std::size_t>(n);
  std::size_t newline_count = 1;
  for (std::size_t i = first_nl + 1; i < s.size(); ++i)
    if (s[i] == '\n') ++newline_count;
  std::string result;
  result.reserve(s.size() + width * newline_count);
  std::size_t pos = 0;
  std::size_t nl  = first_nl;
  while (true) {
    result.append(s.data() + pos, nl - pos + 1);
    result.append(width, ' ');
    pos = nl + 1;
    if (pos >= s.size()) break;
    nl = s.find('\n', pos);
    if (nl == std::string::npos) {
      result.append(s.data() + pos, s.size() - pos);
      break;
    }
  }
  s = std::move(result);
}

inline void filter_pad(std::string& s, int n, std::string_view pad_str) {
  if (n > injamm::detail::max_string_pad_width) n = injamm::detail::max_string_pad_width;
  if (n <= 0) return;
  auto const target = static_cast<std::size_t>(n);
  if (s.size() < target) {
    std::string_view use_pad  = pad_str.empty() ? std::string_view{" "} : pad_str;
    auto const      need      = target - s.size();
    auto const      plen      = use_pad.size();
    s.reserve(target);
    if (plen == 1) {
      s.append(need, use_pad[0]);
      return;
    }
    auto const full = need / plen;
    auto const rem  = need % plen;
    for (std::size_t i = 0; i < full; ++i) s.append(use_pad);
    if (rem != 0) s.append(use_pad.data(), rem);
  }
}

inline void filter_pluralize(std::string& s, std::string_view sg, std::string_view pl) {
  long long val = 0;
  if (injamm::detail::parse_int_strict(s, val)) {
    s.assign((val == 1) ? sg : pl);
    return;
  }
  double dval = 0.0;
  if (injamm::detail::parse_float_strict(s, dval)) {
    s.assign((dval == 1.0) ? sg : pl);
  }
}

inline void filter_format([[maybe_unused]] std::string& s) {
  // formatは整形済み文字列をそのまま返す（runtimeではstd::vformat等を使用）
}

inline bool codegen_has_float_marker(std::string_view s) noexcept {
  // ASCII の 'E' (0x45) と 'e' (0x65) は bit5 の差のみ
  for (unsigned char const c : s)
    if (c == '.' || (c | 0x20u) == 'e') return true;
  return false;
}

inline void filter_int_abs(std::string& s) {
  // VM (filters.hpp) と同一: 小数/指数表記は double で処理
  if (codegen_has_float_marker(s)) {
    double val = 0.0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      char buf[128];
      auto [p2, ec2] = std::to_chars(buf, buf + sizeof(buf), std::abs(val));
      if (ec2 == std::errc{}) {
        s.assign(buf, p2);
      }
    }
  } else {
    long long val = 0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      char buf[32];
      auto [tp, tec] = std::to_chars(buf, buf + sizeof(buf), val);
      if (tec == std::errc{}) {
        std::string_view sv(buf, static_cast<std::size_t>(tp - buf));
        if (!sv.empty() && sv[0] == '-') {
          sv.remove_prefix(1);
        }
        s.assign(sv);
      }
    }
  }
}

inline void filter_int_hex(std::string& s) {
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    char buf[32];
    auto [p, e] = std::to_chars(buf, buf + sizeof(buf), val, 16);
    s.assign(buf, p);
  }
}

inline void filter_int_oct(std::string& s) {
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    char buf[32];
    auto [p, e] = std::to_chars(buf, buf + sizeof(buf), val, 8);
    s.assign(buf, p);
  }
}

inline void filter_int_bin(std::string& s) {
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    char buf[65];  // LLONG_MIN: 符号 + 64 桁
    auto [p, ec2] = std::to_chars(buf, buf + sizeof(buf), val, 2);
    if (ec2 == std::errc{}) {
      s.assign(buf, p);
    }
  }
}

inline void filter_int_neg(std::string& s) {
  // VM (filters.hpp) と同一: 小数/指数表記は double で処理
  if (codegen_has_float_marker(s)) {
    double val = 0.0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      char buf[128];
      auto [p2, ec2] = std::to_chars(buf, buf + sizeof(buf), -val);
      if (ec2 == std::errc{}) {
        s.assign(buf, p2);
      }
    }
  } else {
    long long val = 0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      char buf[33];
      if (val < 0) {
        if (auto [tp, tec] = std::to_chars(buf, buf + sizeof(buf), val); tec == std::errc{}) {
          std::string_view sv(buf, static_cast<std::size_t>(tp - buf));
          if (!sv.empty() && sv[0] == '-') s.assign(sv.substr(1));
        }
      } else {
        buf[0] = '-';
        if (auto [tp, tec] = std::to_chars(buf + 1, buf + sizeof(buf), val); tec == std::errc{}) {
          s.assign(buf, static_cast<std::size_t>(tp - buf));
        }
      }
    }
  }
}

inline std::expected<void, injamm::error_ctx> filter_int_mod(std::string& s, int n) {
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    if (n == 0) return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::division_by_zero});
    if (n == -1 && val == std::numeric_limits<long long>::min()) { s = "0"; return {}; }
    val %= n;
    char buf[32];
    if (auto [tp, tec] = std::to_chars(buf, buf + sizeof(buf), val); tec == std::errc{}) {
      s.assign(buf, static_cast<std::size_t>(tp - buf));
    }
  }
  return {};
}

inline void codegen_assign_bool(std::string& s, bool value) {
  if (value) s.assign("true", 4u);
  else s.assign("false", 5u);
}

inline void filter_int_is_neg(std::string& s) {
  // VM (filters.hpp) と同一: 数値パースしてから判定
  if (codegen_has_float_marker(s)) {
    double val = 0.0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      codegen_assign_bool(s, val < 0);
      return;
    }
  }
  long long val = 0;
  if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    codegen_assign_bool(s, val < 0);
  } else {
    codegen_assign_bool(s, false);
  }
}

/** @brief 小数文字列を含む場合の比較ヘルパ (VM の ne/gt/gte/lt/lte と同一ロジック) */
inline bool filter_int_cmp_float(std::string_view s, int op, int target) {
  // op: 0=ne, 1=gt, 2=gte, 3=lt, 4=lte（比較オペコード）
  double val = 0.0;
  if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    double ftarget = static_cast<double>(target);
    switch (op) {
      case 0: return val != ftarget;
      case 1: return val > ftarget;
      case 2: return val >= ftarget;
      case 3: return val < ftarget;
      case 4: return val <= ftarget;
      default: return false;
    }
  }
  return false;
}

inline void filter_int_eq(std::string& s, int n) {
  if (codegen_has_float_marker(s)) {
    double val = 0.0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      codegen_assign_bool(s, val == static_cast<double>(n));
      return;
    }
  }
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    codegen_assign_bool(s, val == n);
  } else {
    codegen_assign_bool(s, false);
  }
}

inline void filter_int_ne(std::string& s, int n) {
  if (codegen_has_float_marker(s)) {
    codegen_assign_bool(s, filter_int_cmp_float(s, 0, n));
    return;
  }
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    codegen_assign_bool(s, val != n);
  } else {
    codegen_assign_bool(s, false);
  }
}

inline void filter_int_gt(std::string& s, int n) {
  if (codegen_has_float_marker(s)) {
    codegen_assign_bool(s, filter_int_cmp_float(s, 1, n));
    return;
  }
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    codegen_assign_bool(s, val > n);
  } else {
    codegen_assign_bool(s, false);
  }
}

inline void filter_int_gte(std::string& s, int n) {
  if (codegen_has_float_marker(s)) {
    codegen_assign_bool(s, filter_int_cmp_float(s, 2, n));
    return;
  }
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    codegen_assign_bool(s, val >= n);
  } else {
    codegen_assign_bool(s, false);
  }
}

inline void filter_int_lt(std::string& s, int n) {
  if (codegen_has_float_marker(s)) {
    codegen_assign_bool(s, filter_int_cmp_float(s, 3, n));
    return;
  }
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    codegen_assign_bool(s, val < n);
  } else {
    codegen_assign_bool(s, false);
  }
}

inline void filter_int_lte(std::string& s, int n) {
  if (codegen_has_float_marker(s)) {
    codegen_assign_bool(s, filter_int_cmp_float(s, 4, n));
    return;
  }
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    codegen_assign_bool(s, val <= n);
  } else {
    codegen_assign_bool(s, false);
  }
}

inline void filter_int_add(std::string& s, int n) {
  // VM (filters.hpp) と同一: 小数/指数表記は double で処理
  if (codegen_has_float_marker(s)) {
    double val = 0.0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      char buf[128];
      auto [p2, ec2] = std::to_chars(buf, buf + sizeof(buf), val + n);
      if (ec2 == std::errc{}) {
        s.assign(buf, p2);
      }
    }
  } else {
    long long val = 0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      char buf[32];
      auto const res = injamm::detail::int_filter_saturating_add(val, n);
      if (auto [tp, tec] = std::to_chars(buf, buf + sizeof(buf), res); tec == std::errc{}) {
        s.assign(buf, tp - buf);
      }
    }
  }
}

inline void filter_int_sub(std::string& s, int n) {
  if (codegen_has_float_marker(s)) {
    double val = 0.0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      char buf[128];
      auto [p2, ec2] = std::to_chars(buf, buf + sizeof(buf), val - n);
      if (ec2 == std::errc{}) {
        s.assign(buf, p2);
      }
    }
  } else {
    long long val = 0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      char buf[32];
      auto const res = injamm::detail::int_filter_saturating_sub(val, n);
      if (auto [tp, tec] = std::to_chars(buf, buf + sizeof(buf), res); tec == std::errc{}) {
        s.assign(buf, tp - buf);
      }
    }
  }
}

inline void filter_int_mul(std::string& s, int n) {
  if (codegen_has_float_marker(s)) {
    double val = 0.0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      char buf[128];
      auto [p2, ec2] = std::to_chars(buf, buf + sizeof(buf), val * n);
      if (ec2 == std::errc{}) {
        s.assign(buf, p2);
      }
    }
  } else {
    long long val = 0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      char buf[32];
      auto const res = injamm::detail::int_filter_saturating_mul(val, n);
      if (auto [tp, tec] = std::to_chars(buf, buf + sizeof(buf), res); tec == std::errc{}) {
        s.assign(buf, tp - buf);
      }
    }
  }
}

inline std::expected<void, injamm::error_ctx> filter_int_div(std::string& s, int n) {
  if (n == 0) return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::division_by_zero});
  if (codegen_has_float_marker(s)) {
    double val = 0.0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      char buf[128];
      auto [p2, ec2] = std::to_chars(buf, buf + sizeof(buf), val / n);
      if (ec2 == std::errc{}) {
        s.assign(buf, p2);
      }
    }
  } else {
    long long val = 0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      if (n == -1 && val == std::numeric_limits<long long>::min()) { s = "9223372036854775808"; return {}; }
      char buf[32];
      if (auto [tp, tec] = std::to_chars(buf, buf + sizeof(buf), val / n); tec == std::errc{}) {
        s.assign(buf, tp - buf);
      }
    }
  }
  return {};
}

inline void filter_float_precision(std::string& s, int n) {
  if (n < 0) n = 0;
  if (n > injamm::detail::max_float_precision) n = injamm::detail::max_float_precision;
  double val = 0.0;
  auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val);
  if (ec == std::errc{}) {
    char buf[512];
    auto [p, e] = std::to_chars(buf, buf + sizeof(buf), val, std::chars_format::fixed, n);
    if (e == std::errc{}) s.assign(buf, p);
  }
}

// round: VM (filters.hpp) と同一の half-away-from-zero 丸め
// precision < 0 → std::round で整数丸め（小数部除去）
// precision >= 0 → pow10 倍して std::round → pow10 で割って固定小数点表示
inline void filter_float_round(std::string& s, int precision) {
  if (precision < 0) precision = 0;
  if (precision > injamm::detail::max_float_precision) precision = injamm::detail::max_float_precision;
  double val = 0.0;
  auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val);
  if (ec != std::errc{}) return;
  if (precision == 0) {
    val = std::round(val);
    constexpr double k_ll_safe = 9.2e18;
    if (val >= -k_ll_safe && val <= k_ll_safe) {
      char buf[32];
      auto [p, e] = std::to_chars(buf, buf + sizeof(buf), static_cast<long long>(val));
      if (e == std::errc{}) s.assign(buf, p);
    } else {
      char buf[512];
      auto [p, e] = std::to_chars(buf, buf + sizeof(buf), val, std::chars_format::fixed, 0);
      if (e == std::errc{}) s.assign(buf, p);
    }
    return;
  }
  double pow10 = 1.0;
  for (int i = 0; i < precision; ++i) pow10 *= 10.0;
  double const scaled = val * pow10;
  if (std::isfinite(scaled)) val = std::round(scaled) / pow10;
  char buf[512];
  auto [p, e] = std::to_chars(buf, buf + sizeof(buf), val, std::chars_format::fixed, precision);
  if (e == std::errc{}) s.assign(buf, p);
}

using bc_opcode = injamm::detail::bc_opcode;
using compare_operand_kind = injamm::detail::compare_operand_kind;

struct codegen_loop_context {
  bool active = false;
  std::size_t index = 0;
  std::size_t size = 0;
};

namespace codegen_compare_detail {

template <class V>
inline constexpr bool c_string_pointer_v = [] {
  using value_type = std::remove_cvref_t<V>;
  if constexpr (std::is_pointer_v<value_type> &&
                std::same_as<std::remove_cv_t<std::remove_pointer_t<value_type>>, char>) {
    return !std::is_volatile_v<std::remove_pointer_t<value_type>>;
  } else {
    return false;
  }
}();

template <class V>
inline constexpr bool string_value_v =
  std::same_as<std::remove_cvref_t<V>, std::string> ||
  std::same_as<std::remove_cvref_t<V>, std::string_view> ||
  c_string_pointer_v<V>;

template <class V>
constexpr std::string_view string_view_of(V const& value) noexcept {
  using value_type = std::remove_cvref_t<V>;
  if constexpr (c_string_pointer_v<value_type>) {
    return value ? std::string_view{value} : std::string_view{};
  } else {
    return injamm::detail::to_sv(value);
  }
}

// 数値・文字列比較は injamm::detail::compare_values（compare_ops.hpp、VM と共用）を使用する。
// bc_opcode 引数の ADL により unqualified 呼び出しでも解決される。
using injamm::detail::compare_values;

template <class R>
constexpr bool compareStringVariable(bc_opcode op, std::string_view lhs, R const& rhs) noexcept {
  using rhs_type = std::remove_cvref_t<R>;
  if constexpr (injamm::detail::is_std_optional_v<rhs_type>) {
    if (!rhs.has_value()) {
      return false;
    }
    using inner_type = std::remove_cvref_t<decltype(*rhs)>;
    if constexpr (injamm::detail::is_std_optional_v<inner_type>) {
      return false;
    } else {
      return compareStringVariable(op, lhs, *rhs);
    }
  } else if constexpr (string_value_v<rhs_type>) {
    return compare_values(op, lhs, string_view_of(rhs));
  } else if constexpr (std::is_enum_v<rhs_type>) {
    using rhs_u = std::underlying_type_t<rhs_type>;
    auto parsed = 0LL;
    if (injamm::detail::parse_int_strict(lhs, parsed)) {
      if constexpr (std::is_unsigned_v<rhs_u>) {
        return injamm::detail::compare_ll_vs_unsigned(op, parsed, static_cast<unsigned long long>(static_cast<rhs_u>(rhs)));
      } else {
        return compare_values(op, parsed, static_cast<long long>(static_cast<rhs_u>(rhs)));
      }
    }
    auto parsed_u = 0ULL;
    if (injamm::detail::parse_u64_strict(lhs, parsed_u)) {
      if constexpr (std::is_unsigned_v<rhs_u>) {
        return compare_values(op, parsed_u, static_cast<unsigned long long>(static_cast<rhs_u>(rhs)));
      } else {
        return injamm::detail::compare_unsigned_vs_ll(op, parsed_u, static_cast<long long>(static_cast<rhs_u>(rhs)));
      }
    }
    auto parsed_f = 0.0;
    if (injamm::detail::parse_float_strict(lhs, parsed_f)) {
      return compare_values(op, parsed_f, static_cast<double>(static_cast<rhs_u>(rhs)));
    }
    return op == bc_opcode::emit_if_ne;
  } else if constexpr (std::floating_point<rhs_type>) {
    auto parsed_i = 0LL;
    if (injamm::detail::parse_int_strict(lhs, parsed_i)) {
      return compare_values(op, static_cast<double>(parsed_i), static_cast<double>(rhs));
    }
    auto parsed_u = 0ULL;
    if (injamm::detail::parse_u64_strict(lhs, parsed_u)) {
      return compare_values(op, static_cast<double>(parsed_u), static_cast<double>(rhs));
    }
    auto parsed_f = 0.0;
    if (injamm::detail::parse_float_strict(lhs, parsed_f)) {
      return compare_values(op, parsed_f, static_cast<double>(rhs));
    }
    return op == bc_opcode::emit_if_ne;
  } else if constexpr (std::is_arithmetic_v<rhs_type>) {
    auto parsed = 0LL;
    if (injamm::detail::parse_int_strict(lhs, parsed)) {
      /** unsigned 64bit RHS は符号/桁落ちしないよう混在比較（VM と同一規則） */
      if constexpr (std::is_unsigned_v<rhs_type> && sizeof(rhs_type) == 8) {
        return injamm::detail::compare_ll_vs_unsigned(op, parsed, static_cast<unsigned long long>(rhs));
      } else {
        return compare_values(op, parsed, static_cast<long long>(rhs));
      }
    }
    auto parsed_u = 0ULL;
    if (injamm::detail::parse_u64_strict(lhs, parsed_u)) {
      if constexpr (std::is_unsigned_v<rhs_type>) {
        return compare_values(op, parsed_u, static_cast<unsigned long long>(rhs));
      } else {
        return injamm::detail::compare_unsigned_vs_ll(op, parsed_u, static_cast<long long>(rhs));
      }
    }
    auto parsed_f = 0.0;
    if (injamm::detail::parse_float_strict(lhs, parsed_f)) {
      return compare_values(op, parsed_f, static_cast<double>(rhs));
    }
    return op == bc_opcode::emit_if_ne;
  } else {
    return false;
  }
}

template <class L, class R>
constexpr bool compareString(bc_opcode op, compare_operand_kind rhs_kind, L const& lhs, R const& rhs) noexcept {
  auto const lhs_view = string_view_of(lhs);
  if (rhs_kind == compare_operand_kind::variable || rhs_kind == compare_operand_kind::field ||
      rhs_kind == compare_operand_kind::this_ || rhs_kind == compare_operand_kind::loop_special ||
      rhs_kind == compare_operand_kind::parent_loop_special) {
    return compareStringVariable(op, lhs_view, rhs);
  }
  if (rhs_kind == compare_operand_kind::string_literal) {
    if constexpr (string_value_v<std::remove_cvref_t<R>>) {
      return compare_values(op, lhs_view, string_view_of(rhs));
    } else {
      return false;
    }
  }
  if (rhs_kind == compare_operand_kind::int_literal || rhs_kind == compare_operand_kind::int64_literal) {
    if constexpr (std::is_arithmetic_v<std::remove_cvref_t<R>> || std::is_enum_v<std::remove_cvref_t<R>>) {
      auto parsed = 0LL;
      if (!injamm::detail::parse_int_strict(lhs_view, parsed)) {
        auto parsed_u = 0ULL;
        if (injamm::detail::parse_u64_strict(lhs_view, parsed_u)) {
          return injamm::detail::compare_unsigned_vs_ll(op, parsed_u, static_cast<long long>(rhs));
        }
        return op == bc_opcode::emit_if_ne;
      }
      auto const rhs_value = static_cast<long long>(rhs);
      return compare_values(op, parsed, rhs_value);
    } else {
      return false;
    }
  }
  if (rhs_kind == compare_operand_kind::uint64_literal) {
    if constexpr (std::is_arithmetic_v<std::remove_cvref_t<R>> || std::is_enum_v<std::remove_cvref_t<R>>) {
      auto parsed_i = 0LL;
      if (injamm::detail::parse_int_strict(lhs_view, parsed_i)) {
        return injamm::detail::compare_ll_vs_unsigned(op, parsed_i, static_cast<unsigned long long>(rhs));
      }
      auto parsed_u = 0ULL;
      if (injamm::detail::parse_u64_strict(lhs_view, parsed_u)) {
        return compare_values(op, parsed_u, static_cast<unsigned long long>(rhs));
      }
      return op == bc_opcode::emit_if_ne;
    } else {
      return false;
    }
  }
  if (rhs_kind == compare_operand_kind::float_literal) {
    /** 文字列 LHS と浮動小数リテラル: LHS を整数 → 浮動小数の順に厳格解釈して数値比較 */
    if constexpr (std::is_arithmetic_v<std::remove_cvref_t<R>>) {
      auto parsed_i = 0LL;
      if (injamm::detail::parse_int_strict(lhs_view, parsed_i)) {
        return compare_values(op, static_cast<double>(parsed_i), static_cast<double>(rhs));
      }
      auto parsed_u = 0ULL;
      if (injamm::detail::parse_u64_strict(lhs_view, parsed_u)) {
        return compare_values(op, static_cast<double>(parsed_u), static_cast<double>(rhs));
      }
      auto parsed_f = 0.0;
      if (injamm::detail::parse_float_strict(lhs_view, parsed_f)) {
        return compare_values(op, parsed_f, static_cast<double>(rhs));
      }
      return op == bc_opcode::emit_if_ne;
    } else {
      return false;
    }
  }
  return false;
}

template <class L, class R>
constexpr bool compareArithmeticVariable(bc_opcode op, L lhs, R const& rhs) noexcept {
  using rhs_type = std::remove_cvref_t<R>;
  if constexpr (injamm::detail::is_std_optional_v<rhs_type>) {
    if (!rhs.has_value()) {
      return false;
    }
    using inner_type = std::remove_cvref_t<decltype(*rhs)>;
    if constexpr (injamm::detail::is_std_optional_v<inner_type>) {
      return false;
    } else {
      return compareArithmeticVariable(op, lhs, *rhs);
    }
  } else if constexpr (std::is_enum_v<rhs_type>) {
    using rhs_u = std::underlying_type_t<rhs_type>;
    if constexpr (std::floating_point<L>) {
      return compare_values(op, static_cast<double>(lhs), static_cast<double>(static_cast<rhs_u>(rhs)));
    } else if constexpr (std::is_unsigned_v<L> && std::is_unsigned_v<rhs_u>) {
      return compare_values(op, static_cast<unsigned long long>(lhs), static_cast<unsigned long long>(static_cast<rhs_u>(rhs)));
    } else if constexpr (std::is_unsigned_v<L> && !std::is_unsigned_v<rhs_u>) {
      return injamm::detail::compare_unsigned_vs_ll(op, static_cast<unsigned long long>(lhs), static_cast<long long>(static_cast<rhs_u>(rhs)));
    } else if constexpr (!std::is_unsigned_v<L> && std::is_unsigned_v<rhs_u>) {
      return injamm::detail::compare_ll_vs_unsigned(op, static_cast<long long>(lhs), static_cast<unsigned long long>(static_cast<rhs_u>(rhs)));
    } else {
      return compare_values(op, static_cast<long long>(lhs), static_cast<long long>(static_cast<rhs_u>(rhs)));
    }
  } else if constexpr (std::floating_point<rhs_type>) {
    return compare_values(op, static_cast<double>(lhs), static_cast<double>(rhs));
  } else if constexpr (std::is_arithmetic_v<rhs_type>) {
    if constexpr (std::is_unsigned_v<rhs_type> && sizeof(rhs_type) == 8) {
      /** unsigned 64bit RHS は桁落ちしないよう混在比較（VM と同一規則）。
       *  浮動小数 LHS は double で、LHS も unsigned 64bit なら unsigned のまま比較する */
      if constexpr (std::floating_point<L>) {
        return compare_values(op, static_cast<double>(lhs), static_cast<double>(rhs));
      } else if constexpr (std::is_unsigned_v<L> && sizeof(L) == 8) {
        return compare_values(op, static_cast<unsigned long long>(lhs), static_cast<unsigned long long>(rhs));
      } else {
        return injamm::detail::compare_ll_vs_unsigned(op, static_cast<long long>(lhs), rhs);
      }
    } else if constexpr (std::is_unsigned_v<L> && sizeof(L) == 8 && !std::floating_point<rhs_type>) {
      /** unsigned 64bit LHS は long long へのキャストで桁落ちするため混在比較 */
      return injamm::detail::compare_unsigned_vs_ll(op, static_cast<unsigned long long>(lhs), static_cast<long long>(rhs));
    } else {
      auto const rhs_value = static_cast<long long>(rhs);
      if constexpr (std::floating_point<L>) {
        return compare_values(op, static_cast<double>(lhs), static_cast<double>(rhs_value));
      } else {
        return compare_values(op, static_cast<long long>(lhs), rhs_value);
      }
    }
  } else if constexpr (string_value_v<rhs_type>) {
    /** VM handle_emit_if_cmp と同一規則: 数値文字列 RHS は数値比較する（整数・浮動小数を分離） */
    auto const  sv       = string_view_of(rhs);
    auto        parsed_i = 0LL;
    if (injamm::detail::parse_int_strict(sv, parsed_i)) {
      if constexpr (std::floating_point<L>) {
        return compare_values(op, static_cast<double>(lhs), static_cast<double>(parsed_i));
      } else if constexpr (std::is_unsigned_v<L> && sizeof(L) == 8) {
        /** unsigned 64bit LHS vs 負値を含む整数文字列は桁落ちしない混在比較（VM と同一） */
        return injamm::detail::compare_unsigned_vs_ll(op, static_cast<unsigned long long>(lhs), parsed_i);
      } else {
        return compare_values(op, static_cast<long long>(lhs), parsed_i);
      }
    }
    auto parsed_u = 0ULL;
    if (injamm::detail::parse_u64_strict(sv, parsed_u)) {
      if constexpr (std::floating_point<L>) {
        return compare_values(op, static_cast<double>(lhs), static_cast<double>(parsed_u));
      } else if constexpr (std::is_unsigned_v<L>) {
        return compare_values(op, static_cast<unsigned long long>(lhs), parsed_u);
      } else {
        return injamm::detail::compare_ll_vs_unsigned(op, static_cast<long long>(lhs), parsed_u);
      }
    }
    auto parsed_f = 0.0;
    if (injamm::detail::parse_float_strict(sv, parsed_f)) {
      return compare_values(op, static_cast<double>(lhs), parsed_f);
    }
    return op == bc_opcode::emit_if_ne;
  } else {
    return false;
  }
}

template <class L, class R>
constexpr bool compareEnumVariable(bc_opcode op, L lhs, R const& rhs) noexcept {
  using lhs_type = std::remove_cvref_t<L>;
  using rhs_type = std::remove_cvref_t<R>;
  using lhs_u    = std::underlying_type_t<lhs_type>;
  if constexpr (injamm::detail::is_std_optional_v<rhs_type>) {
    if (!rhs.has_value()) {
      return false;
    }
    using inner_type = std::remove_cvref_t<decltype(*rhs)>;
    if constexpr (injamm::detail::is_std_optional_v<inner_type>) {
      return false;
    } else {
      return compareEnumVariable(op, lhs, *rhs);
    }
  } else if constexpr (std::is_enum_v<rhs_type>) {
    using rhs_u = std::underlying_type_t<rhs_type>;
    if constexpr (std::is_unsigned_v<lhs_u> && std::is_unsigned_v<rhs_u>) {
      return compare_values(op, static_cast<unsigned long long>(static_cast<lhs_u>(lhs)),
                            static_cast<unsigned long long>(static_cast<rhs_u>(rhs)));
    } else if constexpr (std::is_unsigned_v<lhs_u> && !std::is_unsigned_v<rhs_u>) {
      return injamm::detail::compare_unsigned_vs_ll(
          op, static_cast<unsigned long long>(static_cast<lhs_u>(lhs)),
          static_cast<long long>(static_cast<rhs_u>(rhs)));
    } else if constexpr (!std::is_unsigned_v<lhs_u> && std::is_unsigned_v<rhs_u>) {
      return injamm::detail::compare_ll_vs_unsigned(
          op, static_cast<long long>(static_cast<lhs_u>(lhs)),
          static_cast<unsigned long long>(static_cast<rhs_u>(rhs)));
    } else {
      return compare_values(op, static_cast<long long>(static_cast<lhs_u>(lhs)),
                            static_cast<long long>(static_cast<rhs_u>(rhs)));
    }
  } else if constexpr (std::floating_point<rhs_type>) {
    /** enum と浮動小数: VM handle_emit_if_cmp と同一（underlying 整数を double で比較） */
    return compare_values(op, static_cast<double>(static_cast<lhs_u>(lhs)), static_cast<double>(rhs));
  } else if constexpr (std::is_arithmetic_v<rhs_type>) {
    /** enum と整数: 符号混在（enum(-1) vs UINT64_MAX 等）でも桁落ち・符号反転しないよう厳密比較 */
    if constexpr (std::is_unsigned_v<lhs_u> && std::is_unsigned_v<rhs_type>) {
      return compare_values(op, static_cast<unsigned long long>(static_cast<lhs_u>(lhs)),
                            static_cast<unsigned long long>(rhs));
    } else if constexpr (std::is_unsigned_v<lhs_u> && !std::is_unsigned_v<rhs_type>) {
      return injamm::detail::compare_unsigned_vs_ll(
          op, static_cast<unsigned long long>(static_cast<lhs_u>(lhs)), static_cast<long long>(rhs));
    } else if constexpr (!std::is_unsigned_v<lhs_u> && std::is_unsigned_v<rhs_type>) {
      return injamm::detail::compare_ll_vs_unsigned(
          op, static_cast<long long>(static_cast<lhs_u>(lhs)), static_cast<unsigned long long>(rhs));
    } else {
      return compare_values(op, static_cast<long long>(static_cast<lhs_u>(lhs)), static_cast<long long>(rhs));
    }
  } else if constexpr (string_value_v<rhs_type>) {
    /** 数値文字列を先に分類し、VM と同じ int64/u64/float 規則で比較する。
     *  いずれにもならない場合だけ列挙子名として解決する。 */
    auto const sv = string_view_of(rhs);
    auto parsed_i = 0LL;
    if (injamm::detail::parse_int_strict(sv, parsed_i)) {
      if constexpr (std::is_unsigned_v<lhs_u>) {
        return injamm::detail::compare_unsigned_vs_ll(
            op, static_cast<unsigned long long>(static_cast<lhs_u>(lhs)), parsed_i);
      } else {
        return compare_values(op, static_cast<long long>(static_cast<lhs_u>(lhs)), parsed_i);
      }
    }
    auto parsed_u = 0ULL;
    if (injamm::detail::parse_u64_strict(sv, parsed_u)) {
      if constexpr (std::is_unsigned_v<lhs_u>) {
        return compare_values(
            op, static_cast<unsigned long long>(static_cast<lhs_u>(lhs)), parsed_u);
      } else {
        return injamm::detail::compare_ll_vs_unsigned(
            op, static_cast<long long>(static_cast<lhs_u>(lhs)), parsed_u);
      }
    }
    auto parsed_f = 0.0;
    if (injamm::detail::parse_float_strict(sv, parsed_f)) {
      return compare_values(op, static_cast<double>(static_cast<lhs_u>(lhs)), parsed_f);
    }
    if (auto ev = injamm::detail::enum_name_to_underlying<lhs_type>(sv)) {
      return compare_values(op, static_cast<lhs_u>(lhs), *ev);
    }
    return op == bc_opcode::emit_if_ne;
  } else {
    return false;
  }
}

} // namespace codegen_compare_detail

namespace codegen_field_detail {

#if INJAMM_CODEGEN_HAS_GLAZE
/** @brief 明示的 glz::meta / glz::merge を持つ型か（メンバ名オーバーライド判定に使用） */
template <class T>
inline constexpr bool has_explicit_glaze_meta_v =
    ::glz::glaze_object_t<std::remove_cvref_t<T>> || ::glz::glaze_merge_t<std::remove_cvref_t<T>>;

/** @brief glz::reflect<T>::keys からコンパイル時にキーのインデックスを探索する（無ければ -1） */
template <class T, injamm::fixed_string Key>
consteval int reflect_key_index() noexcept {
  using U = std::remove_cvref_t<T>;
  if constexpr (injamm::detail::ct_glz_reflectable<U>) {
    if constexpr (requires { ::glz::reflect<U>::keys; }) {
      constexpr auto sz = static_cast<std::size_t>(::glz::reflect<U>::size);
      for (std::size_t i = 0; i < sz; ++i) {
        if (std::string_view{::glz::reflect<U>::keys[i]} == std::string_view{Key.data, Key.size()}) {
          return static_cast<int>(i);
        }
      }
    }
  }
  return -1;
}

template <class T, injamm::fixed_string Key>
inline constexpr int reflect_key_index_v = reflect_key_index<T, Key>();

/** @brief glz::reflect<T> 経由でコンパイル時定数インデックスのメンバへアクセスする */
template <injamm::fixed_string Key, class T>
constexpr decltype(auto) reflect_get(T const& obj) noexcept {
  using U = std::remove_cvref_t<T>;
  constexpr int idx = reflect_key_index_v<U, Key>;
  static_assert(idx >= 0, "field not found in glz::reflect<T>");
  if constexpr (has_explicit_glaze_meta_v<U>) {
    return ::glz::get_member(obj, ::glz::get<static_cast<std::size_t>(idx)>(::glz::reflect<U>::values));
  } else {
    return ::glz::get<static_cast<std::size_t>(idx)>(::glz::to_tie(obj));
  }
}
#else
/** @brief Glaze 非依存フォールバック: 通常メンバ直接アクセスのみ使用 */
template <class T>
inline constexpr bool has_explicit_glaze_meta_v = false;

template <class T, injamm::fixed_string Key>
inline constexpr int reflect_key_index_v = -1;

template <injamm::fixed_string Key, class T>
constexpr decltype(auto) reflect_get(T const& obj) noexcept {
  static_assert(reflect_key_index_v<T, Key> >= 0,
                "field not found (Glaze reflection disabled via INJAMM_CODEGEN_NO_GLAZE or missing <glaze/glaze.hpp>)");
  return obj;
}
#endif

} // namespace codegen_field_detail

template <class L, class R>
constexpr bool codegen_compare(bc_opcode op, compare_operand_kind rhs_kind, L const& lhs, R const& rhs) noexcept {
  using lhs_type = std::remove_cvref_t<L>;
  using rhs_type = std::remove_cvref_t<R>;
  if constexpr (injamm::detail::is_std_optional_v<lhs_type>) {
    /** optional LHS は有効値を展開して比較する（VM handle_emit_if_cmp と同一。無効値は偽） */
    if (!lhs.has_value()) {
      return false;
    }
    return codegen_compare(op, rhs_kind, *lhs, rhs);
  } else if constexpr (codegen_compare_detail::string_value_v<lhs_type>) {
    return codegen_compare_detail::compareString(op, rhs_kind, lhs, rhs);
  } else if constexpr (std::is_enum_v<lhs_type>) {
    using underlying_type = std::underlying_type_t<lhs_type>;
    auto const lhs_value = static_cast<long long>(static_cast<underlying_type>(lhs));
    if (rhs_kind == compare_operand_kind::variable || rhs_kind == compare_operand_kind::field ||
        rhs_kind == compare_operand_kind::this_ || rhs_kind == compare_operand_kind::loop_special ||
        rhs_kind == compare_operand_kind::parent_loop_special) {
      return codegen_compare_detail::compareEnumVariable(op, lhs, rhs);
    }
    if (rhs_kind == compare_operand_kind::string_literal) {
      /** 文字列 RHS は列挙子名として実行時解決する（VM handle_emit_if_cmp と同一規則） */
      if constexpr (codegen_compare_detail::string_value_v<rhs_type>) {
        if (auto ev = injamm::detail::enum_name_to_underlying<lhs_type>(codegen_compare_detail::string_view_of(rhs))) {
          return codegen_compare_detail::compare_values(op, static_cast<underlying_type>(lhs), *ev);
        }
        return op == bc_opcode::emit_if_ne;
      } else {
        return false;
      }
    }
    if constexpr (std::is_arithmetic_v<rhs_type> || std::is_enum_v<rhs_type>) {
      if (rhs_kind == compare_operand_kind::int_literal || rhs_kind == compare_operand_kind::int64_literal ||
          rhs_kind == compare_operand_kind::none) {
        if constexpr (std::is_unsigned_v<underlying_type>) {
          return injamm::detail::compare_unsigned_vs_ll(
            op, static_cast<unsigned long long>(static_cast<underlying_type>(lhs)), static_cast<long long>(rhs));
        } else {
          return codegen_compare_detail::compare_values(op, lhs_value, static_cast<long long>(rhs));
        }
      }
      if (rhs_kind == compare_operand_kind::uint64_literal) {
        if constexpr (std::is_unsigned_v<underlying_type>) {
          return codegen_compare_detail::compare_values(
            op, static_cast<unsigned long long>(static_cast<underlying_type>(lhs)), static_cast<unsigned long long>(rhs));
        } else {
          return injamm::detail::compare_ll_vs_unsigned(op, lhs_value, static_cast<unsigned long long>(rhs));
        }
      }
      if (rhs_kind == compare_operand_kind::float_literal) {
        /** enum と浮動小数リテラル: VM handle_emit_if_cmp と同一（underlying を double で比較） */
        return codegen_compare_detail::compare_values(
          op, static_cast<double>(static_cast<underlying_type>(lhs)), static_cast<double>(rhs));
      }
    }
    return false;
  } else if constexpr (std::is_arithmetic_v<lhs_type>) {
    if (rhs_kind == compare_operand_kind::variable || rhs_kind == compare_operand_kind::field ||
        rhs_kind == compare_operand_kind::this_ || rhs_kind == compare_operand_kind::loop_special ||
        rhs_kind == compare_operand_kind::parent_loop_special) {
      return codegen_compare_detail::compareArithmeticVariable(op, lhs, rhs);
    }
    if (rhs_kind == compare_operand_kind::string_literal) {
      /** 数値 LHS と非数値（文字列）RHS は等しくない（VM と同一） */
      return op == bc_opcode::emit_if_ne;
    }
    if constexpr (std::is_arithmetic_v<rhs_type> || std::is_enum_v<rhs_type>) {
      if (rhs_kind == compare_operand_kind::float_literal) {
        /** 浮動小数リテラル RHS は double で比較 */
        return codegen_compare_detail::compare_values(op, static_cast<double>(lhs), static_cast<double>(rhs));
      }
      if (rhs_kind == compare_operand_kind::int_literal || rhs_kind == compare_operand_kind::int64_literal ||
          rhs_kind == compare_operand_kind::none) {
        if constexpr (std::floating_point<lhs_type>) {
          return codegen_compare_detail::compare_values(op, static_cast<double>(lhs), static_cast<double>(rhs));
        } else if constexpr (std::is_unsigned_v<lhs_type> && sizeof(lhs_type) == 8) {
          /** unsigned 64bit は桁落ちしないよう混在比較（VM と同一規則） */
          return injamm::detail::compare_unsigned_vs_ll(op, lhs, static_cast<long long>(rhs));
        } else {
          return codegen_compare_detail::compare_values(op, static_cast<long long>(lhs), static_cast<long long>(rhs));
        }
      }
      if (rhs_kind == compare_operand_kind::uint64_literal) {
        if constexpr (std::floating_point<lhs_type>) {
          return codegen_compare_detail::compare_values(op, static_cast<double>(lhs), static_cast<double>(rhs));
        } else if constexpr (std::is_unsigned_v<lhs_type> && sizeof(lhs_type) == 8) {
          return codegen_compare_detail::compare_values(op, static_cast<unsigned long long>(lhs),
                                                        static_cast<unsigned long long>(rhs));
        } else {
          return injamm::detail::compare_ll_vs_unsigned(op, static_cast<long long>(lhs),
                                                         static_cast<unsigned long long>(rhs));
        }
      }
    }
    return false;
  } else {
    (void)lhs;
    (void)rhs;
    return false;
  }
}

template <class V>
inline constexpr bool codegen_unsupported_string_v = [] {
  using value_type = std::remove_cvref_t<V>;
  constexpr bool char_array =
      std::is_array_v<value_type> &&
      std::same_as<std::remove_cv_t<std::remove_extent_t<value_type>>, char>;
  constexpr bool volatile_char_pointer =
      std::is_pointer_v<value_type> &&
      std::same_as<std::remove_cv_t<std::remove_pointer_t<value_type>>, char> &&
      std::is_volatile_v<std::remove_pointer_t<value_type>>;
  return char_array || volatile_char_pointer;
}();

template <class Buffer, typename V>
inline void append_value(Buffer& out, V const& v) {
  using U = std::remove_cvref_t<V>;
  if constexpr (codegen_unsupported_string_v<U>) {
    static_assert(!codegen_unsupported_string_v<U>,
                  "raw char arrays and volatile C strings are not supported by codegen output");
  } else if constexpr (std::is_same_v<U, std::string> || std::is_same_v<U, std::string_view>) {
    out.append(v);
  } else if constexpr (codegen_compare_detail::c_string_pointer_v<U>) {
    out.append(v ? std::string_view{v} : std::string_view{});
  } else if constexpr (std::is_same_v<U, bool>) {
    if (v) out.append("true", 4u);
    else out.append("false", 5u);
  } else if constexpr (std::is_arithmetic_v<U>) {
    append_number(out, v);
  } else if constexpr (std::is_enum_v<U>) {
    /** VM / NTTP と同じく serialize_enum 経由で列挙子名を出力（未知値・ENABLE_ENUM=OFF は underlying 整数） */
    (void)injamm::detail::serialize_enum(out, v, /*raw=*/true);
  } else if constexpr (injamm::detail::is_std_optional_v<U>) {
    if (v.has_value()) {
      append_value(out, *v);
    }
#if INJAMM_CODEGEN_HAS_GLAZE
  } else if constexpr (injamm::detail::serializable_v<U>) {
    serialize_value(out, v);
  } else if constexpr (injamm::detail::ct_glz_reflectable<U>) {
    if constexpr (::glz::write_supported<U, ::glz::JSON>) {
      std::string scratch;
      (void)::glz::write_json(v, scratch);
      out.append(scratch);
    }
#endif
  } else {
    out.append(v);
  }
}

/** @brief スカラー（bool/算術型/enum）のセクション本体を 1 回だけ実行するか判定
 *  @details VM (bytecode_exec.hpp do_section) の「非ゼロ = 真」セマンティクスと対応。
 *           codegen はこの trait で if constexpr 分岐を生成し、スカラー値に対して
 *           range-for を出力しないようにする。optional は false（VM 側は
 *           has_value で分岐するため別経路）。 */
template <class V>
inline constexpr bool codegen_scalar_section_v =
    std::is_same_v<std::remove_cvref_t<V>, bool> ||
    std::is_arithmetic_v<std::remove_cvref_t<V>> ||
    std::is_enum_v<std::remove_cvref_t<V>>;

/** @brief std::optional のセクション本体を 1 回だけ実行するか判定（VM の has_value 分岐に対応）
 *  @details VM (bytecode_exec.hpp do_section) は optional を has_value() で判定し、
 *           有値時は *opt を要素スコープとして本体を 1 回実行する。 */
template <class V>
inline constexpr bool codegen_optional_section_v =
    injamm::detail::is_std_optional_v<std::remove_cvref_t<V>>;

#if INJAMM_CODEGEN_HAS_GLAZE
template <class V>
concept codegen_iterable_section = requires(V const& v) {
  v.begin();
  v.end();
};

/** @brief リフレクタブルな構造体（コンテナではない）をフィールド列挙セクションとして扱う */
template <class V>
inline constexpr bool codegen_reflectable_section_v =
    injamm::detail::ct_glz_reflectable<std::remove_cvref_t<V>> &&
    !codegen_iterable_section<std::remove_cvref_t<V>>;
#else
template <class V>
inline constexpr bool codegen_reflectable_section_v = false;
#endif

/** @brief std::string/string_view/C-string セクションを文字範囲ではなく値として 1 回実行する。 */
template <class V>
inline constexpr bool codegen_c_string_pointer_v = codegen_compare_detail::c_string_pointer_v<V>;

template <class V>
inline constexpr bool codegen_string_section_v =
    std::same_as<std::remove_cvref_t<V>, std::string> ||
    std::same_as<std::remove_cvref_t<V>, std::string_view> ||
    codegen_c_string_pointer_v<V>;

/** @brief VM ct_is_vector_like と同一のコンテナ判定（Glaze 非依存ビルドでも使用） */
template <class T>
concept codegen_vector_like =
    !std::is_arithmetic_v<T> && !std::same_as<T, std::string> && !std::same_as<T, std::string_view> &&
    !injamm::detail::single_pass_range<T> &&
    requires(T const& v) {
      typename T::value_type;
      { v.size() } -> std::convertible_to<std::size_t>;
      { v[0] };
      { v.begin() };
      { v.end() };
    };

/** @brief VM ct_is_map_like と同一のコンテナ判定 */
template <class T>
concept codegen_map_like =
    !injamm::detail::single_pass_range<T> &&
    requires(T const& v) {
  typename T::key_type;
  typename T::mapped_type;
  typename T::value_type;
  { v.size() } -> std::convertible_to<std::size_t>;
  { v.begin() };
  { v.end() };
};

/** @brief VM ct_is_set_like と同一のコンテナ判定 */
template <class T>
concept codegen_set_like =
    !std::is_arithmetic_v<T> && !std::same_as<T, std::string> && !std::same_as<T, std::string_view> &&
    !injamm::detail::single_pass_range<T> &&
    requires(T const& v) {
      typename T::value_type;
      { v.size() } -> std::convertible_to<std::size_t>;
      { v.begin() };
      { v.end() };
    } &&
    !requires(T const& v, std::size_t i) { { v[i] }; } &&
    !requires {
      typename T::key_type;
      typename T::mapped_type;
    };

template <typename V>
constexpr bool value_empty(V const& v) {
  using U = std::remove_cvref_t<V>;
  if constexpr (codegen_unsupported_string_v<U>) {
    static_assert(!codegen_unsupported_string_v<U>,
                  "raw char arrays and volatile C strings are not supported by codegen helpers");
  } else if constexpr (std::same_as<U, bool>) {
    // VM (bytecode_exec.hpp do_inverted) と同一: bool は !v、数値は 0 との比較
    return !v;
  } else if constexpr (codegen_vector_like<U> || codegen_map_like<U> || codegen_set_like<U>) {
    return v.empty();
  } else if constexpr (injamm::detail::is_std_optional_v<U>) {
    return !v.has_value();
  } else if constexpr (std::same_as<U, std::string> || std::same_as<U, std::string_view> || codegen_c_string_pointer_v<U>) {
    return injamm::detail::to_sv(v).empty();
  } else if constexpr (std::is_arithmetic_v<U>) {
    return v == 0;
  } else if constexpr (std::is_enum_v<U>) {
    return static_cast<std::underlying_type_t<U>>(v) == 0;
  } else if constexpr (injamm::detail::forward_iterable<U>) {
    if constexpr (requires { v.empty(); }) {
      return v.empty();
    } else if constexpr (requires { v.size(); }) {
      return v.size() == 0;
    } else {
      return !(v.begin() != v.end());
    }
#if INJAMM_CODEGEN_HAS_GLAZE
  } else if constexpr (injamm::detail::ct_glz_reflectable<U> || (std::is_class_v<U> && std::is_aggregate_v<U>)) {
    // reflectable 構造体（非アグリゲート + 明示 glz::meta を含む）とアグリゲート構造体は非空扱い
    return false;
#else
  } else if constexpr (std::is_class_v<U> && std::is_aggregate_v<U>) {
    // Glaze 非依存でもアグリゲート構造体は非空扱い
    return false;
#endif
  } else {
    // VM の初期値どおり: 未対応型（unique_ptr 等）は空として扱う
    return true;
  }
}

template <typename V>
constexpr std::size_t value_size(V const& v) {
  if constexpr (codegen_unsupported_string_v<V>) {
    static_assert(!codegen_unsupported_string_v<V>,
                  "raw char arrays and volatile C strings are not supported by codegen helpers");
  } else if constexpr (std::is_arithmetic_v<V> || std::is_enum_v<V>) {
    (void)v;
    return 0;
  } else if constexpr (injamm::detail::is_std_optional_v<V>) {
    /** optional のサイズは有効値の有無（VM size_of_field と同一規則） */
    return v.has_value() ? 1u : 0u;
  } else if constexpr (std::is_same_v<V, std::string> || std::is_same_v<V, std::string_view>) {
    return v.size();
  } else if constexpr (codegen_c_string_pointer_v<V>) {
    return v ? std::string_view{v}.size() : 0;
#if INJAMM_CODEGEN_HAS_GLAZE
  } else if constexpr (injamm::detail::ct_glz_reflectable<V> && !injamm::detail::forward_iterable<V>) {
    (void)v;
    return 0;
#endif
  } else if constexpr (requires { v.size(); }) {
    return v.size();
  } else if constexpr (requires { v.begin(); v.end(); }) {
    /** size() を持たない iterable（std::forward_list 等）は begin()/end() で走査して数える
     *  （VM handle_emit_var_size の forward_iterable フォールバックと同一規則） */
    std::size_t n = 0;
    auto it = v.begin();
    auto end = v.end();
    for (; it != end; ++it) ++n;
    return n;
  } else {
    (void)v;
    return 0;
  }
}

template <class Buffer, typename V>
inline void html_escape_append_value(Buffer& out, V const& v) {
  using U = std::remove_cvref_t<V>;
  if constexpr (codegen_unsupported_string_v<U>) {
    static_assert(!codegen_unsupported_string_v<U>,
                  "raw char arrays and volatile C strings are not supported by codegen output");
  } else if constexpr (std::is_same_v<U, std::string> || std::is_same_v<U, std::string_view>) {
    html_escape_append(out, v);
  } else if constexpr (codegen_c_string_pointer_v<U>) {
    html_escape_append(out, v ? std::string_view{v} : std::string_view{});
  } else if constexpr (std::is_same_v<U, bool>) {
    if (v) out.append("true", 4u);
    else out.append("false", 5u);
  } else if constexpr (std::is_arithmetic_v<U>) {
    append_number(out, v);
  } else if constexpr (std::is_enum_v<U>) {
    /** VM / NTTP と同じく serialize_enum 経由で列挙子名を HTML エスケープ付き出力 */
    (void)injamm::detail::serialize_enum(out, v, /*raw=*/false);
  } else if constexpr (injamm::detail::is_std_optional_v<U>) {
    if (v.has_value()) {
      html_escape_append_value(out, *v);
    }
#if INJAMM_CODEGEN_HAS_GLAZE
  } else if constexpr (injamm::detail::serializable_v<U>) {
    std::string scratch;
    serialize_value(scratch, v);
    html_escape_append(out, scratch);
  } else if constexpr (injamm::detail::ct_glz_reflectable<U>) {
    if constexpr (::glz::write_supported<U, ::glz::JSON>) {
      std::string scratch;
      (void)::glz::write_json(v, scratch);
      html_escape_append(out, scratch);
    }
#endif
  } else {
    html_escape_append(out, v);
  }
}

/** @brief `{{root}}` 単体の出力を VM/NTTP の handle_emit_at_root と同一規則にする
 *  @details 文字列系は HTML エスケープ、`serializable_v` のスカラーは raw シリアライズ、
 *           構造体・コンテナ・optional などそれ以外の型は何も出力しない。 */
template <class Buffer, class V>
inline void codegen_emit_root_value(Buffer& out, V const& v) {
  using U = std::remove_cvref_t<V>;
  if constexpr (std::is_same_v<U, std::string> || std::is_same_v<U, std::string_view> || codegen_c_string_pointer_v<U>) {
    html_escape_append_value(out, v);
  } else if constexpr (std::is_integral_v<U> || std::is_floating_point_v<U> || std::is_enum_v<U>) {
    append_value(out, v);
  }
}

/** @brief フィルタ入力用に任意の値を _filtered へロードする（optional 展開・Glaze 有無の双方に対応） */
template <class V>
inline void codegen_load_filtered(std::string& out, V const& v) {
  using U = std::remove_cvref_t<V>;
  if constexpr (injamm::detail::is_std_optional_v<U>) {
    out.clear();
    if (v.has_value()) {
      codegen_load_filtered(out, *v);
    }
  } else {
#if INJAMM_CODEGEN_HAS_GLAZE
    if constexpr (::injamm::detail::serializable_v<U>) {
      out.clear();
      ::injamm::detail::serialize_value(out, v);
    } else if constexpr (::injamm::detail::ct_glz_reflectable<U>) {
      out.clear();
      (void)::glz::write_json(v, out);
    } else {
      out.assign(v.data(), v.size());
    }
#else
    out.clear();
    append_value(out, v);
#endif
  }
}

/** @brief to_json フィルタ用に値を _filtered へロードする */
template <class V>
inline void codegen_load_filtered_json(std::string& out, V const& v) {
  out.clear();
#if INJAMM_CODEGEN_HAS_GLAZE
  using U = std::remove_cvref_t<V>;
  if constexpr (injamm::detail::is_std_optional_v<U>) {
    if (v.has_value()) {
      codegen_load_filtered_json(out, *v);
    } else {
      out.append("null");
    }
  } else if constexpr (injamm::detail::char_pointer_v<U>) {
    if (v) {
      std::string_view const sv{v};
      if constexpr (::glz::write_supported<std::string_view, ::glz::JSON>) {
        (void)::glz::write_json(sv, out);
      } else {
        out.append(sv);
      }
    } else {
      out.append("null");
    }
  } else if constexpr (::glz::write_supported<U, ::glz::JSON>) {
    (void)::glz::write_json(v, out);
  } else {
    codegen_load_filtered(out, v);
  }
#else
  codegen_load_filtered(out, v);
#endif
}

#if !INJAMM_CODEGEN_HAS_GLAZE && defined(__cpp_lib_format) && __cpp_lib_format >= 201907L && !defined(INJAMM_NO_FMT)
/** @brief no-glaze ビルド用の std::format 書式検証（VM / -fno-exceptions と同じ文法） */
inline constexpr bool codegen_parse_format_digits(std::string_view f, std::size_t from, std::size_t to,
                                                  std::size_t& out) noexcept {
  while (from < to && f[from] == '0') ++from;
  if (to - from > 5) return false;
  std::size_t v = 0;
  for (std::size_t i = from; i < to; ++i) v = v * 10 + static_cast<std::size_t>(f[i] - '0');
  if (v > 65535) return false;
  out = v;
  return true;
}

struct codegen_format_meta {
  std::size_t width         = 0;
  std::size_t precision     = 0;
  bool        has_precision = false;
  bool        has_locale    = false;
  char        type          = '\0';
};

inline constexpr bool codegen_is_valid_format_spec(std::string_view f, bool integral, bool string_value, bool char_value = false,
                                                   bool char_in_range = true, codegen_format_meta* meta = nullptr) noexcept {
  if (f.find('{') != std::string_view::npos || f.find('}') != std::string_view::npos) return false;
  std::size_t i = 0;
  auto const is_digit = [](char c) { return c >= '0' && c <= '9'; };
  auto const is_align = [](char c) { return c == '<' || c == '>' || c == '^'; };
  auto parse_width = [&]() -> bool {
    std::size_t const begin = i;
    while (i < f.size() && is_digit(f[i])) ++i;
    if (i > begin && f[begin] == '0') return false;
    std::size_t width = 0;
    if (!codegen_parse_format_digits(f, begin, i, width)) return false;
    if (meta) meta->width = width;
    return true;
  };
  auto parse_precision = [&]() -> bool {
    ++i;
    if (i >= f.size() || !is_digit(f[i])) return false;
    std::size_t const begin = i;
    while (i < f.size() && is_digit(f[i])) ++i;
    std::size_t precision = 0;
    if (!codegen_parse_format_digits(f, begin, i, precision)) return false;
    if (meta) {
      meta->has_precision = true;
      meta->precision     = precision;
    }
    return true;
  };
  if (f.size() >= 2 && is_align(f[1])) i = 2;
  else if (!f.empty() && is_align(f[0])) i = 1;
  if (string_value) {
    if (!parse_width()) return false;
    if (i < f.size() && f[i] == '.' && !parse_precision()) return false;
    if (i < f.size() && f[i] == 's') ++i;
    return i == f.size();
  }
  bool const has_sign = i < f.size() && (f[i] == '+' || f[i] == '-' || f[i] == ' ');
  if (has_sign) ++i;
  bool const has_alt = i < f.size() && f[i] == '#';
  if (has_alt) ++i;
  bool const has_zero = i < f.size() && f[i] == '0';
  if (has_zero) ++i;
  if (!parse_width()) return false;
  if (!integral && i < f.size() && f[i] == '.' && !parse_precision()) return false;
  if (i < f.size() && f[i] == 'L') {
    ++i;
    if (meta) meta->has_locale = true;
  }
  bool has_type = false;
  char type = '\0';
  if (i < f.size()) {
    has_type = true;
    type = f[i++];
    auto const allowed = integral ? std::string_view{"bBcdoxX"} : std::string_view{"aAeEfFgG"};
    if (allowed.find(type) == std::string_view::npos) return false;
    if (meta) meta->type = type;
  }
  if (((char_value && !has_type) || (integral && type == 'c')) && (has_sign || has_alt || has_zero)) return false;
  if (integral && !char_value && type == 'c' && !char_in_range) return false;
  return i == f.size();
}

template <class T>
  requires (std::is_arithmetic_v<std::remove_cvref_t<T>> && !std::same_as<std::remove_cvref_t<T>, bool>)
constexpr bool codegen_is_valid_format_spec_for(T const& value, std::string_view f, codegen_format_meta* meta = nullptr) noexcept {
  using base_t = std::remove_cvref_t<T>;
  bool constexpr is_char = std::same_as<base_t, char>;
  bool char_in_range = true;
  if constexpr (std::is_integral_v<base_t> && !is_char) {
    if constexpr (std::is_unsigned_v<base_t>) {
      char_in_range = static_cast<unsigned long long>(value) <=
                      static_cast<unsigned long long>(std::numeric_limits<char>::max());
    } else {
      auto const v = static_cast<long long>(value);
      char_in_range = v >= static_cast<long long>(std::numeric_limits<char>::min()) &&
                      v <= static_cast<long long>(std::numeric_limits<char>::max());
    }
  }
  return codegen_is_valid_format_spec(f, std::is_integral_v<base_t>, false, is_char, char_in_range, meta);
}
constexpr bool codegen_is_valid_format_spec_for(std::string_view, std::string_view f, codegen_format_meta* meta = nullptr) noexcept {
  return codegen_is_valid_format_spec(f, false, true, false, true, meta);
}
#endif

#if !INJAMM_CODEGEN_HAS_GLAZE && defined(__cpp_lib_format) && __cpp_lib_format >= 201907L && !defined(INJAMM_NO_FMT)
/** @brief スタックバッファに書きつつ総文字数を数える出力イテレータ */
struct codegen_format_sink {
  struct state {
    char*       buf;
    std::size_t cap;
    std::size_t count;
  };
  state* s;
  using difference_type = std::ptrdiff_t;
  using value_type      = char;

  codegen_format_sink& operator*() noexcept { return *this; }
  codegen_format_sink& operator++() noexcept { return *this; }
  codegen_format_sink  operator++(int) noexcept { return *this; }
  codegen_format_sink& operator=(char c) noexcept {
    if (s->count < s->cap) s->buf[s->count] = c;
    ++s->count;
    return *this;
  }
};

inline std::size_t codegen_format_bound_string(codegen_format_meta const& meta, std::size_t input_size) noexcept {
  return input_size + meta.width;
}

template <class U>
constexpr std::size_t codegen_format_bound_arithmetic(codegen_format_meta const& meta) noexcept {
  if (meta.has_locale) return std::numeric_limits<std::size_t>::max();
  std::size_t body = 0;
  if constexpr (std::is_integral_v<U>) {
    if (meta.type == 'c' || (std::is_same_v<U, char> && meta.type == '\0'))
      body = 1;
    else
      body = static_cast<std::size_t>(std::numeric_limits<U>::digits) + 4;
  } else {
    constexpr std::size_t max_digits = static_cast<std::size_t>(std::numeric_limits<U>::max_exponent10);
    if (meta.type == 'a' || meta.type == 'A') {
      constexpr std::size_t hex_digits = (static_cast<std::size_t>(std::numeric_limits<U>::digits) + 3) / 4;
      std::size_t const     p          = meta.has_precision ? meta.precision : hex_digits;
      body                             = std::max(p, hex_digits) + hex_digits + 16;
    } else {
      std::size_t const p = meta.has_precision ? meta.precision : 6;
      body                = max_digits + p + 16;
    }
  }
  return std::max(meta.width, body);
}

/** @brief {:fmt} をスタックバッファで組み立て、out の既存容量へ直接フォーマットする */
template <class T>
inline void codegen_vformat_to(std::string& out, std::string_view fmt_str, T const& value, std::size_t bound) {
  char spec_buf[1028];
  spec_buf[0] = '{';
  spec_buf[1] = ':';
  if (!fmt_str.empty()) std::memcpy(spec_buf + 2, fmt_str.data(), fmt_str.size());
  spec_buf[fmt_str.size() + 2] = '}';
  std::string_view const spec{spec_buf, fmt_str.size() + 3};
  if (bound <= 512) {
    char       buf[512];
    auto const end = std::vformat_to(buf, spec, std::make_format_args(value));
    out.append(buf, static_cast<std::size_t>(end - buf));
    return;
  }
  char                       small[256];
  codegen_format_sink::state st{small, sizeof(small), 0};
  std::vformat_to(codegen_format_sink{&st}, spec, std::make_format_args(value));
  if (st.count <= sizeof(small)) {
    out.append(small, st.count);
    return;
  }
  auto const offset = out.size();
  out.resize(offset + st.count);
  auto const end = std::vformat_to(out.data() + offset, spec, std::make_format_args(value));
  out.resize(static_cast<std::size_t>(end - out.data()));
}
#endif

/** @brief format フィルタ用に型付き値をフォーマットして _filtered へロードする */
template <class V>
inline std::expected<void, injamm::error_ctx> codegen_load_filtered_formatted(std::string& out, V const& v, std::string_view fmt_str) {
  using U = std::remove_cvref_t<V>;
  if constexpr (injamm::detail::is_std_optional_v<U>) {
    out.clear();
    if (v.has_value()) return codegen_load_filtered_formatted(out, *v, fmt_str);
    return {};
  } else {
#if INJAMM_CODEGEN_HAS_GLAZE
    if constexpr (::injamm::detail::is_chrono_time_point_v<U>) {
      out.clear();
      ::injamm::detail::serialize_chrono(out, v, fmt_str);
      return {};
    } else if constexpr (std::is_arithmetic_v<U> && !std::is_same_v<U, bool>) {
      out.clear();
      return ::injamm::detail::serialize_formatted(out, v, fmt_str);
    } else if constexpr (std::is_same_v<U, std::string> || std::is_same_v<U, std::string_view> ||
                         ::injamm::detail::char_pointer_v<U>) {
      out.clear();
      return ::injamm::detail::serialize_formatted(out, ::injamm::detail::to_sv(v), fmt_str);
    } else {
      out.clear();
      codegen_load_filtered(out, v);
      return {};
    }
#else
#if defined(__cpp_lib_format) && __cpp_lib_format >= 201907L && !defined(INJAMM_NO_FMT)
    if constexpr (std::is_arithmetic_v<U> && !std::is_same_v<U, bool>) {
      codegen_format_meta meta;
      if (fmt_str.size() > 1024 || !codegen_is_valid_format_spec_for(v, fmt_str, &meta))
        return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::invalid_format});
      out.clear();
      codegen_vformat_to(out, fmt_str, v, codegen_format_bound_arithmetic<U>(meta));
      return {};
    } else if constexpr (std::is_same_v<U, std::string> || std::is_same_v<U, std::string_view> ||
                         ::injamm::detail::char_pointer_v<U>) {
      auto sv = ::injamm::detail::to_sv(v);
      codegen_format_meta meta;
      if (fmt_str.size() > 1024 || !codegen_is_valid_format_spec_for(sv, fmt_str, &meta))
        return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::invalid_format});
      out.clear();
      codegen_vformat_to(out, fmt_str, sv, codegen_format_bound_string(meta, sv.size()));
      return {};
    }
#endif
    (void)fmt_str;
    out.clear();
    codegen_load_filtered(out, v);
    return {};
#endif
  }
}

#ifndef INJAMM_CODEGEN_DISABLE_SIMD
inline void filter_to_upper(std::string& s) { injamm::detail::simd_to_upper(s); }
inline void filter_to_lower(std::string& s) { injamm::detail::simd_to_lower(s); }
#else
inline void filter_to_upper(std::string& s) {
  for (auto& c : s)
    if (c >= 'a' && c <= 'z') c -= 32;
}
inline void filter_to_lower(std::string& s) {
  for (auto& c : s)
    if (c >= 'A' && c <= 'Z') c += 32;
}
#endif

template <bool Upper>
inline char codegen_case_char(char c) noexcept {
  if constexpr (Upper) {
    if (c >= 'a' && c <= 'z') return static_cast<char>(c - 32);
  } else {
    if (c >= 'A' && c <= 'Z') return static_cast<char>(c + 32);
  }
  return c;
}

inline bool codegen_is_html_escape_char(char c) noexcept {
  return c == '&' || c == '<' || c == '>' || c == '"' || c == '\'';
}

template <class Buffer>
inline void codegen_append_html_escape_char(Buffer& out, char c) {
  switch (c) {
  case '&':  out.append("&amp;", 5); break;
  case '<':  out.append("&lt;", 4); break;
  case '>':  out.append("&gt;", 4); break;
  case '"':  out.append("&quot;", 6); break;
  case '\'': out.append("&#x27;", 6); break;
  default:   out.append(&c, 1); break;
  }
}

#if !defined(INJAMM_CODEGEN_DISABLE_SIMD) && (defined(__AVX2__) || defined(__SSE2__))
template <bool Upper>
inline __m128i codegen_case_vec128(__m128i v) noexcept {
  __m128i const lo = _mm_set1_epi8(Upper ? 'a' : 'A');
  __m128i const hi = _mm_set1_epi8(Upper ? 'z' : 'Z');
  __m128i const ge = _mm_cmpeq_epi8(_mm_max_epu8(v, lo), v);
  __m128i const le = _mm_cmpeq_epi8(_mm_min_epu8(v, hi), v);
  __m128i const m  = _mm_and_si128(ge, le);
  if constexpr (Upper) return _mm_sub_epi8(v, _mm_and_si128(m, _mm_set1_epi8(0x20)));
  else return _mm_add_epi8(v, _mm_and_si128(m, _mm_set1_epi8(0x20)));
}

inline __m128i codegen_html_mask128(__m128i v) noexcept {
  __m128i m = _mm_cmpeq_epi8(v, _mm_set1_epi8('<'));
  m         = _mm_or_si128(m, _mm_cmpeq_epi8(v, _mm_set1_epi8('>')));
  m         = _mm_or_si128(m, _mm_cmpeq_epi8(v, _mm_set1_epi8('&')));
  m         = _mm_or_si128(m, _mm_cmpeq_epi8(v, _mm_set1_epi8('"')));
  m         = _mm_or_si128(m, _mm_cmpeq_epi8(v, _mm_set1_epi8('\'')));
  return m;
}
#endif

#if !defined(INJAMM_CODEGEN_DISABLE_SIMD) && defined(__AVX2__)
template <bool Upper>
inline __m256i codegen_case_vec256(__m256i v) noexcept {
  __m256i const lo = _mm256_set1_epi8(Upper ? 'a' : 'A');
  __m256i const hi = _mm256_set1_epi8(Upper ? 'z' : 'Z');
  __m256i const ge = _mm256_cmpeq_epi8(_mm256_max_epu8(v, lo), v);
  __m256i const le = _mm256_cmpeq_epi8(_mm256_min_epu8(v, hi), v);
  __m256i const m  = _mm256_and_si256(ge, le);
  if constexpr (Upper) return _mm256_sub_epi8(v, _mm256_and_si256(m, _mm256_set1_epi8(0x20)));
  else return _mm256_add_epi8(v, _mm256_and_si256(m, _mm256_set1_epi8(0x20)));
}

inline __m256i codegen_html_mask256(__m256i v) noexcept {
  __m256i m = _mm256_cmpeq_epi8(v, _mm256_set1_epi8('<'));
  m         = _mm256_or_si256(m, _mm256_cmpeq_epi8(v, _mm256_set1_epi8('>')));
  m         = _mm256_or_si256(m, _mm256_cmpeq_epi8(v, _mm256_set1_epi8('&')));
  m         = _mm256_or_si256(m, _mm256_cmpeq_epi8(v, _mm256_set1_epi8('"')));
  m         = _mm256_or_si256(m, _mm256_cmpeq_epi8(v, _mm256_set1_epi8('\'')));
  return m;
}
#endif

template <bool Upper>
inline void codegen_copy_cased(char const* src, char* dst, std::size_t n) noexcept {
  std::size_t i = 0;
#if !defined(INJAMM_CODEGEN_DISABLE_SIMD) && defined(__AVX2__)
  for (; i + 32 <= n; i += 32) {
    __m256i const v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + i), codegen_case_vec256<Upper>(v));
  }
  if (i + 16 <= n) {
    __m128i const v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), codegen_case_vec128<Upper>(v));
    i += 16;
  }
#elif !defined(INJAMM_CODEGEN_DISABLE_SIMD) && defined(__SSE2__)
  for (; i + 16 <= n; i += 16) {
    __m128i const v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), codegen_case_vec128<Upper>(v));
  }
#endif
#if !defined(INJAMM_CODEGEN_DISABLE_SIMD) && (defined(__AVX2__) || defined(__SSE2__))
  // SIMD 有効時の末尾テールは自動ベクタ化させない（境界外書き込みの誤最適化・警告を防ぐ）。
  // no-simd / 非 x86 はスカラーループ全体が対象になるため通常書き込みにして性能劣化を避ける。
  for (; i < n; ++i) {
    volatile char* const dst_v = dst + i;
    *dst_v                     = codegen_case_char<Upper>(src[i]);
  }
#else
  for (; i < n; ++i) dst[i] = codegen_case_char<Upper>(src[i]);
#endif
}

/** @brief src を変換コピーしつつ最初の HTML エスケープ対象位置を返す（無ければ n）
 *  @details 最初のエスケープを検出した時点で即座に返す（dst[0..返値-1] は変換済み）。 */
template <bool Upper>
inline std::size_t codegen_copy_cased_until_escape(char const* src, char* dst, std::size_t n) noexcept {
#if !defined(INJAMM_CODEGEN_DISABLE_SIMD) && (defined(__AVX2__) || defined(__SSE2__))
  std::size_t i = 0;
#if defined(__AVX2__)
  for (; i + 32 <= n; i += 32) {
    __m256i const v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + i), codegen_case_vec256<Upper>(v));
    unsigned const mask = static_cast<unsigned>(_mm256_movemask_epi8(codegen_html_mask256(v)));
    if (mask != 0) return i + static_cast<std::size_t>(std::countr_zero(mask));
  }
  if (i + 16 <= n) {
    __m128i const v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), codegen_case_vec128<Upper>(v));
    unsigned const mask = static_cast<unsigned>(_mm_movemask_epi8(codegen_html_mask128(v)));
    if (mask != 0) return i + static_cast<std::size_t>(std::countr_zero(mask));
    i += 16;
  }
#else
  for (; i + 16 <= n; i += 16) {
    __m128i const v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), codegen_case_vec128<Upper>(v));
    unsigned const mask = static_cast<unsigned>(_mm_movemask_epi8(codegen_html_mask128(v)));
    if (mask != 0) return i + static_cast<std::size_t>(std::countr_zero(mask));
  }
#endif
  for (; i < n; ++i) {
    char const           c     = codegen_case_char<Upper>(src[i]);
    volatile char* const dst_v = dst + i;
    *dst_v                     = c;
    if (codegen_is_html_escape_char(c)) return i;
  }
  return n;
#else
  /** no-simd / 非 x86 ではエスケープ位置を先に探索し、変換コピーは
   *  `codegen_copy_cased` の自動ベクタ化可能なループへ委譲する。 */
  if (n == 0) return 0;
  auto const        pos = std::string_view{src, n}.find_first_of("<>&\"'");
  std::size_t const esc = pos == std::string_view::npos ? n : pos;
  codegen_copy_cased<Upper>(src, dst, esc);
  return esc;
#endif
}

template <bool Upper, class Buffer>
inline void codegen_append_cased_escaped_chunks(Buffer& out, std::string_view sv) {
  char        buf[256];
  std::size_t pos = 0;
  while (pos < sv.size()) {
    std::size_t const remaining = sv.size() - pos;
    std::size_t const chunk     = remaining < 256 ? remaining : 256;
    std::size_t const esc       = codegen_copy_cased_until_escape<Upper>(sv.data() + pos, buf, chunk);
    if (esc > 0) out.append(buf, esc);
    if (esc == chunk) {
      pos += chunk;
      continue;
    }
    codegen_append_html_escape_char(out, sv[pos + esc]);
    pos += esc + 1;
  }
}

/** @brief 入力 view が出力 std::string の内部バッファと重なるか（同一オブジェクト・部分 view を含む） */
inline bool codegen_cased_view_aliases_string(std::string const& out, std::string_view sv) noexcept {
  if (sv.empty()) return false;
  auto const*            begin = out.data();
  auto const*            end   = begin + out.size();
  std::less<char const*> less;
  return !less(sv.data(), begin) && less(sv.data(), end);
}

template <bool Upper, bool Raw, class Buffer>
inline void codegen_append_cased_view(Buffer& out, std::string_view sv) {
  if (sv.empty()) return;
  if constexpr (std::same_as<Buffer, std::string>) {
    /** resize_and_overwrite は再確保で入力 view を無効化し得る。また esc 区切りの
     *  追記ループ（Raw == false、256B 以下）も out.append が SSO/再確保で入力を
     *  無効化し得るため、エイリアス時は入力全体を複製してから追記する。 */
    if (codegen_cased_view_aliases_string(out, sv)) {
      std::string const copy(sv);
      codegen_append_cased_view<Upper, Raw>(out, std::string_view{copy});
      return;
    }
  }
  if constexpr (Raw) {
    if constexpr (std::same_as<Buffer, std::string>) {
      auto const base = out.size();
      out.resize_and_overwrite(base + sv.size(), [&](char* p, std::size_t) -> std::size_t {
        codegen_copy_cased<Upper>(sv.data(), p + base, sv.size());
        return base + sv.size();
      });
    } else {
      char        buf[256];
      std::size_t pos = 0;
      while (pos < sv.size()) {
        std::size_t const remaining = sv.size() - pos;
        std::size_t const chunk     = remaining < 256 ? remaining : 256;
        codegen_copy_cased<Upper>(sv.data() + pos, buf, chunk);
        out.append(buf, chunk);
        pos += chunk;
      }
    }
    return;
  }
  if constexpr (std::same_as<Buffer, std::string>) {
    if (sv.size() > 256) {
      auto const  base = out.size();
      std::size_t esc  = sv.size();
      out.resize_and_overwrite(base + sv.size(), [&](char* p, std::size_t) -> std::size_t {
        esc = codegen_copy_cased_until_escape<Upper>(sv.data(), p + base, sv.size());
        return base + esc;
      });
      if (esc == sv.size()) return;
      codegen_append_html_escape_char(out, sv[esc]);
      if (esc + 1 < sv.size()) codegen_append_cased_escaped_chunks<Upper>(out, sv.substr(esc + 1));
      return;
    }
  }
  codegen_append_cased_escaped_chunks<Upper>(out, sv);
}

/** @brief 値を ASCII で大文字/小文字化（+ HTML エスケープ）して out へ直接追記する
 *  @details AOT の `resolve_filtered + filter_string(upper/lower) + emit_filtered[_raw]` 用。
 *           文字列系は中間バッファなしの 1 パスで処理し、それ以外 / optional は従来と
 *           バイト単位で一致するフォールバックへ委譲する。 */
template <bool Upper, bool Raw, class Buffer, class V>
inline void codegen_append_cased(Buffer& out, V const& v) {
  using U = std::remove_cvref_t<V>;
  if constexpr (codegen_unsupported_string_v<U>) {
    static_assert(!codegen_unsupported_string_v<U>, "raw char arrays and volatile C strings are not supported by codegen output");
  } else if constexpr (std::same_as<U, std::string> || std::same_as<U, std::string_view> || codegen_c_string_pointer_v<U>) {
    std::string_view sv;
    if constexpr (std::same_as<U, std::string> || std::same_as<U, std::string_view>) sv = v;
    else sv = v ? std::string_view{v} : std::string_view{};
    codegen_append_cased_view<Upper, Raw>(out, sv);
  } else if constexpr (injamm::detail::is_std_optional_v<U>) {
    if (v.has_value()) codegen_append_cased<Upper, Raw>(out, *v);
  } else {
    std::string tmp;
    codegen_load_filtered(tmp, v);
    codegen_append_cased_view<Upper, Raw>(out, tmp);
  }
}

inline void filter_capitalize(std::string& s) {
  if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
}

inline void filter_trim(std::string& s, std::string const& chars = "") {
  if (chars.empty()) {
    auto start = s.find_first_not_of(" \t\n\r\v\f");
    if (start == std::string::npos) { s.clear(); }
    else { auto end = s.find_last_not_of(" \t\n\r\v\f"); s.erase(end + 1); s.erase(0, start); }
  } else {
    auto start = s.find_first_not_of(chars);
    if (start == std::string::npos) { s.clear(); }
    else { auto end = s.find_last_not_of(chars); s.erase(end + 1); s.erase(0, start); }
  }
}

inline void filter_ltrim(std::string& s, std::string const& chars = "") {
  if (chars.empty()) {
    auto start = s.find_first_not_of(" \t\n\r\v\f");
    if (start == std::string::npos) { s.clear(); }
    else { s.erase(0, start); }
  } else {
    auto start = s.find_first_not_of(chars);
    if (start == std::string::npos) { s.clear(); }
    else { s.erase(0, start); }
  }
}

inline void filter_rtrim(std::string& s, std::string const& chars = "") {
  if (chars.empty()) {
    auto end = s.find_last_not_of(" \t\n\r\v\f");
    if (end == std::string::npos) { s.clear(); }
    else { s.erase(end + 1); }
  } else {
    auto end = s.find_last_not_of(chars);
    if (end == std::string::npos) { s.clear(); }
    else { s.erase(end + 1); }
  }
}

inline void filter_truncate(std::string& s, int max_len) {
  if (max_len < 0) {
    s.clear();
    return;
  }
  if (static_cast<int>(s.size()) > max_len && max_len >= 3) {
    s.erase(static_cast<std::size_t>(max_len) - 3);
    s.append("...");
  } else if (static_cast<int>(s.size()) > max_len) {
    s.erase(static_cast<std::size_t>(max_len));
  }
}

inline void filter_substr(std::string& s, int pos, int len) {
  // VM (filters.hpp) と同一: 負の start → clear、負の len → 末尾まで、0 → 空
  if (pos < 0 || static_cast<std::size_t>(pos) >= s.size()) { s.clear(); return; }
  auto const p = static_cast<std::size_t>(pos);
  if (len >= 0) {
    auto const n = std::min(static_cast<std::size_t>(len), s.size() - p);
    s.erase(p + n);
  }
  if (p > 0) s.erase(0, p);
}

/** @brief 数字列を右から 3 桁ごとにカンマ区切りで out へ書き込む（numify 用） */
inline void codegen_write_grouped_number(std::string& out, std::string_view digits, bool negative, std::string_view suffix = {}) {
  std::size_t const digit_count = digits.size();
  std::size_t const groups      = digit_count > 0 ? (digit_count - 1) / 3 : 0;
  auto const        total       = digit_count + groups + suffix.size() + (negative ? 1u : 0u);
  out.resize_and_overwrite(total, [&](char* p, std::size_t) -> std::size_t {
    std::size_t pos = 0;
    if (negative) p[pos++] = '-';
    for (std::size_t i = 0; i < digit_count; ++i) {
      if (i != 0 && ((digit_count - i) % 3) == 0) p[pos++] = ',';
      p[pos++] = digits[i];
    }
    for (char const c : suffix) p[pos++] = c;
    return pos;
  });
}

inline void filter_trim_left(std::string& s, int n, std::string const& chars = "") {
  filter_trim(s, chars);
  filter_left(s, n);
}

inline void filter_int_numify(std::string& s) {
  bool has_frac = codegen_has_float_marker(s);
  if (has_frac) {
    double val = 0.0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      if (val == 0.0 && std::signbit(val)) val = 0.0;  // -0.0 の符号ビットが to_chars の出力に残るため正規化する
      bool negative = val < 0;
      if (negative) val = -val;
      // VM (filters.hpp) と同一ロジック: 全体を to_chars(fixed, prec) で丸めてから
      // 整数部にのみカンマを挿入する（端数の独立フォーマットは繰り上がりを失い、
      // long long キャストは |val| >= 2^63 で UB になるため廃止）
      auto dot_pos = s.find('.');
      bool frac_nonzero = (val - std::floor(val)) != 0.0;
      std::size_t prec = 0;
      if (frac_nonzero) {
        prec = 6;
        if (dot_pos != std::string::npos) {
          prec = s.size() - dot_pos - 1;
          if (prec > 6) prec = 6;
          if (prec == 0) prec = 1;
        }
      }
      char buf[512];
      if (auto [ptr, ec2] = std::to_chars(buf, buf + sizeof(buf), val, std::chars_format::fixed, static_cast<int>(prec)); ec2 == std::errc{}) {
        std::string_view whole(buf, static_cast<std::size_t>(ptr - buf));
        auto dot = whole.find('.');
        auto digits = whole.substr(0, dot);
        auto suffix = dot != std::string_view::npos ? whole.substr(dot) : std::string_view{};
        codegen_write_grouped_number(s, digits, negative, suffix);
      }
    }
  } else {
    long long val = 0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      char buf[32];
      if (auto [tp, tec] = std::to_chars(buf, buf + sizeof(buf), val); tec == std::errc{}) {
        std::string_view num(buf, static_cast<std::size_t>(tp - buf));
        bool const       negative = !num.empty() && num.front() == '-';
        if (negative) num.remove_prefix(1);
        codegen_write_grouped_number(s, num, negative);
      }
    }
  }
}

inline void filter_numify_precision(std::string& s, int n) {
  filter_int_numify(s);
  filter_float_precision(s, n);
}

inline void filter_int_zerofill(std::string& s, int width) {
  if (width > injamm::detail::max_string_pad_width) width = injamm::detail::max_string_pad_width;
  long long val = 0;
  if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    char buf[32];
    if (auto [tp, tec] = std::to_chars(buf, buf + sizeof(buf), val); tec == std::errc{}) {
      std::string_view digits(buf, static_cast<std::size_t>(tp - buf));
      bool const       negative = !digits.empty() && digits.front() == '-';
      if (negative) digits.remove_prefix(1);
      int const total = static_cast<int>(digits.size()) + (negative ? 1 : 0);
      if (total < width) {
        auto const        padding = static_cast<std::size_t>(width - total);
        auto const        width_sz = static_cast<std::size_t>(width);
        s.resize_and_overwrite(width_sz, [&](char* out, std::size_t) -> std::size_t {
          std::size_t pos = 0;
          if (negative) out[pos++] = '-';
          std::memset(out + pos, '0', padding);
          pos += padding;
          std::memcpy(out + pos, digits.data(), digits.size());
          pos += digits.size();
          return pos;
        });
      }
    }
  }
}

inline void filter_repeat(std::string& s, int n) {
  if (n < 1) {
    s.clear();
  } else if (n > 1 && !s.empty()) {
    constexpr int max_repeat = 10000;
    if (n > max_repeat) n = max_repeat;
    auto saved = s;
    s.reserve(saved.size() * static_cast<std::size_t>(n));
    for (int i = 1; i < n; ++i)
      s += saved;
  }
}

/** @brief セクションフィルタ ops の実行時表現（{{#key | op1 | op2}} の各 op） */
struct cg_section_op {
  std::uint8_t kind; /**< injamm::detail::section_filter_op_kind の生値 */
  int arg;
  int arg2;
};

/** @brief ops を左から右に畳み込んだとき元シーケンスの abs_idx が最終的に残るか判定する
 *  @details VM (bytecode_exec.hpp) kept と同一規則。各 op は「現在シーケンス内の位置 i と
 *           長さ len」を変換するため、stride(1,1)|skip(1) は stride 結果の先頭 1 を捨てる。 */
inline bool cg_kept(cg_section_op const* ops, std::size_t n, std::size_t abs_idx, std::size_t sz) noexcept {
  std::size_t i   = abs_idx;
  std::size_t len = sz;
  for (std::size_t k = 0; k < n; ++k) {
    auto nk = ops[k].arg < 0 ? std::size_t{0} : static_cast<std::size_t>(ops[k].arg);
    switch (static_cast<injamm::detail::section_filter_op_kind>(ops[k].kind)) {
      case injamm::detail::section_filter_op_kind::reverse:
        i = len - 1u - i;
        break;
      case injamm::detail::section_filter_op_kind::take:
        if (i >= nk) return false;
        if (len > nk) len = nk;
        break;
      case injamm::detail::section_filter_op_kind::skip:
        if (i < nk) return false;
        i -= nk;
        len = len > nk ? len - nk : 0u;
        break;
      case injamm::detail::section_filter_op_kind::take_last:
        if (i + nk < len) return false;
        i -= len > nk ? len - nk : 0u;
        len = len > nk ? nk : len;
        break;
      case injamm::detail::section_filter_op_kind::skip_last:
        if (i + nk >= len) return false;
        if (len > nk) len -= nk;
        break;
      case injamm::detail::section_filter_op_kind::stride: {
        auto t     = ops[k].arg < 0 ? std::size_t{0} : static_cast<std::size_t>(ops[k].arg);
        auto s     = ops[k].arg2 < 0 ? std::size_t{0} : static_cast<std::size_t>(ops[k].arg2);
        auto block = t + s;
        if (block == 0) return false;
        if (i % block >= t) return false;
        i   = (i / block) * t + i % block;
        len = t == 0 ? 0u : (len / block) * t + (t < len % block ? t : len % block);
        break;
      }
      case injamm::detail::section_filter_op_kind::join:
        break;
      default:
        break;
    }
  }
  return true;
}

/** @brief kept される要素数（VM kept_count と同一規則） */
inline std::size_t cg_kept_count(cg_section_op const* ops, std::size_t n, std::size_t sz) noexcept {
  std::size_t c = 0;
  for (std::size_t i = 0; i < sz; ++i)
    if (cg_kept(ops, n, i, sz)) ++c;
  return c;
}

/** @brief 連続窓に畳み込めるセクションフィルタの走査範囲 */
struct cg_window_range {
  std::size_t begin{};    /**< 元シーケンスの開始インデックス（含む） */
  std::size_t end{};      /**< 元シーケンスの終了インデックス（含まない） */
  bool        backward{}; /**< true なら end-1 から begin へ降順走査 */
  [[nodiscard]] constexpr std::size_t count() const noexcept { return end >= begin ? end - begin : 0; }
};

/**
 * @brief stride を含まない take/skip/take_last/skip_last/reverse/join パイプラインを連続窓へ畳み込む
 * @details ops を左から右に適用したときに残る元シーケンスの範囲 [begin, end) と走査方向を
 *          O(n_ops) で返す。stride を含むパイプラインでは呼び出さないこと（呼び出し側で
 *          cg_kept_count / cg_kept のフォールバックを使う）。
 */
constexpr cg_window_range cg_section_window(cg_section_op const* ops, std::size_t n, std::size_t sz) noexcept {
  std::size_t base = 0;
  std::size_t len  = sz;
  bool        fwd  = true;
  for (std::size_t k = 0; k < n; ++k) {
    auto const nk = ops[k].arg < 0 ? std::size_t{0} : static_cast<std::size_t>(ops[k].arg);
    switch (static_cast<injamm::detail::section_filter_op_kind>(ops[k].kind)) {
      case injamm::detail::section_filter_op_kind::reverse:
        if (len > 0) base = fwd ? base + (len - 1) : base - (len - 1);
        fwd = !fwd;
        break;
      case injamm::detail::section_filter_op_kind::take:
        if (nk < len) len = nk;
        break;
      case injamm::detail::section_filter_op_kind::skip:
        if (nk >= len) {
          len = 0;
        } else {
          base = fwd ? base + nk : base - nk;
          len -= nk;
        }
        break;
      case injamm::detail::section_filter_op_kind::take_last:
        if (nk == 0) {
          len = 0;
        } else if (nk < len) {
          auto const drop = len - nk;
          base            = fwd ? base + drop : base - drop;
          len             = nk;
        }
        break;
      case injamm::detail::section_filter_op_kind::skip_last:
        if (nk >= len) len = 0;
        else len -= nk;
        break;
      case injamm::detail::section_filter_op_kind::join:
        break;
      case injamm::detail::section_filter_op_kind::stride:
        return {0, 0, false};
      default:
        break;
    }
  }
  if (len == 0) return {0, 0, !fwd};
  if (fwd) return {base, base + len, false};
  return {base - (len - 1), base + 1, true};
}

#endif // INJAMM_CODEGEN_HELPERS_HPP
