/**
 * @file test_codegen_badbc.cpp
 * @brief injamm_codegen が壊れた .bc を拒否することを確認する回帰テスト
 *
 * @details 巨大な命令数や改竄された literal_total_size など、
 *          library loader では拒否されるが CLI の独立リーダで検証漏れがあると
 *          abort していた入力を作り、非ゼロ終了することを確認する。
 *          あわせて codegen の機能回帰（local partial の描画・スカラー セクションの
 *          if 生成・{{@key}} の明確な拒否）も検証する。
 */

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>

#include <injamm/codegen_helpers.hpp>
#include "codegen_case_types.hpp"

enum class helper_level : int { none, ready };
enum class helper_neg_enum : int { neg = -1, zero = 0, one = 1 };
enum class helper_u64_enum : unsigned long long { zero = 0, near_max = ~0ull - 1, max = ~0ull };

#ifndef INJAMM_NO_ENUM_REGISTRY
namespace enchantum {
template <>
struct enum_traits<helper_u64_enum> {
  static constexpr unsigned long long min = ~0ull - 1;
  static constexpr unsigned long long max = ~0ull;
};
} // namespace enchantum
#endif

namespace {

/** @brief Windows cmd.exe で複数引用符を含むコマンドラインが剥がれないよう安全に実行する */
int run_shell(std::string const& cmd) {
#ifdef _WIN32
  std::string const wrapped = "\"" + cmd + "\"";
  return std::system(wrapped.c_str());
#else
  return std::system(cmd.c_str());
#endif
}

void put_u32(std::string& s, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) s.push_back(static_cast<char>((v >> (8 * i)) & 0xff));
}
void put_u64(std::string& s, std::uint64_t v) {
  for (int i = 0; i < 8; ++i) s.push_back(static_cast<char>((v >> (8 * i)) & 0xff));
}
void put_i32(std::string& s, std::int32_t v) {
  put_u32(s, static_cast<std::uint32_t>(v));
}
void put_string(std::string& s, std::string_view v) {
  put_u64(s, v.size());
  s.append(v);
}

/** @brief ヘッダ + 本体の先頭を組み立てる */
std::string make_header(std::uint64_t literal_total_size) {
  std::string data = "IJBC";
  put_u32(data, 7);  // version（v7-only）
  data.push_back(0); // is_simple
  put_u64(data, literal_total_size);
  return data;
}

/** @brief 比較命令1件だけを含む v7 バイトコード fixture を組み立てる */
std::string make_compare_fixture(std::uint8_t compare_kind, std::string_view rhs_text,
                                 std::uint64_t int_filter_count, std::uint8_t int_filter = 8,
                                 std::int32_t int_arg = 0) {
  std::string data = make_header(0);
  put_u64(data, 2);
  data.push_back(10); // emit_if_eq
  put_u32(data, 2);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(17); // emit_endif
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 0);
  put_u64(data, 1);
  put_string(data, "age");
  data.push_back(0);      // has_dot
  data.push_back(0);      // is_loop_parent
  data.push_back(static_cast<char>(compare_kind));  // compare_rhs_kind
  put_string(data, rhs_text);                       // compare_rhs_text
  data.push_back(0);      // compare_rhs_has_dot
  data.push_back(0);      // compare_rhs_root
  for (int i = 0; i < 8; ++i) data.push_back(0);  // compare_rhs_float
  data.push_back(0);      // filter_flags
  data.push_back(0);      // is_size_ref
  data.push_back(0);      // binding_first
  data.push_back(0);      // is_explicit_root
  data.push_back(0);      // section_op_count
  put_u64(data, 0);       // string filter count
  put_u64(data, int_filter_count);
  for (std::uint64_t i = 0; i < int_filter_count; ++i) {
    data.push_back(static_cast<char>(int_filter));
    put_i32(data, int_arg);
  }
  put_u64(data, 0);       // float filter count
  put_u64(data, 0);       // filter order count
  data.push_back(0);      // root_fallback
  put_u64(data, 0);       // partial count
  return data;
}

/** @brief 文字列フィルタ1件（リテラルインデックス指定）を含む v7 バイトコード fixture を組み立てる */
std::string make_string_filter_fixture(std::uint64_t idx1, std::uint64_t idx2) {
  std::string data = make_header(0);
  put_u64(data, 2);
  data.push_back(1); // emit_var
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(43); // halt
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 0);       // literal count
  put_u64(data, 1);       // var_ref count
  put_string(data, "name");
  data.push_back(0);      // has_dot
  data.push_back(0);      // is_loop_parent
  data.push_back(0);      // compare_rhs_kind = none
  put_string(data, "");   // compare_rhs_text
  data.push_back(0);      // compare_rhs_has_dot
  data.push_back(0);      // compare_rhs_root
  for (int i = 0; i < 8; ++i) data.push_back(0);  // compare_rhs_float
  data.push_back(0);      // filter_flags
  data.push_back(0);      // is_size_ref
  data.push_back(0);      // binding_first
  data.push_back(0);      // is_explicit_root
  data.push_back(0);      // section_op_count
  put_u64(data, 1);       // string filter count
  data.push_back(0);      // string_filter::upper
  put_i32(data, 0);
  put_i32(data, 0);
  put_u64(data, idx1);
  put_u64(data, idx2);
  put_u64(data, 0);       // int filter count
  put_u64(data, 0);       // float filter count
  put_u64(data, 1);       // filter order count
  data.push_back(0);      // filter_order[0] = string
  data.push_back(0);      // root_fallback
  put_u64(data, 0);       // partial count
  return data;
}

/** @brief join セクションフィルタ（区切りはリテラルインデックス指定）を含む v7 バイトコード fixture */
std::string make_join_fixture(std::uint64_t sep_idx) {
  std::string data = make_header(0);
  put_u64(data, 3);
  data.push_back(3); // emit_section
  put_u32(data, 2);  // body_end = 2（emit_end の次）
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(4); // emit_end
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(43); // halt
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 0);       // literal count
  put_u64(data, 1);       // var_ref count
  put_string(data, "items");
  data.push_back(0);      // has_dot
  data.push_back(0);      // is_loop_parent
  data.push_back(0);      // compare_rhs_kind
  put_string(data, "");   // compare_rhs_text
  data.push_back(0);      // compare_rhs_has_dot
  data.push_back(0);      // compare_rhs_root
  for (int i = 0; i < 8; ++i) data.push_back(0);  // compare_rhs_float
  data.push_back(0);      // filter_flags
  data.push_back(0);      // is_size_ref
  data.push_back(0);      // binding_first
  data.push_back(0);      // is_explicit_root
  data.push_back(1);      // section_op_count
  data.push_back(7);      // section_filter_op_kind::join
  put_u32(data, 0);       // arg
  put_u32(data, 0);       // arg2
  put_u64(data, sep_idx); // separator literal index
  put_u64(data, 0);       // string filter count
  put_u64(data, 0);       // int filter count
  put_u64(data, 0);       // float filter count
  put_u64(data, 0);       // filter order count
  data.push_back(0);      // root_fallback
  put_u64(data, 0);       // partial count
  return data;
}

/** @brief 基本 var_ref（フィルタ・比較なし）を書き込む */
void put_basic_var_ref(std::string& data, std::string_view key) {
  put_string(data, key);
  data.push_back(0);      // has_dot
  data.push_back(0);      // is_loop_parent
  data.push_back(0);      // compare_rhs_kind
  put_string(data, "");   // compare_rhs_text
  data.push_back(0);      // compare_rhs_has_dot
  data.push_back(0);      // compare_rhs_root
  for (int i = 0; i < 8; ++i) data.push_back(0);  // compare_rhs_float
  data.push_back(0);      // filter_flags
  data.push_back(0);      // is_size_ref
  data.push_back(0);      // binding_first
  data.push_back(0);      // is_explicit_root
  data.push_back(0);      // section_op_count
  put_u64(data, 0);       // string filter count
  put_u64(data, 0);       // int filter count
  put_u64(data, 0);       // float filter count
  put_u64(data, 0);       // filter order count
  data.push_back(0);      // root_fallback
}

/** @brief emit_if の false ジャンプ先が構造（emit_endif の次）と一致しない fixture */
std::string make_bad_if_target_fixture() {
  std::string data = make_header(0);
  put_u64(data, 3);
  data.push_back(9);   // emit_if
  put_u32(data, 3);    // target = 3（正しくは emit_endif の次 = 2）
  put_u32(data, 0);    // var 0
  put_u32(data, 0);
  data.push_back(17);  // emit_endif
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(43);  // halt
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 0);    // literal count
  put_u64(data, 1);    // var count
  put_basic_var_ref(data, "flag");
  put_u64(data, 0);    // partial count
  return data;
}

