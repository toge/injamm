#include "injamm.hpp"
#include "injamm/bytecode_io.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "test_injamm_shared.hpp"

namespace {

using op = injamm::detail::bc_opcode;

template <injamm::fixed_string Tmpl>
void expect_if_filter_negation_parity(std::string_view expected_at_25, std::string_view expected_at_26) {
  BcIfData d25{"test", 25};
  BcIfData d26{"test", 26};
  auto     vm_eng = injamm::engine<BcIfData>(std::string{Tmpl.data, Tmpl.size()});
  auto     vm25   = vm_eng.render(d25);
  auto     vm26   = vm_eng.render(d26);
  auto     ct25   = injamm::render<Tmpl>(d25);
  auto     ct26   = injamm::render<Tmpl>(d26);
  REQUIRE(vm25.has_value());
  REQUIRE(ct25.has_value());
  REQUIRE(vm26.has_value());
  REQUIRE(ct26.has_value());
  CHECK(*vm25 == expected_at_25);
  CHECK(*ct25 == expected_at_25);
  CHECK(*vm26 == expected_at_26);
  CHECK(*ct26 == expected_at_26);
}

void require_emit_if_filtered_operand3(injamm::detail::bytecode const& bc, std::uint32_t expected) {
  bool found = false;
  for (auto const& inst : bc.instructions) {
    if (inst.op == op::emit_if_filtered) {
      found = true;
      CHECK(inst.operand3 == expected);
    }
  }
  REQUIRE(found);
}

}  // namespace

TEST_CASE("if_filter_negated whitespace notation matches NTTP", "[if_filter][ct]") {
  expect_if_filter_negation_parity<"{{#if ! age | eq(25)}}YES{{else}}NO{{/if}}">("NO", "YES");
  expect_if_filter_negation_parity<"{{#if !age | eq(25)}}YES{{else}}NO{{/if}}">("NO", "YES");
  expect_if_filter_negation_parity<"{{#if !  age | eq(25)}}YES{{else}}NO{{/if}}">("NO", "YES");
  expect_if_filter_negation_parity<"{{#if  !age  |  eq(25)  }}YES{{else}}NO{{/if}}">("NO", "YES");
  expect_if_filter_negation_parity<"{{#if !age|eq(25)}}YES{{else}}NO{{/if}}">("NO", "YES");
  expect_if_filter_negation_parity<"{{#if !\tage | eq(25)}}YES{{else}}NO{{/if}}">("NO", "YES");
  expect_if_filter_negation_parity<"{{#if !age\t|\teq(25)}}YES{{else}}NO{{/if}}">("NO", "YES");
  expect_if_filter_negation_parity<"{{#if ! age | eq(25)}}YES{{/if}}">("", "YES");
}

TEST_CASE("if_filter_negated bytecode round-trip preserves operand3", "[bytecode_io][if_filter]") {
  auto        pos_eng = injamm::engine<BcIfData>("{{#if age | eq(25)}}YES{{else}}NO{{/if}}");
  auto const& pos_bc  = pos_eng.get_bytecode();
  require_emit_if_filtered_operand3(pos_bc, 0);

  auto check_round_trip = [](std::string const& tmpl, std::string_view expected_25, std::string_view expected_26) {
    auto        eng = injamm::engine<BcIfData>(tmpl);
    auto const& bc  = eng.get_bytecode();
    require_emit_if_filtered_operand3(bc, 1);

    BcIfData d25{"test", 25};
    BcIfData d26{"test", 26};

    std::stringstream ss;
    REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);
    auto loaded = injamm::load_bytecode<BcIfData>(ss);
    REQUIRE(loaded.has_value());
    require_emit_if_filtered_operand3(*loaded, 1);
    injamm::engine<BcIfData> loaded_eng(std::move(*loaded));
    auto                     r25 = loaded_eng.render(d25);
    auto                     r26 = loaded_eng.render(d26);
    REQUIRE(r25.has_value());
    REQUIRE(r26.has_value());
    CHECK(*r25 == expected_25);
    CHECK(*r26 == expected_26);

    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
    auto loaded_span = injamm::load_bytecode<BcIfData>(std::span<std::uint8_t const>{bytes});
    REQUIRE(loaded_span.has_value());
    require_emit_if_filtered_operand3(*loaded_span, 1);
    injamm::engine<BcIfData> loaded_span_eng(std::move(*loaded_span));
    auto                     s25 = loaded_span_eng.render(d25);
    auto                     s26 = loaded_span_eng.render(d26);
    REQUIRE(s25.has_value());
    REQUIRE(s26.has_value());
    CHECK(*s25 == expected_25);
    CHECK(*s26 == expected_26);
  };

  check_round_trip("{{#if !age | eq(25)}}YES{{else}}NO{{/if}}", "NO", "YES");
  check_round_trip("{{#if !age | eq(25)}}YES{{/if}}", "", "YES");
}

TEST_CASE("bytecode load rejects emit_if_filtered operand3 greater than 1", "[bytecode_io][error][v7]") {
  char const* templates[] = {
      "{{#if !age | eq(25)}}YES{{else}}NO{{/if}}",
      "{{#if !age | eq(25)}}YES{{/if}}",
  };
  for (auto const* tmpl : templates) {
    auto                     eng     = injamm::engine<BcIfData>(tmpl);
    injamm::detail::bytecode bc      = eng.get_bytecode();
    bool                     mutated = false;
    for (auto& inst : bc.instructions) {
      if (inst.op == op::emit_if_filtered) {
        inst.operand3 = 2;
        mutated       = true;
      }
    }
    REQUIRE(mutated);

    std::stringstream ss;
    REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);
    auto r1 = injamm::load_bytecode<BcIfData>(ss);
    REQUIRE_FALSE(r1.has_value());
    if (!r1) {
      CHECK(r1.error().ec == injamm::error_code::syntax_error);
    }

    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
    auto r2 = injamm::load_bytecode<BcIfData>(std::span<std::uint8_t const>{bytes});
    REQUIRE_FALSE(r2.has_value());
    if (!r2) {
      CHECK(r2.error().ec == injamm::error_code::syntax_error);
    }
  }
}
