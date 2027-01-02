/**
 * @file test_codegen_noglaze.cpp
 * @brief 生成された AOT ヘッダが Glaze ヘッダ非存在環境でもコンパイル・実行できることを検証する回帰テスト
 *
 * @details このターゲットは vcpkg の glaze / enchantum インクルードパスを意図的に持たない。
 *          生成ヘッダが <glaze/glaze.hpp> に無条件依存するとコンパイルエラーで回帰を検出できる。
 */

#include <iostream>
#include <locale>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>
#if __has_include(<format>)
#include <format>
#endif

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

struct NoGlazePlainAggregate {
  int value = 1;
};

static_assert(std::is_aggregate_v<NoGlazePlainAggregate>);
static_assert(!value_empty(NoGlazePlainAggregate{}), "Glaze-free aggregate struct must be non-empty");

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
#if defined(__cpp_lib_format) && __cpp_lib_format >= 201907L && !defined(INJAMM_NO_FMT)
  {
    std::string out = "prev";
    auto        bad = codegen_load_filtered_formatted(out, 3, ".2z");
    if (bad || bad.error().ec != injamm::error_code::invalid_format) {
      std::cerr << "FAIL: noglaze invalid format did not return invalid_format\n";
      return 1;
    }
    auto ok = codegen_load_filtered_formatted(out, 1.5, ".2f");
    if (!ok || out != "1.50") {
      std::cerr << "FAIL: noglaze valid numeric format failed\n";
      return 1;
    }
    std::string const  sv_storage = "hi";
    std::string_view   sv{sv_storage};
    char const*        cp = "hi";
    for (int kind = 0; kind < 3; ++kind) {
      out = "prev";
      bool bad_ok = false;
      if (kind == 0) {
        auto r = codegen_load_filtered_formatted(out, sv_storage, ".2f");
        bad_ok = !r && r.error().ec == injamm::error_code::invalid_format;
      } else if (kind == 1) {
        auto r = codegen_load_filtered_formatted(out, sv, ".2f");
        bad_ok = !r && r.error().ec == injamm::error_code::invalid_format;
      } else {
        auto r = codegen_load_filtered_formatted(out, cp, ".2f");
        bad_ok = !r && r.error().ec == injamm::error_code::invalid_format;
      }
      if (!bad_ok) {
        std::cerr << "FAIL: noglaze invalid string format kind=" << kind << "\n";
        return 1;
      }
      bool good_ok = false;
      if (kind == 0) {
        auto r = codegen_load_filtered_formatted(out, sv_storage, ">5s");
        good_ok = r && out == "   hi";
      } else if (kind == 1) {
        auto r = codegen_load_filtered_formatted(out, sv, ">5s");
        good_ok = r && out == "   hi";
      } else {
        auto r = codegen_load_filtered_formatted(out, cp, ">5s");
        good_ok = r && out == "   hi";
      }
      if (!good_ok) {
        std::cerr << "FAIL: noglaze valid string format kind=" << kind << "\n";
        return 1;
      }
    }
    // スタック境界と超過時のフォールバック経路
    for (std::size_t n : {std::size_t{5}, std::size_t{255}, std::size_t{256}, std::size_t{257}, std::size_t{511}, std::size_t{512}, std::size_t{513}, std::size_t{600}, std::size_t{2000}}) {
      std::string const input(n, 'x');
      out = "prev";
      auto r = codegen_load_filtered_formatted(out, std::string_view{input}, "");
      if (!r || out != input) {
        std::cerr << "FAIL: noglaze long string format n=" << n << "\n";
        return 1;
      }
    }
    out = "prev";
    auto long_num = codegen_load_filtered_formatted(out, 1.5, ".600f");
    std::string const expected_long_num = "1.5" + std::string(599, '0');
    if (!long_num || out != expected_long_num) {
      std::cerr << "FAIL: noglaze long numeric format\n";
      return 1;
    }
    // マルチバイト UTF-8 は表示幅基準のため、バイト数の上界でフォールバック経路へ入る
    std::string utf8_200;
    utf8_200.reserve(400);
    for (int i = 0; i < 200; ++i) utf8_200 += "\xC3\xA9";
    std::string const utf8_pad_expected = std::vformat("{:>500}", std::make_format_args(utf8_200));
    out = "prev";
    auto utf8_pad = codegen_load_filtered_formatted(out, std::string_view{utf8_200}, ">500");
    if (!utf8_pad || out != utf8_pad_expected) {
      std::cerr << "FAIL: noglaze UTF-8 width format\n";
      return 1;
    }
    std::string utf8_300;
    utf8_300.reserve(600);
    for (int i = 0; i < 300; ++i) utf8_300 += "\xC3\xA9";
    std::string const utf8_prec_expected = std::vformat("{:.300}", std::make_format_args(utf8_300));
    out = "prev";
    auto utf8_prec = codegen_load_filtered_formatted(out, std::string_view{utf8_300}, ".300");
    if (!utf8_prec || out != utf8_prec_expected) {
      std::cerr << "FAIL: noglaze UTF-8 precision format\n";
      return 1;
    }
    // ロケール指定では grouping による桁区切りを考慮しフォールバック経路へ入る
    struct SingleDigitGrouping : std::numpunct<char> {
      std::string do_grouping() const override { return "\1"; }
      char        do_thousands_sep() const override { return ','; }
    };
    auto const old_locale = std::locale::global(std::locale(std::locale::classic(), new SingleDigitGrouping));
    double     locale_value = 1e308;
    std::string const locale_expected = std::vformat("{:.80Lf}", std::make_format_args(locale_value));
    out = "prev";
    auto grouped = codegen_load_filtered_formatted(out, locale_value, ".80Lf");
    std::locale::global(old_locale);
    if (!grouped || out != locale_expected) {
      std::cerr << "FAIL: noglaze locale grouping format\n";
      return 1;
    }
    // char に整数書式を指定した場合は数値としての長さを使う
    out = "prev";
    auto char_hex = codegen_load_filtered_formatted(out, 'A', "x");
    if (!char_hex || out != "41") {
      std::cerr << "FAIL: noglaze char integer format\n";
      return 1;
    }
  }
