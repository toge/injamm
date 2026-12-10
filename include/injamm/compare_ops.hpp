#pragma once

/** @file compare_ops.hpp
 *  @brief 比較オペランドの共通パース・比較関数（VM / NTTP / AOT で同一規則）
 *
 *  @details 文字列 → 数値の変換は整数・浮動小数で分離し、数値比較は単一の
 *           compare_values に集約する。codegen_helpers.hpp（AOT 生成コード）と
 *           bytecode_exec.hpp（VM）の双方から include される。
 */

#include <bit>
#include <cmath>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string_view>
#include <system_error>

#include "bytecode_fwd.hpp"

namespace injamm::detail {

/** @brief ビット列から double を復元する（コード生成時に値を正確に埋め込むため） */
inline constexpr double double_from_bits(std::uint64_t bits) noexcept {
  return std::bit_cast<double>(bits);
}

/** @brief double をビット列へ変換する */
inline constexpr std::uint64_t bits_of_double(double d) noexcept {
  return std::bit_cast<std::uint64_t>(d);
}

/** @brief 文字列 → 整数（厳格: 全体が整数として解釈できる場合のみ成功）。
 *  std::from_chars の整数版は C++23 で constexpr。 */
constexpr bool parse_int_strict(std::string_view s, long long& out) noexcept {
  if (s.empty()) return false;
  auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
  return ec == std::errc{} && p == s.data() + s.size();
}

/** @brief 文字列 → unsigned 64bit（厳格: 負号なしで全体が整数として解釈できる場合のみ成功）。
 *  long long に収まらない正値を桁落ちせず比較するために使う。 */
constexpr bool parse_u64_strict(std::string_view s, unsigned long long& out) noexcept {
  if (s.empty() || s[0] == '-') return false;
  auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), out);
  return ec == std::errc{} && p == s.data() + s.size();
}

/** @brief double が有限か（IEEE754 の指数部が全て 1 でないこと）。
 *  MSVC の std::isfinite は非 constexpr で NTTP 文脈で使えないためビット判定する。 */
constexpr bool is_finite_double(double v) noexcept {
  return ((bits_of_double(v) >> 52) & 0x7FFu) != 0x7FFu;
}

/** @brief 文字列 → 浮動小数（厳格: 全体が十進実数として解釈できる場合のみ成功）。
 *  std::from_chars の浮動小数版は constexpr ではないため、NTTP からも使える
 *  自前実装（符号 + 整数部 + 任意の小数部 + 任意の十進指数）。 */
constexpr bool parse_float_strict(std::string_view s, double& out) noexcept {
  if (s.empty()) return false;
  std::size_t i    = 0;
  bool        neg  = false;
  if (s[0] == '+' || s[0] == '-') {
    neg = (s[0] == '-');
    i   = 1;
  }
  std::size_t int_digits = 0;
  double      value      = 0.0;
  for (; i < s.size() && s[i] >= '0' && s[i] <= '9'; ++i) {
    value = value * 10.0 + static_cast<double>(s[i] - '0');
    ++int_digits;
  }
  std::size_t frac_digits = 0;
  double      frac_scale  = 1.0;
  if (i < s.size() && s[i] == '.') {
    ++i;
    for (; i < s.size() && s[i] >= '0' && s[i] <= '9'; ++i) {
      frac_scale /= 10.0;
      value += static_cast<double>(s[i] - '0') * frac_scale;
      ++frac_digits;
    }
  }
  if (int_digits == 0 && frac_digits == 0) return false;  // 数字を一切含まない
  /** 指数部（1.5e1 / 2E-3）。符号なし・指数桁なしは不正 */
  if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
    ++i;
    bool exp_neg = false;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) {
      exp_neg = (s[i] == '-');
      ++i;
    }
    std::size_t exp_digits = 0;
    long        exp10      = 0;
    for (; i < s.size() && s[i] >= '0' && s[i] <= '9'; ++i) {
      /** 飽和させる（過大指数は下の有限性判定で拒否される。ループ回数を有界にする） */
      if (exp10 < 100000) exp10 = exp10 * 10 + (s[i] - '0');
      ++exp_digits;
    }
    if (exp_digits == 0) return false;
    if (exp_neg) {
      for (long k = 0; k < exp10; ++k) {
        value /= 10.0;
        if (value == 0.0) break;
      }
    } else {
      for (long k = 0; k < exp10; ++k) {
        value *= 10.0;
        if (!is_finite_double(value)) return false;
        if (value == 0.0) break;
      }
    }
  }
  if (i != s.size()) return false;                        // 末尾に非数字が残る
  /** 桁数が多すぎて double に表現できない（inf に飽和する）場合は数値として
   *  扱わない（inf との比較が常に真/偽になる誤判定を防ぐ） */
  if (!is_finite_double(value)) return false;
  out = neg ? -value : value;
  return true;
}

/** @brief 数値比較の共通ヘルパ（emit_if_eq/ne/gt/gte/lt/lte）。整数・実数共用。 */
template <class U>
constexpr bool compare_values(bc_opcode op, U lv, U rv) noexcept {
  switch (op) {
  case bc_opcode::emit_if_eq:  return lv == rv;
  case bc_opcode::emit_if_ne:  return lv != rv;
  case bc_opcode::emit_if_gt:  return lv > rv;
  case bc_opcode::emit_if_gte: return lv >= rv;
  case bc_opcode::emit_if_lt:  return lv < rv;
  case bc_opcode::emit_if_lte: return lv <= rv;
  default: return false;
  }
}

/** @brief 符号なし 64bit LHS と long long RHS の混在比較（桁落ちを避ける）。
 *  unsigned > LLONG_MAX の値を long long へキャストすると負になるため、
 *  RHS が負なら「非負 LHS > 負 RHS」として判定し、それ以外は unsigned で比較する。 */
constexpr bool compare_unsigned_vs_ll(bc_opcode op, unsigned long long lv, long long rv) noexcept {
  if (rv < 0) {
    switch (op) {
    case bc_opcode::emit_if_eq:  return false;
    case bc_opcode::emit_if_ne:  return true;
    case bc_opcode::emit_if_gt:  return true;
    case bc_opcode::emit_if_gte: return true;
    case bc_opcode::emit_if_lt:  return false;
    case bc_opcode::emit_if_lte: return false;
    default: return false;
    }
  }
  return compare_values(op, lv, static_cast<unsigned long long>(rv));
}

/** @brief long long LHS と符号なし 64bit RHS の混在比較（compare_unsigned_vs_ll の逆方向）。
 *  LHS が負なら非負 RHS より小さい。それ以外は unsigned で比較する。 */
constexpr bool compare_ll_vs_unsigned(bc_opcode op, long long lv, unsigned long long rv) noexcept {
  if (lv < 0) {
    switch (op) {
    case bc_opcode::emit_if_eq:  return false;
    case bc_opcode::emit_if_ne:  return true;
    case bc_opcode::emit_if_gt:  return false;
    case bc_opcode::emit_if_gte: return false;
    case bc_opcode::emit_if_lt:  return true;
    case bc_opcode::emit_if_lte: return true;
    default: return false;
    }
  }
  return compare_values(op, static_cast<unsigned long long>(lv), rv);
}

}  // namespace injamm::detail