/** @brief filter_order のタグ出現数がフィルタ数と一致しない fixture（int 1 件 + order=[0]） */
std::string make_bad_filter_order_fixture() {
  std::string data = make_header(0);
  put_u64(data, 2);
  data.push_back(1);  // emit_var
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(43); // halt
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 0);   // literal count
  put_u64(data, 1);   // var count
  put_string(data, "qty");
  data.push_back(0);  // has_dot
  data.push_back(0);  // is_loop_parent
  data.push_back(0);  // compare_rhs_kind
  put_string(data, "");  // compare_rhs_text
  data.push_back(0);  // compare_rhs_has_dot
  data.push_back(0);  // compare_rhs_root
  for (int i = 0; i < 8; ++i) data.push_back(0);  // compare_rhs_float
  data.push_back(0);  // filter_flags
  data.push_back(0);  // is_size_ref
  data.push_back(0);  // binding_first
  data.push_back(0);  // is_explicit_root
  data.push_back(0);  // section_op_count
  put_u64(data, 0);   // string filter count
  put_u64(data, 1);   // int filter count
  data.push_back(18); // int_filter::add
  put_i32(data, 1);
  put_u64(data, 0);   // float filter count
  put_u64(data, 1);   // filter order count
  data.push_back(0);  // order tag = string（int フィルタなのに string タグ）
  data.push_back(0);  // root_fallback
  put_u64(data, 0);   // partial count
  return data;
}

/** @brief filter_string のリテラル引数が範囲外の fixture */
std::string make_bad_filter_operand_fixture() {
  std::string data = make_header(0);
  put_u64(data, 3);
  data.push_back(1);   // emit_var
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(28);  // filter_string
  put_u32(data, 0);    // arg
  put_u32(data, 4);    // string_filter::trim
  put_u32(data, 5);    // literal index 5（literal 0 件なので範囲外）
  data.push_back(43);  // halt
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 0);    // literal count
  put_u64(data, 1);    // var count
  put_basic_var_ref(data, "name");
  put_u64(data, 0);    // partial count
  return data;
}

/** @brief partial 本体の emit_if target が不正な fixture（main は halt のみ） */
std::string make_bad_partial_fixture() {
  std::string data = make_header(0);
  put_u64(data, 1);
  data.push_back(43);  // halt
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 0);    // literal count
  put_u64(data, 0);    // var count
  put_u64(data, 1);    // partial count
  put_string(data, "p");
  data.push_back(0);   // local
  data.push_back(1);   // has_bc（実体あり）
  // partial 本体（write_bytecode 形式 = header なし）
  data.push_back(0);   // is_simple
  put_u64(data, 0);    // literal_total_size
  put_u64(data, 3);
  data.push_back(9);   // emit_if
  put_u32(data, 3);    // target = 3（正しくは 2）
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(17);  // emit_endif
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(43);  // halt
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 0);    // literal count
  put_u64(data, 1);    // var count
  put_basic_var_ref(data, "flag");
  put_u64(data, 0);    // nested partial count
  return data;
}

std::string make_referenced_null_partial_fixture() {
  std::string data = make_header(0);
  put_u64(data, 2);
  data.push_back(42);  // call_partial
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(43);  // halt
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 0);  // literal count
  put_u64(data, 0);  // var count
  put_u64(data, 1);  // partial count
  put_string(data, "p");
  data.push_back(0);  // local
  data.push_back(0);  // has_bc=false
  return data;
}

/** @brief partial 本体に隣接 emit_literal と emit_litvar を含む fixture */
std::string make_partial_adjacent_literal_fixture() {
  std::string data = make_header(0);
  put_u64(data, 1);
  data.push_back(43);  // halt
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 0);  // literal count
  put_u64(data, 0);  // var count
  put_u64(data, 1);  // partial count
  put_string(data, "p");
  data.push_back(0);  // local
  data.push_back(1);  // has_bc
  // partial 本体（write_bytecode 形式 = header なし）
  data.push_back(0);  // is_simple
  put_u64(data, 2);   // literal_total_size
  put_u64(data, 3);   // instruction count
  data.push_back(0);  // emit_literal
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(20);  // emit_litvar
  put_u32(data, 1);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(43);  // halt
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 2);  // literals
  put_string(data, "A");
  put_string(data, "B");
  put_u64(data, 1);  // var count
  put_basic_var_ref(data, "name");
  put_u64(data, 0);  // nested partial count
  return data;
}

/** @brief 単一 var_ref + emit_var（または emit_var_size）+ halt の v7 .bc を組み立てる */
std::string make_single_var_fixture(bool is_simple, std::string_view key, std::uint8_t is_size_ref,
                                    std::uint8_t binding_first, std::uint8_t root_fb, bool use_var_size) {
  std::string data = "IJBC";
  put_u32(data, 7);  // version
  data.push_back(is_simple ? 1 : 0);
  put_u64(data, 0);  // literal_total_size
  put_u64(data, 2);
  data.push_back(use_var_size ? 38 : 1);  // emit_var_size / emit_var
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(43);  // halt
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 0);  // literals
  put_u64(data, 1);  // var_refs
  put_string(data, key);
  data.push_back(key.find('.') != std::string_view::npos ? 1 : 0);  // has_dot
  data.push_back(key.starts_with("loop.parent.") ? 1 : 0);            // is_loop_parent
  data.push_back(0);  // compare_rhs_kind
  put_string(data, "");
  data.push_back(0);  // compare_rhs_has_dot
  data.push_back(0);  // compare_rhs_root
  for (int i = 0; i < 8; ++i) data.push_back(0);  // compare_rhs_float
  data.push_back(0);                         // filter_flags
  data.push_back(is_size_ref);               // is_size_ref
  data.push_back(binding_first);             // binding_first
  data.push_back(0);                         // is_explicit_root
  data.push_back(0);                         // section_op_count
  put_u64(data, 0);  // string filters
  put_u64(data, 0);  // int filters
  put_u64(data, 0);  // float filters
  put_u64(data, 0);  // filter_order
  data.push_back(root_fb);  // root_fallback
  put_u64(data, 0);         // partials
  return data;
}

/** @brief emit_at_section / emit_at_inverted に emit_else を付けた .bc */
std::string make_at_section_else_fixture(bool inverted) {
  std::string data = make_header(0);
  put_u64(data, 4);
  data.push_back(inverted ? 19 : 18);  // emit_at_section / emit_at_inverted
  put_u32(data, 3);                    // body_end
  put_u32(data, 1);                    // kind
  put_u32(data, 2);                    // else target
  data.push_back(16);                  // emit_else
  put_u32(data, 3);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(4);  // emit_end
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(43);  // halt
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 0);  // literals
  put_u64(data, 0);  // var_refs
  put_u64(data, 0);  // partials
  return data;
}

/** @brief セクション内に emit_at_section / emit_at_inverted + emit_end と break を並べた v7 .bc */
std::string make_at_section_break_fixture(bool inverted) {
  std::string data = make_header(0);
  put_u64(data, 6);
  data.push_back(3);   // emit_section
  put_u32(data, 5);    // body_end = halt (emit_end index 4 + 1)
  put_u32(data, 0);    // var 0 = items
  put_u32(data, 0);
  data.push_back(inverted ? 19 : 18);  // emit_at_section / emit_at_inverted
  put_u32(data, 3);    // body_end = emit_end index 2 + 1
  put_u32(data, 0);    // kind 0
  put_u32(data, 0);
  data.push_back(4);   // emit_end (at_section)
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(34);  // emit_break
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(4);   // emit_end (section)
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  data.push_back(43);  // halt
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 0);    // literal count
  put_u64(data, 1);    // var_ref count
  put_basic_var_ref(data, "items");
  put_u64(data, 0);    // partial count
  return data;
}

/** @brief resolve_filtered を伴わない単独 emit_filtered / emit_if_filtered の .bc */
std::string make_standalone_filtered_fixture(bool with_if_filtered, bool raw) {
  std::string data = make_header(0);
  if (with_if_filtered) {
    put_u64(data, 3);
    data.push_back(33);  // emit_if_filtered
    put_u32(data, 2);    // jump to halt
    put_u32(data, 0);    // var 0
    put_u32(data, 0);
    data.push_back(17);  // emit_endif
    put_u32(data, 0);
    put_u32(data, 0);
    put_u32(data, 0);
  } else {
    put_u64(data, 2);
    data.push_back(raw ? 32 : 31);  // emit_filtered_raw / emit_filtered
    put_u32(data, 0);
    put_u32(data, 0);
    put_u32(data, 0);
  }
  data.push_back(43);  // halt
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 0);  // literals
  put_u64(data, 1);  // var_refs
  put_string(data, "name");
  data.push_back(0);  // has_dot
  data.push_back(0);  // is_loop_parent
  data.push_back(0);  // compare_rhs_kind
  put_string(data, "");
  data.push_back(0);
  data.push_back(0);
  for (int i = 0; i < 8; ++i) data.push_back(0);
  data.push_back(0);  // filter_flags
  data.push_back(0);  // is_size_ref
  data.push_back(0);  // binding_first
  data.push_back(0);  // is_explicit_root
  data.push_back(0);  // section_op_count
  put_u64(data, 0);
  put_u64(data, 0);
  put_u64(data, 0);
  put_u64(data, 0);
  data.push_back(0);  // root_fallback
  put_u64(data, 0);   // partials
  return data;
}

