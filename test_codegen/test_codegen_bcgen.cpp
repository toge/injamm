/**
 * @file test_codegen_bcgen.cpp
 * @brief codegen live テスト用に外部 partial を含む .bc を生成する補助ツール
 *
 * @details テンプレート定義の local partial と、engine レジストリ経由の同名外部
 *          partial を共存させたバイトコードを保存する。
 */

#include <fstream>
#include <iostream>
#include <string>

#include <injamm.hpp>
#include "codegen_case_types.hpp"

int main(int argc, char* argv[]) {
  if (argc != 2) {
    std::cerr << "usage: test_codegen_bcgen <output.bc>\n";
    return 1;
  }
  auto eng = injamm::engine<CaseData>{
      "{{#partialdef greeting local}}L{{name}}{{/partialdef}}|{{> greeting}}",
      {injamm::make_partial<CaseData>("greeting", "G{{name}}")}};
  auto const& bc = eng.get_bytecode();
  if (bc.error.has_error()) {
    std::cerr << "compile failed: " << bc.error.message() << "\n";
    return 1;
  }
  std::ofstream out(argv[1], std::ios::binary);
  if (!out) {
    std::cerr << "cannot open output: " << argv[1] << "\n";
    return 1;
  }
  if (injamm::save_bytecode(bc, out) != injamm::error_code::none) {
    std::cerr << "save failed\n";
    return 1;
  }
  return 0;
}
