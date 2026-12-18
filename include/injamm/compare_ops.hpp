#pragma once

/** @file compare_ops.hpp
 *  @brief 比較オペランドの共通パース・比較関数（VM / NTTP / AOT で同一規則）
 *
 *  @details 文字列 → 数値の変換は整数・浮動小数で分離し、数値比較は単一の
 *           compare_values に集約する。codegen_helpers.hpp（AOT 生成コード）と
 *           bytecode_exec.hpp（VM）の双方から include される。
 */

#include <array>
#include <bit>
#include <cmath>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string_view>
#include <system_error>

#if __has_include(<glaze/util/fast_float.hpp>)
#include <glaze/util/fast_float.hpp>
#define INJAMM_COMPARE_HAS_GLZ_FAST_FLOAT 1
#else
#define INJAMM_COMPARE_HAS_GLZ_FAST_FLOAT 0
#endif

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

/** @brief 十進浮動小数の構文検証（符号・任意の小数部・指数。inf/nan/hex は拒否） */
constexpr bool is_decimal_float_syntax(std::string_view s) noexcept {
  if (s.empty()) return false;
  std::size_t i = 0;
  if (s[i] == '+' || s[i] == '-') ++i;
  std::size_t digits = 0;
  while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
    ++i;
    ++digits;
  }
  if (i < s.size() && s[i] == '.') {
    ++i;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
      ++i;
      ++digits;
    }
  }
  if (digits == 0) return false;
  if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
    ++i;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;
    std::size_t exp_digits = 0;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
      ++i;
      ++exp_digits;
    }
    if (exp_digits == 0) return false;
  }
  return i == s.size();
}

/** @brief constexpr 文字列→double 変換用の固定長符号なし多倍長整数 */
struct pf_big_uint {
  static constexpr int limbs = 96;  // 3072 bit
  std::array<std::uint32_t, limbs> d{};

  constexpr bool is_zero() const noexcept {
    for (auto x : d)
      if (x != 0) return false;
    return true;
  }
  constexpr int msb() const noexcept {
    for (int i = limbs - 1; i >= 0; --i) {
      if (d[i] != 0) {
        int b = 31;
        while (b > 0 && ((d[i] >> b) & 1u) == 0) --b;
        return i * 32 + b;
      }
    }
    return -1;
  }
  constexpr bool mul_small(std::uint32_t m) noexcept {
    std::uint64_t carry = 0;
    for (int i = 0; i < limbs; ++i) {
      std::uint64_t const cur = static_cast<std::uint64_t>(d[i]) * m + carry;
      d[i] = static_cast<std::uint32_t>(cur);
      carry = cur >> 32;
    }
    return carry == 0;
  }
  constexpr bool add_small(std::uint32_t v) noexcept {
    std::uint64_t carry = v;
    for (int i = 0; i < limbs && carry != 0; ++i) {
      std::uint64_t const cur = static_cast<std::uint64_t>(d[i]) + carry;
      d[i] = static_cast<std::uint32_t>(cur);
      carry = cur >> 32;
    }
    return carry == 0;
  }
  constexpr bool shl(int bits) noexcept {
    if (bits < 0) return false;
    if (bits == 0) return true;
    if (is_zero()) return true;
    if (bits >= limbs * 32) return false;
    auto const old = d;
    d.fill(0);
    int const limb_shift = bits / 32;
    int const bit_shift = bits % 32;
    for (int i = 0; i < limbs; ++i) {
      if (old[i] == 0) continue;
      int const dst = i + limb_shift;
      if (dst >= limbs) return false;
      if (bit_shift == 0) {
        d[dst] |= old[i];
      } else {
        d[dst] |= static_cast<std::uint32_t>(static_cast<std::uint64_t>(old[i]) << bit_shift);
        std::uint32_t const high = static_cast<std::uint32_t>(static_cast<std::uint64_t>(old[i]) >> (32 - bit_shift));
        if (high != 0) {
          if (dst + 1 >= limbs) return false;
          d[dst + 1] |= high;
        }
      }
    }
    return true;
  }
  static constexpr int cmp(pf_big_uint const& a, pf_big_uint const& b) noexcept {
    for (int i = limbs - 1; i >= 0; --i) {
      if (a.d[i] < b.d[i]) return -1;
      if (a.d[i] > b.d[i]) return 1;
    }
    return 0;
  }
  constexpr void sub_assign(pf_big_uint const& b) noexcept {
    std::int64_t borrow = 0;
    for (int i = 0; i < limbs; ++i) {
      std::int64_t cur = static_cast<std::int64_t>(d[i]) - static_cast<std::int64_t>(b.d[i]) - borrow;
      if (cur < 0) {
        cur += (std::int64_t{1} << 32);
        borrow = 1;
      } else {
        borrow = 0;
      }
      d[i] = static_cast<std::uint32_t>(cur);
    }
  }
  static constexpr std::uint32_t shifted_limb(pf_big_uint const& b, int i, int shift) noexcept {
    int const ls = shift / 32;
    int const bs = shift % 32;
    int const src = i - ls;
    std::uint64_t val = 0;
    if (src >= 0 && src < limbs) val |= static_cast<std::uint64_t>(b.d[src]) << bs;
    if (bs != 0 && src - 1 >= 0 && src - 1 < limbs) val |= static_cast<std::uint64_t>(b.d[src - 1]) >> (32 - bs);
    return static_cast<std::uint32_t>(val);
  }
  /** a と (b << shift) を比較 */
  static constexpr int cmp_shifted(pf_big_uint const& a, pf_big_uint const& b, int shift) noexcept {
    int const a_bits = a.msb();
    int const b_bits = b.msb() + shift;
    if (a_bits != b_bits) return a_bits < b_bits ? -1 : 1;
    if (a_bits < 0) return 0;
    for (int i = a_bits / 32; i >= 0; --i) {
      std::uint32_t const bl = shifted_limb(b, i, shift);
      if (a.d[i] < bl) return -1;
      if (a.d[i] > bl) return 1;
    }
    return 0;
  }
  /** a から (b << shift) を引く（a >= b << shift 前提） */
  constexpr void sub_shifted(pf_big_uint const& b, int shift) noexcept {
    std::int64_t borrow = 0;
    int const ls = shift / 32;
    int const top = std::min(limbs - 1, b.msb() / 32 + ls + 1);
    for (int i = 0; i <= top; ++i) {
      std::int64_t cur = static_cast<std::int64_t>(d[i]) - static_cast<std::int64_t>(shifted_limb(b, i, shift)) - borrow;
      if (cur < 0) {
        cur += (std::int64_t{1} << 32);
        borrow = 1;
      } else {
        borrow = 0;
      }
      d[i] = static_cast<std::uint32_t>(cur);
    }
    for (int i = top + 1; i < limbs && borrow != 0; ++i) {
      std::int64_t cur = static_cast<std::int64_t>(d[i]) - borrow;
      if (cur < 0) {
        cur += (std::int64_t{1} << 32);
        borrow = 1;
      } else {
        borrow = 0;
      }
      d[i] = static_cast<std::uint32_t>(cur);
    }
  }
  constexpr bool mul_pow5(int e) noexcept {
    constexpr std::uint32_t p5_13 = 1220703125u;  // 5^13
    while (e >= 13) {
      if (!mul_small(p5_13)) return false;
      e -= 13;
    }
    std::uint32_t factor = 1;
    for (int i = 0; i < e; ++i) factor *= 5;
    return e == 0 || mul_small(factor);
  }
};

