#include "injamm.hpp"
#include <catch2/catch_test_macros.hpp>
#include <glaze/glaze.hpp>
#include <string>

struct CtPoolData {
  std::string name{"n"};
};

template <>
struct glz::meta<CtPoolData> {
  static constexpr auto value = glz::object("name", &CtPoolData::name);
};

TEST_CASE("ct_string_pool_litn_many_constfold_literals", "[injamm][ct][pool]") {
  auto constexpr tmpl = injamm::fixed_string(
      "{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}"
      "{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}"
      "{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}"
      "{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}");
  using D = injamm::detail::nttp_render_data<tmpl, false, false, CtPoolData>;
  static_assert(D::ct_bc.literal_count == 16);
  static_assert(D::ct_bc.string_pool_size == 16);
  auto r = injamm::render<tmpl>(CtPoolData{});
  REQUIRE(r.has_value());
  CHECK(*r == std::string(16, 'a'));
  auto vm = injamm::engine<CtPoolData>("{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}"
                                        "{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}"
                                        "{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}"
                                        "{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}{{\"a\" | repeat(1)}}")
                .render(CtPoolData{});
  REQUIRE(vm.has_value());
  CHECK(*r == *vm);
}

TEST_CASE("ct_string_pool_partial_body_repeat_expands_beyond_template_pool", "[injamm][ct][pool][partial]") {
  auto constexpr tmpl = injamm::fixed_string(
      "{{#partialdef big}}{{name}}:{{\"ab\" | repeat(1200)}}{{/partialdef}}head:{{#partial big}}:tail");
  using D = injamm::detail::nttp_render_data<tmpl, false, false, CtPoolData>;
  static_assert(D::ct_bc.error.ec == injamm::error_code::none);
  constexpr auto body_start = D::parsed.partial_body_starts[0];
  constexpr auto body_end   = D::parsed.partial_body_ends[0];
  using BodyD = injamm::detail::nttp_partial_body_data<tmpl, body_start, body_end, false, false, CtPoolData>;
  static_assert(BodyD::ct_bc.error.ec == injamm::error_code::none);
  static_assert(BodyD::ct_bc.string_pool_size > 2400);
  static_assert(BodyD::ct_bc.literal_count >= 2);

  // "ab" の repeat は "abab..." になる
  std::string expected = "n:";
  for (int i = 0; i < 1200; ++i) expected += "ab";

  auto partial = injamm::render_partial<tmpl, "big">(CtPoolData{});
  REQUIRE(partial.has_value());
  CHECK(*partial == expected);

  auto full = injamm::render<tmpl>(CtPoolData{});
  REQUIRE(full.has_value());
  CHECK(*full == "head:" + expected + ":tail");
  auto vm = injamm::engine<CtPoolData>(
                "{{#partialdef big}}{{name}}:{{\"ab\" | repeat(1200)}}{{/partialdef}}head:{{#partial big}}:tail")
                .render(CtPoolData{});
  REQUIRE(vm.has_value());
  CHECK(*full == *vm);
}

TEST_CASE("ct_parsed_and_bytecode_capacity_match_actual_counts", "[injamm][ct][pool]") {
  auto constexpr tmpl = injamm::fixed_string(
      "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
      "{{name | replace(\"n\", \"N\")}}"
      "yyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyy");
  using D = injamm::detail::nttp_render_data<tmpl, false, false, CtPoolData>;
  static_assert(D::parsed.size == 3);
  static_assert(D::parsed.kinds.size() == D::parsed.size);
  static_assert(D::ct_bc.instructions.size() == D::ct_bc.instr_count);
  static_assert(D::ct_bc.instructions.size() > D::parsed.kinds.size());
  static_assert(D::ct_bc.var_refs.size() == D::ct_bc.var_ref_count);
  static_assert(D::ct_bc.lit_entries.size() == D::ct_bc.literal_count);
  static_assert(D::ct_bc.string_pool.size() == D::ct_bc.string_pool_size);
  auto r = injamm::render<tmpl>(CtPoolData{"nn"});
  REQUIRE(r.has_value());
  CHECK(*r == std::string(100, 'x') + "NN" + std::string(100, 'y'));
  auto vm = injamm::engine<CtPoolData>(
                "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
                "{{name | replace(\"n\", \"N\")}}"
                "yyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyy")
                .render(CtPoolData{"nn"});
  REQUIRE(vm.has_value());
  CHECK(*r == *vm);
}

TEST_CASE("ct_parsed_capacity_covers_partials_without_chunks", "[injamm][ct][pool][partial]") {
  auto constexpr tmpl = injamm::fixed_string(
      "{{#partialdef a}}A:{{name}}{{/partialdef}}{{#partialdef b}}B:{{name}}{{/partialdef}}");
  using D = injamm::detail::nttp_render_data<tmpl, false, false, CtPoolData>;
  static_assert(D::parsed.size == 0);
  static_assert(D::parsed.partial_total == 2);
  static_assert(D::parsed.partial_names.size() == 2);
  static_assert(D::ct_bc.instructions.size() == D::ct_bc.instr_count);
  auto a = injamm::render_partial<tmpl, "a">(CtPoolData{"x"});
  REQUIRE(a.has_value());
  CHECK(*a == "A:x");
  auto b = injamm::render_partial<tmpl, "b">(CtPoolData{"y"});
  REQUIRE(b.has_value());
  CHECK(*b == "B:y");
}

TEST_CASE("ct_string_pool_partial_body_many_literals", "[injamm][ct][pool][partial]") {
  auto constexpr tmpl = injamm::fixed_string(
      "{{#partialdef many}}"
      "{{\"x\" | repeat(1)}}{{\"x\" | repeat(1)}}{{\"x\" | repeat(1)}}{{\"x\" | repeat(1)}}"
      "{{\"x\" | repeat(1)}}{{\"x\" | repeat(1)}}{{\"x\" | repeat(1)}}{{\"x\" | repeat(1)}}"
      "{{/partialdef}}{{#partial many}}");
  using D = injamm::detail::nttp_render_data<tmpl, false, false, CtPoolData>;
  constexpr auto body_start = D::parsed.partial_body_starts[0];
  constexpr auto body_end   = D::parsed.partial_body_ends[0];
  using BodyD = injamm::detail::nttp_partial_body_data<tmpl, body_start, body_end, false, false, CtPoolData>;
  static_assert(BodyD::ct_bc.literal_count == 8);
  static_assert(BodyD::ct_bc.string_pool_size == 8);
  auto r = injamm::render_partial<tmpl, "many">(CtPoolData{});
  REQUIRE(r.has_value());
  CHECK(*r == std::string(8, 'x'));
  auto full = injamm::render<tmpl>(CtPoolData{});
  REQUIRE(full.has_value());
  CHECK(*full == *r);
}
