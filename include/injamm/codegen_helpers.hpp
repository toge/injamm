#pragma once
#ifndef INJAMM_CODEGEN_HELPERS_HPP
#define INJAMM_CODEGEN_HELPERS_HPP

#include <charconv>
#include <cmath>
#include <injamm/bytecode_fwd.hpp>
#include <injamm/compare_ops.hpp>
#include <injamm/enum_io.hpp>
#include <injamm/glz_dispatch.hpp>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>

#ifndef INJAMM_CODEGEN_DISABLE_SIMD
#include <injamm/escape.hpp>
#if defined(__AVX2__)
#include <immintrin.h>
#elif defined(__SSE2__)
#include <emmintrin.h>
#elif defined(__ARM_NEON)
#include <arm_neon.h>
#endif
#endif

#ifndef INJAMM_CODEGEN_DISABLE_SIMD
template <class Buffer>
inline void html_escape_append(Buffer& out, std::string_view sv) {
  injamm::detail::html_escape_into(out, sv);
}
#else
template <class Buffer>
inline void html_escape_append(Buffer& out, std::string_view sv) {
  for (char c : sv) {
    switch (c) {
      case '&':  out.append("&amp;");  break;
      case '<':  out.append("&lt;");   break;
      case '>':  out.append("&gt;");   break;
      case '"': out.append("&quot;"); break;
      case '\'': out.append("&#x27;"); break;
      default:   out.append(1, c);    break;
    }
  }
}
#endif

template <class Buffer, typename N>
inline void append_number(Buffer& out, N n) {
  char buf[64];
  auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), n);
  out.append(buf, static_cast<std::size_t>(ptr - buf));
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
  std::string result;
  result.reserve(s.size() + s.size() / 4);
  constexpr char hex[] = "0123456789ABCDEF";
  for (char c : s) {
    auto const uc = static_cast<unsigned char>(c);
    if ((uc >= 'A' && uc <= 'Z') || (uc >= 'a' && uc <= 'z') || (uc >= '0' && uc <= '9') ||
        uc == '-' || uc == '_' || uc == '.' || uc == '~') {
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
  if (static_cast<int>(s.size()) < n)
    s.insert(0, static_cast<std::size_t>(n) - s.size(), ' ');
}

inline void filter_right(std::string& s, int n) {
  if (static_cast<int>(s.size()) < n)
    s.append(static_cast<std::size_t>(n) - s.size(), ' ');
}

inline void filter_center(std::string& s, int n) {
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
  std::string result;
  std::size_t pos = 0;
  while (pos < s.size()) {
    auto found = s.find(old_str, pos);
    if (found == std::string::npos) {
      result.append(s, pos, std::string::npos);
      break;
    }
    result.append(s, pos, found - pos);
    result.append(new_str);
    pos = found + old_str.size();
  }
  s = std::move(result);
}

inline void filter_default(std::string& s, std::string_view def) {
  if (s.empty()) s = def;
}

inline void filter_indent(std::string& s, int n) {
  if (n <= 0) return;
  std::string pad(static_cast<std::size_t>(n), ' ');
  std::string result;
  std::size_t pos = 0;
  while (true) {
    auto nl = s.find('\n', pos);
    if (nl == std::string::npos) break;
    result.append(s.data() + pos, nl - pos + 1);
    result += pad;
    pos = nl + 1;
  }
  result.append(s.data() + pos, s.size() - pos);
  s = std::move(result);
}

inline void filter_pad(std::string& s, int n, std::string_view pad_str) {
  if (n <= 0) return;
  if (static_cast<int>(s.size()) < n) {
    std::string_view use_pad = pad_str.empty() ? std::string_view{" "} : pad_str;
    while (static_cast<int>(s.size()) < n) {
      s.append(use_pad);
    }
    s.resize(static_cast<std::size_t>(n));
  }
}

inline void filter_pluralize(std::string& s, std::string_view sg, std::string_view pl) {
  long long val = 0;
  if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    s.assign((val == 1) ? sg : pl);
  }
}

