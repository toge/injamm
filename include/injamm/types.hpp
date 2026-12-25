#pragma once

#include "config.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#ifndef INJAMM_NO_BYTECODE_IO
#include <ostream>
#endif
#include <string>
#include <string_view>
#include <type_traits>

#if INJAMM_HAS_EXCEPTIONS && __has_include(<frozenchars/mod/core.hpp>)
#include <frozenchars/mod/core.hpp>
#ifndef INJAMM_HAS_FROZENCHARS
#define INJAMM_HAS_FROZENCHARS 1
#endif
#endif

namespace injamm {

/** @brief loop 変数の種別（loop.index / loop.index1 / loop.size / loop.is_first / loop.is_last / loop.key / loop.is_even / loop.is_odd） */
enum class at_var_kind : std::uint8_t { index, index1, size, first, last, key, even, odd };


/** @brief エラーコード
 *
 *  テンプレートレンダリング中に発生する様々なエラーを識別するための列挙型。
 */
enum class error_code : int {
  none             = 0, /**< エラーなし */
  no_read_input    = 1, /**< 入力が空 */
  unexpected_end   = 2, /**< 予期しないテンプレート終端 */
  unknown_key      = 3, /**< 不明なキー */
  syntax_error     = 4, /**< 構文エラー */
  type_mismatch    = 5, /**< 型不一致 */
  invalid_utf8     = 6, /**< 不正な UTF-8（予約; 現行実装では未使用） */
  unknown_filter   = 7, /**< 不明なフィルタ名 */
  division_by_zero = 8, /**< 除数ゼロエラー */
  out_of_memory    = 9, /**< メモリ不足 */
  invalid_format   = 10, /**< 不正なフォーマット文字列 */
};

/** @brief error_code から対応するエラーメッセージを取得する */
inline std::string_view error_code_to_message(error_code ec) noexcept {
  switch (ec) {
  case error_code::none:
    return "No error";
  case error_code::no_read_input:
    return "No input provided";
  case error_code::unexpected_end:
    return "Unexpected end of template";
  case error_code::unknown_key:
    return "Unknown key or field name";
  case error_code::syntax_error:
    return "Template syntax error";
  case error_code::type_mismatch:
    return "Type mismatch";
  case error_code::invalid_utf8:
    return "Invalid UTF-8 sequence";
  case error_code::unknown_filter:
    return "Unknown filter name";
  case error_code::division_by_zero:
    return "Division by zero";
  case error_code::out_of_memory:
    return "Out of memory";
  case error_code::invalid_format:
    return "Invalid format string";
  default:
    return "Unknown error";
  }
}

/** @brief error_code をストリームに出力するためのオーバーロード */
#ifndef INJAMM_NO_BYTECODE_IO
inline std::ostream& operator<<(std::ostream& os, error_code ec) {
  return os << error_code_to_message(ec);
}
#endif

/** @brief ソースコード上の位置情報 */
struct source_location {
  std::size_t      line   = 1;   /**< 行番号（1始まり） */
  std::size_t      column = 1;   /**< 列番号（1始まり、バイト基準） */
  std::string_view line_content; /**< 該当行の文字列スニペット（改行を含まない） */
};

/** @brief テンプレート文字列とバイトオフセットから行・列番号および該当行スニペットを抽出する */
constexpr source_location getSourceLocation(std::string_view source, std::size_t position) noexcept {
  auto const  pos        = std::min(position, source.size());
  std::size_t line       = 1;
  std::size_t col        = 1;
  std::size_t line_start = 0;

  for (std::size_t i = 0; i < pos; ++i) {
    if (source[i] == '\n') {
      ++line;
      col        = 1;
      line_start = i + 1;
    } else {
      ++col;
    }
  }

  auto line_end = line_start;
  while (line_end < source.size() && source[line_end] != '\n' && source[line_end] != '\r') {
    ++line_end;
  }

  return source_location{.line = line, .column = col, .line_content = source.substr(line_start, line_end - line_start)};
}

/** @brief エラーコンテキスト
 *
 *  エラー発生位置とエラーコード、カスタムメッセージを保持する。
 */
struct error_ctx {
  std::size_t      position{};                  /**< エラー発生位置（バイトオフセット） */
  error_code       ec{error_code::none};        /**< エラーコード */
  std::string_view custom_error_message = {};   /**< カスタムエラーメッセージ */

