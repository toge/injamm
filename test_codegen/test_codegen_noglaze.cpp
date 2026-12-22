/**
 * @file test_codegen_noglaze.cpp
 * @brief 生成された AOT ヘッダが Glaze ヘッダ非存在環境でもコンパイル・実行できることを検証する回帰テスト
 *
 * @details このターゲットは vcpkg の glaze / enchantum インクルードパスを意図的に持たない。
 *          生成ヘッダが <glaze/glaze.hpp> に無条件依存するとコンパイルエラーで回帰を検出できる。
 */

#include <iostream>
#include <optional>
#include <string>
#include <vector>

#include "case_noglaze_smoke.hpp"

static_assert(INJAMM_CODEGEN_HAS_GLAZE == 0, "Glaze must not be required or included in Glaze-free AOT builds");

namespace {

enum class NoGlazeLevel : int { zero = 0, one = 1 };

struct NoGlazeSub {
  std::string label = "sub";
};

struct NoGlazeItem {
  std::string name;
  int         score = 0;
};

struct NoGlazeData {
  std::string              title   = "A&B";
  std::string              raw_tag = "<b>";
  int                      count   = 3;
  NoGlazeLevel             level   = NoGlazeLevel::one;
  std::optional<int>       opt_num = 7;
  NoGlazeSub               sub{};
  std::vector<NoGlazeItem> items{{"x", 10}, {"y", 20}};
};

}  // namespace

int main() {
  NoGlazeData d;
  auto res = generated_noglaze::render_noglaze(d);
  if (!res) {
    std::cerr << "FAIL: noglaze render returned error: " << static_cast<int>(res.error().ec) << "\n";
    return 1;
  }
  std::string const expected = "A&amp;B|<b>|SUB|4|[0:X:10][1:Y:20]|Y|7|2";
  if (*res != expected) {
    std::cerr << "FAIL: noglaze output mismatch\n  expected: [" << expected << "]\n  actual:   [" << *res << "]\n";
    return 1;
  }
#if defined(__cpp_lib_format) && __cpp_lib_format >= 201907L
  {
    std::string out = "prev";
    auto        bad = codegen_load_filtered_formatted(out, 3, ".2z");
    if (bad || bad.error().ec != injamm::error_code::invalid_format) {
      std::cerr << "FAIL: noglaze invalid format did not return invalid_format\n";
      return 1;
    }
    auto ok = codegen_load_filtered_formatted(out, 1.5, ".2f");
    if (!ok || out != "1.50") {
      std::cerr << "FAIL: noglaze valid format failed\n";
      return 1;
    }
  }
#endif
  std::cout << "PASS [codegen_noglaze_test]\n";
  return 0;
}