inline void filter_format([[maybe_unused]] std::string& s) {
  // formatは整形済み文字列をそのまま返す（runtimeではstd::vformat等を使用）
}

inline void filter_int_abs(std::string& s) {
  // VM (filters.hpp) と同一: 小数/指数表記は double で処理
  if (s.find('.') != std::string::npos || s.find('e') != std::string::npos || s.find('E') != std::string::npos) {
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
  if (s.find('.') != std::string::npos || s.find('e') != std::string::npos || s.find('E') != std::string::npos) {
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
      char buf[32];
      auto [tp, tec] = std::to_chars(buf, buf + sizeof(buf), val);
      if (tec == std::errc{}) {
        std::string_view sv(buf, static_cast<std::size_t>(tp - buf));
        if (!sv.empty() && sv[0] == '-') {
          sv.remove_prefix(1);
          s.assign(sv);
        } else {
          s = std::string("-") + std::string(sv);
        }
      }
    }
  }
}

inline void filter_int_mod(std::string& s, int n) {
  if (n == 0) return;
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    if (n == -1 && val == std::numeric_limits<long long>::min()) { s = "0"; return; }
    val %= n;
    s = std::to_string(val);
  }
}

inline void filter_int_is_neg(std::string& s) {
  // VM (filters.hpp) と同一: 数値パースしてから判定
  if (s.find('.') != std::string::npos || s.find('e') != std::string::npos || s.find('E') != std::string::npos) {
    double val = 0.0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      s = val < 0 ? "true" : "false";
      return;
    }
  }
  long long val = 0;
  if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    s = val < 0 ? "true" : "false";
  } else {
    s = "false";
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
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    s = (val == n) ? "true" : "false";
  } else {
    s = "false";
  }
}

inline void filter_int_ne(std::string& s, int n) {
  if (s.find('.') != std::string::npos || s.find('e') != std::string::npos || s.find('E') != std::string::npos) {
    s = filter_int_cmp_float(s, 0, n) ? "true" : "false";
    return;
  }
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    s = (val != n) ? "true" : "false";
  } else {
    s = "false";
  }
}

inline void filter_int_gt(std::string& s, int n) {
  if (s.find('.') != std::string::npos || s.find('e') != std::string::npos || s.find('E') != std::string::npos) {
    s = filter_int_cmp_float(s, 1, n) ? "true" : "false";
    return;
  }
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    s = (val > n) ? "true" : "false";
  } else {
    s = "false";
  }
}

inline void filter_int_gte(std::string& s, int n) {
  if (s.find('.') != std::string::npos || s.find('e') != std::string::npos || s.find('E') != std::string::npos) {
    s = filter_int_cmp_float(s, 2, n) ? "true" : "false";
    return;
  }
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    s = (val >= n) ? "true" : "false";
  } else {
    s = "false";
  }
}

inline void filter_int_lt(std::string& s, int n) {
  if (s.find('.') != std::string::npos || s.find('e') != std::string::npos || s.find('E') != std::string::npos) {
    s = filter_int_cmp_float(s, 3, n) ? "true" : "false";
    return;
  }
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    s = (val < n) ? "true" : "false";
  } else {
    s = "false";
  }
}

inline void filter_int_lte(std::string& s, int n) {
  if (s.find('.') != std::string::npos || s.find('e') != std::string::npos || s.find('E') != std::string::npos) {
    s = filter_int_cmp_float(s, 4, n) ? "true" : "false";
    return;
  }
  long long val = 0;
  if (auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    s = (val <= n) ? "true" : "false";
  } else {
    s = "false";
  }
}

inline void filter_int_add(std::string& s, int n) {
  // VM (filters.hpp) と同一: 小数/指数表記は double で処理
  if (s.find('.') != std::string::npos || s.find('e') != std::string::npos || s.find('E') != std::string::npos) {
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
      if (auto [tp, tec] = std::to_chars(buf, buf + sizeof(buf), val + n); tec == std::errc{}) {
        s.assign(buf, tp - buf);
      }
    }
  }
}

