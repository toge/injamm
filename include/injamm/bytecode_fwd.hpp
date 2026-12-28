#pragma once

#include <cstdint>
#include <expected>
#include <string>

namespace injamm {
struct error_ctx;
}
namespace injamm::detail {

/**
 * @note 新しい opcode は必ず halt の前に追加すること（halt が最大値である前提で
 *       バイトコード検証と codegen の網羅性チェックが行われる）。
 *       追加時は util/injamm_codegen.cpp の instruction_effects_for も更新すること
 *       （更新漏れはコンパイル時の static_assert で検出される）。
 */
enum class bc_opcode : std::uint8_t {
  emit_literal = 0,
  emit_var = 1,
  emit_var_raw = 2,
  emit_section = 3,
  emit_end = 4,
  emit_inverted = 5,
  emit_at_index = 6,
  emit_at_first = 7,
  emit_at_last = 8,
  emit_if = 9,
  emit_if_eq = 10,
  emit_if_ne = 11,
  emit_if_gt = 12,
  emit_if_gte = 13,
  emit_if_lt = 14,
  emit_if_lte = 15,
  emit_else = 16,
  emit_endif = 17,
  emit_at_section = 18,
  emit_at_inverted = 19,
  emit_litvar = 20,
  emit_litvar_raw = 21,
  emit_at_root = 22,
  emit_at_root_field = 23,
  emit_at_root_field_raw = 24,
  emit_at_key = 25,
  emit_this = 26,
  resolve_filtered = 27,
  /** @brief 汎用フィルタ命令（operand3 に string_filter / int_filter / float_filter 種別） */
  filter_string = 28,
  filter_int = 29,
  filter_float = 30,
  emit_filtered = 31,
  emit_filtered_raw = 32,
  emit_if_filtered = 33,
  emit_break = 34,
  emit_continue = 35,
  emit_at_index1 = 36,
  emit_at_size = 37,
  emit_var_size = 38,
  emit_if_or = 39,
  emit_if_and = 40,
  emit_if_not = 41,
  call_partial = 42,
  halt = 43
};

enum class string_filter : std::uint8_t {
  upper,
  lower,
  capitalize,
  title,
  trim,
  ltrim,
  rtrim,
  left,
  right,
  center,
  truncate,
  substr,
  replace,
  default_value,
  to_json,
  safe,
  indent,
  pad,
  pluralize,
  format,
  repeat,
  urlencode,
  /** コンパイラ最適化専用の結合フィルタ（ユーザー構文からは解析しない）: trim | left(n) */
  trim_left,
  /** コンパイラ最適化専用の結合フィルタ（ユーザー構文からは解析しない）: numify | precision(p) */
  numify_precision
};

enum class int_filter : std::uint8_t {
  abs,
  hex,
  oct,
  bin,
  neg,
  mod,
  numify,
  is_neg,
  eq,
  ne,
  gt,
  gte,
  lt,
  lte,
  zerofill,
  add,
  sub,
  mul,
  div
};

enum class float_filter : std::uint8_t {
  precision,
  round
};

enum class compare_operand_kind : std::uint8_t {
  none = 0,
  int_literal,          /**< 整数リテラル（int_filters[0] = {eq, 値}） */
  string_literal,       /**< 文字列リテラル（compare_rhs_text。空文字も有効） */
  variable,             /**< 未解決変数（実行時に 値 → root → 外側ループ束縛 の順で解決） */
  float_literal,        /**< 浮動小数リテラル（compare_rhs_float） */
  field,                /**< コンパイル時に現在値フィールドへ解決済み（field_index 使用。実行時に値 → root） */
  this_,                /**< this（現在要素）。ループ外では未解決（0 と比較しない） */
  loop_special,         /**< loop.* メタ（compare_rhs_text を classify_special_var で分類）。ループ外では未解決 */
  parent_loop_special,  /**< loop.parent.* メタ。親ループが無ければ未解決 */
  int64_literal,        /**< signed 64bit 整数リテラル（compare_rhs_text に十進表現。int 範囲外） */
  uint64_literal        /**< unsigned 64bit 整数リテラル（compare_rhs_text に十進表現。LLONG_MAX 超） */
};

/** @brief セクションフィルタオペコード種別 */
enum class section_filter_op_kind : std::uint8_t {
  reverse = 0,     /**< 反転反復 */
  take = 1,        /**< 先頭 n 個を残す */
  skip = 2,        /**< 先頭 n 個を捨てる */
  take_last = 3,   /**< 末尾 n 個を残す */
  skip_last = 4,   /**< 末尾 n 個を捨てる */
  stride = 5,      /**< 先頭 n 個を残し m 個飛ばすことを繰り返す */
  join = 7         /**< 要素間に separator (str_arg1) を挿入。arg1=separator 文字列ID */
};

/** @brief バイトコード形式のバージョン（v7-only）。
 *  writer は常にこの値を出力し、全 reader は一致しない入力を即座に拒否する。
 *  v1–v6 の .bc には互換読み込み・自動変換を提供しない（テンプレートから再生成する）。 */
inline constexpr std::uint32_t bytecode_version = 7;

struct bytecode;

template <class T>
std::expected<std::string, error_ctx> bc_execute(bytecode const& bc, T const& value, std::size_t size_hint = 0);

template <class T>
std::expected<void, error_ctx> bc_execute_into(bytecode const& bc, T const& value, std::string& out);

template <class T, class Sink>
std::expected<void, error_ctx> bc_execute_into_sink(bytecode const& bc, T const& value, Sink& sink);

} // namespace injamm::detail
