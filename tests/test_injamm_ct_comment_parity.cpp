#include "injamm.hpp"
#include <catch2/catch_test_macros.hpp>
#include <glaze/glaze.hpp>
#include <string>
#include <string_view>

struct CtCommentParityData {
  std::string name{"X"};
};

template <>
struct glz::meta<CtCommentParityData> {
  static constexpr auto value = glz::object("name", &CtCommentParityData::name);
};

template <injamm::fixed_string Tmpl, bool TrimBlocks = false, bool LstripBlocks = false>
void expect_comment_parity(std::string_view expected) {
  CtCommentParityData data;
  auto                 vm = injamm::engine<CtCommentParityData>(std::string{Tmpl.data}, TrimBlocks, LstripBlocks).render(data);
  auto                 ct = injamm::render<Tmpl, TrimBlocks, LstripBlocks>(data);
  REQUIRE(vm.has_value());
  REQUIRE(ct.has_value());
  CHECK(*vm == expected);
  CHECK(*ct == expected);
}

template <injamm::fixed_string Tmpl, bool TrimBlocks = false, bool LstripBlocks = false>
void expect_comment_error_parity() {
  CtCommentParityData data;
  auto                 vm = injamm::engine<CtCommentParityData>(std::string{Tmpl.data}, TrimBlocks, LstripBlocks).render(data);
  auto                 ct = injamm::render<Tmpl, TrimBlocks, LstripBlocks>(data);
  REQUIRE_FALSE(vm.has_value());
  REQUIRE_FALSE(ct.has_value());
  CHECK(vm.error().ec == ct.error().ec);
  CHECK(vm.error().position == ct.error().position);
}

TEST_CASE("ct_comment_forms_match_vm", "[injamm][ct][comment]") {
  expect_comment_parity<"A{{! c }}B">("AB");
  expect_comment_parity<"A{{!c}}B">("AB");
  expect_comment_parity<"A{{!}}B">("AB");
  expect_comment_parity<"A{{ ! c }}B">("AB");
  expect_comment_parity<"A{{~! c ~}}B">("AB");
  expect_comment_parity<"A{{~! c}}B">("AB");
  expect_comment_parity<"A{{! c ~}}B">("AB");
  expect_comment_parity<"A{{~ ! c ~}}B">("AB");
  expect_comment_parity<"A{{~! c ~ }}B">("AB");
  expect_comment_parity<"A{{! multi\nline }}B">("AB");
  expect_comment_parity<"A{{~! multi\nline ~}}B">("AB");
  expect_comment_parity<"A{{! {{name}} }}B">("AB");
  expect_comment_parity<"A{{! {{name}}\nmulti }}B">("AB");
  expect_comment_parity<"A{# multi\nline #}B">("AB");
  expect_comment_parity<"A{{! unclosed B">("A{{! unclosed B");
}

TEST_CASE("ct_comment_like_invalid_forms_match_vm_error", "[injamm][ct][comment]") {
  expect_comment_error_parity<"A{{ ~! c ~ }}B">();
  expect_comment_error_parity<"A{{ ~! c}}B">();
  expect_comment_error_parity<"A{{\n! c }}B">();
  expect_comment_error_parity<"A{{~\n! c ~}}B">();
  expect_comment_error_parity<"A{{ ~! multi\nline ~ }}B">();
  expect_comment_error_parity<"A{{ ~! {{name}} ~ }}B">();
}

TEST_CASE("ct_comment_trim_blocks_and_lstrip_match_vm", "[injamm][ct][comment][whitespace]") {
  expect_comment_parity<"A{{! c }}\nB">("A\nB");
  expect_comment_parity<"A{{! c }}\r\nB">("A\r\nB");
  expect_comment_parity<"A{{! c }}\rB">("A\rB");
  expect_comment_parity<"A{{! c }}\nB", true>("AB");
  expect_comment_parity<"A{{! c }}\r\nB", true>("AB");
  expect_comment_parity<"A{{! c }}\rB", true>("AB");
  expect_comment_parity<"A\n{{! c }}\nB", true>("A\nB");
  expect_comment_parity<"A{{! multi\nline }}\nB", true>("AB");
  expect_comment_parity<"A{{~! c ~}}\nB", true>("AB");
  expect_comment_parity<"A{{ ! c }}\nB", true>("AB");
  expect_comment_parity<"A{{! c }}\n{{name}}B", true>("AXB");
  expect_comment_parity<"A{{! c }}\n", true>("A");
  // {# #} は }} で閉じないため trim_blocks の対象外（VM/NTTP 共通）
  expect_comment_parity<"A{# c #}\nB", true>("A\nB");
  // lstrip_blocks はコメントをブロックタグとして扱わない（VM/NTTP 共通）
  expect_comment_parity<"A\n  {{! c }}B", false, true>("A\n  B");
  expect_comment_parity<"A\n  {# c #}B", false, true>("A\n  B");
}