inline void filter_int_sub(std::string& s, int n) {
  if (s.find('.') != std::string::npos || s.find('e') != std::string::npos || s.find('E') != std::string::npos) {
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
      if (auto [tp, tec] = std::to_chars(buf, buf + sizeof(buf), val - n); tec == std::errc{}) {
        s.assign(buf, tp - buf);
      }
    }
  }
}

inline void filter_int_mul(std::string& s, int n) {
  if (s.find('.') != std::string::npos || s.find('e') != std::string::npos || s.find('E') != std::string::npos) {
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
      if (auto [tp, tec] = std::to_chars(buf, buf + sizeof(buf), val * n); tec == std::errc{}) {
        s.assign(buf, tp - buf);
      }
    }
  }
}

inline void filter_int_div(std::string& s, int n) {
  if (n == 0) return;
  if (s.find('.') != std::string::npos || s.find('e') != std::string::npos || s.find('E') != std::string::npos) {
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
      if (n == -1 && val == std::numeric_limits<long long>::min()) { s = "9223372036854775808"; return; }
      char buf[32];
      if (auto [tp, tec] = std::to_chars(buf, buf + sizeof(buf), val / n); tec == std::errc{}) {
        s.assign(buf, tp - buf);
      }
    }
  }
}

inline void filter_float_precision(std::string& s, int n) {
  double val = 0.0;
  auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val);
  if (ec == std::errc{}) {
    char buf[128];
    auto [p, e] = std::to_chars(buf, buf + sizeof(buf), val, std::chars_format::fixed, n);
    s.assign(buf, p);
  }
}

// round: VM (filters.hpp) と同一の half-away-from-zero 丸め
// precision < 0 → std::round で整数丸め（小数部除去）
// precision >= 0 → pow10 倍して std::round → pow10 で割って固定小数点表示
inline void filter_float_round(std::string& s, int precision) {
  double val = 0.0;
  auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val);
  if (ec != std::errc{}) return;
  if (precision < 0) {
    val = std::round(val);
    char buf[128];
    auto [p, e] = std::to_chars(buf, buf + sizeof(buf), val);
    if (e == std::errc{}) s.assign(buf, p);
    return;
  }
  double pow10 = 1.0;
  for (int i = 0; i < precision; ++i) pow10 *= 10.0;
  val = std::round(val * pow10) / pow10;
  char buf[128];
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