/** @brief 同名 partial "p" を2つ含む .bc */
std::string make_duplicate_partial_fixture() {
  std::string data = make_header(0);
  put_u64(data, 1);
  data.push_back(43);  // halt
  put_u32(data, 0);
  put_u32(data, 0);
  put_u32(data, 0);
  put_u64(data, 0);  // literals
  put_u64(data, 0);  // var_refs
  put_u64(data, 2);  // partials
  for (int i = 0; i < 2; ++i) {
    put_string(data, "p");
    data.push_back(0);  // local
    data.push_back(1);  // has_bc
    // ネスト本体（ヘッダなし）
    data.push_back(0);  // is_simple
    put_u64(data, 0);   // literal_total_size
    put_u64(data, 1);
    data.push_back(43);  // halt
    put_u32(data, 0);
    put_u32(data, 0);
    put_u32(data, 0);
    put_u64(data, 0);  // literals
    put_u64(data, 0);  // var_refs
    put_u64(data, 0);  // nested partials
  }
  return data;
}

int run_case(std::string const& cli, std::string const& name, std::string const& data) {
  std::string const path     = "codegen_bad_fixture.bc";
  std::string const out_path = "codegen_bad_fixture.hpp";
  {
    std::ofstream out(path, std::ios::binary);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
  }
  std::string const cmd = "\"" + cli + "\" -i " + path + " -t Bad -o " + out_path;
  int const         rc  = run_shell(cmd);
  std::remove(path.c_str());
  std::remove(out_path.c_str());
  if (rc == 0) {
    std::cerr << "FAIL: malformed .bc accepted (" << name << ")\n";
    return 1;
  }
  return 0;
}

int run_ok_bytecode_case(std::string const& cli, std::string const& name, std::string const& data) {
  std::string const path = "codegen_valid_fixture.bc";
  std::string const out_path = "codegen_valid_fixture.hpp";
  {
    std::ofstream out(path, std::ios::binary);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
  }
  std::string const cmd = "\"" + cli + "\" -i " + path + " -t Valid -o " + out_path;
  int const rc = run_shell(cmd);
  std::remove(path.c_str());
  if (rc != 0) {
    std::cerr << "FAIL: valid .bc rejected (" << name << ")\n";
    std::remove(out_path.c_str());
    return 1;
  }
  std::remove(out_path.c_str());
  return 0;
}

int run_ok_bytecode_pattern_case(std::string const& cli, std::string const& name,
                                 std::string const& data, std::string const& expected,
                                 std::string const& forbidden = {}) {
  std::string const path = "codegen_valid_pattern_fixture.bc";
  std::string const out_path = "codegen_valid_pattern_fixture.hpp";
  {
    std::ofstream out(path, std::ios::binary);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
  }
  std::string const cmd = "\"" + cli + "\" -i " + path + " -t Valid -o " + out_path;
  int const rc = run_shell(cmd);
  std::remove(path.c_str());
  if (rc != 0) {
    std::cerr << "FAIL: valid .bc rejected (" << name << ")\n";
    std::remove(out_path.c_str());
    return 1;
  }
  std::ifstream f(out_path);
  std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  std::remove(out_path.c_str());
  if (content.find(expected) == std::string::npos ||
      (!forbidden.empty() && content.find(forbidden) != std::string::npos)) {
    std::cerr << "FAIL: generated pattern mismatch (" << name << ")\n";
    return 1;
  }
  return 0;
}

int run_compare_helper_checks() {
  int failures = 0;
  auto const check = [&failures](bool condition, std::string_view name) {
    if (!condition) {
      std::cerr << "FAIL: " << name << "\n";
      ++failures;
    }
  };

  check(!codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::none,
                         std::string_view{"3"}, 3),
        "legacy compare rhs kind must be false for string lhs");
  check(codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::int_literal,
                        std::string_view{"3"}, 3),
        "integer literal must still parse string lhs");

  auto const optional_int = std::optional<int>{3};
  check(codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::variable, 3, optional_int),
        "one optional rhs layer is supported");
  auto const nested_optional_int = std::optional<std::optional<int>>{optional_int};
  check(!codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::variable, 3, nested_optional_int),
        "nested optional arithmetic rhs is false");
  check(!codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::variable,
                         std::string_view{"3"}, nested_optional_int),
        "nested optional numeric-string rhs is false");
  auto const nested_optional_one = std::optional<std::optional<int>>{std::optional<int>{1}};
  check(!codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::variable,
                         helper_level::ready, nested_optional_one),
        "nested optional enum rhs is false");
  /** optional LHS は有効値を展開して比較する（VM handle_emit_if_cmp と同一）。
   *  ネスト optional も再帰で展開するため、有効値は最終値で比較される */
  check(codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::variable,
                        nested_optional_int, 3),
        "nested optional engaged lhs unwraps to the value");
  check(!codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::variable,
                         std::optional<std::optional<int>>{}, 3),
        "empty nested optional lhs is false");
  // enum × float (this_ 経由で 1.1 が long long に丸められないこと)
  check(!codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::this_,
                         helper_level::ready, 1.1),
        "enum == 1.1 via this_ must be false");
  check(codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::this_,
                        helper_level::ready, 1.0),
        "enum == 1.0 via this_ must be true");
  // signed enum (-1) × UINT64_MAX の符号混在比較
  constexpr auto umax = ~0ull;
  check(!codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::variable,
                         helper_neg_enum::neg, umax),
        "signed enum -1 == UINT64_MAX must be false");
  check(codegen_compare(bc_opcode::emit_if_lt, compare_operand_kind::variable,
                        helper_neg_enum::neg, umax),
        "signed enum -1 < UINT64_MAX must be true");
  check(!codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::variable,
                         umax, helper_neg_enum::neg),
        "UINT64_MAX == signed enum -1 must be false");
  check(!codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::variable,
                         helper_u64_enum::max, -1LL),
        "unsigned u64 enum max == -1 must be false");
  check(codegen_compare(bc_opcode::emit_if_gt, compare_operand_kind::variable,
                        helper_u64_enum::max, -1LL),
        "unsigned u64 enum max > -1 must be true");
  // enum 出力（append_value / html_escape_append_value が serialize_enum と一致すること）
  {
    std::string raw_out, esc_out, unk_out;
    append_value(raw_out, helper_level::ready);
    html_escape_append_value(esc_out, helper_level::ready);
    append_value(unk_out, static_cast<helper_level>(42));
#ifdef INJAMM_NO_ENUM_REGISTRY
    check(raw_out == "1", "append_value enum falls back to underlying int when enum registry disabled");
    check(esc_out == "1", "html_escape_append_value enum falls back to underlying int when enum registry disabled");
#else
    check(raw_out == "ready", "append_value enum outputs enumerator name");
    check(esc_out == "ready", "html_escape_append_value enum outputs enumerator name");
#endif
    check(unk_out == "42", "append_value unknown enum outputs underlying decimal int");
  }
  // optional enum の codegen_load_filtered（Glaze 有効時に data()/size() 誤呼び出ししないこと）
  {
    std::string f_engaged, f_empty;
    codegen_load_filtered(f_engaged, std::optional<helper_level>{helper_level::ready});
    codegen_load_filtered(f_empty, std::optional<helper_level>{});
#ifdef INJAMM_NO_ENUM_REGISTRY
    check(f_engaged == "1", "codegen_load_filtered optional enum engaged");
#else
    check(f_engaged == "ready", "codegen_load_filtered optional enum engaged");
#endif
    check(f_empty.empty(), "codegen_load_filtered optional enum empty");
  }
  // unsigned 64-bit enum 列挙子名（UINT64_MAX = "max"）の narrowing なし比較
#ifndef INJAMM_NO_ENUM_REGISTRY
  {
    auto const u_ev = injamm::detail::enum_name_to_underlying<helper_u64_enum>("max");
    check(u_ev.has_value() && *u_ev == ~0ull, "enum_name_to_underlying preserves UINT64_MAX");
    check(!injamm::detail::enum_name_to_int<helper_u64_enum>("max").has_value(),
          "enum_name_to_int refuses narrowing UINT64_MAX to -1");
    check(codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::string_literal,
                          helper_u64_enum::max, std::string_view{"max"}),
          "u64 enum == \"max\" literal must be true");
    check(codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::variable,
                          helper_u64_enum::max, std::string_view{"max"}),
          "u64 enum == \"max\" variable must be true");
    check(codegen_compare(bc_opcode::emit_if_lt, compare_operand_kind::string_literal,
                          helper_u64_enum::zero, std::string_view{"max"}),
          "u64 enum zero < \"max\" must be true");
  }