  /** @brief エラーメッセージを生成する */
  [[nodiscard]] std::string message() const {
#if INJAMM_HAS_EXCEPTIONS
    try {
#endif
    if (!custom_error_message.empty()) {
      return std::string(custom_error_message);
    }
    return std::string(error_code_to_message(ec));
#if INJAMM_HAS_EXCEPTIONS
    } catch (...) {
      // ponytail: OOM時は空返却、expected化は見送り
      return {};
    }
#endif
  }

  /** @brief エラーが発生しているか判定する */
  [[nodiscard]] bool has_error() const noexcept { return ec != error_code::none; }

  /** @brief テンプレートエラーをコンパイラ風の診断メッセージにフォーマットする */
  [[nodiscard]] std::string format(std::string_view source, std::string_view filename = "") const;
};

/** @brief テンプレートエラーをコンパイラ風の診断メッセージにフォーマットする */
inline std::string formatError(std::string_view source, error_ctx const& err, std::string_view filename = "") {
#if INJAMM_HAS_EXCEPTIONS
  try {
#endif
  if (!err.has_error()) {
    return "No error";
  }

  auto const loc = getSourceLocation(source, err.position);
  auto const msg = err.message();

  std::string result;
  if (!filename.empty()) {
    result += filename;
    result += ':';
  }
  result += std::to_string(loc.line);
  result += ':';
  result += std::to_string(loc.column);
  result += ": error: ";
  result += msg;
  result += '\n';

  result += "  ";
  result += loc.line_content;
  result += '\n';

  result += "  ";
  for (std::size_t i = 1; i < loc.column; ++i) {
    if (i - 1 < loc.line_content.size() && loc.line_content[i - 1] == '\t') {
      result += '\t';
    } else {
      result += ' ';
    }
  }
  result += '^';
  result += '\n';

  return result;
#if INJAMM_HAS_EXCEPTIONS
  } catch (...) {
    // ponytail: OOM時は空返却、expected化は見送り
    return {};
  }
#endif
}

inline std::string error_ctx::format(std::string_view source, std::string_view filename) const {
  return formatError(source, *this, filename);
}

/** @brief レンダリングモードタグ: エスケープなし（デフォルト） */
struct stencil_tag {};

/** @brief レンダリングモードタグ: HTMLエスケープ有効 */
struct mustache_tag {};

inline constexpr stencil_tag  stencil_v{};
inline constexpr mustache_tag mustache_v{};

/** @brief 結果型エイリアス
 *
 *  テンプレートレンダリングの戻り値型。
 *  成功時は T、失敗時は error_ctx を保持する。
 *
 *  @tparam T 成功時の値の型
 */
template <class T>
using expected = std::expected<T, error_ctx>;

/** @brief NTTP コンパイル時文字列（ヌル終端を含む長さ N） */
template <std::size_t N>
struct fixed_string {
  char data[N]{}; /**< @brief 内部バッファ（ヌル終端文字列） */

  fixed_string() = default;

  /** @brief 文字列リテラルから構築する */
  consteval fixed_string(char const (&str)[N]) {
    for (std::size_t i = 0; i < N; ++i) {
      data[i] = str[i];
    }
  }

  /** @brief 文字列長を返す（ヌル終端除く） */
  [[nodiscard]] constexpr std::size_t size() const noexcept {
    std::size_t len = 0;
    while (len < N && data[len] != '\0')
      ++len;
    return len;
  }

#if INJAMM_HAS_FROZENCHARS
  /** @brief frozenchars::FrozenString から構築する（NTTP 変換用）
   *
   *  explicit にすることで、_fs リテラル（FrozenString）が render の
   *  fixed_string オーバーロードへ暗黙変換・推定されるのを防ぐ。
   *  FrozenString は auto NTTP オーバーロード側で直接扱われる。 */
  explicit constexpr fixed_string(frozenchars::FrozenString<N> const& fs) {
    for (std::size_t i = 0; i < N; ++i) {
      data[i] = fs.data()[i];
    }
  }
#endif
};

// ---- ランタイムフィールドアクセス concept（sqlite3 ext との共有） ----
namespace detail {