// 数値比較は injamm::detail::compare_values（compare_ops.hpp、VM と共用）を使用する。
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
    switch (op) {
      case bc_opcode::emit_if_eq: {
        return lhs == string_view_of(rhs);
      }
      case bc_opcode::emit_if_ne: {
        return lhs != string_view_of(rhs);
      }
      default: {
        return false;
      }
    }
  } else if constexpr (std::is_enum_v<rhs_type>) {
    auto const rhs_value = static_cast<long long>(static_cast<std::underlying_type_t<rhs_type>>(rhs));
    auto parsed = 0LL;
    if (injamm::detail::parse_int_strict(lhs, parsed)) {
      return compare_values(op, parsed, rhs_value);
    }
    auto parsed_u = 0ULL;
    if (injamm::detail::parse_u64_strict(lhs, parsed_u)) {
      return injamm::detail::compare_unsigned_vs_ll(op, parsed_u, rhs_value);
    }
    auto parsed_f = 0.0;
    if (injamm::detail::parse_float_strict(lhs, parsed_f)) {
      return compare_values(op, parsed_f, static_cast<double>(rhs_value));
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
      switch (op) {
        case bc_opcode::emit_if_eq: {
          return lhs_view == string_view_of(rhs);
        }
        case bc_opcode::emit_if_ne: {
          return lhs_view != string_view_of(rhs);
        }
        default: {
          return false;
        }
      }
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
    auto const rhs_value = static_cast<long long>(static_cast<std::underlying_type_t<rhs_type>>(rhs));
    if constexpr (std::floating_point<L>) {
      return compare_values(op, static_cast<double>(lhs), static_cast<double>(rhs_value));
    } else {
      return compare_values(op, static_cast<long long>(lhs), rhs_value);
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
  auto const lhs_value = static_cast<long long>(static_cast<std::underlying_type_t<lhs_type>>(lhs));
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
    auto const rhs_value = static_cast<long long>(static_cast<std::underlying_type_t<rhs_type>>(rhs));
    return compare_values(op, lhs_value, rhs_value);
  } else if constexpr (std::floating_point<rhs_type>) {
    /** enum と浮動小数: VM handle_emit_if_cmp と同一（long long へ切り捨てて比較） */
    return compare_values(op, lhs_value, static_cast<long long>(rhs));
  } else if constexpr (std::is_arithmetic_v<rhs_type>) {
    return compare_values(op, lhs_value, static_cast<long long>(rhs));
  } else if constexpr (string_value_v<rhs_type>) {
    /** 数値文字列を先に分類し、VM と同じ int64/u64/float 規則で比較する。
     *  いずれにもならない場合だけ列挙子名として解決する。 */
    auto const sv = string_view_of(rhs);
    using underlying_type = std::underlying_type_t<lhs_type>;
    auto parsed_i = 0LL;
    if (injamm::detail::parse_int_strict(sv, parsed_i)) {
      if constexpr (std::is_unsigned_v<underlying_type>) {
        return injamm::detail::compare_unsigned_vs_ll(
            op, static_cast<unsigned long long>(static_cast<underlying_type>(lhs)), parsed_i);
      } else {
        return compare_values(op, static_cast<long long>(static_cast<underlying_type>(lhs)), parsed_i);
      }
    }
    auto parsed_u = 0ULL;
    if (injamm::detail::parse_u64_strict(sv, parsed_u)) {
      if constexpr (std::is_unsigned_v<underlying_type>) {
        return compare_values(
            op, static_cast<unsigned long long>(static_cast<underlying_type>(lhs)), parsed_u);
      } else {
        return injamm::detail::compare_ll_vs_unsigned(
            op, static_cast<long long>(static_cast<underlying_type>(lhs)), parsed_u);
      }
    }
    auto parsed_f = 0.0;
    if (injamm::detail::parse_float_strict(sv, parsed_f)) {
      return compare_values(op, static_cast<double>(static_cast<underlying_type>(lhs)), parsed_f);
    }
    if (auto ev = injamm::detail::enum_name_to_int<lhs_type>(sv)) {
      return compare_values(op, lhs_value, *ev);
    }
    return op == bc_opcode::emit_if_ne;
  } else {
    return false;
  }
}

} // namespace codegen_compare_detail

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
    auto const lhs_value = static_cast<long long>(static_cast<std::underlying_type_t<lhs_type>>(lhs));
    if (rhs_kind == compare_operand_kind::variable || rhs_kind == compare_operand_kind::field) {
      return codegen_compare_detail::compareEnumVariable(op, lhs, rhs);
    }
    if (rhs_kind == compare_operand_kind::string_literal) {
      /** 文字列 RHS は列挙子名として実行時解決する（VM handle_emit_if_cmp と同一規則） */
      if constexpr (codegen_compare_detail::string_value_v<rhs_type>) {
        if (auto ev = injamm::detail::enum_name_to_int<lhs_type>(codegen_compare_detail::string_view_of(rhs))) {
          return codegen_compare_detail::compare_values(op, lhs_value, *ev);
        }
        return op == bc_opcode::emit_if_ne;
      } else {
        return false;
      }
    }
    if (rhs_kind == compare_operand_kind::this_ || rhs_kind == compare_operand_kind::loop_special ||
        rhs_kind == compare_operand_kind::parent_loop_special) {
      /** loop メタ RHS は数値化された式で渡される */
      if constexpr (std::is_arithmetic_v<rhs_type> || std::is_enum_v<rhs_type>) {
        return codegen_compare_detail::compare_values(op, lhs_value, static_cast<long long>(rhs));
      } else {
        return false;
      }
    }
    if constexpr (std::is_arithmetic_v<rhs_type> || std::is_enum_v<rhs_type>) {
      if (rhs_kind == compare_operand_kind::int_literal || rhs_kind == compare_operand_kind::int64_literal ||
          rhs_kind == compare_operand_kind::none) {
        return codegen_compare_detail::compare_values(
          op, lhs_value, static_cast<long long>(rhs));
      }
      if (rhs_kind == compare_operand_kind::uint64_literal) {
        return injamm::detail::compare_ll_vs_unsigned(op, lhs_value, static_cast<unsigned long long>(rhs));
      }
      if (rhs_kind == compare_operand_kind::float_literal) {
        return false;  // enum と浮動小数は比較しない（VM と同一）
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
  if constexpr (codegen_unsupported_string_v<V>) {
    static_assert(!codegen_unsupported_string_v<V>,
                  "raw char arrays and volatile C strings are not supported by codegen output");
  } else if constexpr (std::is_same_v<V, std::string> || std::is_same_v<V, std::string_view>) {
    out.append(v);
  } else if constexpr (codegen_compare_detail::c_string_pointer_v<V>) {
    out.append(v ? std::string_view{v} : std::string_view{});
  } else if constexpr (std::is_same_v<V, bool>) {
    out.append(v ? "true" : "false");
  } else if constexpr (std::is_arithmetic_v<V>) {
    append_number(out, v);
  } else if constexpr (std::is_enum_v<V>) {
    out.append(std::to_string(static_cast<std::underlying_type_t<V>>(v)));
  } else if constexpr (injamm::detail::serializable_v<V>) {
    serialize_value(out, v);
  } else if constexpr (injamm::detail::ct_glz_reflectable<V>) {
    if constexpr (::glz::write_supported<V, ::glz::JSON>) {
      std::string scratch;
      (void)::glz::write_json(v, scratch);
      out.append(scratch);
    }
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

/** @brief std::string/string_view/C-string セクションを文字範囲ではなく値として 1 回実行する。 */
template <class V>
inline constexpr bool codegen_c_string_pointer_v = codegen_compare_detail::c_string_pointer_v<V>;

template <class V>
inline constexpr bool codegen_string_section_v =
    std::same_as<std::remove_cvref_t<V>, std::string> ||
    std::same_as<std::remove_cvref_t<V>, std::string_view> ||
    codegen_c_string_pointer_v<V>;

template <typename V>
constexpr bool value_empty(V const& v) {
  if constexpr (codegen_unsupported_string_v<V>) {
    static_assert(!codegen_unsupported_string_v<V>,
                  "raw char arrays and volatile C strings are not supported by codegen helpers");
  } else if constexpr (codegen_c_string_pointer_v<V>) {
    return !v || v[0] == '\0';
  } else if constexpr (std::is_same_v<V, std::string> || std::is_same_v<V, std::string_view>) {
    return v.empty();
  } else if constexpr (std::is_same_v<V, bool>) {
    // VM (bytecode_exec.hpp do_inverted) と同一: bool は !v、数値は 0 との比較
    return !v;
  } else if constexpr (std::is_enum_v<V>) {
    return static_cast<std::underlying_type_t<V>>(v) == 0;
  } else if constexpr (std::is_arithmetic_v<V>) {
    return v == 0;
  } else if constexpr (injamm::detail::is_std_optional_v<V>) {
    return !v.has_value();
  } else if constexpr (injamm::detail::ct_glz_reflectable<V>) {
    // VM と同一: 構造体は空とみなさない（本体は実行されない）
    return false;
  } else {
    return v.empty();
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
  } else if constexpr (injamm::detail::ct_glz_reflectable<V>) {
    (void)v;
    return 0;
  } else if constexpr (requires { v.size(); }) {
    return v.size();
  } else {
    /** size() を持たない iterable（std::forward_list 等）は begin()/end() で走査して数える
     *  （VM handle_emit_var_size の forward_iterable フォールバックと同一規則） */
    std::size_t n = 0;
    for (auto it = v.begin(), end = v.end(); it != end; ++it) ++n;
    return n;
  }
}

template <class Buffer, typename V>
inline void html_escape_append_value(Buffer& out, V const& v) {
  if constexpr (codegen_unsupported_string_v<V>) {
    static_assert(!codegen_unsupported_string_v<V>,
                  "raw char arrays and volatile C strings are not supported by codegen output");
  } else if constexpr (std::is_same_v<V, std::string> || std::is_same_v<V, std::string_view>) {
    html_escape_append(out, v);
  } else if constexpr (codegen_c_string_pointer_v<V>) {
    html_escape_append(out, v ? std::string_view{v} : std::string_view{});
  } else if constexpr (std::is_same_v<V, bool>) {
    out.append(v ? "true" : "false");
  } else if constexpr (std::is_arithmetic_v<V>) {
    append_number(out, v);
  } else if constexpr (std::is_enum_v<V>) {
    html_escape_append(out, std::to_string(static_cast<std::underlying_type_t<V>>(v)));
  } else if constexpr (injamm::detail::serializable_v<V>) {
    std::string scratch;
    serialize_value(scratch, v);
    html_escape_append(out, scratch);
  } else if constexpr (injamm::detail::ct_glz_reflectable<V>) {
    if constexpr (::glz::write_supported<V, ::glz::JSON>) {
      std::string scratch;
      (void)::glz::write_json(v, scratch);
      html_escape_append(out, scratch);
    }
  } else {
    html_escape_append(out, v);
  }
}

#if defined(__AVX2__) && !defined(INJAMM_CODEGEN_DISABLE_SIMD)
inline void filter_to_upper(std::string& s) {
  auto* data = s.data();
  auto len = s.size();
  std::size_t i = 0;
  for (; i + 32 <= len; i += 32) {
    __m256i chunk = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data + i));
    __m256i ge_a = _mm256_cmpeq_epi8(_mm256_max_epu8(chunk, _mm256_set1_epi8('a')), chunk);
    __m256i le_z = _mm256_cmpeq_epi8(_mm256_min_epu8(chunk, _mm256_set1_epi8('z')), chunk);
    __m256i is_lower = _mm256_and_si256(ge_a, le_z);
    __m256i result = _mm256_sub_epi8(chunk, _mm256_and_si256(is_lower, _mm256_set1_epi8(0x20)));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(data + i), result);
  }
  for (; i < len; ++i)
    if (data[i] >= 'a' && data[i] <= 'z') data[i] -= 32;
}
#elif defined(__SSE2__) && !defined(INJAMM_CODEGEN_DISABLE_SIMD)
inline void filter_to_upper(std::string& s) {
  auto* data = s.data();
  auto len = s.size();
  std::size_t i = 0;
  for (; i + 16 <= len; i += 16) {
    __m128i chunk = _mm_loadu_si128(reinterpret_cast<const __m128i*>(data + i));
    __m128i ge_a = _mm_cmpeq_epi8(_mm_max_epu8(chunk, _mm_set1_epi8('a')), chunk);
    __m128i le_z = _mm_cmpeq_epi8(_mm_min_epu8(chunk, _mm_set1_epi8('z')), chunk);
    __m128i is_lower = _mm_and_si128(ge_a, le_z);
    __m128i result = _mm_sub_epi8(chunk, _mm_and_si128(is_lower, _mm_set1_epi8(0x20)));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(data + i), result);
  }
  for (; i < len; ++i)
    if (data[i] >= 'a' && data[i] <= 'z') data[i] -= 32;
}
#elif defined(__ARM_NEON) && !defined(INJAMM_CODEGEN_DISABLE_SIMD)
inline void filter_to_upper(std::string& s) {
  auto* data = s.data();
  auto len = s.size();
  std::size_t i = 0;
  uint8x16_t a = vdupq_n_u8('a');
  uint8x16_t z = vdupq_n_u8('z');
  uint8x16_t offset = vdupq_n_u8(0x20);
  for (; i + 16 <= len; i += 16) {
    uint8x16_t chunk = vld1q_u8(reinterpret_cast<const uint8_t*>(data + i));
    uint8x16_t ge_a = vceqq_u8(vmaxq_u8(chunk, a), chunk);
    uint8x16_t le_z = vceqq_u8(vminq_u8(chunk, z), chunk);
    uint8x16_t is_lower = vandq_u8(ge_a, le_z);
    uint8x16_t result = vsubq_u8(chunk, vandq_u8(is_lower, offset));
    vst1q_u8(reinterpret_cast<uint8_t*>(data + i), result);
  }
  for (; i < len; ++i)
    if (data[i] >= 'a' && data[i] <= 'z') data[i] -= 32;
}
#else
inline void filter_to_upper(std::string& s) {
  for (auto& c : s)
    if (c >= 'a' && c <= 'z') c -= 32;
}
#endif

