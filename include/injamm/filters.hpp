#pragma once
#include "config.hpp"
#include "detail/append_guard.hpp"
#include "detail/simd_case.hpp"

#include "bytecode.hpp"
#include "compare_ops.hpp"
#include "escape.hpp"
#include "int_filter_math.hpp"
#include "parse.hpp"
#include "types.hpp"
#include <array>
#include <charconv>
#include <glaze/util/fast_float.hpp>
#include <glaze/util/zmij.hpp>
#include <cmath>
#include <limits>
#include <expected>
#include <optional>
#include <string>

// Workaround: Emscripten では __EMSCRIPTEN__ が 32bit 扱いとなり GLZ_FASTFLOAT_32BIT が定義され、
// glz::full_multiplication (atoi.hpp) が _umul128 を呼び出す。しかし _umul128 は
// glz::fast_float 側で定義されており、glz 名前空間からは可視でない（__MINGW64__ が
// 定義されている場合はそもそも未定義）。そこで glz::_umul128（および __MINGW64__
// 定義時は glz::fast_float::_umul128）を定義することで呼び出しを解決する。
#if defined(__EMSCRIPTEN__)
namespace glz {
inline constexpr std::uint64_t _umul128(std::uint64_t ab, std::uint64_t cd, std::uint64_t* hi) {
  return fast_float::umul128_generic(ab, cd, hi);
}
#if defined(__MINGW64__)
namespace fast_float {
inline constexpr std::uint64_t _umul128(std::uint64_t ab, std::uint64_t cd, std::uint64_t* hi) {
  return umul128_generic(ab, cd, hi);
}
} // namespace fast_float
#endif
} // namespace glz
#endif

