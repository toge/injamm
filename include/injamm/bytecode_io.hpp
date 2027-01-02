/**
 * @file bytecode_io.hpp
 * @brief バイトコードのバイナリ保存・読み込み
 *
 * @details コンパイル済みの bytecode をバイナリ形式でストリームに保存し、
 *          後で読み込んで再利用するための関数を提供する。
 *          フォーマット: マジック "IJBC" + バージョン 7（リトルエンディアン）。
 *          v7-only: writer は常に 7 を出力し、reader は 7 以外を即座に拒否する
 *          （v1–v6 の .bc には互換読み込みを提供しない。テンプレートから再生成すること）。
 *          field_index は保存せず、読み込み時に glaze リフレクションで再解決する。
 *          stream 版 load_bytecode は span 版へ委譲し、3 reader（stream/span/codegen CLI）
 *          が同一の検証規則（validate_bytecode_graph）を共有する。
 *
 *          INJAMM_NO_BYTECODE_IO が定義されている場合は istream/ostream API を
 *          除外し、span ベースの save_bytecode/load_bytecode のみを提供する。
 */

#pragma once

#include "config.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <bit>
#include <cstring>
#include <new>
#ifndef INJAMM_NO_BYTECODE_IO
#include <istream>
#include <ostream>
#endif
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "bytecode.hpp"
#include "compare_ops.hpp"
#include "glz_dispatch.hpp"