#if defined(__AVX2__) && !defined(INJAMM_CODEGEN_DISABLE_SIMD)
inline void filter_to_lower(std::string& s) {
  auto* data = s.data();
  auto len = s.size();
  std::size_t i = 0;
  for (; i + 32 <= len; i += 32) {
    __m256i chunk = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data + i));
    __m256i ge_a = _mm256_cmpeq_epi8(_mm256_max_epu8(chunk, _mm256_set1_epi8('A')), chunk);
    __m256i le_z = _mm256_cmpeq_epi8(_mm256_min_epu8(chunk, _mm256_set1_epi8('Z')), chunk);
    __m256i is_upper = _mm256_and_si256(ge_a, le_z);
    __m256i result = _mm256_add_epi8(chunk, _mm256_and_si256(is_upper, _mm256_set1_epi8(0x20)));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(data + i), result);
  }
  for (; i < len; ++i)
    if (data[i] >= 'A' && data[i] <= 'Z') data[i] += 32;
}
#elif defined(__SSE2__) && !defined(INJAMM_CODEGEN_DISABLE_SIMD)
inline void filter_to_lower(std::string& s) {
  auto* data = s.data();
  auto len = s.size();
  std::size_t i = 0;
  for (; i + 16 <= len; i += 16) {
    __m128i chunk = _mm_loadu_si128(reinterpret_cast<const __m128i*>(data + i));
    __m128i ge_a = _mm_cmpeq_epi8(_mm_max_epu8(chunk, _mm_set1_epi8('A')), chunk);
    __m128i le_z = _mm_cmpeq_epi8(_mm_min_epu8(chunk, _mm_set1_epi8('Z')), chunk);
    __m128i is_upper = _mm_and_si128(ge_a, le_z);
    __m128i result = _mm_add_epi8(chunk, _mm_and_si128(is_upper, _mm_set1_epi8(0x20)));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(data + i), result);
  }
  for (; i < len; ++i)
    if (data[i] >= 'A' && data[i] <= 'Z') data[i] += 32;
}
#elif defined(__ARM_NEON) && !defined(INJAMM_CODEGEN_DISABLE_SIMD)
inline void filter_to_lower(std::string& s) {
  auto* data = s.data();
  auto len = s.size();
  std::size_t i = 0;
  uint8x16_t a = vdupq_n_u8('A');
  uint8x16_t z = vdupq_n_u8('Z');
  uint8x16_t offset = vdupq_n_u8(0x20);
  for (; i + 16 <= len; i += 16) {
    uint8x16_t chunk = vld1q_u8(reinterpret_cast<const uint8_t*>(data + i));
    uint8x16_t ge_a = vceqq_u8(vmaxq_u8(chunk, a), chunk);
    uint8x16_t le_z = vceqq_u8(vminq_u8(chunk, z), chunk);
    uint8x16_t is_upper = vandq_u8(ge_a, le_z);
    uint8x16_t result = vaddq_u8(chunk, vandq_u8(is_upper, offset));
    vst1q_u8(reinterpret_cast<uint8_t*>(data + i), result);
  }
  for (; i < len; ++i)
    if (data[i] >= 'A' && data[i] <= 'Z') data[i] += 32;
}
#else
inline void filter_to_lower(std::string& s) {
  for (auto& c : s)
    if (c >= 'A' && c <= 'Z') c += 32;
}
#endif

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
  if (static_cast<int>(s.size()) > max_len && max_len >= 3) {
    s.erase(static_cast<std::size_t>(max_len) - 3);
    s.append("...");
  } else if (static_cast<int>(s.size()) > max_len) {
    s.erase(static_cast<std::size_t>(max_len));
  }
}