#endif
  // Glaze 非依存ビルドでも value_empty / cg_truthy が VM と同じ型分類
  {
    constexpr std::string_view empty_sv{};
    constexpr char const*    empty_cstr = "";
    static_assert(value_empty(empty_sv), "constexpr value_empty string_view");
    static_assert(value_empty(empty_cstr), "constexpr value_empty char const*");
    static_assert(!value_empty(static_cast<char const*>("a")), "constexpr value_empty non-empty char const*");

    NoGlazeSub          sub;
    std::unique_ptr<int> p_null;
    std::unique_ptr<int> p_full = std::make_unique<int>(1);
    if (value_empty(sub) || generated_noglaze::cgns_render_noglaze::cg_truthy(sub)) {
      std::cerr << "FAIL: noglaze aggregate struct must be non-empty / truthy false\n";
      return 1;
    }
    auto check_ptr = [](std::unique_ptr<int> const& p) {
      return value_empty(p) && !generated_noglaze::cgns_render_noglaze::cg_truthy(p);
    };
    if (!check_ptr(p_null) || !check_ptr(p_full)) {
      std::cerr << "FAIL: noglaze unique_ptr must be empty / truthy false\n";
      return 1;
    }
  }

  // Glaze 非依存時の append_number は std::to_chars フォールバックで動作すること
  {
    std::string out;
    append_number(out, 1.5);
    if (out != "1.5") {
      std::cerr << "FAIL: noglaze append_number double fallback\n";
      return 1;
    }
    out.clear();
    append_number(out, 3.25f);
    if (out != "3.25") {
      std::cerr << "FAIL: noglaze append_number float fallback\n";
      return 1;
    }
    out.clear();
    append_number(out, 1.5L);
    if (out != "1.5") {
      std::cerr << "FAIL: noglaze append_number long double fallback\n";
      return 1;
    }
  }
  std::cout << "PASS [codegen_noglaze_test]\n";
  return 0;
}