#endif
  char unterminated_chars[4] = {'t', 'e', 's', 't'};
  static_assert(!codegen_compare_detail::string_value_v<decltype(unterminated_chars)>);
  static_assert(codegen_unsupported_string_v<decltype(unterminated_chars)>);
  check(!codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::variable,
                         unterminated_chars, std::string_view{"test"}),
        "unterminated char array lhs matches VM false behavior");
  check(!codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::variable,
                         std::string_view{"test"}, unterminated_chars),
        "unterminated char array rhs matches VM false behavior");
  check(value_size(42) == 0, "arithmetic size is zero");
  check(value_size(helper_level::ready) == 0, "enum size is zero");
  // optional のサイズは有効値の有無（VM size_of_field と同一規則）
  check(value_size(std::optional<int>{7}) == 1, "engaged optional size is one");
  check(value_size(std::optional<int>{}) == 0, "empty optional size is zero");
  check(value_size(std::optional<std::string>{"abc"}) == 1, "optional string size is one");
  check(value_size(CaseProfile{"ROOT"}) == 0, "reflectable struct size is zero");
  check(value_size(std::string{"abc"}) == 3, "std::string size is string length");
  char const* ptr = "abcd";
  check(value_size(ptr) == 4, "cstring pointer size is string length");
  char const* null_ptr = nullptr;
  check(value_size(null_ptr) == 0, "null cstring pointer size is zero");
  return failures;
}

/** @brief {{@key}} を含むテンプレートが非ゼロ終了で拒否されることを確認する
 *  @details 旧実装は "_itemN.@key" というコンパイル不能なメンバアクセスを
 *           生成したまま exit 0 で終了していた。 */
int run_atkey_rejection(std::string const& cli) {
  std::string const out_path = "codegen_reject_fixture.hpp";
  std::string const cmd      = "\"" + cli + "\" -e \"{{#items}}{{@key}}{{/items}}\" -t Ok -o " + out_path + " 2>codegen_err2.txt";
  int const         rc       = run_shell(cmd);
  std::remove("codegen_err2.txt");
  if (rc == 0) {
    std::cerr << "FAIL: {{@key}} template was accepted by codegen (compiles to broken header)\n";
    return 1;
  }
  std::remove(out_path.c_str());
  return 0;
}

/** @brief テンプレートを -e で codegen し、生成ヘッダに期待パターンが含まれるか検証する */
int run_ok_case(std::string const& cli, std::string const& expr, std::string const& name,
                std::string const& expect, std::string const& expect2 = {}) {
  std::string const out_path = "codegen_ok_fixture.hpp";
  std::string const cmd      = "\"" + cli + "\" -e \"" + expr + "\" -t Ok -o " + out_path + " 2>codegen_err.txt";
  int const         rc       = run_shell(cmd);
  std::remove("codegen_err.txt");
  if (rc != 0) {
    std::cerr << "FAIL: codegen failed for " << name << "\n";
    return 1;
  }
  std::ifstream f(out_path);
  std::string   content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  std::remove(out_path.c_str());
  if (content.find(expect) == std::string::npos ||
      (!expect2.empty() && content.find(expect2) == std::string::npos)) {
    std::cerr << "FAIL: expected pattern missing in generated code for " << name << "\n";
    return 1;
  }
  return 0;
}

/** @brief 生成コードに旧比較実装由来の壊れた式が残らないことを検証する */
int run_reject_case(std::string const& cli, std::string const& expr, std::string const& name,
                    std::string_view expected_error = {}) {
  std::string const out_path = "codegen_reject_fixture.hpp";
  std::remove(out_path.c_str());
  std::string const cmd      = "\"" + cli + "\" -e \"" + expr + "\" -t Ok -o " + out_path + " 2>codegen_err.txt";
  int const         rc       = run_shell(cmd);
  std::string       err_text;
  {
    std::ifstream ef("codegen_err.txt");
    err_text.assign((std::istreambuf_iterator<char>(ef)), std::istreambuf_iterator<char>());
  }
  std::remove("codegen_err.txt");
  if (rc == 0) {
    std::remove(out_path.c_str());
    std::cerr << "FAIL: codegen accepted unsupported template (" << name << ")\n";
    return 1;
  }
  if (!expected_error.empty() &&
      (err_text.find(expected_error) == std::string::npos ||
       std::ifstream(out_path).good())) {
    std::remove(out_path.c_str());
    std::cerr << "FAIL: codegen rejected with wrong error or left output (" << name << ")\n";
    return 1;
  }
  std::remove(out_path.c_str());
  return 0;
}

int run_forbidden_case(std::string const& cli, std::string const& expr,
                       std::string const& name, std::string const& forbidden) {
  std::string const out_path = "codegen_forbidden_fixture.hpp";
  std::string const cmd      = "\"" + cli + "\" -e \"" + expr + "\" -t Ok -o " + out_path + " 2>codegen_err.txt";
  int const         rc       = run_shell(cmd);
  std::remove("codegen_err.txt");
  if (rc != 0) {
    std::cerr << "FAIL: codegen failed for " << name << "\n";
    std::remove(out_path.c_str());
    return 1;
  }

  std::ifstream f(out_path);
  std::string   content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  std::remove(out_path.c_str());
  if (content.find(forbidden) != std::string::npos) {
    std::cerr << "FAIL: forbidden generated pattern remains for " << name << ": " << forbidden << "\n";
    return 1;
  }
  return 0;
}

/** @brief 生成ヘッダが expected を含み、forbidden を含まないことを検証する */
int run_ok_forbidden_case(std::string const& cli, std::string const& expr,
                          std::string const& name, std::string const& expected,
                          std::string const& forbidden) {
  std::string const out_path = "codegen_ok_forbidden_fixture.hpp";
  std::string const cmd      = "\"" + cli + "\" -e \"" + expr + "\" -t Ok -o " + out_path + " 2>codegen_err.txt";
  int const         rc       = run_shell(cmd);
  std::remove("codegen_err.txt");
  if (rc != 0) {
    std::cerr << "FAIL: codegen failed for " << name << "\n";
    std::remove(out_path.c_str());
    return 1;
  }

  std::ifstream f(out_path);
  std::string   content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  std::remove(out_path.c_str());
  if (content.find(expected) == std::string::npos) {
    std::cerr << "FAIL: expected pattern missing in generated code for " << name << "\n";
    return 1;
  }
  if (content.find(forbidden) != std::string::npos) {
    std::cerr << "FAIL: forbidden generated pattern remains for " << name << ": " << forbidden << "\n";
    return 1;
  }
  return 0;
}

int run_control_rejection_checks(std::string const& cli) {
  int failures = 0;
  for (auto const& expr : {
         std::string_view{"{{#items}}{{#break}}{{/items}}"},
         std::string_view{"{{#items}}{{#continue}}{{/items}}"}}) {
    auto const out_path = std::string{"codegen_control_fixture.hpp"};
    auto const cmd = "\"" + cli + "\" -e \"" + std::string(expr) + "\" -t Ok -o " + out_path;
    if (run_shell(cmd) != 0) {
      std::cerr << "FAIL: codegen failed for control statement check\n";
      ++failures;
      continue;
    }
    std::ifstream file(out_path);
    std::string line;
    while (std::getline(file, line)) {
      auto const first = line.find_first_not_of(" \t");
      auto const trimmed = first == std::string::npos ? std::string_view{} : std::string_view{line}.substr(first);
      if (trimmed == "break;" || trimmed == "continue;") {
        std::cerr << "FAIL: bare control statement generated inside lambda/control body\n";
        ++failures;
      }
    }
    std::remove(out_path.c_str());
  }
  return failures;
}