namespace injamm::detail {

/** @brief 浮動小数表記（'.' / 'e' / 'E' のいずれか）を含むかを 1 パスで判定する */
constexpr bool is_float_text(std::string_view sv) noexcept {
  return sv.find_first_of(".eE") != std::string_view::npos;
}

/** @brief 桁区切りカンマ付き数値を str へ書き込む（str は再利用し、suffix を後置する） */
constexpr void write_grouped_number(std::string& str, std::string_view digits, bool negative, std::string_view suffix = {}) {
  std::size_t const digit_count = digits.size();
  std::size_t const groups      = digit_count > 0 ? (digit_count - 1) / 3 : 0;
  auto const        total       = digit_count + groups + suffix.size() + (negative ? 1u : 0u);
  str.resize(total);
  std::size_t out = 0;
  if (negative) str[out++] = '-';
  for (std::size_t i = 0; i < digit_count; ++i) {
    if (i != 0 && ((digit_count - i) % 3) == 0) str[out++] = ',';
    str[out++] = digits[i];
  }
  for (char const c : suffix) str[out++] = c;
}

/** @brief numify フィルタ本体（VM / NTTP / 結合フィルタ numify_precision 共用） */
constexpr void apply_numify(std::string& str) {
  if (is_float_text(str)) {
    double val{};
    if (auto [p, ec] = glz::fast_float::from_chars(str.data(), str.data() + str.size(), val); ec == std::errc()) {
      if (val == 0.0 && std::signbit(val)) val = 0.0;  // -0.0 の符号ビットが to_chars の出力に残るため正規化する
      bool negative = val < 0;
      if (negative)
        val = -val;
      // 丸めは全体を to_chars(fixed, prec) に任せる:
      // 1) 旧実装は端数部を独立フォーマットしていたため 0.9999999 → "0.000000" のような
      //    繰り上がり桁の喪失があった
      // 2) 整数部を long long にキャストしており |val| >= 2^63 で UB だった
      auto        dot_pos = str.find('.');
      bool        has_frac = (val - std::floor(val)) != 0.0;
      std::size_t prec     = 0;
      if (has_frac) {
        prec = 6;  // ドットを含まない入力（指数表記等）の既定
        if (dot_pos != std::string::npos) {
          prec = str.size() - dot_pos - 1;
          if (prec > 6)
            prec = 6;
          if (prec == 0)
            prec = 1;
        }
      }
      std::array<char, 512> buf;
      auto [ptr, ec2] = std::to_chars(buf.data(), buf.data() + buf.size(), val, std::chars_format::fixed, static_cast<int>(prec));
      if (ec2 == std::errc()) {
        std::string_view const whole(buf.data(), static_cast<std::size_t>(ptr - buf.data()));
        auto const             dot    = whole.find('.');
        auto const             digits = whole.substr(0, dot);
        auto const             suffix = (dot != std::string_view::npos) ? whole.substr(dot) : std::string_view{};
        write_grouped_number(str, digits, negative, suffix);
      }
    }
  } else {
    long long val{};
    if (auto [p, ec] = std::from_chars(str.data(), str.data() + str.size(), val); ec == std::errc()) {
      std::array<char, 32> buf;
      auto [ptr, ec2] = std::to_chars(buf.data(), buf.data() + buf.size(), val);
      if (ec2 == std::errc()) {
        std::string_view num(buf.data(), static_cast<std::size_t>(ptr - buf.data()));
        bool const       negative = !num.empty() && num.front() == '-';
        if (negative) num.remove_prefix(1);
        write_grouped_number(str, num, negative);
      }
    }
  }
}

/** @brief precision フィルタ本体（VM / NTTP / 結合フィルタ numify_precision 共用） */
constexpr void apply_precision(std::string& str, int arg) {
  double val{};
  if (auto [p, ec] = glz::fast_float::from_chars(str.data(), str.data() + str.size(), val); ec == std::errc()) {
    int prec = static_cast<int>(arg);
    if (prec < 0) prec = 0;
    if (prec > max_float_precision) prec = max_float_precision;
    std::array<char, 512> buf;
    auto [ptr, ec2] = std::to_chars(buf.data(), buf.data() + buf.size(), val, std::chars_format::fixed, prec);
    if (ec2 == std::errc()) {
      str.assign(buf.data(), ptr - buf.data());
    }
  }
}

/** @brief trim フィルタ本体（Python 準拠 strip 系。VM / NTTP / 結合フィルタ trim_left 共用） */
constexpr void apply_trim(std::string& str, std::string_view chars) {
  if (chars.empty()) {
    auto start = str.find_first_not_of(" \t\n\r\v\f");
    if (start == std::string::npos) {
      str.clear();
    } else {
      auto end = str.find_last_not_of(" \t\n\r\v\f");
      str.erase(end + 1);
      str.erase(0, start);
    }
  } else {
    auto start = str.find_first_not_of(chars);
    if (start == std::string::npos) {
      str.clear();
    } else {
      auto end = str.find_last_not_of(chars);
      str.erase(end + 1);
      str.erase(0, start);
    }
  }
}

/**
 * @brief 文字列フィルタを適用する
 * @param str 対象の文字列
 * @param entry 適用するフィルタの種別と引数
 */
[[nodiscard]] constexpr std::expected<void, error_ctx> apply_string_filter(std::string& str, string_filter_entry const& entry) {
  switch (entry.filter) {
  case string_filter::upper:
    if !consteval {
      simd_to_upper(str);
    } else {
      for (auto& c : str) {
        if (c >= 'a' && c <= 'z')
          c -= 32;
      }
    }
    break;
  case string_filter::lower:
    if !consteval {
      simd_to_lower(str);
    } else {
      for (auto& c : str) {
        if (c >= 'A' && c <= 'Z')
          c += 32;
      }
    }
    break;
  case string_filter::capitalize:
    if (!str.empty() && str[0] >= 'a' && str[0] <= 'z') {
      str[0] -= 32;
    }
    break;
  case string_filter::title: {
    bool new_word = true;
    for (auto& c : str) {
      if (c == ' ' || c == '\t') {
        new_word = true;
      } else if (new_word && c >= 'a' && c <= 'z') {
        c -= 32;
        new_word = false;
      } else {
        new_word = false;
      }
    }
    break;
  }
  case string_filter::trim: {
    apply_trim(str, entry.str_arg1);
    break;
  }
  case string_filter::ltrim: {
    if (entry.str_arg1.empty()) {
      auto start = str.find_first_not_of(" \t\n\r\v\f");
      if (start == std::string::npos) {
        str.clear();
      } else {
        str.erase(0, start);
      }
    } else {
      auto start = str.find_first_not_of(entry.str_arg1);
      if (start == std::string::npos) {
        str.clear();
      } else {
        str.erase(0, start);
      }
    }
    break;
  }
  case string_filter::rtrim: {
    if (entry.str_arg1.empty()) {
      auto end = str.find_last_not_of(" \t\n\r\v\f");
      if (end == std::string::npos) {
        str.clear();
      } else {
        str.erase(end + 1);
      }
    } else {
      auto end = str.find_last_not_of(entry.str_arg1);
      if (end == std::string::npos) {
        str.clear();
      } else {
        str.erase(end + 1);
      }
    }
    break;
  }
  case string_filter::trim_left: {
    /** 結合フィルタ: trim（entry.str_arg1）→ left(entry.arg1) */
    apply_trim(str, entry.str_arg1);
    auto width = entry.arg1;
    if (width > 0) {
      if (width > max_string_pad_width) width = max_string_pad_width;
      if (str.size() < static_cast<std::size_t>(width)) {
        str.insert(0, static_cast<std::size_t>(width) - str.size(), ' ');
      }
    }
    break;
  }
  case string_filter::numify_precision:
    /** 結合フィルタ: numify → precision（entry.arg1 は小数点以下桁数） */
    apply_numify(str);
    apply_precision(str, entry.arg1);
    break;
  case string_filter::left: {
    auto width = entry.arg1;
    if (width <= 0) break;
    if (width > max_string_pad_width) width = max_string_pad_width;
    if (str.size() < static_cast<std::size_t>(width)) {
      str.insert(0, static_cast<std::size_t>(width) - str.size(), ' ');
    }
    break;
  }
  case string_filter::right: {
    auto width = entry.arg1;
    if (width <= 0) break;
    if (width > max_string_pad_width) width = max_string_pad_width;
    if (str.size() < static_cast<std::size_t>(width)) {
      (void)hot_append(str, static_cast<std::size_t>(width) - str.size(), ' ');
    }
    break;
  }
  case string_filter::center: {
    auto width = entry.arg1;
    if (width <= 0) break;
    if (width > max_string_pad_width) width = max_string_pad_width;
    if (str.size() < static_cast<std::size_t>(width)) {
      auto pad       = static_cast<std::size_t>(width) - str.size();
      auto left_pad  = pad / 2;
      str.reserve(static_cast<std::size_t>(width));
      str.insert(0, left_pad, ' ');
      (void)hot_append(str, pad - left_pad, ' ');
    }
    break;
  }
  case string_filter::truncate: {
    auto max_len = entry.arg1;
    if (max_len < 0) { str.clear(); break; }
    if (str.size() > static_cast<std::size_t>(max_len) && max_len >= 3) {
      str.erase(static_cast<std::size_t>(max_len - 3));
      (void)hot_append(str, "...");
    } else if (str.size() > static_cast<std::size_t>(max_len)) {
      str.erase(static_cast<std::size_t>(max_len));
    }
    break;
  }
  case string_filter::substr: {
    auto start  = entry.arg1;
    auto length = entry.arg2;
    if (start < 0 || static_cast<std::size_t>(start) >= str.size()) {
      str.clear();
      break;
    }
    auto const pos = static_cast<std::size_t>(start);
    if (length >= 0) {
      auto const len = std::min(static_cast<std::size_t>(length), str.size() - pos);
      str.erase(pos + len);
    }
    if (pos > 0) str.erase(0, pos);
    break;
  }
  case string_filter::replace: {
    if (!entry.str_arg1.empty()) {
      /** replace(old,new): str 中の str_arg1 を str_arg2 に置換 */
      auto const first = str.find(entry.str_arg1);
      if (first != std::string::npos) {
        std::string result;
        result.reserve(str.size());
        std::size_t pos   = 0;
        std::size_t found = first;
        while (true) {
          (void)hot_append(result, str, pos, found - pos);
          (void)hot_append(result, entry.str_arg2);
          pos = found + entry.str_arg1.size();
          if (pos >= str.size()) break;
          found = str.find(entry.str_arg1, pos);
          if (found == std::string::npos) {
            (void)hot_append(result, str, pos, str.size() - pos);
            break;
          }
        }
        str = std::move(result);
      }
    } else {
      /** 引数なし replace: str 中の全 '\n' を ' ' に置換（後方互換） */
      for (auto& c : str) {
        if (c == '\n') c = ' ';
      }
    }
    break;
  }
  case string_filter::default_value: {
    if (str.empty() && !entry.str_arg1.empty()) {
      str = entry.str_arg1;
    }
    break;
  }
  case string_filter::to_json:
  case string_filter::safe:
  case string_filter::format:
    // resolve_filtered で特殊処理済み。no-op。
    break;
  case string_filter::urlencode: {
    /** urlencode: RFC 3986 の unreserved（ALPHA / DIGIT / "-" / "_" / "." / "~"）以外を %XX 大文字16進へ */
    char const* const data = str.data();
    auto const        size = str.size();
    std::size_t       i    = 0;
    while (i < size) {
      auto const uc = static_cast<unsigned char>(data[i]);
      if (!((uc >= 'A' && uc <= 'Z') || (uc >= 'a' && uc <= 'z') || (uc >= '0' && uc <= '9') ||
            uc == '-' || uc == '_' || uc == '.' || uc == '~'))
        break;
      ++i;
    }
    if (i == size) break;
    std::string result;
    result.reserve(size + size / 4);
    (void)hot_append(result, data, i);
    constexpr char hex[] = "0123456789ABCDEF";
    for (std::size_t j = i; j < size; ++j) {
      char const c  = data[j];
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
    str = std::move(result);
    break;
  }
  case string_filter::repeat: {
    auto n = entry.arg1;
    if (n < 1) {
      str.clear();
    } else if (n > 1 && !str.empty()) {
      // 巨大展開によるメモリ枯渇を防ぐ（テンプレート authored の範囲だが任意数値で
      // 数十 GiB を要求できるため上限を設ける）。
      constexpr int max_repeat = 10000;
      if (n > max_repeat) n = max_repeat;
      auto const unit = str.size();
      auto const max_n_by_size = std::numeric_limits<std::size_t>::max() / unit;
      if (static_cast<std::size_t>(n) > max_n_by_size) n = static_cast<int>(max_n_by_size);
      str.reserve(unit * static_cast<std::size_t>(n));
      int copies = 1;
      while (copies * 2 <= n) {
        auto const old_size = str.size();
        (void)hot_append(str, str.data(), old_size);
        copies *= 2;
      }
      if (copies < n) {
        (void)hot_append(str, str.data(), static_cast<std::size_t>(n - copies) * unit);
      }
    }
    break;
  }
  case string_filter::indent: {
    if (entry.arg1 > 0 && !str.empty()) {
      auto const first_nl = str.find('\n');
      if (first_nl == std::string::npos) break;
      constexpr int max_indent = 1000;
      auto const width  = static_cast<std::size_t>(entry.arg1 > max_indent ? max_indent : entry.arg1);
      std::size_t newline_count = 0;
      for (char const c : str)
        if (c == '\n') ++newline_count;
      std::string result;
      result.reserve(str.size() + width * newline_count);
      std::size_t pos = 0;
      std::size_t nl  = first_nl;
      while (true) {
        (void)hot_append(result, str, pos, nl - pos);
        result.push_back('\n');
        (void)hot_append(result, width, ' ');
        pos = nl + 1;
        if (pos >= str.size()) break;
        nl = str.find('\n', pos);
        if (nl == std::string::npos) {
          (void)hot_append(result, str, pos, str.size() - pos);
          break;
        }
      }
      str = std::move(result);
    }
    break;
  }
  case string_filter::pad: {
    auto width = entry.arg1;
    if (width > max_string_pad_width) width = max_string_pad_width;
    if (static_cast<int>(str.size()) < width && width > 0) {
      auto const target = static_cast<std::size_t>(width);
      std::string_view pad_str = entry.str_arg1.empty() ? std::string_view{" "} : entry.str_arg1;
      str.reserve(target + pad_str.size());
      /** 複数文字パディングを直接追記し、超過分を切り詰める */
      while (str.size() < target) {
        (void)hot_append(str, pad_str);
      }
      str.resize(target);
    }
    break;
  }
  case string_filter::pluralize: {
    long long val{};
    if (parse_int_strict(str, val)) {
      str.assign((val == 1) ? entry.str_arg1 : entry.str_arg2);
      break;
    }
    double dval{};
    if (parse_float_strict(str, dval)) {
      str.assign((dval == 1.0) ? entry.str_arg1 : entry.str_arg2);
    }
    break;
  }
  }
  return {};
}

/**
 * @brief 整数フィルタを適用する
 * @param str 対象の文字列
 * @param entry 適用するフィルタの種別と引数
 */
[[nodiscard]] constexpr std::expected<void, error_ctx> apply_int_filter(std::string& str, int_filter_entry const& entry) {
  switch (entry.filter) {
  case int_filter::abs: {
    auto data = str.data();
    auto size = str.size();
    if (is_float_text(str)) {
      double val{};
      if (auto [p, ec] = glz::fast_float::from_chars(data, data + size, val); ec == std::errc()) {
        std::array<char, glz::zmij::double_buffer_size> buf;
        auto end = glz::to_chars(buf.data(), std::abs(val));
        str.assign(buf.data(), end - buf.data());
      }
    } else {
      long long val{};
      if (auto [p, ec] = std::from_chars(data, data + size, val); ec == std::errc()) {
        std::array<char, 32> buf;
        if (auto [tp, tec] = std::to_chars(buf.data(), buf.data() + buf.size(), val); tec == std::errc()) {
          std::string_view sv(buf.data(), tp - buf.data());
          if (!sv.empty() && sv[0] == '-')
            sv.remove_prefix(1);
          str.assign(sv);
        }
      }
    }
    break;
  }
  case int_filter::hex: {
    long long val{};
    if (auto [p, ec] = std::from_chars(str.data(), str.data() + str.size(), val); ec == std::errc()) {
      std::array<char, 32> buf;
      auto [ptr, ec2] = std::to_chars(buf.data(), buf.data() + buf.size(), val, 16);
      str.assign(buf.data(), ptr - buf.data());
    }
    break;
  }
  case int_filter::oct: {
    long long val{};
    if (auto [p, ec] = std::from_chars(str.data(), str.data() + str.size(), val); ec == std::errc()) {
      std::array<char, 32> buf;
      auto [ptr, ec2] = std::to_chars(buf.data(), buf.data() + buf.size(), val, 8);
      str.assign(buf.data(), ptr - buf.data());
    }
    break;
  }
  case int_filter::bin: {
    long long val{};
    if (auto [p, ec] = std::from_chars(str.data(), str.data() + str.size(), val); ec == std::errc()) {
      std::array<char, 65> buf;  // LLONG_MIN: 符号 + 64 桁
      auto [ptr, ec2] = std::to_chars(buf.data(), buf.data() + buf.size(), val, 2);
      if (ec2 == std::errc()) {
        str.assign(buf.data(), ptr - buf.data());
      }
    }
    break;
  }
  case int_filter::neg: {
    auto data = str.data();
    auto size = str.size();
    if (is_float_text(str)) {
      double val{};
      if (auto [p, ec] = glz::fast_float::from_chars(data, data + size, val); ec == std::errc()) {
        std::array<char, glz::zmij::double_buffer_size> buf;
        auto end = glz::to_chars(buf.data(), -val);
        str.assign(buf.data(), end - buf.data());
      }
    } else {
      long long val{};
      if (auto [p, ec] = std::from_chars(data, data + size, val); ec == std::errc()) {
        std::array<char, 33> buf;
        if (val < 0) {
          if (auto [tp, tec] = std::to_chars(buf.data(), buf.data() + buf.size(), val); tec == std::errc()) {
            std::string_view sv(buf.data(), tp - buf.data());
            if (!sv.empty() && sv[0] == '-') str.assign(sv.substr(1));
          }
        } else {
          buf[0] = '-';
          if (auto [tp, tec] = std::to_chars(buf.data() + 1, buf.data() + buf.size(), val); tec == std::errc()) {
            str.assign(buf.data(), tp - buf.data());
          }
        }
      }
    }
    break;
  }
  case int_filter::mod: {
    long long val{};
    if (auto [p, ec] = std::from_chars(str.data(), str.data() + str.size(), val); ec == std::errc()) {
      auto divisor = entry.arg;
      if (divisor == 0) {
        return std::unexpected(error_ctx{.ec = error_code::division_by_zero});
      }
      if (divisor == -1 && val == std::numeric_limits<long long>::min()) {
        str.assign("0");
        break;
      }
      std::array<char, 32> buf;
      auto [tp, tec] = std::to_chars(buf.data(), buf.data() + buf.size(), val % divisor);
      if (tec == std::errc()) {
        str.assign(buf.data(), tp - buf.data());
      }
    }
    break;
  }
  case int_filter::numify: {
    apply_numify(str);
    break;
  }
  case int_filter::is_neg: {
    auto data = str.data();
    auto size = str.size();
    if (is_float_text(str)) {
      double val{};
      if (auto [p, ec] = glz::fast_float::from_chars(data, data + size, val); ec == std::errc()) {
        str = val < 0 ? "true" : "false";
      } else {
        long long val2{};
        if (auto [p2, ec2] = std::from_chars(data, data + size, val2); ec2 == std::errc()) {
          str = val2 < 0 ? "true" : "false";
        } else {
          str = "false";
        }
      }
    } else {
      long long val{};
      if (auto [p, ec] = std::from_chars(data, data + size, val); ec == std::errc()) {
        str = val < 0 ? "true" : "false";
      } else {
        str = "false";
      }
    }
    break;
  }
  case int_filter::eq: {
    auto target = entry.arg;
    auto data   = str.data();
    auto size   = str.size();
    if (is_float_text(str)) {
      double val{};
      if (auto [p, ec] = glz::fast_float::from_chars(data, data + size, val); ec == std::errc()) {
        str = (val == static_cast<double>(target)) ? "true" : "false";
      } else {
        long long val2{};
        if (auto [p2, ec2] = std::from_chars(data, data + size, val2); ec2 == std::errc()) {
          str = (val2 == target) ? "true" : "false";
        } else {
          str = "false";
        }
      }
    } else {
      long long val{};
      if (auto [p, ec] = std::from_chars(data, data + size, val); ec == std::errc()) {
        str = (val == target) ? "true" : "false";
      } else {
        str = "false";
      }
    }
    break;
  }

  case int_filter::ne:
  case int_filter::gt:
  case int_filter::gte:
  case int_filter::lt:
  case int_filter::lte: {
    auto target = static_cast<long long>(entry.arg);
    auto data   = str.data();
    auto size   = str.size();
    bool result = false;
    if (is_float_text(str)) {
      double val{};
      if (auto [p, ec] = glz::fast_float::from_chars(data, data + size, val); ec == std::errc()) {
        double ftarget = static_cast<double>(entry.arg);
        switch (entry.filter) {
        case int_filter::ne:
          result = (val != ftarget);
          break;
        case int_filter::gt:
          result = (val > ftarget);
          break;
        case int_filter::gte:
          result = (val >= ftarget);
          break;
        case int_filter::lt:
          result = (val < ftarget);
          break;
        case int_filter::lte:
          result = (val <= ftarget);
          break;
        default:
          break;
        }
      } else {
        long long val2{};
        if (auto [p2, ec2] = std::from_chars(data, data + size, val2); ec2 == std::errc()) {
          switch (entry.filter) {
          case int_filter::ne:
            result = (val2 != target);
            break;
          case int_filter::gt:
            result = (val2 > target);
            break;
          case int_filter::gte:
            result = (val2 >= target);
            break;
          case int_filter::lt:
            result = (val2 < target);
            break;
          case int_filter::lte:
            result = (val2 <= target);
            break;
          default:
            break;
          }
        }
      }
    } else {
      long long val{};
      if (auto [p, ec] = std::from_chars(data, data + size, val); ec == std::errc()) {
        switch (entry.filter) {
        case int_filter::ne:
          result = (val != target);
          break;
        case int_filter::gt:
          result = (val > target);
          break;
        case int_filter::gte:
          result = (val >= target);
          break;
        case int_filter::lt:
          result = (val < target);
          break;
        case int_filter::lte:
          result = (val <= target);
          break;
        default:
          break;
        }
      }
    }
    str = result ? "true" : "false";
    break;
  }
  case int_filter::add: {
    auto arg    = entry.arg;
    auto data   = str.data();
    auto size   = str.size();
    if (is_float_text(str)) {
      double val{};
      if (auto [p, ec] = glz::fast_float::from_chars(data, data + size, val); ec == std::errc()) {
        std::array<char, glz::zmij::double_buffer_size> buf;
        auto end = glz::to_chars(buf.data(), val + arg);
        str.assign(buf.data(), end - buf.data());
      }
    } else {
      long long val{};
      if (auto [p, ec] = std::from_chars(data, data + size, val); ec == std::errc()) {
        std::array<char, 32> buf;
        auto const res = int_filter_saturating_add(val, arg);
        if (auto [tp, tec] = std::to_chars(buf.data(), buf.data() + buf.size(), res); tec == std::errc()) {
          str.assign(buf.data(), tp - buf.data());
        }
      }
    }
    break;
  }
  case int_filter::sub: {
    auto arg    = entry.arg;
    auto data   = str.data();
    auto size   = str.size();
    if (is_float_text(str)) {
      double val{};
      if (auto [p, ec] = glz::fast_float::from_chars(data, data + size, val); ec == std::errc()) {
        std::array<char, glz::zmij::double_buffer_size> buf;
        auto end = glz::to_chars(buf.data(), val - arg);
        str.assign(buf.data(), end - buf.data());
      }
    } else {
      long long val{};
      if (auto [p, ec] = std::from_chars(data, data + size, val); ec == std::errc()) {
        std::array<char, 32> buf;
        auto const res = int_filter_saturating_sub(val, arg);
        if (auto [tp, tec] = std::to_chars(buf.data(), buf.data() + buf.size(), res); tec == std::errc()) {
          str.assign(buf.data(), tp - buf.data());
        }
      }
    }
    break;
  }
  case int_filter::mul: {
    auto arg    = entry.arg;
    auto data   = str.data();
    auto size   = str.size();
    if (is_float_text(str)) {
      double val{};
      if (auto [p, ec] = glz::fast_float::from_chars(data, data + size, val); ec == std::errc()) {
        std::array<char, glz::zmij::double_buffer_size> buf;
        auto end = glz::to_chars(buf.data(), val * arg);
        str.assign(buf.data(), end - buf.data());
      }
    } else {
      long long val{};
      if (auto [p, ec] = std::from_chars(data, data + size, val); ec == std::errc()) {
        std::array<char, 32> buf;
        auto const res = int_filter_saturating_mul(val, arg);
        if (auto [tp, tec] = std::to_chars(buf.data(), buf.data() + buf.size(), res); tec == std::errc()) {
          str.assign(buf.data(), tp - buf.data());
        }
      }
    }
    break;
  }
  case int_filter::div: {
    auto arg    = entry.arg;
    auto data   = str.data();
    auto size   = str.size();
    if (arg == 0) {
      return std::unexpected(error_ctx{.ec = error_code::division_by_zero});
    }
    if (is_float_text(str)) {
      double val{};
      if (auto [p, ec] = glz::fast_float::from_chars(data, data + size, val); ec == std::errc()) {
        std::array<char, glz::zmij::double_buffer_size> buf;
        auto end = glz::to_chars(buf.data(), val / arg);
        str.assign(buf.data(), end - buf.data());
      }
    } else {
      long long val{};
      if (auto [p, ec] = std::from_chars(data, data + size, val); ec == std::errc()) {
        if (arg == -1 && val == std::numeric_limits<long long>::min()) {
          unsigned long long u = 9223372036854775808ULL;
          std::array<char, 32> buf;
          auto [tp, tec] = std::to_chars(buf.data(), buf.data() + buf.size(), u);
          if (tec == std::errc()) str.assign(buf.data(), tp - buf.data());
        } else {
          std::array<char, 32> buf;
          if (auto [tp, tec] = std::to_chars(buf.data(), buf.data() + buf.size(), val / arg); tec == std::errc()) {
            str.assign(buf.data(), tp - buf.data());
          }
        }
      }
    }
    break;
  }
  case int_filter::zerofill: {
    long long val{};
    if (auto [p, ec] = std::from_chars(str.data(), str.data() + str.size(), val); ec == std::errc()) {
      std::array<char, 32> buf;
      if (auto [tp, tec] = std::to_chars(buf.data(), buf.data() + buf.size(), val); tec == std::errc()) {
        std::string_view sv(buf.data(), tp - buf.data());
        bool const       negative = !sv.empty() && sv.front() == '-';
        if (negative) sv.remove_prefix(1);
        auto width = entry.arg;
        if (width > max_string_pad_width) width = max_string_pad_width;
        auto const total = static_cast<int>(sv.size() + (negative ? 1u : 0u));
        if (total < width) {
          auto const padding = static_cast<std::size_t>(width - total);
          str.resize(static_cast<std::size_t>(width));
          std::size_t out = 0;
          if (negative) str[out++] = '-';
          for (std::size_t i = 0; i < padding; ++i) str[out++] = '0';
          for (char const c : sv) str[out++] = c;
        }
      }
    }
    break;
  }
  }
  return {};
}

/**
 * @brief 実数フィルタを適用する
 * @param str 対象の文字列
 * @param entry 適用するフィルタの種別と引数
 */
[[nodiscard]] constexpr std::expected<void, error_ctx> apply_float_filter(std::string& str, float_filter_entry const& entry) {
  switch (entry.filter) {
  case float_filter::precision: {
    apply_precision(str, entry.arg);
    break;
  }
  case float_filter::round: {
    double val{};
    if (auto [p, ec] = glz::fast_float::from_chars(str.data(), str.data() + str.size(), val); ec != std::errc()) break;
    int prec = entry.arg;
    if (prec < 0) prec = 0;
    if (prec > max_float_precision) prec = max_float_precision;
    if (prec == 0) {
      val = std::round(val);
      /** long long 範囲内のみ整数変換（範囲外の double→long long は UB のため固定小数出力にフォールバック） */
      constexpr double k_ll_safe = 9.2e18;
      if (val >= -k_ll_safe && val <= k_ll_safe) {
        std::array<char, 32> buf;
        auto [ptr, ec2] = std::to_chars(buf.data(), buf.data() + buf.size(), static_cast<long long>(val));
        if (ec2 == std::errc()) str.assign(buf.data(), ptr - buf.data());
      } else {
        std::array<char, 512> buf;
        auto [ptr, ec2] = std::to_chars(buf.data(), buf.data() + buf.size(), val, std::chars_format::fixed, 0);
        if (ec2 == std::errc()) str.assign(buf.data(), ptr - buf.data());
      }
    } else {
      double pow10 = 1.0;
      for (int i = 0; i < prec; ++i) pow10 *= 10.0;
      double const scaled = val * pow10;
      if (std::isfinite(scaled)) val = std::round(scaled) / pow10;
      std::array<char, 512> buf;
      auto [ptr, ec2] = std::to_chars(buf.data(), buf.data() + buf.size(), val, std::chars_format::fixed, prec);
      if (ec2 == std::errc()) str.assign(buf.data(), ptr - buf.data());
    }
    break;
  }
  }
  return {};
}

/**
 * @brief 文字列リテラル式を定数畳み込みする
 * @param key キー文字列（引用符でくくられているかチェックされる）
 * @param raw 生出力モード（{{{ }}}）または safe フィルタ）
 * @param filters 文字列フィルタチェーン
 * @param int_filters 整数フィルタチェーン
 * @param float_filters 実数フィルタチェーン
 * @return 畳み込み結果。キーが文字列リテラルでない場合は nullopt
 */
[[nodiscard]] constexpr std::optional<std::string>
try_fold_string_constant(std::string_view key, bool raw,
                         std::vector<string_filter_entry> const& filters,
                         std::vector<int_filter_entry> const& int_filters,
                         std::vector<float_filter_entry> const& float_filters,
                         std::vector<std::uint8_t> const& filter_order = {}) {
  auto str_val = parse_string_literal(key);
  if (!str_val) return std::nullopt;

  std::string result = std::move(*str_val);
  bool use_raw = raw;

  /** 混在チェーンもテンプレート記述順で適用する（実行時と同一順）。filter_order が
   *  空の旧経路は従来のグループ順。数値フィルタが文字列に適用できない場合は
   *  畳み込み不可（ランタイムへ委譲）する。 */
  std::size_t si2 = 0, ii2 = 0, fi2 = 0;
  auto step = [&](std::uint8_t tag) -> bool {
    switch (tag) {
      case 0: {
        auto const& f = filters[si2++];
        if (f.filter == string_filter::safe) { use_raw = true; return true; }
        // to_json と format はランタイムで特殊処理されるため畳み込み不可
        if (f.filter == string_filter::to_json || f.filter == string_filter::format) return false;
        return apply_string_filter(result, f).has_value();
      }
      case 1: return apply_int_filter(result, int_filters[ii2++]).has_value();
      case 2: return apply_float_filter(result, float_filters[fi2++]).has_value();
      default: return false;
    }
  };
  if (!filter_order.empty()) {
    for (auto tag : filter_order) {
      if (!step(tag)) return std::nullopt;
    }
  } else {
    for (auto const& f : filters) {
      if (f.filter == string_filter::safe) { use_raw = true; continue; }
      // to_json と format はランタイムで特殊処理されるため畳み込み不可
      if (f.filter == string_filter::to_json || f.filter == string_filter::format)
        return std::nullopt;
      auto r = apply_string_filter(result, f);
      if (!r) return std::nullopt;
    }
    for (auto const& f : int_filters) {
      auto r = apply_int_filter(result, f);
      if (!r) return std::nullopt;
    }
    for (auto const& f : float_filters) {
      auto r = apply_float_filter(result, f);
      if (!r) return std::nullopt;
    }
  }

  if (!use_raw) {
    std::string escaped;
    html_escape_scalar(escaped, result);
    result = std::move(escaped);
  }

  return result;
}

}  // namespace injamm::detail
