#pragma once
#include "config.hpp"
#include "detail/append_guard.hpp"

#include "config.hpp"
#include "enum_io.hpp"
#include "types.hpp"
#include <array>
#include <charconv>
#ifndef INJAMM_NO_CHRONO
#include <chrono>
#endif
#include <concepts>
#ifndef INJAMM_NO_CHRONO
#include <ctime>
#endif
#ifdef INJAMM_USE_FMT
#ifndef INJAMM_NO_FMT
#include <fmt/format.h>
#endif
#else
#ifndef INJAMM_NO_FMT
#include <format>
#endif
#endif
#include <glaze/util/zmij.hpp>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>

namespace injamm::detail {

/** @brief シリアライズ可能な型の判定
 *
 *  整数型（bool除く）、浮動小数点型、std::string、std::string_view、enum 型をシリアライズ対象とする。
 *  std::vector<U> などのコンテナ型を serialize_value から除外するガードとして機能する。
 */
template <class T>
inline constexpr bool serializable_v =
    std::integral<T> || std::floating_point<T> ||
    std::same_as<T, std::string> || std::same_as<T, std::string_view> ||
    std::is_enum_v<T> || char_pointer_v<T>;

/** @brief std::optional かどうかを判定する型特性 */
template <class T>
inline constexpr bool is_std_optional_v = false;

template <class T>
inline constexpr bool is_std_optional_v<std::optional<T>> = true;

/** @brief std::map / std::unordered_map かどうかを判定する型特性 */
template <class T>
inline constexpr bool is_std_map_like_v = false;

template <class K, class V, class Comp, class Alloc>
inline constexpr bool is_std_map_like_v<std::map<K, V, Comp, Alloc>> = true;

template <class K, class V, class Hash, class Eq, class Alloc>
inline constexpr bool is_std_map_like_v<std::unordered_map<K, V, Hash, Eq, Alloc>> = true;

#ifndef INJAMM_NO_CHRONO
/** @brief std::chrono::time_point かどうかを判定する型特性 */
template <class T>
struct is_chrono_time_point : std::false_type {};

template <class Clock, class Duration>
struct is_chrono_time_point<std::chrono::time_point<Clock, Duration>> : std::true_type {};

template <class T>
inline constexpr bool is_chrono_time_point_v = is_chrono_time_point<T>::value;
#else
template <class T>
inline constexpr bool is_chrono_time_point_v = false;
#endif // !INJAMM_NO_CHRONO

// ---- fallible append helpers (cycle-free) ----
#if defined(__GNUC__) || defined(__clang__)
#define INJAMM_COLD [[gnu::cold]]
#else
#define INJAMM_COLD
#endif
//
// detail::try_append (bytecode_io.hpp) は std::string 専用のため、
// serialize_value.hpp からはインクルードできない（bytecode_io →
// glz_dispatch → serialize_value の循環になる）。汎用 Buffer 用に
// 同等の try/catch をここで定義する。
// serialize_formatted（cold path）の expected 実装でのみ使用する。
// cold 属性でホットパスのインライン収支を圧迫しない（wide 系劣化の対策）。

/** @brief 汎用バッファへの追記を例外安全に試行する */
template <class Buffer>
INJAMM_COLD inline bool try_append_buf(Buffer& out, std::string_view sv) noexcept {
#if INJAMM_HAS_EXCEPTIONS
  try {
    (void)hot_append(out, sv);
    return true;
  } catch (...) {
    return false;
  }
#else
  if constexpr (requires { out.max_size(); out.size(); }) {
    if (sv.size() > out.max_size() - out.size()) return false;
  }
  (void)hot_append(out, sv);
  return true;
#endif
}

/** @brief 汎用バッファへの (ptr, n) 追記を例外安全に試行する */
template <class Buffer>
INJAMM_COLD inline bool try_append_buf(Buffer& out, char const* ptr, std::size_t n) noexcept {
#if INJAMM_HAS_EXCEPTIONS
  try {
    (void)hot_append(out, ptr, n);
    return true;
  } catch (...) {
    return false;
  }
#else
  if constexpr (requires { out.max_size(); out.size(); }) {
    if (n > out.max_size() - out.size()) return false;
  }
  (void)hot_append(out, ptr, n);
  return true;
#endif
}

/** @brief out_of_memory の unexpected を生成する */
INJAMM_COLD inline ::injamm::expected<void> oom_error() noexcept {
  return std::unexpected(error_ctx{0, error_code::out_of_memory, "Out of memory"});
}

/** @brief invalid_format の unexpected を生成する */
INJAMM_COLD inline ::injamm::expected<void> invalid_format_error() noexcept {
  return std::unexpected(error_ctx{0, error_code::invalid_format, "Invalid format string"});
}

/** @brief `{:` + fmt + `}` を短ければスタックバッファへ、長ければ std::string へ構築するホルダ */
struct format_spec_buffer {
  static constexpr std::size_t    stack_capacity = 64;
  std::array<char, stack_capacity> stack;
  std::string                      heap;
  std::string_view                 view{};
};

inline ::injamm::expected<void> build_format_spec(std::string_view fmt, format_spec_buffer& buf) noexcept {
  auto const total = fmt.size() + 3;
  if (total <= format_spec_buffer::stack_capacity) {
    buf.stack[0] = '{';
    buf.stack[1] = ':';
    for (std::size_t i = 0; i < fmt.size(); ++i) buf.stack[2 + i] = fmt[i];
    buf.stack[2 + fmt.size()] = '}';
    buf.view = std::string_view{buf.stack.data(), total};
    return {};
  }
#if INJAMM_HAS_EXCEPTIONS
  try {
    buf.heap.reserve(total);
    (void)hot_append(buf.heap, "{:");
    (void)hot_append(buf.heap, fmt);
    buf.heap.push_back('}');
  } catch (...) {
    return oom_error();
  }
#else
  if (total > buf.heap.max_size()) return oom_error();
  (void)hot_append(buf.heap, "{:");
  (void)hot_append(buf.heap, fmt);
  buf.heap.push_back('}');
#endif
  buf.view = buf.heap;
  return {};
}

/** @brief 整数型（bool除く）をバッファに変換して追記する
 *
 *  @tparam Buffer 出力バッファ型
 *  @tparam T 整数型
 *  @param[in,out] out 出力先バッファ
 *  @param[in] value 変換する値
 */
template <class Buffer, class T>
  requires std::integral<T> && (!std::same_as<T, bool>)
inline void serialize_value(Buffer& out, T value) {
  std::array<char, 32> buf;
  if (std::is_constant_evaluated()) buf.fill('\0');
  auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), value);
  if (ec == std::errc{}) {
    (void)hot_append(out, std::string_view{buf.data(), static_cast<std::size_t>(ptr - buf.data())});
  }
}

