/**
 * @file test_codegen_bcgen.cpp
 * @brief codegen live テスト用に外部 partial 等を含む .bc を生成する補助ツール
 *
 * @details テンプレート定義の local partial と、engine レジストリ経由の同名外部
 *          partial を共存させたバイトコードなどを保存する。
 */

#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

#include <injamm.hpp>
#include "codegen_case_types.hpp"

namespace {

int save_bc(injamm::detail::bytecode const& bc, char const* path) {
  if (bc.error.has_error()) {
    std::cerr << "compile failed: " << bc.error.message() << "\n";
    return 1;
  }
  std::ofstream out(path, std::ios::binary);
  if (!out) {
    std::cerr << "cannot open output: " << path << "\n";
    return 1;
  }
  if (injamm::save_bytecode(bc, out) != injamm::error_code::none) {
    std::cerr << "save failed\n";
    return 1;
  }
  return 0;
}

} // namespace

int main(int argc, char* argv[]) {
  if (argc != 3) {
    std::cerr << "usage: test_codegen_bcgen <local_ext|external_nested|null_duplicate> <output.bc>\n";
    return 1;
  }
  std::string_view const mode = argv[1];
  char const* const      path = argv[2];

  if (mode == "local_ext") {
    auto eng = injamm::engine<CaseData>{
        "{{#partialdef greeting local}}L{{name}}{{/partialdef}}|{{> greeting}}",
        {injamm::make_partial<CaseData>("greeting", "G{{name}}")}};
    return save_bc(eng.get_bytecode(), path);
  }
  if (mode == "external_nested") {
    auto eng = injamm::engine<CaseData>{
        "{{#partialdef other}}O{{/partialdef}}{{> ext}}",
        {injamm::make_partial<CaseData>("ext", "{{#partialdef sub}}S{{/partialdef}}{{> sub}}")}};
    return save_bc(eng.get_bytecode(), path);
  }
  if (mode == "null_duplicate") {
    injamm::detail::bytecode bc;
    bc.instructions.push_back({injamm::detail::bc_opcode::halt, 0, 0, 0});
    auto ok = injamm::make_partial<CaseData>("p", "OK");
    bc.partial_entries.push_back({"p", nullptr, false});
    bc.partial_entries.push_back({"p", ok.bc, false});
    return save_bc(bc, path);
  }

  std::cerr << "unknown mode: " << mode << "\n";
  return 1;
}