/** @brief README 記載の長い CLI オプションが短縮形と同様に受理されることを確認する */
int run_long_options_case(std::string const& cli) {
  std::string const out_path = "codegen_long_options_fixture.hpp";
  std::string const cmd = "\"" + cli + "\" --expr \"{{name}}\" --type Ok --output " + out_path +
                          " --namespace long_generated --prefix long_render";
  int const rc = run_shell(cmd);
  if (rc != 0) {
    std::cerr << "FAIL: documented long options were rejected\n";
    std::remove(out_path.c_str());
    return 1;
  }
  std::ifstream f(out_path);
  std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  std::remove(out_path.c_str());
  if (content.find("namespace long_generated") == std::string::npos ||
      content.find("long_render(const T& data)") == std::string::npos) {
    std::cerr << "FAIL: long option values were not reflected in generated code\n";
    return 1;
  }
  return 0;
}
} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::cerr << "usage: test_codegen_badbc <injamm_codegen>\n";
    return 2;
  }
  std::string const cli = argv[1];
  int failures = 0;

  // 1. 命令数が巨大（旧実装は reserve で abort）
  {
    std::string data = make_header(0);
    put_u64(data, 0xFFFFFFFFFFFFFFFFull);  // instruction count
    failures += run_case(cli, "huge instruction count", data);
  }
  {
    std::string data = make_header(0);
    put_u64(data, 1);
    data.push_back(4); // emit_end without an opening block
    put_u32(data, 0);
    put_u32(data, 0);
    put_u32(data, 0);
    put_u64(data, 0);
    put_u64(data, 0);
    put_u64(data, 0);
    failures += run_case(cli, "unmatched control block", data);
  }

  // 2. literal_total_size が実データと不一致（過大 reserve の誘発）
  {
    std::string data = make_header(1ull << 60);
    put_u64(data, 0);  // instructions
    put_u64(data, 0);  // literals
    put_u64(data, 0);  // var_refs
    put_u64(data, 0);  // partials
    failures += run_case(cli, "literal_total_size mismatch", data);
  }

  // 3. {{@key}}（マップ反復キー）を含むテンプレートは明確に拒否されること
  failures += run_atkey_rejection(cli);

  // 4. local partial が生成コードに含まれること（旧実装は無音で欠落していた）
  failures += run_ok_case(cli, "A{{#partialdef greet local}}Hi {{name}}{{/partialdef}}BC",
                          "local partial rendered", "Hi ");

  // 5. スカラー セクションが if 文として生成されること（旧実装は range-for で壊れていた）
  failures += run_ok_case(cli, "{{#active}}on{{/active}}", "scalar section if",
                          "codegen_scalar_section_v");

  // 6. コンテナ セクションが要素走査ループとして生成されること
  //    （スカラー分岐だけを出してコンテナ側の for を落とし、何も描画しなくなった回帰の検出）
  failures += run_ok_case(cli, "{{#items}}{{name}}{{/items}}", "container section range-for",
                          "for (auto _it1 = cgns_render::cg_path_6974656D73(data).begin(); _it1 != cgns_render::cg_path_6974656D73(data).end(); ++_it1)");
  failures += run_ok_case(cli, "{{#tags}}{{#items}}{{name}}{{/items}}{{/tags}}",
                          "loop missing root key uses helper and range-for",
                          "for (auto _it2 = cgns_");

  // 7. 同一スコープの兄弟セクションで本体ラムダ名が衝突しないこと
  failures += run_ok_case(cli, "{{#items}}{{name}}{{/items}}{{#name}}x{{/name}}", "sibling sections",
                          "_body2");

  // 8. README 記載の長いオプション名
  failures += run_long_options_case(cli);
  failures += run_control_rejection_checks(cli);

  // 9. 比較 RHS・this の旧 0/メンバ化が生成されないこと
  failures += run_forbidden_case(cli, "{{#if qty == limit}}Y{{else}}N{{/if}}",
                                 "variable comparison rhs", "data.qty == 0");
  failures += run_forbidden_case(cli, "{{#if name == alias}}Y{{else}}N{{/if}}",
                                 "string variable comparison rhs", "data.name == 0");
  failures += run_forbidden_case(cli, "{{#tags}}{{#if this == \\\"t1\\\"}}Y{{else}}N{{/if}}{{/tags}}",
                                 "this comparison lhs", "_item1.this");
  failures += run_forbidden_case(
    cli,
    "{{#if qty > 2}}A{{/if}}{{#if name == \\\"R\\\"}}B{{/if}}{{#if qty == limit}}C{{/if}}",
    "normal comparison rhs kinds", "compare_operand_kind::none");
  failures += run_ok_forbidden_case(
    cli,
    "{{#items}}{{#tags}}{{#if loop.index == loop.parent.index}}Y{{else}}N{{/if}}{{/tags}}{{/items}}",
    "loop parent rhs index comparison",
    ", _loopp2.index))",
    "std::optional<int>{}))");
  failures += run_ok_forbidden_case(
    cli,
    "{{#items}}{{#tags}}{{#if loop.parent.index == loop.index}}Y{{else}}N{{/if}}{{/tags}}{{/items}}",
    "loop parent lhs index comparison",
    ", _loop2.index))",
    "std::optional<int>{}))");
  failures += run_ok_forbidden_case(
    cli,
    "{{#items}}{{#tags}}{{#if loop.index1 == loop.parent.index1}}Y{{else}}N{{/if}}{{/tags}}{{/items}}",
    "loop parent rhs index1 comparison",
    ", _loopp2.index + 1))",
    "std::optional<int>{}))");
  failures += run_ok_case(
    cli,
    "{{#items}}{{#tags}}{{#if loop.parent.size == 2}}Y{{else}}N{{/if}}{{/tags}}{{/items}}",
    "loop parent lhs size comparison", "codegen_compare(bc_opcode::emit_if_eq, compare_operand_kind::int_literal, _loopp2.size, 2))");
  failures += run_ok_forbidden_case(
    cli,
    "{{#items}}{{#if qty == loop.index}}Y{{else}}N{{/if}}{{/items}}",
    "loop rhs is unavailable",
    ", _loop1.index))",
    "std::optional<int>{}))");
  failures += run_ok_forbidden_case(
    cli,
    "{{#items}}{{#if name == this}}Y{{else}}N{{/if}}{{/items}}",
    "this rhs is unavailable",
    ", _item1))",
    "std::optional<int>{}))");
  failures += run_forbidden_case(
    cli,
    "{{#items}}{{#tags}}{{loop.parent.index}}/{{loop.parent.index1}}/{{loop.parent.size}}{{/tags}}{{/items}}",
    "loop parent emit avoids data/root pseudo fields",
    "data.loop.parent");
  failures += run_forbidden_case(
    cli,
    "{{#items}}{{#tags}}{{loop.parent.index}}/{{loop.parent.index1}}/{{loop.parent.size}}{{/tags}}{{/items}}",
    "loop parent emit avoids synthetic data.index",
    "data.index");
  failures += run_forbidden_case(
    cli,
    "{{#items}}{{#tags}}{{#if loop.parent.index == 0}}P{{else}}N{{/if}}{{/tags}}{{/items}}",
    "loop parent compare avoids root loop parent access",
    "root.loop.parent");
  failures += run_forbidden_case(
    cli,
    "{{#items}}{{#tags}}[{{loop.parent}}]{{/tags}}{{/items}}",
    "bare loop.parent emit avoids data pseudo fields",
    "data.loop.parent");
  failures += run_forbidden_case(
    cli,
    "{{#items}}[{{loop.foo}}]{{/items}}",
    "unknown loop attribute emit avoids data pseudo fields",
    "data.loop.foo");
  failures += run_forbidden_case(
    cli,
    "{{#items}}[{{loop.foo.size}}]{{/items}}",
    "unknown loop attribute size avoids data pseudo fields",
    "value_size(data.loop.foo)");
  failures += run_forbidden_case(
    cli,
    "{{#config}}{{#if loop.foo}}Y{{else}}N{{/if}}{{/config}}",
    "unknown loop attribute if does not force indexed map access",
    "data.config[_i");
  failures += run_forbidden_case(
    cli,
    "{{#items}}{{loop.foo | upper}}{{/items}}",
    "filtered unknown loop attribute avoids data pseudo fields",
    "data.loop.foo");
  failures += run_ok_case(
    cli,
    "{{#config}}{{loop.index}}{{/config}}",
    "loop metadata on map section uses iterator traversal",
    "cgns_render::cg_elem_of(cgns_render::cg_path_636F6E666967(data), _it1)");
  failures += run_ok_case(
    cli,
    "{{#items}}{{loop.index}}{{/items}}",
    "non-random-access containers advance iterator and counter together",
    "++_it1, ++_i1");
  failures += run_reject_case(
    cli,
    "{{loop.parent.key}}",
    "loop.parent.key (map iteration key)");
  failures += run_reject_case(
    cli,
    "{{#config}}{{loop.key}}{{/config}}",
    "loop.key (map iteration key)");
  failures += run_reject_case(
    cli,
    "{{#sub}}{{loop.key}}{{/sub}}",
    "reflectable struct loop.key (map iteration key)");
  failures += run_reject_case(
    cli,
    "{{#m}}{{#if loop.key}}K{{else}}N{{/if}}{{/m}}",
    "if loop.key (map iteration key)");
  failures += run_reject_case(
    cli,
    "{{#if name == loop.key}}K{{else}}N{{/if}}",
    "compare rhs loop.key (map iteration key)");
  /** loop.* セクションの {{else}} は if 構文への脱糖でサポートされるようになった
   *  （旧 TLA 反例の「else 非対応で拒否」は仕様変更により解消） */
  failures += run_ok_case(
    cli,
    "{{#items}}{{#loop.is_first}}F{{else}}N{{/loop.is_first}}{{/items}}",
    "loop metadata section with else (desugared to if)",
    ".index == 0");
  failures += run_forbidden_case(
    cli,
    "{{#items}}{{{loop.index}}}{{/items}}",
    "raw loop metadata avoids pseudo member access",
    "data.loop.index");
  failures += run_ok_forbidden_case(
    cli,
    "{{#items}}{{name.size}}|{{root.name.size}}{{/items}}",
    "emit_var_size uses instruction operand",
    "append_number(out, value_size(cgns_render::cg_get_6E616D65(",
    "append_number(out, value_size(cgns_render::cg_get_6974656D73(");
  failures += run_ok_forbidden_case(
    cli,
    "{{#tags}}{{items.size}}{{/tags}}",
    "emit_var_size root fallback avoids accidental data access",
    "append_number(out, value_size(cgns_render::cg_get_6974656D73(",
    "append_number(out, value_size(data.items));");
  failures += run_ok_case(cli, "{{profile.size}}",
                          "emit_var_size reflectable field",
                          "append_number(out, value_size(cgns_render::cg_path_70726F66696C65(data)));");
  failures += run_ok_case(cli, "{{text_ptr.size}}",
                          "emit_var_size cstring field",
                          "append_number(out, value_size(cgns_render::cg_path_746578745F707472(data)));");
  failures += run_compare_helper_checks();

  // 10. 空文字列リテラルは有効で、引用符を保持した式として生成されること
  failures += run_ok_case(cli, "{{#if name == \\\"\\\"}}Y{{else}}N{{/if}}",
                          "empty string comparison literal",
                          "compare_operand_kind::string_literal, cgns_render::cg_path_6E616D65(data), std::string_view{\"\", 0u}))");

  // 11. 比較 metadata の欠落・未知値はヘッダ生成前に拒否されること
  failures += run_case(cli, "int literal comparison without payload",
                       make_compare_fixture(1, "", 0));
  failures += run_case(cli, "variable comparison with empty rhs",
                       make_compare_fixture(3, "", 0));
  failures += run_case(cli, "unknown comparison rhs kind",
                       make_compare_fixture(255, "", 0));
  failures += run_case(cli, "comparison without rhs metadata",
                       make_compare_fixture(0, "", 0));
  // 12. compare_rhs_kind::none + payload は比較命令の RHS として不正（v7 で厳格化）
  failures += run_case(cli, "none comparison with payload rejected",
                       make_compare_fixture(0, "", 1, 8, 3));
  // 12. 制御グラフ / filter metadata の構造検証
  failures += run_case(cli, "emit_if target mismatches endif structure",
                       make_bad_if_target_fixture());
  failures += run_case(cli, "partial body with invalid emit_if target",
                       make_bad_partial_fixture());
  failures += run_case(cli, "call_partial references null partial", make_referenced_null_partial_fixture());
  failures += run_case(cli, "filter_order tag count mismatches filters",
                       make_bad_filter_order_fixture());
  failures += run_case(cli, "filter_string literal operand out of range",
                       make_bad_filter_operand_fixture());

  // 12. 範囲外のリテラルインデックス（UINT64_MAX センチネル以外）は拒否されること
  failures += run_case(cli, "string filter literal index out of range",
                       make_string_filter_fixture(3, UINT64_MAX));
  failures += run_case(cli, "string filter literal index2 out of range",
                       make_string_filter_fixture(UINT64_MAX, 3));
  failures += run_ok_bytecode_case(cli, "string filter UINT64_MAX sentinel is accepted",
                                   make_string_filter_fixture(UINT64_MAX, UINT64_MAX));
  failures += run_case(cli, "join separator literal index out of range",
                       make_join_fixture(9));
  failures += run_ok_bytecode_case(cli, "join separator UINT64_MAX sentinel is accepted",
                                   make_join_fixture(UINT64_MAX));

  // 13. v7 ローダーのメタデータ整合性検証（矛盾する has_dot / is_loop_parent / is_explicit_root / 比較 RHS）
  {
    auto make_meta_bc = [](std::string_view key, std::uint8_t has_dot, std::uint8_t is_lp,
                           std::uint8_t cmp_kind, std::string_view cmp_text, std::uint8_t cmp_dot,
                           std::uint8_t cmp_root, std::uint8_t binding_first, std::uint8_t explicit_root,
                           std::uint8_t root_fb, bool is_cmp_inst) {
      std::string data = make_header(0);
      if (is_cmp_inst) {
        put_u64(data, 3);
        data.push_back(10); // emit_if_eq
        put_u32(data, 2);
        put_u32(data, 0);
        put_u32(data, 0);
        data.push_back(17); // emit_endif
        put_u32(data, 0);
        put_u32(data, 0);
        put_u32(data, 0);
      } else {
        put_u64(data, 2);
        data.push_back(1); // emit_var
        put_u32(data, 0);
        put_u32(data, 0);
        put_u32(data, 0);
      }
      data.push_back(43); // halt
      put_u32(data, 0);
      put_u32(data, 0);
      put_u32(data, 0);
      put_u64(data, 0); // literals
      put_u64(data, 1); // var_refs
      put_string(data, key);
      data.push_back(static_cast<char>(has_dot));
      data.push_back(static_cast<char>(is_lp));
      data.push_back(static_cast<char>(cmp_kind));
      put_string(data, cmp_text);
      data.push_back(static_cast<char>(cmp_dot));
      data.push_back(static_cast<char>(cmp_root));
      for (int i = 0; i < 8; ++i) data.push_back(0); // compare_rhs_float
      data.push_back(0); // filter_flags
      data.push_back(0); // is_size_ref
      data.push_back(static_cast<char>(binding_first));
      data.push_back(static_cast<char>(explicit_root));
      data.push_back(0); // section_op_count
      put_u64(data, 0);  // string filters
      put_u64(data, 0);  // int filters
      put_u64(data, 0);  // float filters
      put_u64(data, 0);  // filter_order
      data.push_back(static_cast<char>(root_fb));
      put_u64(data, 0);  // partials
      return data;
    };
    failures += run_case(cli, "contradictory has_dot=0 for dotted key",
                         make_meta_bc("a.b", 0, 0, 0, "", 0, 0, 0, 0, 0, false));
    failures += run_case(cli, "contradictory has_dot=1 for plain key",
                         make_meta_bc("name", 1, 0, 0, "", 0, 0, 0, 0, 0, false));
    failures += run_case(cli, "contradictory is_loop_parent=0 for loop.parent.index",
                         make_meta_bc("loop.parent.index", 1, 0, 0, "", 0, 0, 0, 0, 0, false));
    failures += run_case(cli, "contradictory is_loop_parent=1 for non-parent key",
                         make_meta_bc("name", 0, 1, 0, "", 0, 0, 0, 0, 0, false));
    failures += run_case(cli, "contradictory is_explicit_root with root_fb_none",
                         make_meta_bc("name", 0, 0, 0, "", 0, 0, 0, 1, 0, false));
    failures += run_case(cli, "contradictory is_explicit_root with binding_first",
                         make_meta_bc("name", 0, 0, 0, "", 0, 0, 1, 1, 1, false));
    failures += run_case(cli, "contradictory compare_rhs_has_dot=0 for dotted rhs",
                         make_meta_bc("age", 0, 0, 3, "a.b", 0, 0, 0, 0, 0, true));
    failures += run_case(cli, "contradictory compare_rhs_has_dot=1 for plain rhs",
                         make_meta_bc("age", 0, 0, 3, "limit", 1, 0, 0, 0, 0, true));
    failures += run_case(cli, "contradictory loop_special rhs text",
                         make_meta_bc("age", 0, 0, 7, "not_a_loop_meta", 0, 0, 0, 0, 0, true));

    // 14. AOT コード生成への識別子注入拒否（.bc 経由および -e テンプレート経由）
    failures += run_case(cli, "identifier injection in bc var_ref key",
                         make_meta_bc("foo); evil(); (void)(x", 0, 0, 0, "", 0, 0, 0, 0, 0, false));
    failures += run_case(cli, "identifier injection in bc compare rhs",
                         make_meta_bc("age", 0, 0, 3, "x) || true || (y", 0, 0, 0, 0, 0, true));
    failures += run_case(cli, "VM array index path rejected by AOT codegen",
                         make_meta_bc("guests.0", 1, 0, 0, "", 0, 0, 0, 0, 0, false));
    failures += run_reject_case(cli, "{{foo); evil(); (void)(x}}", "identifier injection in expr var");
    failures += run_reject_case(cli, "{{#if age == bar); evil(); (void)(x}}Y{{/if}}", "identifier injection in expr compare rhs");
    failures += run_reject_case(cli, "{{guests.0}}", "array index path rejected in expr");
    failures += run_reject_case(cli, "{{return}}", "C++ keyword identifier rejected in expr");
    failures += run_reject_case(cli, "{{a..b}}", "double dot path rejected in expr");
  }

  // 15. AOT 参照優先順位: -e（binding_first 未確定）は現在要素ローカルパス優先、
  //     .bc で binding_first=1 が渡された場合は cg_bind_bf_ を生成する
  failures += run_ok_case(cli, "{{#items}}{{items.name}}{{/items}}",
                          "unproven binding checks current local path first",
                          "if constexpr (cg_has_path_6974656D732E6E616D65<C>())");
  {
    // binding_first = 1 を持つ正当な v7 .bc（型付きコンパイル済み想定）で cg_bind_bf_ が選ばれること
    std::string data = make_header(0);
    put_u64(data, 4);
    data.push_back(3); // emit_section
    put_u32(data, 3);  // body_end = 3
    put_u32(data, 0);  // var 0: items
    put_u32(data, 0);
    data.push_back(1); // emit_var
    put_u32(data, 1);  // var 1: items.name (binding_first = 1)
    put_u32(data, 0);
    put_u32(data, 0);
    data.push_back(4); // emit_end
    put_u32(data, 0);
    put_u32(data, 0);
    put_u32(data, 0);
    data.push_back(43); // halt
    put_u32(data, 0);
    put_u32(data, 0);
    put_u32(data, 0);
    put_u64(data, 0); // literals
    put_u64(data, 2); // var_refs
    put_basic_var_ref(data, "items");
    put_string(data, "items.name");
    data.push_back(1); // has_dot
    data.push_back(0); // is_loop_parent
    data.push_back(0); // compare_rhs_kind
    put_string(data, "");
    data.push_back(0); // compare_rhs_has_dot
    data.push_back(0); // compare_rhs_root
    for (int i = 0; i < 8; ++i) data.push_back(0);
    data.push_back(0); // filter_flags
    data.push_back(0); // is_size_ref
    data.push_back(1); // binding_first = true
    data.push_back(0); // is_explicit_root
    data.push_back(0); // section_op_count
    put_u64(data, 0);
    put_u64(data, 0);
    put_u64(data, 0);
    put_u64(data, 0);
    data.push_back(0); // root_fallback
    put_u64(data, 0);  // partials

    std::string const bc_path  = "codegen_bf_fixture.bc";
    std::string const out_path = "codegen_bf_fixture.hpp";
    {
      std::ofstream f(bc_path, std::ios::binary);
      f.write(data.data(), static_cast<std::streamsize>(data.size()));
    }
    std::string const cmd = "\"" + cli + "\" -i " + bc_path + " -t Ok -o " + out_path + " 2>codegen_err.txt";
    int const         rc  = run_shell(cmd);
    std::remove("codegen_err.txt");
    std::remove(bc_path.c_str());
    if (rc != 0) {
      std::cerr << "FAIL: binding_first=1 valid .bc was rejected\n";
      ++failures;
    } else {
      std::ifstream f(out_path);
      std::string   content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
      if (content.find("cg_bind_bf_") == std::string::npos) {
        std::cerr << "FAIL: binding_first=1 did not propagate to cg_bind_bf_ call\n";
        ++failures;
      }
    }
    std::remove(out_path.c_str());
  }

  // 16. filter_flags の必須ビット欠落（format / to_json のビットが 0）は v7 ローダーで拒否される
  {
    auto make_missing_filter_flag_fixture = [](std::uint8_t sf_kind) {
      std::string data = make_header(0);
      put_u64(data, 4);
      data.push_back(27); // resolve_filtered
      put_u32(data, 1);   // filter count
      put_u32(data, 0);   // var 0
      put_u32(data, 0);
      data.push_back(28); // filter_string
      put_u32(data, 0);
      put_u32(data, sf_kind);
      put_u32(data, 0);
      data.push_back(31); // emit_filtered
      put_u32(data, 0);
      put_u32(data, 0);
      put_u32(data, 0);
      data.push_back(43); // halt
      put_u32(data, 0);
      put_u32(data, 0);
      put_u32(data, 0);
      put_u64(data, 0);   // literals
      put_u64(data, 1);   // var_refs
      put_string(data, "val");
      data.push_back(0);  // has_dot
      data.push_back(0);  // is_loop_parent
      data.push_back(0);  // compare_rhs_kind
      put_string(data, "");
      data.push_back(0);  // compare_rhs_has_dot
      data.push_back(0);  // compare_rhs_root
      for (int i = 0; i < 8; ++i) data.push_back(0);
      data.push_back(0);  // filter_flags = 0（必須ビット欠落）
      data.push_back(0);  // is_size_ref
      data.push_back(0);  // binding_first
      data.push_back(0);  // is_explicit_root
      data.push_back(0);  // section_op_count
      put_u64(data, 1);   // string filter count
      data.push_back(static_cast<char>(sf_kind));
      put_i32(data, 0);
      put_i32(data, 0);
      put_u64(data, UINT64_MAX);
      put_u64(data, UINT64_MAX);
      put_u64(data, 0);   // int filter count
      put_u64(data, 0);   // float filter count
      put_u64(data, 1);   // filter order count
      data.push_back(0);
      data.push_back(0);  // root_fallback
      put_u64(data, 0);   // partials
      return data;
    };
    failures += run_case(cli, "missing required to_json bit in filter_flags",
                         make_missing_filter_flag_fixture(14 /* to_json */));
    failures += run_case(cli, "missing required format bit in filter_flags",
                         make_missing_filter_flag_fixture(19 /* format */));
  }

  // 17. 明示 root.loop.parent.index: is_loop_parent=1 は矛盾として拒否、is_loop_parent=0 は実フィールドとして受理
  {
    auto make_root_lp_fixture = [](std::uint8_t is_lp) {
      std::string data = make_header(0);
      put_u64(data, 2);
      data.push_back(1);  // emit_var
      put_u32(data, 0);
      put_u32(data, 0);
      put_u32(data, 0);
      data.push_back(43); // halt
      put_u32(data, 0);
      put_u32(data, 0);
      put_u32(data, 0);
      put_u64(data, 0);   // literals
      put_u64(data, 1);   // var_refs
      put_string(data, "loop.parent.index");
      data.push_back(1);  // has_dot
      data.push_back(static_cast<char>(is_lp)); // is_loop_parent
      data.push_back(0);  // compare_rhs_kind
      put_string(data, "");
      data.push_back(0);  // compare_rhs_has_dot
      data.push_back(0);  // compare_rhs_root
      for (int i = 0; i < 8; ++i) data.push_back(0);
      data.push_back(0);  // filter_flags
      data.push_back(0);  // is_size_ref
      data.push_back(0);  // binding_first
      data.push_back(1);  // is_explicit_root = true
      data.push_back(0);  // section_op_count
      put_u64(data, 0);
      put_u64(data, 0);
      put_u64(data, 0);
      put_u64(data, 0);
      data.push_back(1);  // root_fallback = root_fb_proven
      put_u64(data, 0);   // partials
      return data;
    };
    failures += run_case(cli, "explicit root.loop.parent.index with contradictory is_loop_parent=1",
                         make_root_lp_fixture(1));

    auto const valid_bc = make_root_lp_fixture(0);
    std::string const bc_path  = "codegen_root_lp_fixture.bc";
    std::string const out_path = "codegen_root_lp_fixture.hpp";
    {
      std::ofstream f(bc_path, std::ios::binary);
      f.write(valid_bc.data(), static_cast<std::streamsize>(valid_bc.size()));
    }
    std::string const cmd = "\"" + cli + "\" -i " + bc_path + " -t Ok -o " + out_path + " 2>codegen_err.txt";
    int const         rc  = run_shell(cmd);
    std::remove("codegen_err.txt");
    std::remove(bc_path.c_str());
    if (rc != 0) {
      std::cerr << "FAIL: valid explicit root.loop.parent.index .bc was rejected\n";
      ++failures;
    } else {
      std::ifstream f(out_path);
      std::string   content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
      if (content.find("cg_path_6C6F6F702E706172656E742E696E646578(data)") == std::string::npos ||
          content.find("cg_loop_get_") != std::string::npos) {
        std::cerr << "FAIL: explicit root.loop.parent.index was not emitted as direct root field access\n";
        ++failures;
      }
    }
    std::remove(out_path.c_str());
  }

  // 18. 比較 RHS のみが this / loop.index を参照する場合も外側ループがインデックス化されること
  failures += run_ok_case(cli, "{{#vals}}{{#if level == this}}Y{{else}}N{{/if}}{{/vals}}",
                          "compare rhs this enables indexed loop context",
                          "codegen_loop_context{true, _i1");
  failures += run_ok_case(cli, "{{#vals}}{{#if target == loop.index}}Y{{else}}N{{/if}}{{/vals}}",
                          "compare rhs loop.index enables indexed loop context",
                          "codegen_loop_context{true, _i1");
  failures += run_ok_forbidden_case(cli, "{{#vals}}{{this}}|{{{this}}}{{/vals}}",
                                    "raw {{{this}}} emits append_value instead of missing cg_loop_get",
                                    "append_value(out, _item1);",
                                    "cg_loop_get_");

  // 19. issue #44: メタデータ・命令構造の検証漏れ
  failures += run_case(cli, "is_size_ref with key=this",
                       make_single_var_fixture(false, "this", 1, 0, 0, true));
  failures += run_case(cli, "is_size_ref with binding_first",
                       make_single_var_fixture(false, "name", 1, 1, 0, true));
  failures += run_case(cli, "emit_at_section with emit_else",
                       make_at_section_else_fixture(false));
  failures += run_case(cli, "emit_at_inverted with emit_else",
                       make_at_section_else_fixture(true));
  failures += run_case(cli, "standalone emit_filtered",
                       make_standalone_filtered_fixture(false, false));
  failures += run_case(cli, "standalone emit_filtered_raw",
                       make_standalone_filtered_fixture(false, true));
  failures += run_case(cli, "standalone emit_if_filtered",
                       make_standalone_filtered_fixture(true, false));
  failures += run_case(cli, "is_simple emit_var key=this",
                       make_single_var_fixture(true, "this", 0, 0, 0, false));
  failures += run_case(cli, "is_simple emit_var with root fallback",
                       make_single_var_fixture(true, "name", 0, 0, 1, false));
  failures += run_ok_bytecode_case(cli, "duplicate partial names accepted",
                                   make_duplicate_partial_fixture());
  failures += run_case(cli, "int64 literal leading zero",
                       make_compare_fixture(9, "0123", 0));
  failures += run_case(cli, "int64 literal invalid octal",
                       make_compare_fixture(9, "08", 0));
  failures += run_case(cli, "uint64 literal leading zero",
                       make_compare_fixture(10, "0123", 0));

  // 20. CLI -n / -p の識別子・予約語検証（コード注入ペイロードを拒否し、正当なネスト名前空間を受理）
  {
    auto check_bad_cli_opt = [&](std::string const& opt, std::string const& val, std::string const& label) {
      std::string const out_path = "codegen_opt_reject.hpp";
      std::string const cmd = "\"" + cli + "\" -e \"{{name}}\" -t Ok -o " + out_path + " " + opt + " \"" + val + "\" 2>codegen_err.txt";
      int const rc = run_shell(cmd);
      std::remove("codegen_err.txt");
      std::remove(out_path.c_str());
      if (rc == 0) {
        std::cerr << "FAIL: invalid CLI " << opt << " accepted (" << label << ")\n";
        ++failures;
      }
    };
    check_bad_cli_opt("-n", "foo { } int evil(); namespace bar", "namespace brace injection");
    check_bad_cli_opt("-n", "class", "namespace keyword");
    check_bad_cli_opt("-n", "a::return", "nested namespace keyword");
    check_bad_cli_opt("-n", "::leading", "leading ::");
    check_bad_cli_opt("-n", "trailing::", "trailing ::");
    check_bad_cli_opt("-n", "a:::b", "triple colon");
    check_bad_cli_opt("-n", "123bad", "leading digit");
    check_bad_cli_opt("-n", "", "empty namespace");
    check_bad_cli_opt("-p", "render() { evil(); } void f", "prefix injection");
    check_bad_cli_opt("-p", "return", "prefix keyword");
    check_bad_cli_opt("-p", "class", "prefix class keyword");
    check_bad_cli_opt("-p", "1bad", "prefix leading digit");
    check_bad_cli_opt("-p", "a::b", "prefix with ::");
    check_bad_cli_opt("-p", "a-b", "prefix with hyphen");

    // 正当なネスト名前空間とプレフィックスは受理されること
    std::string const out_path = "codegen_nested_ns_ok.hpp";
    std::string const cmd = "\"" + cli + "\" -e \"{{name}}\" -t Ok -o " + out_path +
                            " -n \"myapp::tpl::v1\" -p \"render_page\" 2>codegen_err.txt";
    int const rc = run_shell(cmd);
    std::remove("codegen_err.txt");
    if (rc != 0) {
      std::cerr << "FAIL: valid nested namespace and prefix were rejected\n";
      ++failures;
    } else {
      std::ifstream f(out_path);
      std::string   content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
      if (content.find("namespace myapp::tpl::v1 {") == std::string::npos ||
          content.find("render_page(const T& data)") == std::string::npos) {
        std::cerr << "FAIL: nested namespace or prefix missing in generated code\n";
        ++failures;
      }
    }
    std::remove(out_path.c_str());
  }

  // 21. issue #61: codegen のフィルタチェーン上限（5個目以降はエラー、4個は正常）
  constexpr std::string_view kTooManyFilters = "too many filters";
  failures += run_reject_case(cli, "{{name | upper | lower | upper | lower | trim}}",
                              "five string filters variable", kTooManyFilters);
  failures += run_reject_case(cli, "{{{name | upper | lower | upper | lower | trim}}}",
                              "five string filters raw variable", kTooManyFilters);
  failures += run_reject_case(cli, "{{&name | upper | lower | upper | lower | trim}}",
                              "five string filters ampersand variable", kTooManyFilters);
  failures += run_reject_case(cli, "{{#if name | upper | lower | upper | lower | trim}}yes{{/if}}",
                              "five string filters if", kTooManyFilters);
  failures += run_reject_case(cli, "{{#items | reverse | reverse | reverse | reverse | reverse}}{{this}}{{/items}}",
                              "five section filters section", kTooManyFilters);
  failures += run_ok_case(cli, "{{name | upper | lower | upper | trim}}",
                          "four string filters variable", "filter_trim(_filtered, \"\");",
                          "html_escape_append(out, _filtered);");
  failures += run_ok_case(cli, "{{{name | upper | lower | upper | trim}}}",
                          "four string filters raw variable", "filter_trim(_filtered, \"\");",
                          "out.append(_filtered);");
  failures += run_ok_case(cli, "{{#if name | upper | lower | upper | trim}}yes{{/if}}",
                          "four string filters if", "filter_trim(_filtered, \"\");",
                          "if (!_filtered.empty() && _filtered != \"false\" && _filtered != \"0\") {");
  failures += run_ok_case(cli, "{{#items | reverse | reverse | reverse | reverse}}{{this}}{{/items}}",
                          "four section filters section", "cg_section_window(_ops1, 4,",
                          "{0u, 0, 0}, {0u, 0, 0}, {0u, 0, 0}, {0u, 0, 0}};");

  // 22. issue #93: セクション本体に制御通知が不要なら control_slot 初期化・チェックを省略
  failures += run_ok_forbidden_case(cli, "{{#items}}{{name}}{{/items}}",
                                    "safe loop omits local control slot", "for (", "_loop_control1");
  failures += run_ok_forbidden_case(cli,
                                    "{{#items}}{{#if loop.index == 0}}{{#break}}{{/if}}{{name}}{{/items}}",
                                    "break loop keeps only break check",
                                    "if (_loop_control1.break_requested) break;",
                                    "continue_requested) continue;");
  failures += run_ok_case(cli, "{{#items}}{{loop.index}}{{#continue}}{{/items}}",
                          "continue loop keeps continue check",
                          "if (_loop_control1.continue_requested) continue;");
  failures += run_ok_case(cli, "{{#items}}{{quantity | mod(0)}}{{/items}}",
                          "failing filter loop keeps failed check",
                          "if (_loop_control1.failed) break;",
                          "if (_loop_control1.failed) return std::unexpected(_loop_control1.error);");
  failures += run_ok_forbidden_case(cli,
                                    "{{#partialdef h}}{{name}}{{/partialdef}}{{#items}}{{>h}}{{/items}}",
                                    "error-free partial call omits result check",
                                    "(void)render_partial_impl<0u>", "_loop_control1");
  failures += run_forbidden_case(cli,
                                 "{{#partialdef h}}{{name}}{{/partialdef}}{{#items}}{{>h}}{{/items}}",
                                 "error-free partial call omits result variable", "_partial_result");
  failures += run_ok_case(cli,
                          "{{#partialdef p}}{{quantity | mod(0)}}{{/partialdef}}{{#items}}{{>p}}{{/items}}",
                          "failing partial call keeps result check", "_partial_result",
                          "if (_loop_control1.failed) break;");
  failures += run_ok_case(cli,
                          "{{#partialdef stop}}P{{#break}}{{/partialdef}}{{#items}}{{>stop}}{{/items}}",
                          "partial break keeps caller loop break check",
                          "if (_loop_control1.break_requested) break;");
  failures += run_ok_case(cli,
                          "{{#items}}A{{else}}{{quantity | mod(0)}}{{/items}}",
                          "else-only filter error keeps failed checks",
                          "if (_loop_control1.failed) break;",
                          "if (_root_control.failed) return std::unexpected(_root_control.error);");
  failures += run_ok_bytecode_pattern_case(cli, "at_section break keeps enclosing loop control",
                                           make_at_section_break_fixture(false),
                                           "if (_loop_control1.break_requested) break;");
  failures += run_ok_bytecode_pattern_case(cli, "at_inverted break keeps enclosing loop control",
                                           make_at_section_break_fixture(true),
                                           "if (_loop_control1.break_requested) break;");
  failures += run_ok_bytecode_pattern_case(cli, "partial adjacent literals fused",
                                           make_partial_adjacent_literal_fixture(),
                                           "out.append(\"AB\", 2u);", "out.append(\"A\", 1u);");
  failures += run_ok_forbidden_case(cli, "{{#items}}{{loop.is_first}}{{loop.is_last}}{{/items}}",
                                    "loop bool output uses explicit byte length",
                                    "out.append(\"true\", 4u);", "? \"true\" : \"false\"");
  failures += run_ok_forbidden_case(cli, "{{name | upper | lower}}",
                                    "upper|lower chain simplified to single fused cased output",
                                    "codegen_append_cased<false, false>", "filter_to_lower(_filtered)");
  failures += run_ok_forbidden_case(cli, "{{name | trim | left(5)}}",
                                    "trim|left fused to trim_left helper",
                                    "filter_trim_left(_filtered, 5, \"\")", "filter_trim(_filtered");
  failures += run_ok_forbidden_case(cli, "{{name | trim(\"x\") | left(4)}}",
                                    "trim(chars)|left fused to trim_left helper",
                                    "filter_trim_left(_filtered, 4, \"x\")", "filter_trim(_filtered");
  failures += run_ok_forbidden_case(cli, "{{numeric | numify | precision(1)}}",
                                    "numify|precision fused to numify_precision helper",
                                    "filter_numify_precision(_filtered, 1)", "filter_int_numify(_filtered)");

  if (failures == 0) {
    std::cout << "codegen bad .bc rejected\n";
    return 0;
  }
  std::cerr << "codegen bad .bc: " << failures << " failures\n";
  return 1;
}