  /** @brief 出力先 sink の制約。std::string も満たす（テンプレート sink 方式の中核）
   *
   *  escape_hatch.hpp / bytecode_exec.hpp の両方から参照されるため、全ヘッダが
   *  必ず先にインクルードする types.hpp に置く（include 順に依存しない）。
   */
  template <class S>
  concept output_sink = requires(S s, std::string_view sv) {
    s.append(sv);
    s.append(sv.data(), sv.size());
  };

  template <class T>
  concept runtime_field_accessible = requires(T const& t, std::string_view key) {
    { t.find(key) } -> std::convertible_to<std::string_view>;
  };

  template <class T>
  concept forward_iterable = requires(T& t) {
    typename T::value_type;
    { t.begin() };
    { t.end() };
  };

  /** @brief 単一パス前方レンジ（再走査不可）のカスタマイズ点
   *
   *  @details forward_iterable のうち begin() を複数回呼ぶとカーソルが消費されて
   *  壊れる型（sqlite3_result 等）は
   *  `template <> inline constexpr bool is_single_pass_range_v<MyType> = true;`
   *  と特殊化する。bytecode_exec は事前走査（size 計測）やイテレータの再走査を
   *  避け、reverse / take_last / skip_last を type_mismatch エラーにする。
   */
  template <class T>
  inline constexpr bool is_single_pass_range_v = false;

  template <class T>
  concept single_pass_range = forward_iterable<T> && is_single_pass_range_v<std::remove_cvref_t<T>>;

  /** @brief pad / zerofill / left / right / center の最大幅（DoS 対策） */
  inline constexpr int max_string_pad_width = 100000;

  /** @brief round / precision フィルタの最大小数桁（pow10 飽和と巨大バッファ確保の防止） */
  inline constexpr int max_float_precision = 30;

  /** @brief char ポインタ型（const char*, char*）かどうかを判定する
   *
   *  std::string / std::string_view は除外。nullptr 安全な string_view 変換は
   *  to_sv() を使用する。
   */
  template <class T>
  concept char_pointer_v = std::is_pointer_v<std::remove_cvref_t<T>> && std::same_as<std::remove_cv_t<std::remove_pointer_t<std::remove_cvref_t<T>>>, char>;

  /** @brief std::string / std::string_view / char ポインタから安全に string_view を得る
   *
   *  nullptr ポインタは空 string_view に変換する。emit_value / truthy / section /
   *  comparison など、文字列系分岐で const char* にも対応するための統一入口。
   */
  template <class T>
    requires std::same_as<std::remove_cvref_t<T>, std::string> || std::same_as<std::remove_cvref_t<T>, std::string_view> || char_pointer_v<T>
  constexpr std::string_view to_sv(T const& t) noexcept {
    using D = std::remove_cvref_t<T>;
    if constexpr (char_pointer_v<D>) {
      return t ? std::string_view{t} : std::string_view{};
    } else if constexpr (std::same_as<D, std::string_view>) {
      return t;
    } else {
      return {t.data(), t.size()};  // std::string
    }
  }

}  // namespace detail

// クラステンプレートの推定ガイド。injamm::fixed_string("...") で N を推定可能にする。
template <std::size_t N>
fixed_string(char const (&str)[N]) -> fixed_string<N>;

#if INJAMM_HAS_FROZENCHARS
// FrozenString からの推定（minify_html 等のパイプ結果を fixed_string に構築する場合）。
template <std::size_t N>
fixed_string(frozenchars::FrozenString<N> const&) -> fixed_string<N>;
#endif

}  // namespace injamm