/** @brief bool型をバッファに変換して追記する
 *
 *  @tparam Buffer 出力バッファ型
 *  @param[in,out] out 出力先バッファ
 *  @param[in] b 変換する値
 */
template <class Buffer>
inline void serialize_value(Buffer& out, bool b) {
  (void)hot_append(out, b ? std::string_view{"true"} : std::string_view{"false"});
}

/** @brief string_view型をバッファに追記する
 *
 *  @tparam Buffer 出力バッファ型
 *  @param[in,out] out 出力先バッファ
 *  @param[in] s 追記する文字列
 */
template <class Buffer>
inline void serialize_value(Buffer& out, std::string_view s) {
  (void)hot_append(out, s);
}

/** @brief string型をバッファに追記する
 *
 *  @tparam Buffer 出力バッファ型
 *  @param[in,out] out 出力先バッファ
 *  @param[in] s 追記する文字列
 */
template <class Buffer>
inline void serialize_value(Buffer& out, std::string const& s) {
  (void)hot_append(out, std::string_view{s});
}

/** @brief std::optional 型をバッファに変換して追記する
 *
 *  値を持つ場合は内部値をシリアライズし、空の場合は何も出力しない。
 *
 *  @tparam Buffer 出力バッファ型
 *  @tparam T optional の内部型
 *  @param[in,out] out 出力先バッファ
 *  @param[in] opt optional 値
 */