namespace injamm {

#ifndef INJAMM_NO_BYTECODE_IO
/** @brief バイトコードをバイナリ形式でストリームに保存する */
[[nodiscard]] error_code save_bytecode(detail::bytecode const& bc, std::ostream& os);

/**
 * @brief バイナリ形式からバイトコードを読み込む
 *
 * @tparam T コンテキスト型（field_index 再解決に使用）
 * @param is 入力ストリーム
 * @return expected<detail::bytecode> 読み込まれたバイトコード、またはエラー
 */
template <class T>
[[nodiscard]] expected<detail::bytecode> load_bytecode(std::istream& is);
#endif // !INJAMM_NO_BYTECODE_IO

namespace detail {

using literal_lookup_map = std::unordered_map<std::string_view, std::uint64_t>;

constexpr std::size_t literal_lookup_hash_threshold = 16;

inline literal_lookup_map build_literal_lookup_map(std::vector<std::string> const& literals) {
  literal_lookup_map map;
  map.reserve(literals.size());
  for (std::size_t i = 0; i < literals.size(); ++i) {
    map.try_emplace(std::string_view{literals[i]}, static_cast<std::uint64_t>(i));
  }
  return map;
}

inline std::uint64_t lookup_literal_index(std::vector<std::string> const& literals,
                                          literal_lookup_map const* map,
                                          std::string_view value) {
  if (map != nullptr) {
    auto const it = map->find(value);
    return it != map->end() ? it->second : UINT64_MAX;
  }
  auto const it = std::find_if(literals.begin(), literals.end(),
                               [&](std::string const& s) { return s == value; });
  return it != literals.end() ? static_cast<std::uint64_t>(std::distance(literals.begin(), it)) : UINT64_MAX;
}

inline bool needs_literal_lookup(bytecode const& bc) noexcept {
  return bc.literals.size() >= literal_lookup_hash_threshold &&
         std::any_of(bc.var_refs.begin(), bc.var_refs.end(),
                     [](bc_var_ref const& ref) { return ref.section_op_count > 0 || !ref.filters.empty(); });
}

#ifndef INJAMM_NO_BYTECODE_IO
// ---- ストリームベース書き込みヘルパ ----

/** @brief 1バイト書き込み */
inline void write_u8(std::ostream& os, std::uint8_t v) { os.put(static_cast<char>(v)); }

/** @brief 32ビット符号なし整数をリトルエンディアンで書き込み */
inline void write_u32_le(std::ostream& os, std::uint32_t v) {
  char tmp[4] = {static_cast<char>(v & 0xFF), static_cast<char>((v >> 8) & 0xFF),
                 static_cast<char>((v >> 16) & 0xFF), static_cast<char>((v >> 24) & 0xFF)};
  os.write(tmp, 4);
}

/** @brief 64ビット符号なし整数をリトルエンディアンで書き込み */
inline void write_u64_le(std::ostream& os, std::uint64_t v) {
  char tmp[8];
  for (int i = 0; i < 8; ++i) {
    tmp[i] = static_cast<char>(v & 0xFF);
    v >>= 8;
  }
  os.write(tmp, 8);
}

/** @brief 32ビット符号あり整数をリトルエンディアンで書き込み */
inline void write_i32_le(std::ostream& os, std::int32_t v) {
  write_u32_le(os, static_cast<std::uint32_t>(v));
}

/** @brief 文字列を長さ前置で書き込み（サイズ(64bit) + 実データ） */
inline void write_string(std::ostream& os, std::string_view s) {
  write_u64_le(os, s.size());
  os.write(s.data(), static_cast<std::streamsize>(s.size()));
}

// ---- 構造体シリアライザ ----

/** @brief int_filter_entry を書き込み（フィルタ種別 + 引数） */
inline void write_int_filter_entry(std::ostream& os, int_filter_entry const& e) {
  write_u8(os, static_cast<std::uint8_t>(e.filter));
  write_i32_le(os, e.arg);
}

/** @brief float_filter_entry を書き込み（フィルタ種別 + 引数） */
inline void write_float_filter_entry(std::ostream& os, float_filter_entry const& e) {
  write_u8(os, static_cast<std::uint8_t>(e.filter));
  write_i32_le(os, e.arg);
}

/** @brief string_filter_entry を書き込み（文字列引数はリテラルインデックスに変換） */
inline void write_string_filter_entry(std::ostream& os, std::vector<std::string> const& literals,
                                       string_filter_entry const& e,
                                       literal_lookup_map const* map = nullptr) {
  write_u8(os, static_cast<std::uint8_t>(e.filter));
  write_i32_le(os, e.arg1);
  write_i32_le(os, e.arg2);
  // str_arg1: リテラルインデックスとして保存（見つからない場合は UINT64_MAX）
  write_u64_le(os, lookup_literal_index(literals, map, e.str_arg1));
  // str_arg2: 同上
  write_u64_le(os, lookup_literal_index(literals, map, e.str_arg2));
}

/** @brief bc_var_ref を書き込み（キー・フィルタ・比較情報など全フィールド） */
inline void write_var_ref(std::ostream& os, std::vector<std::string> const& literals,
                           bc_var_ref const& ref,
                           literal_lookup_map const* map = nullptr) {
  write_string(os, ref.key);
  write_u8(os, ref.has_dot ? 1 : 0);
  write_u8(os, ref.is_loop_parent ? 1 : 0);
  write_u8(os, static_cast<std::uint8_t>(ref.compare_rhs_kind));
  write_string(os, ref.compare_rhs_text);
  write_u8(os, ref.compare_rhs_has_dot ? 1 : 0);
  write_u8(os, ref.compare_rhs_root ? 1 : 0);
  // float_literal 用の浮動小数 RHS（ビット列で正確に保存）
  write_u64_le(os, std::bit_cast<std::uint64_t>(ref.compare_rhs_float));
  write_u8(os, ref.filter_flags);
  write_u8(os, ref.is_size_ref ? 1 : 0);
  write_u8(os, ref.binding_first ? 1 : 0);
  write_u8(os, ref.is_explicit_root ? 1 : 0);
  write_u8(os, ref.section_op_count);
  for (std::uint8_t i = 0; i < ref.section_op_count; ++i) {
    write_u8(os, static_cast<std::uint8_t>(ref.section_ops[i].kind));
    write_u32_le(os, static_cast<std::uint32_t>(ref.section_ops[i].arg));
    write_u32_le(os, static_cast<std::uint32_t>(ref.section_ops[i].arg2));
    // str_arg1: リテラルインデックスとして保存（v5 で追加、join の separator 用）
    write_u64_le(os, lookup_literal_index(literals, map, ref.section_ops[i].str_arg1));
  }

  write_u64_le(os, ref.filters.size());
  for (auto const& f : ref.filters) write_string_filter_entry(os, literals, f, map);

  write_u64_le(os, ref.int_filters.size());
  for (auto const& f : ref.int_filters) write_int_filter_entry(os, f);

  write_u64_le(os, ref.float_filters.size());
  for (auto const& f : ref.float_filters) write_float_filter_entry(os, f);

  // フィルタ適用順（テンプレート記述順。混在チェーンの順序保持用）
  write_u64_le(os, ref.filter_order.size());
  for (auto tag : ref.filter_order) write_u8(os, tag);

  /** v6: ルート型フォールバックフラグ（root_fb_*） */
  write_u8(os, ref.root_fallback);
}

/** @brief bc_instruction を書き込み（opcode + 3 オペランド） */
inline void write_instruction(std::ostream& os, bc_instruction const& inst) {
  write_u8(os, static_cast<std::uint8_t>(inst.op));
  write_u32_le(os, inst.operand);
  write_u32_le(os, inst.operand2);
  write_u32_le(os, inst.operand3);
}

// 前方宣言（再帰的な partial 対応）
void write_bytecode(std::ostream& os, bytecode const& bc);
void write_partial_entry(std::ostream& os, partial_entry const& pe);

/** @brief partial_entry を書き込み（名前・local フラグ + 内部バイトコードを再帰的に書き込み） */
inline void write_partial_entry(std::ostream& os, partial_entry const& pe) {
  write_string(os, pe.name);
  write_u8(os, pe.local ? 1 : 0);
  /** 未コンパイル（自己参照プレースホルダ）と空本体を区別する */
  write_u8(os, pe.bc ? 1 : 0);
  if (pe.bc) write_bytecode(os, *pe.bc);
}

/** @brief bytecode 全体を書き込み（シンプルフラグ・命令列・リテラル・変数参照・partial） */
inline void write_bytecode(std::ostream& os, bytecode const& bc) {
  write_u8(os, bc.is_simple ? 1 : 0);
  write_u64_le(os, bc.literal_total_size);

  write_u64_le(os, bc.instructions.size());
  for (auto const& inst : bc.instructions) write_instruction(os, inst);

  write_u64_le(os, bc.literals.size());
  for (auto const& lit : bc.literals) write_string(os, lit);

  write_u64_le(os, bc.var_refs.size());
  literal_lookup_map        literal_map;
  literal_lookup_map const* map = nullptr;
  if (needs_literal_lookup(bc)) {
    literal_map = build_literal_lookup_map(bc.literals);
    map         = &literal_map;
  }
  for (auto const& ref : bc.var_refs) write_var_ref(os, bc.literals, ref, map);

  write_u64_le(os, bc.partial_entries.size());
  for (auto const& pe : bc.partial_entries) write_partial_entry(os, pe);
}

// ---- 読み込みは span_cursor 経由で単一実装（stream 版 load_bytecode は span 版へ委譲する） ----
#endif // !INJAMM_NO_BYTECODE_IO

/** @brief リテラルインデックスを復元する。UINT64_MAX は「文字列なし」の正規値、
 *  それ以外で範囲外なら改竄としてエラーにする（@return false で検出） */
inline bool resolve_literal_index(std::uint64_t idx, std::vector<std::string> const& literals,
                                  std::string const*& out) noexcept {
  if (idx == UINT64_MAX) {
    out = nullptr;
    return true;
  }
  if (idx < literals.size()) {
    out = &literals[static_cast<std::size_t>(idx)];
    return true;
  }
  return false;
}

/** @brief オペコードが有効な範囲か確認 */
inline bool is_valid_opcode(bc_opcode op) noexcept {
  auto const value = static_cast<std::underlying_type_t<bc_opcode>>(op);
  auto const min = static_cast<std::underlying_type_t<bc_opcode>>(bc_opcode::emit_literal);
  auto const max = static_cast<std::underlying_type_t<bc_opcode>>(bc_opcode::halt);
  return value >= min && value <= max;
}

/** @brief string_filter が有効範囲か確認 */
inline bool is_valid_string_filter(string_filter f) noexcept {
  auto const value = static_cast<std::underlying_type_t<string_filter>>(f);
  auto const min = static_cast<std::underlying_type_t<string_filter>>(string_filter::upper);
  auto const max = static_cast<std::underlying_type_t<string_filter>>(string_filter::numify_precision);
  return value >= min && value <= max;
}

/** @brief int_filter が有効範囲か確認 */
inline bool is_valid_int_filter(int_filter f) noexcept {
  auto const value = static_cast<std::underlying_type_t<int_filter>>(f);
  auto const min = static_cast<std::underlying_type_t<int_filter>>(int_filter::abs);
  auto const max = static_cast<std::underlying_type_t<int_filter>>(int_filter::div);
  return value >= min && value <= max;
}

/** @brief float_filter が有効範囲か確認 */
inline bool is_valid_float_filter(float_filter f) noexcept {
  auto const value = static_cast<std::underlying_type_t<float_filter>>(f);
  auto const min = static_cast<std::underlying_type_t<float_filter>>(float_filter::precision);
  auto const max = static_cast<std::underlying_type_t<float_filter>>(float_filter::round);
  return value >= min && value <= max;
}

/** @brief compare_operand_kind が有効範囲か確認 */
inline bool is_valid_compare_operand_kind(compare_operand_kind k) noexcept {
  auto const value = static_cast<std::underlying_type_t<compare_operand_kind>>(k);
  auto const min = static_cast<std::underlying_type_t<compare_operand_kind>>(compare_operand_kind::none);
  auto const max = static_cast<std::underlying_type_t<compare_operand_kind>>(compare_operand_kind::uint64_literal);
  return value >= min && value <= max;
}

/** @brief C++ 予約語（キーワード）か判定する（コード生成時のトークン注入・不正メンバー名防止） */
inline constexpr bool is_cpp_keyword(std::string_view s) noexcept {
  constexpr std::string_view keywords[] = {
      "alignas", "alignof", "and", "and_eq", "asm", "auto", "bitand", "bitor", "bool", "break",
      "case", "catch", "char", "char8_t", "char16_t", "char32_t", "class", "compl", "concept",
      "const", "consteval", "constexpr", "constinit", "const_cast", "continue", "co_await",
      "co_return", "co_yield", "decltype", "default", "delete", "do", "double", "dynamic_cast",
      "else", "enum", "explicit", "export", "extern", "false", "float", "for", "friend", "goto",
      "if", "inline", "int", "long", "mutable", "namespace", "new", "noexcept", "not", "not_eq",
      "nullptr", "operator", "or", "or_eq", "private", "protected", "public", "register",
      "reinterpret_cast", "requires", "return", "short", "signed", "sizeof", "static",
      "static_assert", "static_cast", "struct", "switch", "template", "this", "thread_local",
      "throw", "true", "try", "typedef", "typeid", "typename", "union", "unsigned", "using",
      "virtual", "void", "volatile", "wchar_t", "while", "xor", "xor_eq"};
  for (auto kw : keywords) {
    if (s == kw) return true;
  }
  return false;
}

/** @brief ASCII C++ 識別子（[A-Za-z_][A-Za-z0-9_]* かつ非予約語）か検証する */
inline constexpr bool is_valid_cpp_ident(std::string_view s, bool reject_keywords = true) noexcept {
  if (s.empty()) return false;
  auto const is_alpha = [](char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
  };
  auto const is_alnum = [&](char c) noexcept {
    return is_alpha(c) || (c >= '0' && c <= '9');
  };
  if (!is_alpha(s[0])) return false;
  for (std::size_t i = 1; i < s.size(); ++i) {
    if (!is_alnum(s[i])) return false;
  }
  if (reject_keywords && is_cpp_keyword(s)) return false;
  return true;
}

/** @brief 純粋な C++ ドット区切りメンバーパス（ident(.ident)*）か検証する（AOT 式展開の安全要件）
 *  @param allow_this 単独の "this" を許可するか */
inline constexpr bool is_valid_cpp_dotted_path(std::string_view s, bool allow_this = true) noexcept {
  if (s.empty()) return false;
  if (allow_this && s == "this") return true;
  std::size_t pos = 0;
  while (pos <= s.size()) {
    auto const dot = s.find('.', pos);
    auto const seg = (dot == std::string_view::npos) ? s.substr(pos) : s.substr(pos, dot - pos);
    if (!is_valid_cpp_ident(seg, /*reject_keywords=*/true)) return false;
    if (dot == std::string_view::npos) break;
    pos = dot + 1;
    if (pos == s.size()) return false; // 末尾ドットを拒否
  }
  return true;
}

/** @brief VM 変数参照パスとして有効か検証する（ident(.(ident|[0-9]+))* および任意のレガシー @ident）
 *  @details VM は配列添字（guests.0 / members.1.name）とレガシー @var（@index 等）を
 *           正当なキーとして扱うが、任意の記号・空白・制御文字・空セグメント・連続ドットは拒否する。 */
inline constexpr bool is_valid_vm_ref_path(std::string_view s, bool allow_at = true, bool allow_this = true) noexcept {
  if (s.empty()) return false;
  if (allow_this && s == "this") return true;
  if (allow_at && s[0] == '@') {
    return is_valid_cpp_ident(s.substr(1), /*reject_keywords=*/false);
  }
  auto const is_digits = [](std::string_view seg) noexcept {
    if (seg.empty()) return false;
    for (char c : seg) {
      if (c < '0' || c > '9') return false;
    }
    return true;
  };
  std::size_t pos = 0;
  bool        first = true;
  while (pos <= s.size()) {
    auto const dot = s.find('.', pos);
    auto const seg = (dot == std::string_view::npos) ? s.substr(pos) : s.substr(pos, dot - pos);
    if (first) {
      if (!is_valid_cpp_ident(seg, /*reject_keywords=*/true)) return false;
      first = false;
    } else {
      if (!is_valid_cpp_ident(seg, /*reject_keywords=*/true) && !is_digits(seg)) return false;
    }
    if (dot == std::string_view::npos) break;
    pos = dot + 1;
    if (pos == s.size()) return false; // 末尾ドットを拒否
  }
  return true;
}

/** @brief 10進符号付き64bit整数リテラル文字列か検証する（先頭任意 '-' + 数字列のみ、先頭ゼロ禁止） */
inline constexpr bool is_valid_int64_literal_text(std::string_view s) noexcept {
  if (s.empty()) return false;
  std::size_t i = (s[0] == '-') ? 1u : 0u;
  if (i >= s.size()) return false;
  /** AOT がそのまま C++ 整数リテラルとして出力するため、先頭ゼロ（八進扱い）を拒否する */
  if (s[i] == '0' && s.size() - i > 1) return false;
  for (std::size_t j = i; j < s.size(); ++j) {
    if (s[j] < '0' || s[j] > '9') return false;
  }
  long long v = 0;
  return parse_int_strict(s, v);
}

/** @brief 10進符号なし64bit整数リテラル文字列か検証する（数字列のみ、先頭ゼロ禁止） */
inline constexpr bool is_valid_u64_literal_text(std::string_view s) noexcept {
  if (s.empty()) return false;
  if (s[0] == '0' && s.size() > 1) return false;
  for (char c : s) {
    if (c < '0' || c > '9') return false;
  }
  unsigned long long v = 0;
  return parse_u64_strict(s, v);
}

/** @brief section_filter_op_kind が有効 range か確認（6 は未使用のため除外） */
inline bool is_valid_section_filter_op_kind(section_filter_op_kind k) noexcept {
  switch (k) {
    case section_filter_op_kind::reverse:
    case section_filter_op_kind::take:
    case section_filter_op_kind::skip:
    case section_filter_op_kind::take_last:
    case section_filter_op_kind::skip_last:
    case section_filter_op_kind::stride:
    case section_filter_op_kind::join:
      return true;
    default:
      return false;
  }
}

// ---- field_index 再解決（T に依存） ----

/** @brief glaze リフレクションでキーに対応するフィールドインデックスを解決 */
template <class T>
std::uint32_t resolve_field_idx(std::string_view key) {
  return compile_ctx_resolve_field<T>(key);
}

/** @brief 読み込んだ bc_var_ref の field_index を T のリフレクションで再解決 */
template <class T>
void re_resolve_var_ref(bc_var_ref& ref) {
  if (ref.key.empty()) return;

  /** special 分類はシリアライズされないため読み込み時に再計算する。
   *  明示 root.X はルート構造体の実フィールドであり、loop.* / this メタとして分類しない。 */
  ref.special = ref.is_explicit_root ? special_var_kind::none : classify_special_var(ref.key);

  if (ref.has_dot) {
    // ドット付きパス: 先頭セグメントのみ解決
    auto dot = ref.key.find('.');
    auto first = std::string_view{ref.key}.substr(0, dot);
    ref.field_index = resolve_field_idx<T>(first);
  } else if (!ref.is_loop_parent) {
    ref.field_index = resolve_field_idx<T>(ref.key);
  }

  /** シリアライズされない比較 RHS の実行時キャッシュを再構築する（冪等） */
  auto const rhs_text = std::string_view{ref.compare_rhs_text};
  ref.compare_rhs_int64    = 0;
  ref.compare_rhs_special  = special_var_kind::none;
  ref.compare_rhs_is_size  = false;
  ref.compare_rhs_path_hint_len = 0;
  if (ref.compare_rhs_kind == compare_operand_kind::int64_literal) {
    long long v = 0;
    (void)parse_int_strict(rhs_text, v);
    ref.compare_rhs_int64 = v;
  } else if (ref.compare_rhs_kind == compare_operand_kind::uint64_literal) {
    unsigned long long v = 0;
    (void)parse_u64_strict(rhs_text, v);
    ref.compare_rhs_uint64 = v;
  } else if (ref.compare_rhs_kind == compare_operand_kind::loop_special ||
             ref.compare_rhs_kind == compare_operand_kind::parent_loop_special) {
    ref.compare_rhs_special = classify_special_var(rhs_text);
  }

  // 比較演算子の右辺が変数 / 解決済みフィールドの場合も同様に解決
  if ((ref.compare_rhs_kind == compare_operand_kind::variable ||
       ref.compare_rhs_kind == compare_operand_kind::field) && !rhs_text.empty()) {
    if (rhs_text.size() > 5 && rhs_text.ends_with(".size") && classify_special_var(rhs_text) == special_var_kind::none) {
      ref.compare_rhs_is_size = true;
    }
    if (ref.compare_rhs_has_dot) {
      std::array<std::uint32_t, 4> out{};
      auto const                   count = compile_ctx_resolve_path_fixed<T>(rhs_text, out.data(), out.size(), 0);
      ref.compare_rhs_field_index = (count != 0 ? out[0] : UINT32_MAX);
      if (count != 0 && out[0] != UINT32_MAX) {
        auto n = std::min<std::size_t>(count, ref.compare_rhs_path_indices.size());
        for (std::size_t i = 0; i < n; ++i) ref.compare_rhs_path_indices[i] = out[i];
        ref.compare_rhs_path_hint_len = static_cast<std::uint8_t>(n);
      }
    } else {
      ref.compare_rhs_field_index = resolve_field_idx<T>(rhs_text);
    }
  }
}

// ---- span ベース書き込みヘルパ (vector<uint8_t>&、ストリーム不要) ----

inline void write_u8(std::vector<std::uint8_t>& buf, std::uint8_t v) { buf.push_back(v); }

inline void write_u32_le(std::vector<std::uint8_t>& buf, std::uint32_t v) {
  std::uint8_t tmp[4] = {static_cast<std::uint8_t>(v & 0xFF), static_cast<std::uint8_t>((v >> 8) & 0xFF),
                         static_cast<std::uint8_t>((v >> 16) & 0xFF), static_cast<std::uint8_t>((v >> 24) & 0xFF)};
  buf.insert(buf.end(), tmp, tmp + 4);
}

inline void write_u64_le(std::vector<std::uint8_t>& buf, std::uint64_t v) {
  std::uint8_t tmp[8];
  for (int i = 0; i < 8; ++i) {
    tmp[i] = static_cast<std::uint8_t>(v & 0xFF);
    v >>= 8;
  }
  buf.insert(buf.end(), tmp, tmp + 8);
}

inline void write_i32_le(std::vector<std::uint8_t>& buf, std::int32_t v) {
  write_u32_le(buf, static_cast<std::uint32_t>(v));
}

inline void write_string(std::vector<std::uint8_t>& buf, std::string_view s) {
  write_u64_le(buf, s.size());
  buf.insert(buf.end(), reinterpret_cast<std::uint8_t const*>(s.data()),
             reinterpret_cast<std::uint8_t const*>(s.data()) + s.size());
}

inline void write_int_filter_entry(std::vector<std::uint8_t>& buf, int_filter_entry const& e) {
  write_u8(buf, static_cast<std::uint8_t>(e.filter));
  write_i32_le(buf, e.arg);
}

inline void write_float_filter_entry(std::vector<std::uint8_t>& buf, float_filter_entry const& e) {
  write_u8(buf, static_cast<std::uint8_t>(e.filter));
  write_i32_le(buf, e.arg);
}

inline void write_string_filter_entry(std::vector<std::uint8_t>& buf, std::vector<std::string> const& literals,
                                      string_filter_entry const& e,
                                      literal_lookup_map const* map = nullptr) {
  write_u8(buf, static_cast<std::uint8_t>(e.filter));
  write_i32_le(buf, e.arg1);
  write_i32_le(buf, e.arg2);
  write_u64_le(buf, lookup_literal_index(literals, map, e.str_arg1));
  write_u64_le(buf, lookup_literal_index(literals, map, e.str_arg2));
}

inline void write_var_ref(std::vector<std::uint8_t>& buf, std::vector<std::string> const& literals,
                          bc_var_ref const& ref,
                          literal_lookup_map const* map = nullptr) {
  write_string(buf, ref.key);
  write_u8(buf, ref.has_dot ? 1 : 0);
  write_u8(buf, ref.is_loop_parent ? 1 : 0);
  write_u8(buf, static_cast<std::uint8_t>(ref.compare_rhs_kind));
  write_string(buf, ref.compare_rhs_text);
  write_u8(buf, ref.compare_rhs_has_dot ? 1 : 0);
  write_u8(buf, ref.compare_rhs_root ? 1 : 0);
  // float_literal 用の浮動小数 RHS（ビット列で正確に保存）
  write_u64_le(buf, std::bit_cast<std::uint64_t>(ref.compare_rhs_float));
  write_u8(buf, ref.filter_flags);
  write_u8(buf, ref.is_size_ref ? 1 : 0);
  write_u8(buf, ref.binding_first ? 1 : 0);
  write_u8(buf, ref.is_explicit_root ? 1 : 0);
  write_u8(buf, ref.section_op_count);
  for (std::uint8_t i = 0; i < ref.section_op_count; ++i) {
    write_u8(buf, static_cast<std::uint8_t>(ref.section_ops[i].kind));
    write_u32_le(buf, static_cast<std::uint32_t>(ref.section_ops[i].arg));
    write_u32_le(buf, static_cast<std::uint32_t>(ref.section_ops[i].arg2));
    write_u64_le(buf, lookup_literal_index(literals, map, ref.section_ops[i].str_arg1));
  }
  write_u64_le(buf, ref.filters.size());
  for (auto const& f : ref.filters) write_string_filter_entry(buf, literals, f, map);
  write_u64_le(buf, ref.int_filters.size());
  for (auto const& f : ref.int_filters) write_int_filter_entry(buf, f);
  write_u64_le(buf, ref.float_filters.size());
  for (auto const& f : ref.float_filters) write_float_filter_entry(buf, f);
  write_u64_le(buf, ref.filter_order.size());
  for (auto tag : ref.filter_order) write_u8(buf, tag);
  write_u8(buf, ref.root_fallback);
}

inline void write_instruction(std::vector<std::uint8_t>& buf, bc_instruction const& inst) {
  write_u8(buf, static_cast<std::uint8_t>(inst.op));
  write_u32_le(buf, inst.operand);
  write_u32_le(buf, inst.operand2);
  write_u32_le(buf, inst.operand3);
}

// 前方宣言（再帰的な partial 対応）
void write_bytecode(std::vector<std::uint8_t>& buf, bytecode const& bc);
void write_partial_entry(std::vector<std::uint8_t>& buf, partial_entry const& pe);

inline void write_partial_entry(std::vector<std::uint8_t>& buf, partial_entry const& pe) {
  write_string(buf, pe.name);
  write_u8(buf, pe.local ? 1 : 0);
  /** 未コンパイル（自己参照プレースホルダ）と空本体を区別する */
  write_u8(buf, pe.bc ? 1 : 0);
  if (pe.bc) write_bytecode(buf, *pe.bc);
}

inline std::size_t bytecode_serialized_size(bytecode const& bc) {
  std::size_t n = 1 + 8;  // is_simple + literal_total_size
  n += 8 + bc.instructions.size() * 13;
  n += 8;
  for (auto const& lit : bc.literals) n += 8 + lit.size();
  n += 8;
  for (auto const& ref : bc.var_refs) {
    n += 8 + ref.key.size() + 3;  // key + has_dot + is_loop_parent + compare_rhs_kind
    n += 8 + ref.compare_rhs_text.size() + 2 + 8;  // compare_rhs_text + has_dot/root + float
    n += 5;  // filter_flags + is_size_ref + binding_first + is_explicit_root + section_op_count
    n += static_cast<std::size_t>(ref.section_op_count) * 17;
    n += 8 + ref.filters.size() * 25;
    n += 8 + ref.int_filters.size() * 5;
    n += 8 + ref.float_filters.size() * 5;
    n += 8 + ref.filter_order.size();
    n += 1;  // root_fallback
  }
  n += 8;
  for (auto const& pe : bc.partial_entries) {
    n += 8 + pe.name.size() + 2;
    if (pe.bc) n += bytecode_serialized_size(*pe.bc);
  }
  return n;
}

inline void write_bytecode(std::vector<std::uint8_t>& buf, bytecode const& bc) {
  write_u8(buf, bc.is_simple ? 1 : 0);
  write_u64_le(buf, bc.literal_total_size);
  write_u64_le(buf, bc.instructions.size());
  for (auto const& inst : bc.instructions) write_instruction(buf, inst);
  write_u64_le(buf, bc.literals.size());
  for (auto const& lit : bc.literals) write_string(buf, lit);
  write_u64_le(buf, bc.var_refs.size());
  literal_lookup_map        literal_map;
  literal_lookup_map const* map = nullptr;
  if (needs_literal_lookup(bc)) {
    literal_map = build_literal_lookup_map(bc.literals);
    map         = &literal_map;
  }
  for (auto const& ref : bc.var_refs) write_var_ref(buf, bc.literals, ref, map);
  write_u64_le(buf, bc.partial_entries.size());
  for (auto const& pe : bc.partial_entries) write_partial_entry(buf, pe);
}

// ---- span ベース読み込みヘルパ (cursor、ストリーム不要) ----

/** @brief span ベース読み込み状態（カーソル + エラー） */
struct span_cursor {
  std::span<std::uint8_t const> data;
  std::size_t pos = 0;
  bool ok = true;
  error_code ec = error_code::none;
};

/** @brief vector::reserve を例外安全に試行（span_cursor 版） */
template <class Vec>
inline bool try_reserve(Vec& v, std::size_t n, span_cursor& cur) noexcept {
#if INJAMM_HAS_EXCEPTIONS
  try {
    v.reserve(n);
    return true;
  } catch (...) {
    cur.ok = false;
    cur.ec = error_code::out_of_memory;
    return false;
  }
#else
  if (n > v.max_size()) { cur.ok = false; cur.ec = error_code::out_of_memory; return false; }
  v.reserve(n);
  return true;
#endif
}

/** @brief string::append を例外安全に試行 */
inline bool try_append(std::string& s, std::string_view sv, error_ctx* err) noexcept {
#if INJAMM_HAS_EXCEPTIONS
  try {
    s.append(sv);
    return true;
  } catch (...) {
    if (err != nullptr) {
      err->ec = error_code::out_of_memory;
    }
    return false;
  }
#else
  if (sv.size() > s.max_size() - s.size()) {
    if (err != nullptr) {
      err->ec = error_code::out_of_memory;
    }
    return false;
  }
  s.append(sv);
  return true;
#endif
}

/** @brief vector::push_back を例外安全に試行 */
template <class Vec, class Val>
inline bool try_push_back(Vec& v, Val const& val, error_ctx* err) noexcept {
#if INJAMM_HAS_EXCEPTIONS
  try {
    v.push_back(val);
    return true;
  } catch (...) {
    if (err != nullptr) {
      err->ec = error_code::out_of_memory;
    }
    return false;
  }
#else
  if (v.size() >= v.max_size()) {
    if (err != nullptr) {
      err->ec = error_code::out_of_memory;
    }
    return false;
  }
  v.push_back(val);
  return true;
#endif
}

inline std::uint8_t read_u8(span_cursor& cur) noexcept {
  if (!cur.ok) return 0;
  if (cur.pos >= cur.data.size()) { cur.ok = false; cur.ec = error_code::no_read_input; return 0; }
  return cur.data[cur.pos++];
}

/** @brief 厳格な bool バイト読み込み（0 / 1 以外は改変として拒否） */
inline bool read_bool(span_cursor& cur) noexcept {
  auto const v = read_u8(cur);
  if (cur.ok && v > 1) { cur.ok = false; cur.ec = error_code::syntax_error; return false; }
  return v != 0;
}

template <class U>
inline U read_le_uint(span_cursor& cur) noexcept {
  static_assert(std::is_unsigned_v<U> && (sizeof(U) == 4 || sizeof(U) == 8));
  if (!cur.ok) return 0;
  if (cur.pos > cur.data.size() || cur.data.size() - cur.pos < sizeof(U)) {
    cur.ok = false;
    cur.ec = error_code::no_read_input;
    return 0;
  }
  U v{};
  std::memcpy(&v, cur.data.data() + cur.pos, sizeof(U));
  if constexpr (std::endian::native == std::endian::big) {
    v = std::byteswap(v);
  }
  cur.pos += sizeof(U);
  return v;
}

inline std::uint32_t read_u32_le(span_cursor& cur) noexcept {
  return read_le_uint<std::uint32_t>(cur);
}

inline std::uint64_t read_u64_le(span_cursor& cur) noexcept {
  return read_le_uint<std::uint64_t>(cur);
}

inline std::int32_t read_i32_le(span_cursor& cur) noexcept {
  return static_cast<std::int32_t>(read_u32_le(cur));
}

inline std::string read_string(span_cursor& cur) {
  auto len = read_u64_le(cur);
  if (!cur.ok) return {};
  constexpr std::uint64_t max_string_len = 16 * 1024 * 1024;
  if (len > max_string_len) { cur.ok = false; cur.ec = error_code::syntax_error; return {}; }
  if (cur.pos + static_cast<std::size_t>(len) > cur.data.size()) { cur.ok = false; cur.ec = error_code::no_read_input; return {}; }
  std::string s(reinterpret_cast<char const*>(cur.data.data() + cur.pos), static_cast<std::size_t>(len));
  cur.pos += static_cast<std::size_t>(len);
  return s;
}

inline bc_instruction read_instruction(span_cursor& cur) noexcept {
  bc_instruction inst;
  inst.op = static_cast<bc_opcode>(read_u8(cur));
  if (cur.ok && !is_valid_opcode(inst.op)) { cur.ok = false; cur.ec = error_code::syntax_error; }
  inst.operand  = read_u32_le(cur);
  inst.operand2 = read_u32_le(cur);
  inst.operand3 = read_u32_le(cur);
  return inst;
}

inline string_filter_entry read_string_filter_entry(span_cursor& cur, std::vector<std::string> const& literals) noexcept {
  string_filter_entry e;
  e.filter = static_cast<string_filter>(read_u8(cur));
  if (cur.ok && !is_valid_string_filter(e.filter)) { cur.ok = false; cur.ec = error_code::syntax_error; return e; }
  e.arg1 = read_i32_le(cur);
  e.arg2 = read_i32_le(cur);
  auto idx1 = read_u64_le(cur);
  auto idx2 = read_u64_le(cur);
  std::string const* s1 = nullptr;
  std::string const* s2 = nullptr;
  if (cur.ok && (!resolve_literal_index(idx1, literals, s1) || !resolve_literal_index(idx2, literals, s2))) {
    cur.ok = false;
    cur.ec = error_code::syntax_error;
    return e;
  }
  if (s1) {
    e.str_arg1     = *s1;
    e.str_arg1_idx = (idx1 <= UINT32_MAX) ? static_cast<std::uint32_t>(idx1) : UINT32_MAX;
  }
  if (s2) {
    e.str_arg2     = *s2;
    e.str_arg2_idx = (idx2 <= UINT32_MAX) ? static_cast<std::uint32_t>(idx2) : UINT32_MAX;
  }
  return e;
}

inline int_filter_entry read_int_filter_entry(span_cursor& cur) noexcept {
  int_filter_entry e;
  e.filter = static_cast<int_filter>(read_u8(cur));
  if (cur.ok && !is_valid_int_filter(e.filter)) { cur.ok = false; cur.ec = error_code::syntax_error; return e; }
  e.arg = read_i32_le(cur);
  return e;
}

inline float_filter_entry read_float_filter_entry(span_cursor& cur) noexcept {
  float_filter_entry e;
  e.filter = static_cast<float_filter>(read_u8(cur));
  if (cur.ok && !is_valid_float_filter(e.filter)) { cur.ok = false; cur.ec = error_code::syntax_error; return e; }
  e.arg = read_i32_le(cur);
  return e;
}

template <class T>
bytecode read_bytecode_body(span_cursor& cur, int depth = 0);

/** @brief ストリーム読み込み時の最大バイトサイズ（DoS / OOM 防止上限: 64 MiB） */
inline constexpr std::size_t max_bytecode_stream_size = 64u * 1024u * 1024u;

#ifndef INJAMM_NO_BYTECODE_IO
/**
 * @brief 入力ストリームを上限サイズ・ストリーム状態・割り当て失敗を検証しつつバッファへ読み込む
 *
 * @details std::bad_alloc / std::length_error / 上限超過は error_code::out_of_memory へ、
 *          ストリームの badbit / 非 EOF failbit / std::ios_base::failure は
 *          error_code::no_read_input へ明示的に変換する。
 */
[[nodiscard]] inline expected<void> read_stream_to_buffer(
    std::istream& is, std::vector<std::uint8_t>& buf,
    std::size_t max_bytes = max_bytecode_stream_size) noexcept {
  if (is.bad() || (is.fail() && !is.eof())) {
    return std::unexpected(error_ctx{0, error_code::no_read_input, "Invalid input stream"});
  }
  if (is.eof()) {
    return {};
  }
#if INJAMM_HAS_EXCEPTIONS
  try {
#endif
    char chunk[4096];
    while (true) {
      is.read(chunk, static_cast<std::streamsize>(sizeof(chunk)));
      auto const raw_got = is.gcount();
      if (raw_got > 0) {
        auto const got = static_cast<std::size_t>(raw_got);
        if (got > max_bytes || buf.size() > max_bytes - got || got > buf.max_size() - buf.size()) {
          return std::unexpected(error_ctx{buf.size(), error_code::out_of_memory, "Bytecode stream exceeds size limit"});
        }
        buf.insert(buf.end(), reinterpret_cast<std::uint8_t const*>(chunk),
                   reinterpret_cast<std::uint8_t const*>(chunk) + got);
      }
      if (is.bad()) {
        return std::unexpected(error_ctx{buf.size(), error_code::no_read_input, "Stream read error"});
      }
      if (is.eof()) {
        break;
      }
      if (is.fail()) {
        return std::unexpected(error_ctx{buf.size(), error_code::no_read_input, "Stream read error"});
      }
      if (raw_got == 0) {
        break;
      }
    }
    return {};
#if INJAMM_HAS_EXCEPTIONS
  } catch (std::bad_alloc const&) {
    return std::unexpected(error_ctx{buf.size(), error_code::out_of_memory, "Out of memory"});
  } catch (std::length_error const&) {
    return std::unexpected(error_ctx{buf.size(), error_code::out_of_memory, "Buffer length limit exceeded"});
  } catch (std::ios_base::failure const&) {
    return std::unexpected(error_ctx{buf.size(), error_code::no_read_input, "Stream read error"});
  } catch (...) {
    return std::unexpected(error_ctx{buf.size(), error_code::out_of_memory, "Out of memory"});
  }
#endif
}
#endif // !INJAMM_NO_BYTECODE_IO

} // namespace detail

#ifndef INJAMM_NO_BYTECODE_IO
/** @brief バイトコードをストリームに保存（マジック + バージョン + 実データ） */
inline error_code save_bytecode(detail::bytecode const& bc, std::ostream& os);
#endif

/** @brief span 版 load_bytecode の前方宣言（stream 版の委譲先） */
template <class T>
[[nodiscard]] expected<detail::bytecode> load_bytecode(std::span<std::uint8_t const> buf);

#ifndef INJAMM_NO_BYTECODE_IO
inline error_code save_bytecode(detail::bytecode const& bc, std::ostream& os) {
  constexpr char magic[] = {'I', 'J', 'B', 'C'};
  os.write(magic, 4);
  detail::write_u32_le(os, detail::bytecode_version); // v7-only
  if (!os) return error_code::no_read_input;

  detail::write_bytecode(os, bc);
  if (!os) return error_code::no_read_input;

  return error_code::none;
}

/**
 * @brief ストリームからバイトコードを読み込む
 *
 * @tparam T コンテキスト型（field_index 再解決に使用）
 * @param is 入力ストリーム
 * @return expected<detail::bytecode> 読み込まれたバイトコード、またはエラー
 *
 * @details v7 からは span 版の同一実装へ委譲し、3 reader（stream/span/codegen CLI）
 *          が同一の検証規則を共有する。
 */
template <class T>
expected<detail::bytecode> load_bytecode(std::istream& is) {
  std::vector<std::uint8_t> buf;
  if (auto r = detail::read_stream_to_buffer(is, buf); !r) {
    return std::unexpected(r.error());
  }
  return load_bytecode<T>(std::span<std::uint8_t const>(buf.data(), buf.size()));
}
#endif // !INJAMM_NO_BYTECODE_IO

// ---- span ベース公開 API（常に有効） ----

/**
 * @brief バイトコードをバイト列（vector<uint8_t>）に保存する
 *
 * 例外なしビルドでも使用可能。出力バッファに追記する。
 * @param bc 保存するバイトコード
 * @param out 出力先バッファ（追記）
 * @return error_code エラーコード（現在は常に none）
 */
[[nodiscard]] inline error_code save_bytecode(detail::bytecode const& bc, std::vector<std::uint8_t>& out) {
  constexpr std::uint8_t magic[] = {'I', 'J', 'B', 'C'};
  auto const             extra   = std::size_t{8} + detail::bytecode_serialized_size(bc);
  if (extra <= out.max_size() - out.size()) out.reserve(out.size() + extra);
  out.insert(out.end(), magic, magic + 4);
  detail::write_u32_le(out, detail::bytecode_version); // v7-only
  detail::write_bytecode(out, bc);
  return error_code::none;
}

/**
 * @brief バイト列（span<const uint8_t>）からバイトコードを読み込む
 *
 * 例外なしビルドでも使用可能。ゼロコピーで読み込む。
 * @tparam T コンテキスト型（field_index 再解決に使用）
 * @param buf 入力バイト列
 * @return expected<detail::bytecode> 読み込まれたバイトコード、またはエラー
 */
template <class T>
[[nodiscard]] expected<detail::bytecode> load_bytecode(std::span<std::uint8_t const> buf) {
  detail::span_cursor cur{buf, 0};

  // マジックチェック（マジック判定をサイズ下限より先に行う）
  if (buf.size() < 4)
    return std::unexpected(error_ctx{0, error_code::no_read_input, "Buffer too small"});
  if (buf[0] != 'I' || buf[1] != 'J' || buf[2] != 'B' || buf[3] != 'C')
    return std::unexpected(error_ctx{0, error_code::syntax_error, "Invalid magic"});
  if (buf.size() < 8)
    return std::unexpected(error_ctx{0, error_code::no_read_input, "Buffer too small"});
  cur.pos = 4;

  // バージョンチェック（v7-only: 旧形式は再生成する）
  auto version = detail::read_u32_le(cur);
  if (!cur.ok)
    return std::unexpected(error_ctx{0, cur.ec, "Failed to read version"});
  if (version != detail::bytecode_version) {
    return std::unexpected(error_ctx{0, error_code::type_mismatch, "Unsupported bytecode version"});
  }

#if INJAMM_HAS_EXCEPTIONS
  try {
#endif
    auto bc = detail::read_bytecode_body<T>(cur);
    if (!cur.ok)
      return std::unexpected(error_ctx{cur.pos, cur.ec, "Failed to read bytecode"});
    return bc;
#if INJAMM_HAS_EXCEPTIONS
  } catch (std::bad_alloc const&) {
    return std::unexpected(error_ctx{cur.pos, error_code::out_of_memory, "Out of memory"});
  } catch (std::length_error const&) {
    return std::unexpected(error_ctx{cur.pos, error_code::out_of_memory, "Buffer length limit exceeded"});
  }
#endif
}

namespace detail {

/** @brief 既知の loop.* メタ（比較 RHS 用、loop.key は除く）か判定する */
inline constexpr bool is_known_loop_compare_meta(special_var_kind sp) noexcept {
  return sp == special_var_kind::loop_index || sp == special_var_kind::loop_index1 ||
         sp == special_var_kind::loop_size || sp == special_var_kind::loop_is_first ||
         sp == special_var_kind::loop_is_last || sp == special_var_kind::loop_is_even ||
         sp == special_var_kind::loop_is_odd;
}

/** @brief 既知の loop.parent.* メタ（比較 RHS 用、loop.parent.key は除く）か判定する */
inline constexpr bool is_known_parent_loop_compare_meta(special_var_kind sp) noexcept {
  return sp == special_var_kind::lp_index || sp == special_var_kind::lp_index1 ||
         sp == special_var_kind::lp_size || sp == special_var_kind::lp_is_first ||
         sp == special_var_kind::lp_is_last || sp == special_var_kind::lp_is_even ||
         sp == special_var_kind::lp_is_odd;
}

/** @brief 比較命令が参照する var_ref の payload 整合を検証する（v7 共通規則）。
 *  比較 var_ref は LHS キーを持ち、セクション ops / フィルタを持たない。
 *  種別ごとに payload 形状・文字列構文・dot/root フラグの整合を要求する。 */
inline bool is_valid_compare_ref(bc_var_ref const& ref) noexcept {
  if (ref.key.empty() || ref.section_op_count != 0 ||
      ref.filter_flags != 0 || !ref.filters.empty() || !ref.float_filters.empty() ||
      !ref.filter_order.empty()) {
    return false;
  }
  auto const eq_kind    = static_cast<std::uint8_t>(int_filter::eq);
  auto const float_zero = (std::bit_cast<std::uint64_t>(ref.compare_rhs_float) == 0);
  switch (ref.compare_rhs_kind) {
    case compare_operand_kind::none:
      // RHS なしの比較は emit_if 真偽へ落ちるため比較命令からは参照されない。payload があっても拒否する
      return false;
    case compare_operand_kind::int_literal:
      return ref.compare_rhs_text.empty() && !ref.compare_rhs_has_dot && !ref.compare_rhs_root && float_zero &&
             ref.int_filters.size() == 1 && ref.int_filters[0].filter == static_cast<int_filter>(eq_kind);
    case compare_operand_kind::int64_literal:
      return !ref.compare_rhs_has_dot && !ref.compare_rhs_root && float_zero &&
             ref.int_filters.empty() && is_valid_int64_literal_text(ref.compare_rhs_text);
    case compare_operand_kind::uint64_literal:
      return !ref.compare_rhs_has_dot && !ref.compare_rhs_root && float_zero &&
             ref.int_filters.empty() && is_valid_u64_literal_text(ref.compare_rhs_text);
    case compare_operand_kind::string_literal:
      return ref.int_filters.empty() && !ref.compare_rhs_has_dot && !ref.compare_rhs_root && float_zero;
    case compare_operand_kind::float_literal:
      return ref.compare_rhs_text.empty() && !ref.compare_rhs_has_dot && !ref.compare_rhs_root && ref.int_filters.empty();
    case compare_operand_kind::this_:
      return ref.compare_rhs_text == "this" && !ref.compare_rhs_has_dot && !ref.compare_rhs_root &&
             float_zero && ref.int_filters.empty();
    case compare_operand_kind::loop_special:
      return ref.compare_rhs_has_dot && !ref.compare_rhs_root && float_zero && ref.int_filters.empty() &&
             is_known_loop_compare_meta(classify_special_var(ref.compare_rhs_text));
    case compare_operand_kind::parent_loop_special:
      return ref.compare_rhs_has_dot && !ref.compare_rhs_root && float_zero && ref.int_filters.empty() &&
             is_known_parent_loop_compare_meta(classify_special_var(ref.compare_rhs_text));
    case compare_operand_kind::field:
    case compare_operand_kind::variable: {
      if (!ref.int_filters.empty() || !float_zero) return false;
      if (!is_valid_vm_ref_path(ref.compare_rhs_text, /*allow_at=*/false, /*allow_this=*/false)) return false;
      bool const actual_dot = (ref.compare_rhs_text.find('.') != std::string::npos);
      if (ref.compare_rhs_has_dot != actual_dot) return false;
      /** 非 root の既知ループメタは loop_special / parent_loop_special として分類されている必要がある */
      if (!ref.compare_rhs_root) {
        auto const sp = classify_special_var(ref.compare_rhs_text);
        if (is_known_loop_compare_meta(sp) || is_known_parent_loop_compare_meta(sp)) return false;
      }
      return true;
    }
    default:
      return false;
  }
}

/** @brief bc_var_ref 単体のメタデータ整合性を検証する（v7 共通規則）
 *  @details key の識別子・パス構文、has_dot / is_loop_parent / is_explicit_root /
 *           binding_first / root_fallback / filter_flags / 比較 RHS メタデータの
 *           相互整合を検証し、改変による VM と AOT の解釈乖離を防ぐ。 */
inline bool is_valid_var_ref_metadata(bc_var_ref const& ref) noexcept {
  if (ref.root_fallback > root_fb_unproven) return false;
  if (!is_valid_compare_operand_kind(ref.compare_rhs_kind)) return false;
  if (ref.filter_flags > 3) return false;
  bool const literal_key = parse_string_literal(ref.key).has_value();
  if (!literal_key && !is_valid_vm_ref_path(ref.key, /*allow_at=*/true, /*allow_this=*/true)) return false;
  if (literal_key) {
    /** リテラルキーはフィルタ付き resolve_filtered 経路専用:
     *  矛盾フラグ・フィルタなしリテラルを拒否する */
    if (ref.is_explicit_root || ref.binding_first || ref.is_size_ref || ref.is_loop_parent ||
        ref.section_op_count != 0 || ref.compare_rhs_kind != compare_operand_kind::none) {
      return false;
    }
    if (ref.filters.empty() && ref.int_filters.empty() && ref.float_filters.empty()) return false;
  }

  bool const actual_dot = (ref.key.find('.') != std::string::npos);
  if (ref.has_dot != actual_dot) return false;

  bool const actual_lp = !ref.is_explicit_root && std::string_view{ref.key}.starts_with("loop.parent.");
  if (ref.is_loop_parent != actual_lp) return false;

  auto const sp = ref.is_explicit_root ? special_var_kind::none : classify_special_var(ref.key);
  /** .size 参照は base キーのサイズ解決専用。this（special=this_）は AOT のサイズ解決経路が無く、
   *  binding_first はコンパイラが .size に付与しないため拒否する */
  if (ref.is_size_ref && (sp == special_var_kind::this_ || ref.binding_first)) return false;
  if (ref.is_explicit_root) {
    if (ref.root_fallback != root_fb_proven) return false;
    if (ref.binding_first) return false;
    if (ref.key[0] == '@') return false;
  }
  if (ref.binding_first) {
    if (sp != special_var_kind::none || ref.is_loop_parent || ref.key[0] == '@') return false;
  }

  /** filter_flags は対応フィルタ（to_json = bit0 / format = bit1）の有無と完全一致すること */
  std::uint8_t expected_flags = 0;
  for (auto const& f : ref.filters) {
    if (f.filter == string_filter::to_json) expected_flags |= 1;
    else if (f.filter == string_filter::format) expected_flags |= 2;
  }
  if (ref.filter_flags != expected_flags) return false;

  if (ref.compare_rhs_kind == compare_operand_kind::none) {
    if (!ref.compare_rhs_text.empty() || ref.compare_rhs_has_dot || ref.compare_rhs_root ||
        std::bit_cast<std::uint64_t>(ref.compare_rhs_float) != 0) {
      return false;
    }
  } else {
    if (!is_valid_compare_ref(ref)) return false;
  }
  return true;
}

/** @brief 命令グラフの構造検証（v7 の 3 reader 共通規則）
 *  @details operand 境界・jump 構造（後方/自己ジャンプ = 無限ループの拒否）・
 *           block 対応（emit_else/emit_endif/emit_end のネストと二重 else）・
 *           比較 var_ref の payload 整合・root_fallback の値域を検証する。
 *  @return エラー時は syntax_error、正常時は none */
inline error_code validate_bc_one(bytecode const& b) {
    auto const n_lit = b.literals.size();
    auto const n_var = b.var_refs.size();
    auto const n_ins = b.instructions.size();
    auto const n_par = b.partial_entries.size();

    auto const is_literal_key = [&](std::uint32_t idx) {
      return idx < n_var && parse_string_literal(b.var_refs[idx].key).has_value();
    };

    for (auto const& ref : b.var_refs) {
      if (!is_valid_var_ref_metadata(ref)) return error_code::syntax_error;
      if (b.is_simple) {
        /** 単純テンプレート高速パスは this_ と root フォールバックを通常パスと別規則で扱うため、
         *  これらを含む bytecode を is_simple として受理しない。 */
        if (ref.special == special_var_kind::this_ ||
            (!ref.is_explicit_root && ref.root_fallback != root_fb_none)) {
          return error_code::syntax_error;
        }
      }
    }
    enum class block_kind : std::uint8_t { section_like, condition };
    struct open_block {
      block_kind    kind;
      std::uint32_t opener = 0;   /**< emit_if* / emit_section の命令インデックス */
      std::uint32_t else_index = 0; /**< emit_else の命令インデックス（0 = else なし） */
    };
    std::vector<open_block> blocks;
    int nesting = 0;  // block ネスト深さ（コンパイラ max_nesting_depth と同じ上限で深さ爆発を拒否）
    for (std::size_t i = 0; i < n_ins; ++i) {
      auto const& inst = b.instructions[i];
      // jump target は現在位置より前方の命令のみ（後方/自己ジャンプは無限ループになり得る）
      auto const jump_ok = [&](std::uint32_t target) { return target > i && target < n_ins; };
      switch (inst.op) {
        case bc_opcode::emit_literal:
          if (inst.operand >= n_lit) return error_code::syntax_error;
          break;
        case bc_opcode::emit_litvar:
        case bc_opcode::emit_litvar_raw:
          if (inst.operand >= n_lit || inst.operand2 >= n_var) return error_code::syntax_error;
          if (is_literal_key(inst.operand2)) return error_code::syntax_error;
          if (b.var_refs[inst.operand2].is_size_ref) return error_code::syntax_error;  // .size は専用命令経路のみ
          if (b.var_refs[inst.operand2].compare_rhs_kind != compare_operand_kind::none) return error_code::syntax_error;
          break;
        case bc_opcode::emit_var:
        case bc_opcode::emit_var_raw:
        case bc_opcode::emit_at_root_field:
        case bc_opcode::emit_at_root_field_raw:
          if (inst.operand >= n_var) return error_code::syntax_error;
          if (is_literal_key(inst.operand)) return error_code::syntax_error;
          if (b.var_refs[inst.operand].is_size_ref) return error_code::syntax_error;   // emit_var_size 専用
          if (b.var_refs[inst.operand].compare_rhs_kind != compare_operand_kind::none) return error_code::syntax_error;
          break;
        case bc_opcode::emit_var_size:
          if (inst.operand >= n_var) return error_code::syntax_error;
          if (!b.var_refs[inst.operand].is_size_ref) return error_code::syntax_error;  // 逆も不正
          if (b.var_refs[inst.operand].compare_rhs_kind != compare_operand_kind::none) return error_code::syntax_error;
          break;
        case bc_opcode::emit_section:
        case bc_opcode::emit_inverted: {
          if (inst.operand2 >= n_var) return error_code::syntax_error;
          if (is_literal_key(inst.operand2)) return error_code::syntax_error;
          if (b.var_refs[inst.operand2].compare_rhs_kind != compare_operand_kind::none) return error_code::syntax_error;
          if (!jump_ok(inst.operand)) return error_code::syntax_error;
          if (inst.operand3 != 0 && !jump_ok(inst.operand3)) return error_code::syntax_error;
          if (++nesting > 256) return error_code::syntax_error;  // max_nesting_depth と同一上限
          blocks.push_back({block_kind::section_like, static_cast<std::uint32_t>(i), 0});
          break;
        }
        case bc_opcode::emit_if:
        case bc_opcode::emit_if_or:
        case bc_opcode::emit_if_and:
        case bc_opcode::emit_if_not:
        case bc_opcode::emit_if_filtered:
          if (inst.operand2 >= n_var) return error_code::syntax_error;
          /** リテラルキーは resolve_filtered 後の emit_if_filtered のみ許容 */
          if (inst.op != bc_opcode::emit_if_filtered && is_literal_key(inst.operand2)) return error_code::syntax_error;
          if (b.var_refs[inst.operand2].compare_rhs_kind != compare_operand_kind::none) return error_code::syntax_error;
          if (!jump_ok(inst.operand)) return error_code::syntax_error;
          if ((inst.op == bc_opcode::emit_if_or || inst.op == bc_opcode::emit_if_and) &&
              (inst.operand3 >= n_var || is_literal_key(inst.operand3) ||
               b.var_refs[inst.operand3].compare_rhs_kind != compare_operand_kind::none)) {
            return error_code::syntax_error;
          }
          /** emit_if_filtered の operand3 は否定フラグ（0/1） */
          if (inst.op == bc_opcode::emit_if_filtered && inst.operand3 > 1) return error_code::syntax_error;
          if (++nesting > 256) return error_code::syntax_error;
          blocks.push_back({block_kind::condition, static_cast<std::uint32_t>(i), 0});
          break;
        case bc_opcode::emit_if_eq:
        case bc_opcode::emit_if_ne:
        case bc_opcode::emit_if_gt:
        case bc_opcode::emit_if_gte:
        case bc_opcode::emit_if_lt:
        case bc_opcode::emit_if_lte:
          if (inst.operand2 >= n_var) return error_code::syntax_error;
          if (is_literal_key(inst.operand2)) return error_code::syntax_error;
          if (!jump_ok(inst.operand)) return error_code::syntax_error;
          if (!is_valid_compare_ref(b.var_refs[inst.operand2])) return error_code::syntax_error;
          if (++nesting > 256) return error_code::syntax_error;
          blocks.push_back({block_kind::condition, static_cast<std::uint32_t>(i), 0});
          break;
        case bc_opcode::resolve_filtered:
          if (inst.operand2 >= n_var) return error_code::syntax_error;
          if (b.var_refs[inst.operand2].compare_rhs_kind != compare_operand_kind::none) return error_code::syntax_error;
          break;
        case bc_opcode::call_partial:
          if (inst.operand >= n_par || !b.partial_entries[inst.operand].bc) {
            return error_code::syntax_error;
          }
          break;
        case bc_opcode::emit_else: {
          if (blocks.empty() || blocks.back().else_index != 0) return error_code::syntax_error;
          /** VM の emit_at_section / emit_at_inverted は else を扱わない（AOT だけ else を生成するため拒否） */
          auto const opener_op = b.instructions[blocks.back().opener].op;
          if (opener_op == bc_opcode::emit_at_section || opener_op == bc_opcode::emit_at_inverted)
            return error_code::syntax_error;
          // else は必ず endif へ前方ジャンプする（0 は pc=0 への無限ループになるため拒否）
          if (!jump_ok(inst.operand)) return error_code::syntax_error;
          /** 構造整合: emit_if / emit_section の else 開始指定（operand / operand3）は
           *  emit_else の次の命令（else 本体の先頭）でなければならない
           *  （AOT は命令順から構造を再構築するため、VM のジャンプ先が構造と
           *  一致しないと出力が分岐する） */
          auto const opener = b.instructions[blocks.back().opener];
          if (blocks.back().kind == block_kind::condition) {
            if (opener.operand != i + 1) return error_code::syntax_error;
          } else {
            if (opener.operand3 != i + 1) return error_code::syntax_error;
          }
          blocks.back().else_index = static_cast<std::uint32_t>(i);
          break;
        }
        case bc_opcode::emit_end: {
          if (blocks.empty() || blocks.back().kind != block_kind::section_like) return error_code::syntax_error;
          auto const& top = blocks.back();
          auto const& opener = b.instructions[top.opener];
          /** closer 自体の operand は 0（VM 生成）または opener の命令インデックス（NTTP 生成）のみ */
          if (inst.operand != 0 && inst.operand != top.opener) return error_code::syntax_error;
          /** 構造整合: section の本体終端（operand）は emit_end の次、
           *  else の endif 跳び（operand）も emit_end の次でなければならない */
          if (opener.operand != i + 1) return error_code::syntax_error;
          if (top.else_index != 0) {
            if (b.instructions[top.else_index].operand != i + 1) return error_code::syntax_error;
            if (opener.operand3 != top.else_index + 1) return error_code::syntax_error;
          } else {
            /** else を持たない section に else ジャンプ先が残っていると VM だけ else 側へ飛ぶ */
            if (opener.operand3 != 0) return error_code::syntax_error;
          }
          blocks.pop_back();
          --nesting;
          break;
        }
        case bc_opcode::emit_endif: {
          if (blocks.empty() || blocks.back().kind != block_kind::condition) return error_code::syntax_error;
          /** endif は jump payload を持たない */
          if (inst.operand != 0) return error_code::syntax_error;
          /** 構造整合: 条件の false ジャンプ先（emit_if.operand）は
           *  else 本体の先頭（else あり）または emit_endif の次（else なし）。
           *  emit_else.operand は emit_endif の次。 */
          auto const& top = blocks.back();
          auto const& opener = b.instructions[top.opener];
          if (top.else_index != 0) {
            if (b.instructions[top.else_index].operand != i + 1) return error_code::syntax_error;
          } else {
            if (opener.operand != i + 1) return error_code::syntax_error;
            /** and/or 以外の条件は operand3 を使わない（else ジャンプ先の残存を拒否）。
             *  emit_if_filtered は否定フラグ（0/1）のみ許容 */
            if (opener.op != bc_opcode::emit_if_or && opener.op != bc_opcode::emit_if_and &&
                opener.operand3 != 0 &&
                !(opener.op == bc_opcode::emit_if_filtered && opener.operand3 == 1)) {
              return error_code::syntax_error;
            }
          }
          blocks.pop_back();
          --nesting;
          break;
        }
        case bc_opcode::emit_at_section:
        case bc_opcode::emit_at_inverted:
          if (!jump_ok(inst.operand)) return error_code::syntax_error;
          if (inst.operand2 > 4) return error_code::syntax_error;  // @var 種別は 0..4（index/index1/size/first/last）
          if (inst.operand3 != 0) return error_code::syntax_error; // else 非対応
          if (++nesting > 256) return error_code::syntax_error;
          blocks.push_back({block_kind::section_like, static_cast<std::uint32_t>(i), 0});
          break;
        case bc_opcode::filter_string:
          if (inst.operand2 > 64 || !is_valid_string_filter(static_cast<string_filter>(inst.operand2))) return error_code::syntax_error;
          /** 文字列リテラル引数を持つフィルタの operand3 は literals の範囲内でなければならない
           *  （substr は operand3 が文字数なので対象外） */
          {
            auto const kind = static_cast<string_filter>(inst.operand2);
            bool const uses_literal = kind == string_filter::trim || kind == string_filter::ltrim ||
                                      kind == string_filter::rtrim || kind == string_filter::trim_left ||
                                      kind == string_filter::replace || kind == string_filter::default_value ||
                                      kind == string_filter::pad || kind == string_filter::pluralize;
            if (uses_literal && inst.operand3 != UINT32_MAX) {
              if (inst.operand3 >= n_lit) return error_code::syntax_error;
              if ((kind == string_filter::replace || kind == string_filter::pluralize) &&
                  inst.operand3 + 1 >= n_lit) return error_code::syntax_error;
            }
          }
          break;
        case bc_opcode::filter_int:
          if (inst.operand2 > 64 || !is_valid_int_filter(static_cast<int_filter>(inst.operand2))) return error_code::syntax_error;
          break;
        case bc_opcode::filter_float:
          if (inst.operand2 > 64 || !is_valid_float_filter(static_cast<float_filter>(inst.operand2))) return error_code::syntax_error;
          break;
        case bc_opcode::emit_filtered:
        case bc_opcode::emit_filtered_raw:
        case bc_opcode::emit_at_index:
        case bc_opcode::emit_at_first:
        case bc_opcode::emit_at_last:
        case bc_opcode::emit_at_index1:
        case bc_opcode::emit_at_size:
        case bc_opcode::emit_at_root:
        case bc_opcode::emit_at_key:
          break;
        case bc_opcode::emit_this:
          if (inst.operand > 1) return error_code::syntax_error;
          break;
        case bc_opcode::emit_break:
        case bc_opcode::emit_continue:
        case bc_opcode::halt:
          break;
        default:
          return error_code::syntax_error;
      }
    }
    if (!blocks.empty()) return error_code::syntax_error;  // 未閉鎖 block

    /** resolve_filtered のフィルタ命令列と var_ref メタデータの一致検証。
     *  VM は命令の operand3/literals を、AOT は var_ref.filters を読むため、
     *  両者が食い違うと出力が分岐する。命令列・件数・種別・引数・literal index を
     *  すべて照合し、孤立した filter_* 命令も拒否する。 */
    {
      std::vector<std::uint8_t> covered(n_ins, 0);
      std::vector<std::uint8_t> terminal_covered(n_ins, 0);
      std::vector<std::uint8_t> literal_resolved(n_var, 0);
      for (std::size_t i = 0; i < n_ins; ++i) {
        auto const& inst = b.instructions[i];
        if (inst.op != bc_opcode::resolve_filtered) continue;
        auto const& ref   = b.var_refs[inst.operand2];
        if (is_literal_key(inst.operand2)) literal_resolved[inst.operand2] = 1;
        auto const  count = static_cast<std::size_t>(inst.operand);
        /** count 件のフィルタ命令 + 終端命令（emit_filtered/_raw/emit_if_filtered）が必要 */
        if (count > n_ins || i + count + 1 >= n_ins) return error_code::syntax_error;
        auto const& term = b.instructions[i + count + 1];
        if (term.op != bc_opcode::emit_filtered && term.op != bc_opcode::emit_filtered_raw &&
            term.op != bc_opcode::emit_if_filtered) {
          return error_code::syntax_error;
        }
        terminal_covered[i + count + 1] = 1;
        if (term.op == bc_opcode::emit_if_filtered && term.operand2 != inst.operand2) {
          return error_code::syntax_error;
        }
        std::size_t si = 0, ii = 0, fi = 0;
        for (std::size_t k = 0; k < count; ++k) {
          auto const&  finst = b.instructions[i + 1 + k];
          covered[i + 1 + k] = 1;
          std::uint8_t tag    = 0;
          if (!ref.filter_order.empty()) {
            if (ref.filter_order.size() != count) return error_code::syntax_error;
            tag = ref.filter_order[k];
          } else {
            tag = (k < ref.filters.size())
                      ? 0
                      : (k < ref.filters.size() + ref.int_filters.size()) ? 1 : 2;
          }
          switch (tag) {
            case 0: {
              if (si >= ref.filters.size()) return error_code::syntax_error;
              auto const& fe = ref.filters[si++];
              if (finst.op != bc_opcode::filter_string) return error_code::syntax_error;
              auto const kind = static_cast<string_filter>(finst.operand2);
              if (fe.filter != kind || fe.arg1 != static_cast<int>(finst.operand)) return error_code::syntax_error;
              if (kind == string_filter::substr) {
                if (fe.arg2 != static_cast<int>(finst.operand3)) return error_code::syntax_error;
              } else {
                bool const uses_literal = kind == string_filter::trim || kind == string_filter::ltrim ||
                                          kind == string_filter::rtrim || kind == string_filter::trim_left ||
                                          kind == string_filter::replace || kind == string_filter::default_value ||
                                          kind == string_filter::pad || kind == string_filter::pluralize;
                if (!uses_literal) {
                  /** リテラルを取らないフィルタは operand3 が UINT32_MAX、または
                   *  （format 等）メタデータ文字列と同一の literal を指す場合のみ許可 */
                  if (finst.operand3 != UINT32_MAX) {
                    if (finst.operand3 >= n_lit) return error_code::syntax_error;
                    if (std::string_view{b.literals[finst.operand3]} != fe.str_arg1) return error_code::syntax_error;
                  }
                } else if (finst.operand3 == UINT32_MAX) {
                  if (!fe.str_arg1.empty()) return error_code::syntax_error;
                  /** replace/pluralize は空 str1 でも str1+str2 の 2 literal を必須にする */
                  if (kind == string_filter::replace || kind == string_filter::pluralize) {
                    return error_code::syntax_error;
                  }
                } else {
                  if (finst.operand3 >= n_lit) return error_code::syntax_error;
                  if (std::string_view{b.literals[finst.operand3]} != fe.str_arg1) return error_code::syntax_error;
                  if (kind == string_filter::replace || kind == string_filter::pluralize) {
                    if (finst.operand3 + 1 >= n_lit) return error_code::syntax_error;
                    if (std::string_view{b.literals[finst.operand3 + 1]} != fe.str_arg2) return error_code::syntax_error;
                  }
                }
              }
              break;
            }
            case 1: {
              if (ii >= ref.int_filters.size()) return error_code::syntax_error;
              auto const& fe = ref.int_filters[ii++];
              if (finst.op != bc_opcode::filter_int) return error_code::syntax_error;
              if (fe.filter != static_cast<int_filter>(finst.operand2) ||
                  fe.arg != static_cast<int>(finst.operand)) {
                return error_code::syntax_error;
              }
              if (finst.operand3 != 0) return error_code::syntax_error;
              break;
            }
            case 2: {
              if (fi >= ref.float_filters.size()) return error_code::syntax_error;
              auto const& fe = ref.float_filters[fi++];
              if (finst.op != bc_opcode::filter_float) return error_code::syntax_error;
              if (fe.filter != static_cast<float_filter>(finst.operand2) ||
                  fe.arg != static_cast<int>(finst.operand)) {
                return error_code::syntax_error;
              }
              if (finst.operand3 != 0) return error_code::syntax_error;
              break;
            }
            default:
              return error_code::syntax_error;
          }
        }
        if (si != ref.filters.size() || ii != ref.int_filters.size() || fi != ref.float_filters.size()) {
          return error_code::syntax_error;
        }
      }
      /** filter_* は必ず resolve_filtered の直後に現れる（孤立命令は VM/AOT で扱いが分岐） */
      for (std::size_t i = 0; i < n_ins; ++i) {
        auto const op = b.instructions[i].op;
        if ((op == bc_opcode::filter_string || op == bc_opcode::filter_int || op == bc_opcode::filter_float) &&
            !covered[i]) {
          return error_code::syntax_error;
        }
        /** emit_filtered* / emit_if_filtered は resolve_filtered の終端のみ許容
         *  （単独実行は AOT で _filtered 未宣言参照になり生成コードがコンパイル不能） */
        if ((op == bc_opcode::emit_filtered || op == bc_opcode::emit_filtered_raw ||
             op == bc_opcode::emit_if_filtered) &&
            !terminal_covered[i]) {
          return error_code::syntax_error;
        }
        /** リテラルキーの emit_if_filtered は resolve_filtered の終端のみ許容 */
        if (op == bc_opcode::emit_if_filtered && is_literal_key(b.instructions[i].operand2) &&
            !literal_resolved[b.instructions[i].operand2]) {
          return error_code::syntax_error;
        }
      }
    }

    // halt はちょうど 1 つで最終命令（複数 halt や halt 後の命令は VM と AOT で出力が分岐する）
    std::size_t halt_count = 0;
    for (auto const& inst : b.instructions) {
      if (inst.op == bc_opcode::halt) ++halt_count;
    }
    /** 非空 graph かつ halt はちょうど 1 つで最終命令。
     *  未コンパイル partial は partial_entry の has_bc フラグで表現するため、
     *  実体のある bytecode が空になることはない。 */
    if (n_ins == 0 || halt_count != 1 || b.instructions[n_ins - 1].op != bc_opcode::halt) {
      return error_code::syntax_error;
    }

    // 到達可能性: pc=0 から順方向フロー（fallthrough + jump target）で辿り、
    // どの命令にも到達しない命令列は拒否する（VM は到達不能命令を無視するが
    // AOT は全命令を生成するため出力が分岐する）
    if (n_ins > 0) {
      std::vector<std::uint8_t> reach(n_ins, 0);
      reach[0] = 1;
      for (std::size_t i = 0; i < n_ins; ++i) {
        if (!reach[i]) continue;
        auto const& inst = b.instructions[i];
        if (inst.op == bc_opcode::halt) continue;         // fallthrough なし
        if (i + 1 < n_ins) reach[i + 1] = 1;              // 順方向 fallthrough
        switch (inst.op) {
          case bc_opcode::emit_if:
          case bc_opcode::emit_if_or:
          case bc_opcode::emit_if_and:
          case bc_opcode::emit_if_not:
          case bc_opcode::emit_if_eq:
          case bc_opcode::emit_if_ne:
          case bc_opcode::emit_if_gt:
          case bc_opcode::emit_if_gte:
          case bc_opcode::emit_if_lt:
          case bc_opcode::emit_if_lte:
          case bc_opcode::emit_if_filtered:
          case bc_opcode::emit_else:
          case bc_opcode::emit_at_section:
          case bc_opcode::emit_at_inverted:
            if (inst.operand != 0 && inst.operand < n_ins) reach[inst.operand] = 1;
            break;
          case bc_opcode::emit_section:
          case bc_opcode::emit_inverted:
            if (inst.operand < n_ins) reach[inst.operand] = 1;
            if (inst.operand3 != 0 && inst.operand3 < n_ins) reach[inst.operand3] = 1;
            break;
          default:
            break;
        }
      }
      for (std::size_t i = 0; i < n_ins; ++i) {
        if (!reach[i]) return error_code::syntax_error;
      }
    }
    return error_code::none;
}

/** @brief validate_bc_one を本体と各 partial に再帰適用する */
inline error_code validate_bytecode_graph(bytecode const& bc) {
  auto ec = validate_bc_one(bc);
  if (ec != error_code::none) return ec;
  for (auto const& pe : bc.partial_entries) {
    if (pe.bc) {
      ec = validate_bytecode_graph(*pe.bc);
      if (ec != error_code::none) return ec;
    }
  }
  return error_code::none;
}

/** @brief span ベースのバイトコード本体読み込み（命令列・リテラル・変数参照・partial）。
 *  v7: バージョン別分岐は廃止し、単一形式を読んだ後に validate_bytecode_graph で
 *  厳格検証し、末尾に未消費バイトがないことを確認する。 */
template <class T>
bytecode read_bytecode_body(span_cursor& cur, int depth) {
  if (depth > 64) { cur.ok = false; cur.ec = error_code::syntax_error; return {}; }
  bytecode bc;

  bc.is_simple = read_bool(cur);
  bc.literal_total_size = read_u64_le(cur);
  if (!cur.ok) return bc;

  // 命令列
  auto ic = read_u64_le(cur);
  if (!cur.ok) return bc;
  constexpr std::uint64_t max_instructions = 1 << 20;
  if (ic > max_instructions) { cur.ok = false; cur.ec = error_code::syntax_error; return bc; }
  if (!try_reserve(bc.instructions, static_cast<std::size_t>(ic), cur)) return bc;
  for (std::uint64_t i = 0; i < ic; ++i) {
    if (!cur.ok) break;
    bc.instructions.push_back(read_instruction(cur));
  }
  if (!cur.ok) return bc;

  // リテラルテーブル
  auto lc = read_u64_le(cur);
  if (!cur.ok) return bc;
  constexpr std::uint64_t max_literals = 1 << 20;
  if (lc > max_literals) { cur.ok = false; cur.ec = error_code::syntax_error; return bc; }
  if (!try_reserve(bc.literals, static_cast<std::size_t>(lc), cur)) return bc;
  for (std::uint64_t i = 0; i < lc; ++i) {
    if (!cur.ok) break;
    bc.literals.push_back(read_string(cur));
  }
  if (!cur.ok) return bc;

  // 宣言された literal_total_size が実データの合計と一致することを検証する
  {
    std::uint64_t literal_bytes = 0;
    for (auto const& lit : bc.literals) literal_bytes += lit.size();
    if (bc.literal_total_size != literal_bytes) { cur.ok = false; cur.ec = error_code::syntax_error; return bc; }
  }

  // 変数参照テーブル
  auto vc = read_u64_le(cur);
  if (!cur.ok) return bc;
  constexpr std::uint64_t max_var_refs = 1 << 20;
  if (vc > max_var_refs) { cur.ok = false; cur.ec = error_code::syntax_error; return bc; }
  if (!try_reserve(bc.var_refs, static_cast<std::size_t>(vc), cur)) return bc;
  std::vector<std::pair<std::uint32_t, std::string>> pending_key_literals;
  for (std::uint64_t i = 0; i < vc; ++i) {
    if (!cur.ok) break;
    auto key           = read_string(cur);
    auto has_dot       = read_bool(cur);
    auto is_loop_par   = read_bool(cur);
    auto cmp_kind      = static_cast<compare_operand_kind>(read_u8(cur));
    auto cmp_text      = read_string(cur);
    auto cmp_has_dot   = read_bool(cur);
    auto cmp_root      = read_bool(cur);
    auto cmp_float     = std::bit_cast<double>(read_u64_le(cur));
    auto filter_flags  = read_u8(cur);
    auto is_size_ref   = read_bool(cur);
    auto binding_first = read_bool(cur);
    auto explicit_root = read_bool(cur);
    if (cur.ok && (!is_valid_compare_operand_kind(cmp_kind) || filter_flags > 3)) { cur.ok = false; cur.ec = error_code::syntax_error; return bc; }
    if (!cur.ok) return bc;

    bc_var_ref ref;
    ref.key = std::move(key);
    ref.has_dot = has_dot;
    ref.is_loop_parent = is_loop_par;
    ref.compare_rhs_kind = cmp_kind;
    ref.compare_rhs_text = std::move(cmp_text);
    ref.compare_rhs_has_dot = cmp_has_dot;
    ref.compare_rhs_root = cmp_root;
    ref.compare_rhs_float = cmp_float;
    ref.filter_flags = filter_flags;
    ref.is_size_ref = is_size_ref;
    /** コンパイル時の束縛実証は文脈型なしには再計算できないため保存する */
    ref.binding_first = binding_first;
    ref.is_explicit_root = explicit_root;
    // セクションフィルタパイプライン
    ref.section_op_count = read_u8(cur);
    if (cur.ok && ref.section_op_count > bc_var_ref::max_section_ops) { cur.ok = false; cur.ec = error_code::syntax_error; return bc; }
    for (std::uint8_t si = 0; si < ref.section_op_count && si < bc_var_ref::max_section_ops; ++si) {
      auto kind = static_cast<section_filter_op_kind>(read_u8(cur));
      if (cur.ok && !is_valid_section_filter_op_kind(kind)) { cur.ok = false; cur.ec = error_code::syntax_error; return bc; }
      ref.section_ops[si].kind = kind;
      ref.section_ops[si].arg  = static_cast<std::int32_t>(read_u32_le(cur));
      ref.section_ops[si].arg2 = static_cast<std::int32_t>(read_u32_le(cur));
      auto idx = read_u64_le(cur);
      std::string const* sep = nullptr;
      if (cur.ok && !resolve_literal_index(idx, bc.literals, sep)) {
        cur.ok = false;
        cur.ec = error_code::syntax_error;
        return bc;
      }
      if (sep) {
        ref.section_ops[si].str_arg1     = *sep;
        ref.section_ops[si].str_arg1_idx = (idx <= UINT32_MAX) ? static_cast<std::uint32_t>(idx) : UINT32_MAX;
      }
    }
    if (!cur.ok) return bc;

    // 文字列フィルター
    auto fc = read_u64_le(cur);
    if (!cur.ok) return bc;
    if (fc > 64) { cur.ok = false; cur.ec = error_code::syntax_error; return bc; }
    if (!try_reserve(ref.filters, static_cast<std::size_t>(fc), cur)) return bc;
    for (std::uint64_t j = 0; j < fc; ++j) {
      if (!cur.ok) break;
      ref.filters.push_back(read_string_filter_entry(cur, bc.literals));
    }
    if (!cur.ok) return bc;

    // 整数フィルター
    auto ifc = read_u64_le(cur);
    if (!cur.ok) return bc;
    if (ifc > 64) { cur.ok = false; cur.ec = error_code::syntax_error; return bc; }
    if (!try_reserve(ref.int_filters, static_cast<std::size_t>(ifc), cur)) return bc;
    for (std::uint64_t j = 0; j < ifc; ++j) {
      if (!cur.ok) break;
      ref.int_filters.push_back(read_int_filter_entry(cur));
    }
    if (!cur.ok) return bc;

    // 浮動小数点フィルター
    auto ffc = read_u64_le(cur);
    if (!cur.ok) return bc;
    if (ffc > 64) { cur.ok = false; cur.ec = error_code::syntax_error; return bc; }
    if (!try_reserve(ref.float_filters, static_cast<std::size_t>(ffc), cur)) return bc;
    for (std::uint64_t j = 0; j < ffc; ++j) {
      if (!cur.ok) break;
      ref.float_filters.push_back(read_float_filter_entry(cur));
    }
    if (!cur.ok) return bc;

    // フィルタ適用順（記述順）。要素数は 3 種の合計と一致しなければならない
    auto oc = read_u64_le(cur);
    if (!cur.ok) return bc;
    if (oc > 192) { cur.ok = false; cur.ec = error_code::syntax_error; return bc; }
    if (!try_reserve(ref.filter_order, static_cast<std::size_t>(oc), cur)) return bc;
    for (std::uint64_t j = 0; j < oc; ++j) {
      if (!cur.ok) break;
      auto tag = read_u8(cur);
      if (cur.ok && tag > 2) { cur.ok = false; cur.ec = error_code::syntax_error; return bc; }
      ref.filter_order.push_back(tag);
    }
    if (!cur.ok) return bc;
    /** 比較 payload（int_filters[0] = {eq, 値}）はフィルタではないため order と合致しない。
     *  それ以外は order 数 = 3 種のフィルタ合計でなければならない */
    bool const cmp_payload = (ref.compare_rhs_kind != compare_operand_kind::none &&
                              ref.filters.empty() && ref.float_filters.empty() &&
                              ref.int_filters.size() == 1 &&
                              ref.int_filters[0].filter == int_filter::eq);
    if (!cmp_payload) {
      if (ref.filter_order.size() != ref.filters.size() + ref.int_filters.size() + ref.float_filters.size()) {
        cur.ok = false; cur.ec = error_code::syntax_error; return bc;
      }
      /** 各タグの出現数が対応するフィルタ数を超えると実行時に範囲外参照になる */
      std::size_t n0 = 0, n1 = 0, n2 = 0;
      for (auto tag : ref.filter_order) {
        if (tag > 2) { cur.ok = false; cur.ec = error_code::syntax_error; return bc; }
        if (tag == 0) ++n0;
        else if (tag == 1) ++n1;
        else ++n2;
      }
      if (n0 != ref.filters.size() || n1 != ref.int_filters.size() || n2 != ref.float_filters.size()) {
        cur.ok = false; cur.ec = error_code::syntax_error; return bc;
      }
    }

    // ルート型フォールバックフラグ（root_fb_*）
    ref.root_fallback = read_u8(cur);
    if (!cur.ok) return bc;

    // コンテキスト型 T で field_index を再解決
    re_resolve_var_ref<T>(ref);
    if (!ref.is_size_ref) {
      if (auto literal = parse_string_literal(ref.key)) {
        auto const it = std::find(bc.literals.begin(), bc.literals.end(), *literal);
        if (it != bc.literals.end()) {
          ref.key_literal_idx = static_cast<std::uint32_t>(std::distance(bc.literals.begin(), it));
        } else {
          pending_key_literals.emplace_back(static_cast<std::uint32_t>(bc.var_refs.size()), std::move(*literal));
        }
      }
    }
    for (auto const& f : ref.filters) {
      if (f.filter == string_filter::format) {
        ref.chrono_format_idx = f.str_arg1_idx;
        break;
      }
    }
    bc.var_refs.push_back(std::move(ref));
  }
  if (cur.ok && !pending_key_literals.empty()) {
    std::size_t const base = bc.literals.size();
    if (!try_reserve(bc.literals, base + pending_key_literals.size(), cur)) return bc;
    for (std::size_t i = 0; i < pending_key_literals.size(); ++i) {
      bc.literal_total_size += pending_key_literals[i].second.size();
      bc.literals.push_back(std::move(pending_key_literals[i].second));
      bc.var_refs[pending_key_literals[i].first].key_literal_idx = static_cast<std::uint32_t>(base + i);
    }
    bc.rebind_views();
  }

  // partial エントリ（再帰的に読み込み）
  auto pc = read_u64_le(cur);
  if (!cur.ok) return bc;
  constexpr std::uint64_t max_partials = 1024;
  if (pc > max_partials) { cur.ok = false; cur.ec = error_code::syntax_error; return bc; }
  if (!try_reserve(bc.partial_entries, static_cast<std::size_t>(pc), cur)) return bc;
  for (std::uint64_t i = 0; i < pc; ++i) {
    if (!cur.ok) break;
    auto name  = read_string(cur);
    if (!cur.ok) break;
    auto local = read_bool(cur);
    if (!cur.ok) break;
    auto has_bc = read_bool(cur);
    if (!cur.ok) break;
    std::shared_ptr<bytecode> partial_bc;
    if (has_bc) {
      partial_bc = std::make_shared<bytecode>(read_bytecode_body<T>(cur, depth + 1));
      if (!cur.ok) break;
    }
    bc.partial_entries.push_back(partial_entry{std::move(name), std::move(partial_bc), local});
  }
  if (!cur.ok) return bc;

  // is_simple が declared true の場合は、高速パスが実際に許す opcode に限定する
  if (bc.is_simple) {
    for (auto const& inst : bc.instructions) {
      switch (inst.op) {
        case bc_opcode::emit_literal:
        case bc_opcode::halt:
          break;
        case bc_opcode::emit_litvar:
        case bc_opcode::emit_litvar_raw:
          if (inst.operand >= bc.literals.size() || inst.operand2 >= bc.var_refs.size()) { cur.ok = false; cur.ec = error_code::syntax_error; }
          break;
        case bc_opcode::emit_var:
        case bc_opcode::emit_var_raw:
          if (inst.operand >= bc.var_refs.size()) { cur.ok = false; cur.ec = error_code::syntax_error; }
          break;
        default:
          cur.ok = false;
          cur.ec = error_code::syntax_error;
          break;
      }
      if (!cur.ok) return bc;
    }
  }

  // 命令グラフ検証（3 reader 共通）
  auto graph_ec = validate_bytecode_graph(bc);
  if (graph_ec != error_code::none) { cur.ok = false; cur.ec = graph_ec; return bc; }
  /** partial は read_bytecode_body の再帰呼び出し側で個別に計算済み */
  bc.recompute_section_simple_flags();

  // 末尾に未消費バイトがある形式は拒否する（partial 内部は後続データが続くためトップレベルのみ）
  if (depth == 0 && cur.pos != cur.data.size()) { cur.ok = false; cur.ec = error_code::syntax_error; }
  return bc;
}

} // namespace detail

} // namespace injamm
