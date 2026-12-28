#include "injamm.hpp"
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <glaze/glaze.hpp>
#include <string>

struct CtSubnormalData {
  double      price{};
  std::string text{};
};

template <>
struct glz::meta<CtSubnormalData> {
  static constexpr auto value = glz::object("price", &CtSubnormalData::price, "text", &CtSubnormalData::text);
};

TEST_CASE("ct_cmp_subnormal_float_boundaries", "[injamm][ct][compare][v7]") {
  constexpr double min_sub  = std::bit_cast<double>(std::uint64_t{0x1});
  constexpr double max_sub  = std::bit_cast<double>(std::uint64_t{0x000FFFFFFFFFFFFFULL});
  constexpr double min_norm = std::bit_cast<double>(std::uint64_t{0x0010000000000000ULL});

  auto check_price = [&]<injamm::fixed_string Tmpl>(double price, std::string_view expected) {
    auto r = injamm::render<Tmpl>(CtSubnormalData{price, {}});
    REQUIRE(r.has_value());
    CHECK(*r == expected);
  };
  check_price.operator()<"{{#if price == 5e-324}}Y{{else}}N{{/if}}">(min_sub, "Y");
  check_price.operator()<"{{#if price == 2.4703282292062328e-324}}Y{{else}}N{{/if}}">(min_sub, "Y");
  check_price.operator()<"{{#if price == 2.4703282292062327e-324}}Y{{else}}N{{/if}}">(0.0, "N");
  check_price.operator()<"{{#if price == 2.2250738585072009e-308}}Y{{else}}N{{/if}}">(max_sub, "Y");
  check_price.operator()<"{{#if price == 2.2250738585072012e-308}}Y{{else}}N{{/if}}">(min_norm, "Y");
  check_price.operator()<"{{#if price == -5e-324}}Y{{else}}N{{/if}}">(-min_sub, "Y");
  check_price.operator()<"{{#if price == -2.4703282292062328e-324}}Y{{else}}N{{/if}}">(-min_sub, "Y");
  check_price.operator()<"{{#if price == -2.4703282292062327e-324}}Y{{else}}N{{/if}}">(0.0, "N");
  check_price.operator()<"{{#if price != 5e-324}}Y{{else}}N{{/if}}">(0.0, "Y");
  check_price.operator()<"{{#if price != 5e-324}}Y{{else}}N{{/if}}">(min_sub, "N");

  auto check_text = [&]<injamm::fixed_string Tmpl>(std::string text, double price, std::string_view expected) {
    auto r = injamm::render<Tmpl>(CtSubnormalData{price, std::move(text)});
    REQUIRE(r.has_value());
    CHECK(*r == expected);
  };
  check_text.operator()<"{{#if text == 5e-324}}Y{{else}}N{{/if}}">("5e-324", 0.0, "Y");
  check_text.operator()<"{{#if text == 2.4703282292062328e-324}}Y{{else}}N{{/if}}">("5e-324", 0.0, "Y");
  check_text.operator()<"{{#if text == 2.4703282292062327e-324}}Y{{else}}N{{/if}}">("0", 0.0, "N");
  check_text.operator()<"{{#if text == 2.2250738585072009e-308}}Y{{else}}N{{/if}}">("2.2250738585072009e-308", 0.0, "Y");
  check_text.operator()<"{{#if text == 2.2250738585072012e-308}}Y{{else}}N{{/if}}">("2.2250738585072014e-308", 0.0, "Y");
  check_text.operator()<"{{#if text == -5e-324}}Y{{else}}N{{/if}}">("-5e-324", 0.0, "Y");
  check_text.operator()<"{{#if text == price}}Y{{else}}N{{/if}}">("5e-324", min_sub, "Y");
  check_text.operator()<"{{#if text == price}}Y{{else}}N{{/if}}">("2.4703282292062327e-324", 0.0, "N");
  check_text.operator()<"{{#if text == price}}Y{{else}}N{{/if}}">("2.2250738585072009e-308", max_sub, "Y");
  check_text.operator()<"{{#if text != price}}Y{{else}}N{{/if}}">("2.4703282292062327e-324", 0.0, "Y");
  check_text.operator()<"{{#if text != price}}Y{{else}}N{{/if}}">("5e-324", min_sub, "N");
}