inline void filter_substr(std::string& s, int pos, int len) {
  // VM (filters.hpp) と同一: 負の start → clear、len<=0 → 末尾残す
  if (pos < 0) { s.clear(); return; }
  if (pos >= static_cast<int>(s.size())) { s.clear(); return; }
  if (len > 0 && pos + len < static_cast<int>(s.size())) {
    s.erase(static_cast<std::size_t>(pos + len));
  }
  if (pos > 0) {
    s.erase(0, static_cast<std::size_t>(pos));
  }
}

/** @brief 数字列を右から 3 桁ごとにカンマ区切りする（numify 用） */
inline void group_digits(std::string& out, std::string_view num) {
  int digits = static_cast<int>(num.size());
  int groups = (digits - 1) / 3;
  out.resize(static_cast<std::size_t>(digits + groups), '\0');
  int out_pos = static_cast<int>(out.size()) - 1;
  int count = 0;
  for (int i = digits - 1; i >= 0; --i) {
    out[static_cast<std::size_t>(out_pos--)] = num[static_cast<std::size_t>(i)];
    ++count;
    if (count % 3 == 0 && i > 0) out[static_cast<std::size_t>(out_pos--)] = ',';
  }
}

inline void filter_int_numify(std::string& s) {
  bool has_frac = s.find('.') != std::string::npos || s.find('e') != std::string::npos || s.find('E') != std::string::npos;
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
        std::string grouped;
        group_digits(grouped, digits);
        if (dot != std::string_view::npos) grouped += whole.substr(dot);
        s = negative ? "-" + grouped : grouped;
      }
    }
  } else {
    long long val = 0;
    if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
      std::string num = std::to_string(val);
      bool negative = !num.empty() && num[0] == '-';
      if (negative) num.erase(0, 1);
      std::string grouped;
      group_digits(grouped, num);
      s = negative ? "-" + grouped : grouped;
    }
  }
}

inline void filter_int_zerofill(std::string& s, int width) {
  long long val = 0;
  if (auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), val); ec == std::errc{}) {
    auto digits_str = std::to_string(val);
    bool negative = !digits_str.empty() && digits_str[0] == '-';
    if (negative) digits_str.erase(0, 1);
    int total = negative ? static_cast<int>(digits_str.size()) + 1 : static_cast<int>(digits_str.size());
    if (total < width) {
      auto padding = width - total;
      if (negative) s = "-" + std::string(static_cast<std::size_t>(padding), '0') + digits_str;
      else s = std::string(static_cast<std::size_t>(padding), '0') + digits_str;
    }
  }
}

inline void filter_repeat(std::string& s, int n) {
  if (n < 1) {
    s.clear();
  } else if (n > 1 && !s.empty()) {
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

#endif // INJAMM_CODEGEN_HELPERS_HPP