template <class Buffer, class T>
inline void serialize_value(Buffer& out, std::optional<T> const& opt) {
  if (opt.has_value()) {
    serialize_value(out, *opt);
  }
}

/** @brief char ポインタ（const char*, char*）をバッファに追記する
 *
 *  nullptr の場合は何も出力しない（空文字列相当）。フィルタ scratch 等の
 *  serializable_v フォールバック経由で呼ばれる。
 *
 *  @tparam Buffer 出力バッファ型
 *  @tparam T      char ポインタ型（const char*, char*）
 *  @param[in,out] out 出力先バッファ
 *  @param[in]     ptr 変換するポインタ（nullptr 可）
 */
template <class Buffer, class T>
  requires char_pointer_v<T>
inline void serialize_value(Buffer& out, T const& ptr) {
  if (ptr) (void)hot_append(out, std::string_view{ptr});
}

/** @brief 浮動小数点型をバッファに変換して追記する
 *
 *  glaze 7.5.0 で統合された zmij による高速 float/double 文字列化。
 *
 *  @tparam Buffer 出力バッファ型
 *  @tparam T 浮動小数点型
 *  @param[in,out] out 出力先バッファ
 *  @param[in] value 変換する値
 */
template <class Buffer, class T>
  requires std::floating_point<T>
inline void serialize_value(Buffer& out, T value) {
  std::array<char, glz::zmij::double_buffer_size> buf;
  if (std::is_constant_evaluated()) buf.fill('\0');
  auto end = glz::to_chars(buf.data(), value);
  (void)hot_append(out, std::string_view{buf.data(), static_cast<std::size_t>(end - buf.data())});
}

/** @brief enum 型をバッファに変換して追記する（filter scratch 用、常に raw 出力）
 *
 *  フィルタパスは独自エスケープ処理を持つため、ここでは raw=true で serialize_enum を呼ぶ。
 *
 *  @tparam Buffer 出力バッファ型
 *  @tparam E enum 型
 *  @param[in,out] out 出力先バッファ
 *  @param[in] value 変換する enum 値
 */
template <class Buffer, class E>
  requires std::is_enum_v<E>
inline void serialize_value(Buffer& out, E value) {
  (void)serialize_enum(out, value, /*raw=*/true);
}

#ifndef INJAMM_NO_CHRONO
/** @brief chrono time_point を指定フォーマットでバッファに追記する
 *
 *  fmt には strftime スタイルの指定子を渡す（例: "%Y-%m-%d"）。
 *  fmt 未指定時は ISO 8601 形式（%Y-%m-%dT%H:%M:%S）で出力する。
 *  strftime は null-terminated 文字列を要求するため、内部で std::string に変換する。
 *
 *  @tparam Buffer 出力バッファ型
 *  @tparam Clock 時計型
 *  @tparam Duration 時間間隔型
 *  @param[in,out] out 出力先バッファ
 *  @param[in] tp 変換する time_point
 *  @param[in] fmt strftime フォーマット文字列（デフォルト: ISO 8601）
 */
template <class Buffer, class Clock, class Duration>
inline void serialize_chrono(Buffer& out, std::chrono::time_point<Clock, Duration> const& tp,
                             std::string_view fmt = "%Y-%m-%dT%H:%M:%S") {
  std::chrono::system_clock::time_point sys_tp;
  if constexpr (std::is_same_v<Clock, std::chrono::system_clock>) {
    sys_tp = tp;
  } else {
    // clock_cast は macOS libc++ 旧版や emscripten 等で未実装なため直接使用しない。
    // system_clock 以外のクロックはエポックを共有するとみなして duration をキャストする。
    sys_tp = std::chrono::system_clock::time_point{
        std::chrono::duration_cast<std::chrono::system_clock::duration>(tp.time_since_epoch())};
  }
  auto tt = std::chrono::system_clock::to_time_t(sys_tp);
  std::tm tm{};
#if defined(_WIN32)
  localtime_s(&tm, &tt);
#else
  localtime_r(&tt, &tm);
#endif
  char buf[256];
  std::array<char, 64> fmt_stack;
  std::string fmt_heap;
  char const* fmt_c = nullptr;
  if (fmt.size() < fmt_stack.size()) {
    for (std::size_t i = 0; i < fmt.size(); ++i) fmt_stack[i] = fmt[i];
    fmt_stack[fmt.size()] = '\0';
    fmt_c = fmt_stack.data();
  } else {
    fmt_heap.assign(fmt.data(), fmt.size());
    fmt_c = fmt_heap.c_str();
  }
  auto len = std::strftime(buf, sizeof(buf), fmt_c, &tm);
  if (len > 0) (void)hot_append(out, std::string_view{buf, static_cast<std::size_t>(len)});
}
#endif // !INJAMM_NO_CHRONO

