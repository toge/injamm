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
void expect_comment_error_parity(injamm::error_code expected_ec = injamm::error_code::unknown_key) {
  CtCommentParityData data;
  auto                 vm = injamm::engine<CtCommentParityData>(std::string{Tmpl.data}, TrimBlocks, LstripBlocks).render(data);
  auto                 ct = injamm::render<Tmpl, TrimBlocks, LstripBlocks>(data);
  REQUIRE_FALSE(vm.has_value());
  REQUIRE_FALSE(ct.has_value());
  CHECK(vm.error().ec == expected_ec);
  CHECK(ct.error().ec == expected_ec);
  CHECK(vm.error().position == ct.error().position);
}

template <injamm::fixed_string Tmpl, bool TrimBlocks = false, bool LstripBlocks = false>
void expect_compile_error_parity(injamm::error_code expected_ec, std::size_t expected_position) {
  CtCommentParityData data;
  auto                 vm = injamm::engine<CtCommentParityData>(std::string{Tmpl.data}, TrimBlocks, LstripBlocks).render(data);
  auto                 ct = injamm::render<Tmpl, TrimBlocks, LstripBlocks>(data);
  REQUIRE_FALSE(vm.has_value());
  REQUIRE_FALSE(ct.has_value());
  CHECK(vm.error().ec == expected_ec);
  CHECK(ct.error().ec == expected_ec);
  CHECK(vm.error().position == expected_position);
  CHECK(ct.error().position == expected_position);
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
  expect_comment_parity<"A{{ ~! c ~ }}B">("AB");
  expect_comment_parity<"A{{ ~! c}}B">("AB");
  expect_comment_parity<"A{{ ~ ! multi\nline ~ }}B">("AB");
  expect_comment_parity<"A{{ ~! {{name}} ~ }}B">("AB");
  expect_comment_parity<"A{{! multi\nline }}B">("AB");
  expect_comment_parity<"A{{~! multi\nline ~}}B">("AB");
  expect_comment_parity<"A{{! {{name}} }}B">("AB");
  expect_comment_parity<"A{{! {{name}}\nmulti }}B">("AB");
  expect_comment_parity<"A{# multi\nline #}B">("AB");
  expect_comment_parity<"A{{! unclosed B">("A{{! unclosed B");
  expect_comment_parity<"A{# unclosed B">("A{# unclosed B");
  // 未閉鎖コメントの後方に通常タグがある場合、{{! はリテラルとして残し後続タグは展開する
  expect_comment_parity<"A{{! unclosed {{name}} B">("A{{! unclosed X B");
  expect_comment_parity<"A{{ ! unclosed {{name}} B">("A{{ ! unclosed X B");
  expect_comment_parity<"A{{~! unclosed {{name}} B">("A{{~! unclosed X B");
  // 未閉鎖コメント後のチルダタグも通常タグとして処理される
  expect_comment_parity<"A{{! unclosed {{~ name ~}} B">("A{{! unclosed X B");
  expect_comment_parity<"A{{! unclosed {{~#name~}}y{{~/name~}} B">("A{{! unclosed y B");
  expect_comment_parity<"A{{ ~! unclosed {{~ name ~}} B">("A{{ ~! unclosed X B");
  // コメント内のネストタグ / 未閉鎖コメント後の #exists を壊さない
  expect_comment_parity<"{{#exists name}}{{! {{x}} {{/exists}} }}ok{{/exists}}">("ok");
  expect_comment_parity<"{{#exists name}}{{! {{x}} {{#exists a}} }}ok{{/exists}}">("ok");
  expect_comment_parity<"{{! unclosed {{#exists name}}ok{{/exists}}">("{{! unclosed ok");
  // コメント内の {{else}} / 未閉鎖コメント後の {{else}} の扱いを CT find_toplevel_else と統一
  expect_comment_parity<"{{#if name}}{{! {{x}} {{else}} }}yes{{else}}no{{/if}}">("yes");
  expect_comment_parity<"{{#if name}}{{! {{x}} {{#if name}} }}yes{{else}}no{{/if}}">("yes");
  expect_comment_parity<"{{#if name}}{{! unclosed {{else}}no{{/if}}">("{{! unclosed ");
  expect_comment_parity<"{{#if 0}}{{! {{x}} {{else}} }}yes{{else}}no{{/if}}">("no");
  expect_comment_parity<"{{#if 1}}{{! {{x}} {{else}} }}yes{{else}}no{{/if}}">("yes");
}

TEST_CASE("ct_comment_like_invalid_forms_match_vm_error", "[injamm][ct][comment]") {
  // 改行はタグ内先頭の空白スキップ対象外（space/tab のみ）のためコメントにならない
  expect_comment_error_parity<"A{{\n! c }}B">();
  expect_comment_error_parity<"A{{~\n! c ~}}B">();
  expect_comment_error_parity<"A{{ \n! c }}B">();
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
  expect_comment_parity<"A{{\t! c }}\nB", true>("AB");
  expect_comment_parity<"A{{! c }}\n\nB", true>("A\nB");
  expect_comment_parity<"A{{! c }}\r", true>("A");
  expect_comment_parity<"A{{! c1 }}\n{{! c2 }}\nB", true>("AB");
  expect_comment_parity<"A{{~! {{name}} ~}}\nB", true>("AB");
  // {# #} は }} で閉じないため trim_blocks の対象外（VM/NTTP 共通）
  expect_comment_parity<"A{# c #}\nB", true>("A\nB");
  // lstrip_blocks はコメントをブロックタグとして扱わない（VM/NTTP 共通）
  expect_comment_parity<"A\n  {{! c }}B", false, true>("A\n  B");
  expect_comment_parity<"A\n  {# c #}B", false, true>("A\n  B");
  expect_comment_parity<"A{{! c }}  {{#name}}y{{/name}}", false, true>("Ay");
  // trim_blocks + lstrip_blocks 併用: コメント行のインデントを保持し、次行のタグ前だけを lstrip
  expect_comment_parity<"A\n  {{! c }}\n  {{#name}}y{{/name}}", true, true>("A\n  y");
  expect_comment_parity<"{{#name}}\n  {{! c }}\n{{/name}}", true, true>("  ");
  expect_comment_parity<"{{#if name}}\n  {{! c }}\n  {{else}}\n  no\n{{/if}}", true, true>("  ");
}

TEST_CASE("ct_comment_source_map_error_positions_match_vm", "[injamm][ct][comment][error]") {
  expect_compile_error_parity<"A{{! c }}\n{{#name}}hi", true>(injamm::error_code::unexpected_end, 10);
  expect_compile_error_parity<"A{{! c }}\r\n{{#name}}hi", true>(injamm::error_code::unexpected_end, 11);
  expect_compile_error_parity<"A{{! c }}\r{{#name}}hi", true>(injamm::error_code::unexpected_end, 10);
  expect_compile_error_parity<"A{{~! c ~}}\r\n{{#name}}hi", true>(injamm::error_code::unexpected_end, 13);
  // trim_blocks=false でもコメント後のソース位置マップが一致する
  expect_compile_error_parity<"A{{! c }}\n{{#name}}hi", false>(injamm::error_code::unexpected_end, 10);
}
