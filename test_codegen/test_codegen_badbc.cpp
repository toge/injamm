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

namespace {
enum class helper_level : int { none, ready };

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

int run_case(std::string const& cli, std::string const& name, std::string const& data) {
  std::string const path     = "codegen_bad_fixture.bc";
  std::string const out_path = "codegen_bad_fixture.hpp";
  {
    std::ofstream out(path, std::ios::binary);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
  }
  std::string const cmd = "\"" + cli + "\" -i " + path + " -t Bad -o " + out_path;
  int const         rc  = std::system(cmd.c_str());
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
  int const rc = std::system(cmd.c_str());
  std::remove(path.c_str());
  if (rc != 0) {
    std::cerr << "FAIL: valid .bc rejected (" << name << ")\n";
    std::remove(out_path.c_str());
    return 1;
  }
  std::remove(out_path.c_str());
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
  int const         rc       = std::system(cmd.c_str());
  std::remove("codegen_err2.txt");
  if (rc == 0) {
    std::cerr << "FAIL: {{@key}} template was accepted by codegen (compiles to broken header)\n";
    return 1;
  }
  std::remove(out_path.c_str());
  return 0;
}

/** @brief テンプレートを -e で codegen し、生成ヘッダに期待パターンが含まれるか検証する */
int run_ok_case(std::string const& cli, std::string const& expr, std::string const& name, std::string const& expect) {
  std::string const out_path = "codegen_ok_fixture.hpp";
  std::string const cmd      = "\"" + cli + "\" -e \"" + expr + "\" -t Ok -o " + out_path + " 2>codegen_err.txt";
  int const         rc       = std::system(cmd.c_str());
  std::remove("codegen_err.txt");
  if (rc != 0) {
    std::cerr << "FAIL: codegen failed for " << name << "\n";
    return 1;
  }
  std::ifstream f(out_path);
  std::string   content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  std::remove(out_path.c_str());
  if (content.find(expect) == std::string::npos) {
    std::cerr << "FAIL: expected pattern missing in generated code for " << name << "\n";
    return 1;
  }
  return 0;
}

/** @brief 生成コードに旧比較実装由来の壊れた式が残らないことを検証する */
int run_reject_case(std::string const& cli, std::string const& expr, std::string const& name) {
  std::string const out_path = "codegen_reject_fixture.hpp";
  std::string const cmd      = "\"" + cli + "\" -e \"" + expr + "\" -t Ok -o " + out_path + " 2>codegen_err.txt";
  int const         rc       = std::system(cmd.c_str());
  std::remove("codegen_err.txt");
  std::remove(out_path.c_str());
  if (rc == 0) {
    std::cerr << "FAIL: codegen accepted unsupported template (" << name << ")\n";
    return 1;
  }
  return 0;
}

int run_forbidden_case(std::string const& cli, std::string const& expr,
                       std::string const& name, std::string const& forbidden) {
  std::string const out_path = "codegen_forbidden_fixture.hpp";
  std::string const cmd      = "\"" + cli + "\" -e \"" + expr + "\" -t Ok -o " + out_path + " 2>codegen_err.txt";
  int const         rc       = std::system(cmd.c_str());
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
  int const         rc       = std::system(cmd.c_str());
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
    if (std::system(cmd.c_str()) != 0) {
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
  int const rc = std::system(cmd.c_str());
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
  failures += run_ok_case(cli, "A{{#partialdef greet local}}Hi {{name}}{{/partialdef}}B{{>greet}}C",
                          "local partial rendered", "Hi ");

  // 5. スカラー セクションが if 文として生成されること（旧実装は range-for で壊れていた）
  failures += run_ok_case(cli, "{{#active}}on{{/active}}", "scalar section if",
                          "codegen_scalar_section_v");

  // 6. コンテナ セクションが要素走査ループとして生成されること
  //    （スカラー分岐だけを出してコンテナ側の for を落とし、何も描画しなくなった回帰の検出）
  failures += run_ok_case(cli, "{{#items}}{{name}}{{/items}}", "container section range-for",
                          "for (auto _it1 = data.items.begin(); _it1 != data.items.end(); ++_it1)");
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
    "cgns_render::cg_elem_of(data.config, _it1)");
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
                          "append_number(out, value_size(data.profile));");
  failures += run_ok_case(cli, "{{text_ptr.size}}",
                          "emit_var_size cstring field",
                          "append_number(out, value_size(data.text_ptr));");
  failures += run_compare_helper_checks();

  // 10. 空文字列リテラルは有効で、引用符を保持した式として生成されること
  failures += run_ok_case(cli, "{{#if name == \\\"\\\"}}Y{{else}}N{{/if}}",
                          "empty string comparison literal",
                          "compare_operand_kind::string_literal, data.name, std::string_view{\"\", 0u}))");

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

  if (failures == 0) {
    std::cout << "codegen bad .bc rejected\n";
    return 0;
  }
  std::cerr << "codegen bad .bc: " << failures << " failures\n";
  return 1;
}