#ifndef INJAMM_NO_FMT
/** @brief 幅/精度の数字列 f[from,to) が std::format 実装の上限 65535 を超えるか
 *  @details libstdc++ / libc++ の vformat は幅・精度 > 65535 で format_error を送出する。
 *           -fno-exceptions ではそれが abort になるため、事前に invalid_format で弾く。 */
constexpr bool format_digits_overflow(std::string_view f, std::size_t from, std::size_t to) noexcept {
  while (from < to && f[from] == '0') ++from;
  if (to - from > 5) return true;  // 6 桁以上は必ず 65535 を超える
  std::size_t v = 0;
  for (std::size_t i = from; i < to; ++i) v = v * 10 + static_cast<std::size_t>(f[i] - '0');
  return v > 65535;
}

#if !INJAMM_HAS_EXCEPTIONS
/**
 * @brief std::format の書式指定子を型ごとの文法で検証する
 *
 * -fno-exceptions では不正な指定子を渡すと std::vformat が abort するため、
 * 整数・浮動小数・文字列・char それぞれの文法（fill/align・sign・#・0・width・
 * precision・L・型文字の組み合わせ）を事前に検証して invalid_format で弾く。
 */
constexpr bool is_valid_format_spec(std::string_view f, bool integral, bool string_value, bool char_value = false,
                                    bool char_in_range = true) noexcept {
  if (f.find('{') != std::string_view::npos || f.find('}') != std::string_view::npos) return false;
  std::size_t i = 0;
  auto const is_digit = [](char c) { return c >= '0' && c <= '9'; };
  auto const is_align = [](char c) { return c == '<' || c == '>' || c == '^'; };
  auto parse_width = [&]() -> bool {
    std::size_t const begin = i;
    while (i < f.size() && is_digit(f[i])) ++i;
    if (i > begin && f[begin] == '0') return false;
    return !format_digits_overflow(f, begin, i);
  };
  auto parse_precision = [&]() -> bool {
    ++i;  // '.'
    if (i >= f.size() || !is_digit(f[i])) return false;
    std::size_t const begin = i;
    while (i < f.size() && is_digit(f[i])) ++i;
    return !format_digits_overflow(f, begin, i);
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
  if (i < f.size() && f[i] == 'L') ++i;
  bool has_type = false;
  char type = '\0';
  if (i < f.size()) {
    has_type = true;
    type = f[i++];
    auto const allowed = integral ? std::string_view{"bBcdoxX"} : std::string_view{"aAeEfFgG"};
    if (allowed.find(type) == std::string_view::npos) return false;
  }
  if (((char_value && !has_type) || (integral && type == 'c')) && (has_sign || has_alt || has_zero)) return false;
  if (integral && !char_value && type == 'c' && !char_in_range) return false;
  return i == f.size();
}

/** @brief 算術値用の書式検証（value の型から整数/浮動を判定） */
template <class T>
constexpr bool is_valid_format_spec_for(T const& value, std::string_view f) noexcept {
  using base_t = std::remove_cvref_t<T>;
  bool constexpr is_char = std::same_as<base_t, char>;
  bool char_in_range = true;
  if constexpr (std::is_integral_v<base_t> && !is_char && !std::same_as<base_t, bool>) {
    if constexpr (std::is_unsigned_v<base_t>) {
      char_in_range = static_cast<unsigned long long>(value) <=
                      static_cast<unsigned long long>(std::numeric_limits<char>::max());
    } else {
      auto const v = static_cast<long long>(value);
      char_in_range = v >= static_cast<long long>(std::numeric_limits<char>::min()) &&
                      v <= static_cast<long long>(std::numeric_limits<char>::max());
    }
  }
  return is_valid_format_spec(f, std::is_integral_v<base_t>, false, is_char, char_in_range);
}
/** @brief 文字列用の書式検証 */
constexpr bool is_valid_format_spec_for(std::string_view, std::string_view f) noexcept {
  return is_valid_format_spec(f, false, true);
}
#endif

/** @brief 算術型を std::format スタイルのフォーマット指定子でバッファに追記する
 *
 *  fmt には std::format のフォーマットスペックを指定する（引数の部分のみ）。
 *  例: "05" → "{:05}" → std::format("{:05}", 42) → "00042"
 *  例: ".2f" → "{:.2f}" → std::format("{:.2f}", 3.14) → "3.14"
 *
 *  不正なフォーマット指定は invalid_format、確保失敗は out_of_memory を返す。
 *
 *  @tparam Buffer 出力バッファ型
 *  @tparam T 算術型
 *  @param[in,out] out 出力先バッファ
 *  @param[in] value 変換する値
 *  @param[in] fmt std::format フォーマットスペック
 */
template <class Buffer, class T>
  requires std::is_arithmetic_v<T> && (!std::same_as<T, bool>)
INJAMM_COLD inline ::injamm::expected<void> serialize_formatted(Buffer& out, T value, std::string_view fmt) noexcept {
  // libc++ (macOS) では "{:05}" の 0-埋めフラグが誤って解析され std::format_error となる。
  // fmt ライブラリでも同様の問題があるため、純粋な 0埋め幅指定（例: "05","008"）は
  // 自前で実装し、他の指定子（"#06x",".2f" 等）は std::vformat/fmt::vformat に委譲する。
  bool zerofill_only = std::is_integral_v<T> && !std::same_as<std::remove_cvref_t<T>, char> && !fmt.empty() && fmt.front() == '0';
  if (zerofill_only) {
    for (char c : fmt)
      if (c < '0' || c > '9') { zerofill_only = false; break; }
  }
  if (zerofill_only) {
    if ((fmt.size() > 1 && fmt[1] == '0') || format_digits_overflow(fmt, 1, fmt.size())) return invalid_format_error();
    int width = 0;
    for (char c : fmt) {
      if (width > 10000) break;
      width = width * 10 + (c - '0');
    }
    if (width > 1024) width = 1024;
    std::array<char, 32> num_buf;
    if (std::is_constant_evaluated()) num_buf.fill('\0');
    auto [ptr, ec] = std::to_chars(num_buf.data(), num_buf.data() + num_buf.size(), value);
    if (ec != std::errc{}) return {};
    std::string_view num(num_buf.data(), static_cast<std::size_t>(ptr - num_buf.data()));
    bool const       neg = !num.empty() && num.front() == '-';
    if (neg) num.remove_prefix(1);
    auto const total = num.size() + (neg ? 1u : 0u);
    if (static_cast<int>(total) < width) {
      std::array<char, 1025> out_buf;
      std::size_t            pos = 0;
      if (neg) out_buf[pos++] = '-';
      auto const padding = static_cast<std::size_t>(width) - total;
      for (std::size_t i = 0; i < padding; ++i) out_buf[pos++] = '0';
      for (char const c : num) out_buf[pos++] = c;
      if (!try_append_buf(out, out_buf.data(), pos)) return oom_error();
    } else {
      if (!try_append_buf(out, std::string_view{num_buf.data(), static_cast<std::size_t>(ptr - num_buf.data())})) return oom_error();
    }
    return {};
  }
  format_spec_buffer spec;
  if (auto r = build_format_spec(fmt, spec); !r) return std::unexpected(r.error());
#if !INJAMM_HAS_EXCEPTIONS
  // 例外なし: vformat は不正フォーマットで abort/trap するため、疑わしい入力は
  // 呼び出す前に invalid_format で弾く。出力余地がなければ out_of_memory。
  if (fmt.size() > 1024 || !is_valid_format_spec_for(value, fmt)) return invalid_format_error();
  if constexpr (requires { out.max_size(); out.size(); }) {
    if (fmt.size() + 32 > out.max_size() - out.size()) return oom_error();
  }
#ifdef INJAMM_USE_FMT
  fmt::vformat_to(std::back_inserter(out), spec.view, fmt::make_format_args(value));
#else
  std::vformat_to(std::back_inserter(out), spec.view, std::make_format_args(value));
#endif
  return {};
#else
  try {
#ifdef INJAMM_USE_FMT
    fmt::vformat_to(std::back_inserter(out), spec.view, fmt::make_format_args(value));
#else
    std::vformat_to(std::back_inserter(out), spec.view, std::make_format_args(value));
#endif
#ifdef INJAMM_USE_FMT
  } catch (fmt::format_error const&) {
    return invalid_format_error();
  } catch (...) {
    return oom_error();
  }
#else
  } catch (std::format_error const&) {
    return invalid_format_error();
  } catch (...) {
    return oom_error();
  }
#endif
  return {};
#endif
}