/** @brief num/den を 54bit 以下の商へ丸める（最近接偶数、sticky は切り捨てた下位桁の非ゼロ） */
constexpr bool pf_divide_round(pf_big_uint num, pf_big_uint den, bool sticky, std::uint64_t& out_q) noexcept {
  if (den.is_zero()) return false;
  int const start = num.msb() - den.msb();
  if (start > 62) return false;
  std::uint64_t q = 0;
  pf_big_uint rem = num;
  int const den_bits = den.msb();
  for (int bit = start; bit >= 0; --bit) {
    if (den_bits + bit >= pf_big_uint::limbs * 32) continue;
    if (pf_big_uint::cmp_shifted(rem, den, bit) >= 0) {
      rem.sub_shifted(den, bit);
      q |= (std::uint64_t{1} << bit);
    }
  }
  pf_big_uint twice = rem;
  if (!twice.shl(1)) return false;
  int const c = pf_big_uint::cmp(twice, den);
  bool const up = c > 0 || (c == 0 && ((q & 1u) != 0 || sticky));
  if (up) ++q;
  out_q = q;
  return true;
}

/** @brief constexpr 経路の厳密な十進→double 変換（最近接偶数丸め、inf/アンダーフロー拒否） */
constexpr bool parse_float_strict_exact(std::string_view s, double& out) noexcept {
  std::size_t i = 0;
  bool neg = false;
  if (s[0] == '+' || s[0] == '-') {
    neg = (s[0] == '-');
    i = 1;
  }
  constexpr int max_sig = 768;
  char sig[max_sig]{};
  int sig_count = 0;
  int total_mant = 0;
  int frac_digits = 0;
  int first_nz = -1;
  bool after_dot = false;
  bool truncated_nonzero = false;
  for (; i < s.size(); ++i) {
    char const c = s[i];
    if (c >= '0' && c <= '9') {
      if (first_nz < 0) {
        if (c != '0') {
          first_nz = total_mant;
          sig[sig_count++] = c;
        }
      } else if (sig_count < max_sig) {
        sig[sig_count++] = c;
      } else if (c != '0') {
        truncated_nonzero = true;
      }
      if (after_dot) ++frac_digits;
      ++total_mant;
    } else if (c == '.') {
      if (after_dot) return false;
      after_dot = true;
    } else {
      break;
    }
  }
  if (first_nz < 0) {
    if (i < s.size()) {
      if (s[i] != 'e' && s[i] != 'E') return false;
      ++i;
      if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;
      std::size_t const exp_begin = i;
      while (i < s.size() && s[i] >= '0' && s[i] <= '9') ++i;
      if (i == exp_begin || i != s.size()) return false;
    }
    out = neg ? -0.0 : 0.0;
    return true;
  }
  long long exp_val = 0;
  if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
    ++i;
    bool exp_neg = false;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) {
      exp_neg = (s[i] == '-');
      ++i;
    }
    std::size_t const exp_begin = i;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
      if (exp_val < 100000) exp_val = exp_val * 10 + (s[i] - '0');
      ++i;
    }
    if (i == exp_begin) return false;
    if (exp_neg) exp_val = -exp_val;
  }
  if (i != s.size()) return false;
  int const l_nz = total_mant - first_nz;
  long long const top = static_cast<long long>(l_nz - 1) + exp_val - frac_digits;
  if (top > 308 || top < -324) return false;
  long long const e10 = top + 1 - sig_count;
  pf_big_uint N;
  for (int k = 0; k < sig_count; ++k) {
    if (!N.mul_small(10)) return false;
    if (!N.add_small(static_cast<std::uint32_t>(sig[k] - '0'))) return false;
  }
  pf_big_uint A = N;
  pf_big_uint B;
  B.add_small(1);
  if (e10 >= 0) {
    if (!A.mul_pow5(static_cast<int>(e10))) return false;
  } else {
    if (!B.mul_pow5(static_cast<int>(-e10))) return false;
  }
  int const msb_a = A.msb();
  int const msb_b = B.msb();
  if (msb_a < 0 || msb_b < 0) return false;
  int const diff = msb_a - msb_b;
  bool ratio_ge = false;
  if (diff >= 0) {
    pf_big_uint t = B;
    if (!t.shl(diff)) return false;
    ratio_ge = pf_big_uint::cmp(A, t) >= 0;
  } else {
    pf_big_uint t = A;
    if (!t.shl(-diff)) return false;
    ratio_ge = pf_big_uint::cmp(t, B) >= 0;
  }
  int const floor_ratio = ratio_ge ? diff : diff - 1;
  int E = floor_ratio + static_cast<int>(e10);
  std::uint64_t bits = 0;
  if (E >= -1022) {
    if (E > 1023) return false;
    int const shift = static_cast<int>(e10) - E + 52;
    pf_big_uint num = A;
    pf_big_uint den = B;
    if (shift >= 0) {
      if (!num.shl(shift)) return false;
    } else {
      if (!den.shl(-shift)) return false;
    }
    std::uint64_t q = 0;
    if (!pf_divide_round(num, den, truncated_nonzero, q)) return false;
    if (q == (std::uint64_t{1} << 53)) {
      q >>= 1;
      ++E;
    }
    if (E > 1023 || q < (std::uint64_t{1} << 52)) return false;
    bits = (static_cast<std::uint64_t>(E + 1023) << 52) | (q & ((std::uint64_t{1} << 52) - 1));
  } else {
    if (E < -1075) return false;
    int const shift = static_cast<int>(e10) + 1074;
    pf_big_uint num = A;
    pf_big_uint den = B;
    if (shift >= 0) {
      if (!num.shl(shift)) return false;
    } else {
      if (!den.shl(-shift)) return false;
    }
    std::uint64_t q = 0;
    if (!pf_divide_round(num, den, truncated_nonzero, q)) return false;
    if (q == 0 || q > (std::uint64_t{1} << 52)) return false;
    bits = q;
  }
  if (neg) bits |= (std::uint64_t{1} << 63);
  out = double_from_bits(bits);
  return true;
}

/** @brief 文字列 → 浮動小数（厳格: 全体が十進実数として解釈できる場合のみ成功）。
 *  実行時は from_chars で正しく丸め、NTTP の定数評価時は厳密な多倍長十進変換を使う。
 *  inf への飽和や 0 へのアンダーフローは数値として扱わない。 */
constexpr bool parse_float_strict(std::string_view s, double& out) noexcept {
  if (s.empty()) return false;
  if consteval {
    return parse_float_strict_exact(s, out);
  } else {
    if (!is_decimal_float_syntax(s)) return false;
    char const* first = s.data();
    char const* last = s.data() + s.size();
    if (*first == '+') ++first;
    double v = 0.0;
#if INJAMM_COMPARE_HAS_GLZ_FAST_FLOAT
    auto [p, ec] = glz::fast_float::from_chars(first, last, v);
#else
    auto [p, ec] = std::from_chars(first, last, v);
#endif
    if (ec != std::errc{} || p != last) return false;
    out = v;
    return true;
  }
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