/** @brief 文字列を std::format スタイルのフォーマット指定子でバッファに追記する
 *
 *  fmt には std::format のフォーマットスペックを指定する（引数の部分のみ）。
 *  例: "<20" → "{:<20}" → 左寄せ幅20
 *  例: ">20" → "{:>20}" → 右寄せ幅20
 *  例: "*^20" → "{:*^20}" → 中央寄せ '*' 埋め幅20
 *
 *  不正なフォーマット指定は invalid_format、確保失敗は out_of_memory を返す。
 *
 *  @tparam Buffer 出力バッファ型
 *  @param[in,out] out 出力先バッファ
 *  @param[in] value 変換する文字列
 *  @param[in] fmt std::format フォーマットスペック
 */
template <class Buffer>
INJAMM_COLD inline ::injamm::expected<void> serialize_formatted(Buffer& out, std::string_view value, std::string_view fmt) noexcept {
  format_spec_buffer spec;
  if (auto r = build_format_spec(fmt, spec); !r) return std::unexpected(r.error());
#if !INJAMM_HAS_EXCEPTIONS
  // 例外なし: vformat は不正フォーマットで abort/trap するため、疑わしい入力は
  // 呼び出す前に invalid_format で弾く。出力余地がなければ out_of_memory。
  if (fmt.size() > 1024 || !is_valid_format_spec_for(value, fmt)) return invalid_format_error();
  if constexpr (requires { out.max_size(); out.size(); }) {
    if (fmt.size() + 32 > out.max_size() - out.size()) return oom_error();
  }
#ifdef INJAMM_USE_FMT
  fmt::vformat_to(std::back_inserter(out), spec.view, fmt::make_format_args(value));
#else
  std::vformat_to(std::back_inserter(out), spec.view, std::make_format_args(value));
#endif
  return {};
#else
  try {
#ifdef INJAMM_USE_FMT
    fmt::vformat_to(std::back_inserter(out), spec.view, fmt::make_format_args(value));
#else
    std::vformat_to(std::back_inserter(out), spec.view, std::make_format_args(value));
#endif
#ifdef INJAMM_USE_FMT
  } catch (fmt::format_error const&) {
    return invalid_format_error();
  } catch (...) {
    return oom_error();
  }
#else
  } catch (std::format_error const&) {
    return invalid_format_error();
  } catch (...) {
    return oom_error();
  }
#endif
  return {};
#endif
}
#endif // !INJAMM_NO_FMT

#ifdef INJAMM_NO_FMT
/** @brief format フィルタ無効時のスタブ（何も出力しない） */
template <class Buffer, class T>
inline ::injamm::expected<void> serialize_formatted(Buffer&, T const&, std::string_view) noexcept {
  return {};
}
template <class Buffer>
inline ::injamm::expected<void> serialize_formatted(Buffer&, std::string_view, std::string_view) noexcept {
  return {};
}
#endif // INJAMM_NO_FMT

} // namespace injamm::detail
