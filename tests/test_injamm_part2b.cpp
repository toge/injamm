#include "injamm.hpp"
#include "injamm/bytecode_debug.hpp"
#include "injamm/bytecode_exec.hpp"
#include "injamm/bytecode_io.hpp"
#include "injamm/types.hpp"
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <climits>
#include <cstring>
#include <forward_list>
#include <glaze/glaze.hpp>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "test_injamm_shared.hpp"

TEST_CASE("partial_unknown_name_error", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{name}}"};
  auto          r   = eng.render(user, "nonexistent");
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("partial_compile_undefined", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef info}}{{name}}{{/partialdef}}"
                                                    "{{#partial missing}}"};
  auto          r   = eng.render(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("partial_include_from_registry", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{> header}} {{name}}", {injamm::make_partial<BcPartialUser>("header", "<h1>{{name}}({{age}})</h1>")}};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "<h1>Alice(30)</h1> Alice");
}

TEST_CASE("partial_include_registry_with_partialdef", "[injamm][partial]") {
  BcPartialUser user{"Bob", 25};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef inline}}{{name}}{{/partialdef}}"
                                                    "{{> header}}{{#partial inline}}",
                                                    {injamm::make_partial<BcPartialUser>("header", "[{{name}}]")}};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "[Bob]Bob");
}

TEST_CASE("partial_include_unknown_name_error", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{> missing}}", {injamm::make_partial<BcPartialUser>("header", "x")}};
  auto          r   = eng.render(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("partial_in_partial", "[injamm][partial]") {
  BcPartialUsers data{{{"Bob", 25}, {"Charlie", 35}}};
  auto           eng = injamm::engine<BcPartialUsers>{"{{#partialdef name}}{{name}}{{/partialdef}}"
                                                      "{{#partialdef card}}{{#partial name}}({{age}})/{{/partialdef}}"
                                                      "{{#users}}{{#partial card}}{{/users}}"};
  auto           r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Bob(25)/Charlie(35)/");
}

TEST_CASE("partialdef_now_basic", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"|{{#partialdef greeting now}}Hi {{name}}{{/partialdef}}|"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "|Hi Alice|");
}

TEST_CASE("partialdef_now_with_vars", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef greeting now}}{{name}}-{{age}}{{/partialdef}}|"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice-30|");
}

TEST_CASE("partialdef_now_then_reuse", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef greeting now}}{{name}}{{/partialdef}} and {{#partial greeting}}"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice and Alice");
}

TEST_CASE("partialdef_now_in_loop", "[injamm][partial]") {
  BcPartialUsers data{{{"Bob", 25}, {"Charlie", 35}}};
  auto           eng = injamm::engine<BcPartialUsers>{"{{#users}}{{#partialdef name now}}{{name}}{{/partialdef}}{{/users}}"};
  auto           r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "BobCharlie");
}

TEST_CASE("partialdef_now_disassemble", "[injamm][partial]") {
  auto bc      = injamm::engine<BcPartialUser>{"{{#partialdef greeting now}}hi{{/partialdef}}"};
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("call_partial"));
  REQUIRE(asm_str.contains("partial=\"greeting\""));
}

TEST_CASE("partialdef_local_basic", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"|{{#partialdef greeting local}}Hi {{name}}{{/partialdef}}|"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "|Hi Alice|");
}

TEST_CASE("partialdef_local_in_loop", "[injamm][partial]") {
  BcPartialUsers data{{{"Bob", 25}, {"Charlie", 35}}};
  auto           eng = injamm::engine<BcPartialUsers>{"{{#users}}{{#partialdef name local}}{{name}}{{/partialdef}}{{/users}}"};
  auto           r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "BobCharlie");
}

TEST_CASE("partialdef_local_not_reusable", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef greeting local}}{{name}}{{/partialdef}}{{#partial greeting}}"};
  // local partial は名前検索では参照不可 → unknown_key エラー
  auto r = eng.render(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("partialdef_local_not_referenced_by_include", "[injamm][partial]") {
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef greeting local}}{{name}}{{/partialdef}}{{> greeting}}"};
  auto          r   = eng.render(BcPartialUser{"Alice", 30});
  REQUIRE(!r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);

  auto eng_now = injamm::engine<BcPartialUser>{"{{#partialdef greeting now local}}{{name}}{{/partialdef}}{{> greeting}}"};
  auto r_now   = eng_now.render(BcPartialUser{"Alice", 30});
  REQUIRE(!r_now.has_value());
  CHECK(r_now.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("partialdef_local_not_named_render", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef greeting local}}{{name}}{{/partialdef}}"};
  // engine::render(value, name) でも local は参照不可
  auto r = eng.render(user, "greeting");
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("partialdef_local_does_not_shadow_nonlocal", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{
    "{{#partialdef greeting local}}L{{name}}{{/partialdef}}|"
    "{{#partialdef greeting}}G{{name}}{{/partialdef}}{{> greeting}}"};
  auto r = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "LAlice|GAlice");
}

TEST_CASE("partialdef_local_does_not_shadow_external_partial", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{
    "{{#partialdef greeting local}}L{{name}}{{/partialdef}}|{{> greeting}}",
    {injamm::make_partial<BcPartialUser>("greeting", "EXT")}};
  auto r = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "LAlice|EXT");

  auto named = eng.render(user, "greeting");
  REQUIRE(named.has_value());
  CHECK(*named == "EXT");
}

TEST_CASE("partialdef_now_local_combined", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{// now(local 順不同) + local: 即時描画し、外部からは参照不可
                                                    "|{{#partialdef greeting now local}}Hi {{name}}{{/partialdef}}|{{#partial greeting}}"};
  auto          r   = eng.render(user);
  // 即時描画分のみ（|Hi Alice|）、後の {{#partial greeting}} は unknown_key になる
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("partialdef_now_local_combined_order", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{// local now の順序でも同様
                                                    "{{#partialdef greeting local now}}Hi {{name}}{{/partialdef}}"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Hi Alice");
}

TEST_CASE("partialdef_nested_basic", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef outer}}"
                                                    "{{#partialdef inner}}{{name}}{{/partialdef}}"
                                                    "x{{#partial inner}}y"
                                                    "{{/partialdef}}"
                                                    "|{{#partial outer}}|"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "|xAlicey|");
}

TEST_CASE("partialdef_nested_three_levels", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef l1}}"
                                                    "{{#partialdef l2}}"
                                                    "{{#partialdef l3}}{{name}}{{/partialdef}}"
                                                    "{{#partial l3}}"
                                                    "{{/partialdef}}"
                                                    "{{#partial l2}}"
                                                    "{{/partialdef}}"
                                                    "{{#partial l1}}"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice");
}

TEST_CASE("partialdef_nested_with_now", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef outer}}"
                                                    "{{#partialdef inner now}}{{name}}{{/partialdef}}"
                                                    "{{/partialdef}}"
                                                    "{{#partial outer}}"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice");
}

TEST_CASE("partialdef_nested_in_section", "[injamm][partial]") {
  BcPartialUsers data{};
  data.users.push_back(BcPartialUser{"Alice", 30});
  data.users.push_back(BcPartialUser{"Bob", 25});
  auto eng = injamm::engine<BcPartialUsers>{"{{#partialdef row}}"
                                            "<tr><td>{{name}}</td></tr>"
                                            "{{/partialdef}}"
                                            "{{#users}}{{#partial row}}{{/users}}"};
  auto r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "<tr><td>Alice</td></tr><tr><td>Bob</td></tr>");
}

// ---- disassemble: 未カバーのオペコード形式ブランチ ----
// 既存の disassemble テストは emit_var / emit_section / emit_if / 一部の
// フィルタしか網羅していない。以下は残りのオペコード形式分岐を担保する。

TEST_CASE("disassemble_at_index1", "[disassemble]") {
  auto bc      = injamm::engine<BcUsersData>("{{#users}}{{loop.index1}}{{/users}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("emit_at_index1"));
  REQUIRE(asm_str.contains("@index1"));
}

TEST_CASE("disassemble_at_root", "[disassemble]") {
  /** root.X は root_fb_proven 付きの通常参照へ正規化される（v7 の root 全経路統一） */
  auto bc      = injamm::engine<BcRootData>("{{root}}|{{root.app_name}}|{{{root.app_name}}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("emit_at_root "));
  REQUIRE(asm_str.contains("app_name"));
  REQUIRE(injamm::engine<BcRootData>("{{root.app_name}}").disassemble().contains("emit_var "));
  REQUIRE(injamm::engine<BcRootData>("{{{root.app_name}}}").disassemble().contains("emit_var_raw"));
}

TEST_CASE("disassemble_string_filters_with_operand", "[disassemble]") {
  auto bc      = injamm::engine<BcUser>("{{name | substr(1, 2)}}|{{name | left(5)}}|{{name | right(5)}}|{{name | center(5)}}|{{name | truncate(3)}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("filter_string"));
  REQUIRE(asm_str.contains("substr"));
  REQUIRE(asm_str.contains("left"));
  REQUIRE(asm_str.contains("right"));
  REQUIRE(asm_str.contains("center"));
  REQUIRE(asm_str.contains("truncate"));
}

TEST_CASE("disassemble_int_arith_filters", "[disassemble]") {
  auto bc      = injamm::engine<BcUser>("{{age | add(1)}}|{{age | sub(1)}}|{{age | mul(2)}}|{{age | div(2)}}|{{age | mod(2)}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("filter_int"));
  REQUIRE(asm_str.contains("add"));
  REQUIRE(asm_str.contains("sub"));
  REQUIRE(asm_str.contains("mul"));
  REQUIRE(asm_str.contains("div"));
  REQUIRE(asm_str.contains("mod"));
}

TEST_CASE("disassemble_int_comparison_filters", "[disassemble]") {
  auto bc      = injamm::engine<BcUser>("{{age | eq(1)}}|{{age | ne(2)}}|{{age | gt(0)}}|{{age | gte(0)}}|{{age | lt(5)}}|{{age | lte(5)}}|{{age | zerofill(3)}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("filter_int"));
  REQUIRE(asm_str.contains("eq"));
  REQUIRE(asm_str.contains("ne"));
  REQUIRE(asm_str.contains("gt"));
  REQUIRE(asm_str.contains("gte"));
  REQUIRE(asm_str.contains("lt"));
  REQUIRE(asm_str.contains("lte"));
  REQUIRE(asm_str.contains("zerofill"));
  // var_refs テーブルでの int_filter_name 出力を担保（各 var_ref は単一フィルタ）
  REQUIRE(asm_str.contains("filters=[eq]"));
  REQUIRE(asm_str.contains("filters=[ne]"));
  REQUIRE(asm_str.contains("filters=[gt]"));
  REQUIRE(asm_str.contains("filters=[gte]"));
  REQUIRE(asm_str.contains("filters=[lt]"));
  REQUIRE(asm_str.contains("filters=[lte]"));
  REQUIRE(asm_str.contains("filters=[zerofill]"));
}

TEST_CASE("disassemble_float_precision_filter", "[disassemble]") {
  auto bc      = injamm::engine<BcFloatData>("{{value | precision(2)}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("filter_float"));
  // var_refs テーブルでの float_filter_name 出力を担保
  REQUIRE(asm_str.contains("filters=[precision]"));
}

TEST_CASE("disassemble_pad_pluralize_default", "[disassemble]") {
  auto bc      = injamm::engine<BcLlData>("{{val | pad(10)}}|{{val | pluralize(\"item\", \"items\")}}|{{val | default(\"x\")}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("filter_string"));
  REQUIRE(asm_str.contains("pad"));
  REQUIRE(asm_str.contains("pluralize"));
  REQUIRE(asm_str.contains("default"));
}

TEST_CASE("disassemble_partial_call", "[disassemble]") {
  auto bc      = injamm::engine<BcPartialUser>{"{{#partialdef greeting}}hi{{/partialdef}}{{#partial greeting}}"};
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("call_partial"));
  REQUIRE(asm_str.contains("partial=\"greeting\""));
}

TEST_CASE("disassemble_if_filtered", "[disassemble]") {
  auto bc      = injamm::engine<BcUser>("{{#if age | gt(1)}}yes{{/if}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("emit_if_filtered"));
  REQUIRE(asm_str.contains("filter_int"));
  REQUIRE(asm_str.contains("gt"));
}

// ---- parse.hpp: 未使用(デッド)だが純粋関数として独立テスト可能なコメント除去 ----
// {#...#} 形式のコメントを除去する constexpr ユーティリティ。
// 先頭が {{# のように '{' が前にある場合はエスケープされコメントとみなさない。

// ---- chrono format フィルタ ----

TEST_CASE("chrono: format filter basic", "[filter][chrono]") {
  // 2024-01-15 10:30:00 UTC は Unix 時刻 1705312200 に対応する
  auto       tp = std::chrono::system_clock::from_time_t(1705312200);
  ChronoData d{tp};
  auto       bc     = injamm::engine<ChronoData>("{{ ts | format(\"%Y-%m-%d\") }}");
  auto       result = bc.render(d);
  REQUIRE(result);
  // ローカルタイムゾーン依存のため日付プレフィックス検証
  CHECK(result->find("2024-01-") != std::string::npos);
}

TEST_CASE("chrono: default ISO 8601", "[filter][chrono]") {
  auto       tp = std::chrono::system_clock::from_time_t(1705312200);
  ChronoData d{tp};
  auto       bc     = injamm::engine<ChronoData>("{{ ts }}");
  auto       result = bc.render(d);
  REQUIRE(result);
  CHECK(result->find("2024-01-") != std::string::npos);
  CHECK(result->find("T") != std::string::npos);
}

TEST_CASE("chrono: format with time", "[filter][chrono]") {
  auto       tp = std::chrono::system_clock::from_time_t(1705312200);
  ChronoData d{tp};
  auto       bc     = injamm::engine<ChronoData>("{{ ts | format(\"%H:%M\") }}");
  auto       result = bc.render(d);
  REQUIRE(result);
  CHECK_FALSE(result->empty());
}

TEST_CASE("chrono: format on non-formattable is noop", "[filter][chrono]") {
  BcBoolData data{true};
  auto       bc     = injamm::engine<BcBoolData>("{{ flag | format(\"05\") }}");
  auto       result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "true");
}

TEST_CASE("int: format zerofill", "[filter][format]") {
  BcUser data{"hello", 42};
  auto   bc     = injamm::engine<BcUser>("{{ age | format(\"05\") }}");
  auto   result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "00042");
}

TEST_CASE("int: format hex", "[filter][format]") {
  BcUser data{"hello", 255};
  auto   bc     = injamm::engine<BcUser>("{{ age | format(\"#06x\") }}");
  auto   result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "0x00ff");
}

TEST_CASE("float: format precision", "[filter][format]") {
  struct FData {
    double val;
  };
  // glz::meta は既存の BcFloatData を利用
  BcFloatData data{3.14159};
  auto        bc     = injamm::engine<BcFloatData>("{{ value | format(\".2f\") }}");
  auto        result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "3.14");
}

TEST_CASE("format followed by literal (string_view stabilize)", "[filter][format][bug]") {
  /** 後続リテラルで literals が再確保され string_view がダングリングしていた回帰テスト */
  BcFloatData data{3.14159};
  auto        bc     = injamm::engine<BcFloatData>("{{ value | format(\".2f\") }}x");
  auto        result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "3.14x");
}

TEST_CASE("format between vars (string_view stabilize)", "[filter][format][bug]") {
  BcFloatData data{3.14159};
  auto        bc     = injamm::engine<BcFloatData>("{{ value | format(\".2f\") }}|{{ value }}");
  auto        result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "3.14|3.14159");
}

TEST_CASE("float: format scientific", "[filter][format]") {
  BcFloatData data{1234.5};
  auto        bc     = injamm::engine<BcFloatData>("{{ value | format(\".2e\") }}");
  auto        result = bc.render(data);
  REQUIRE(result);
  CHECK(result->find("1.23") != std::string::npos);
}

TEST_CASE("string: format left align", "[filter][format]") {
  BcUser data{"hi", 0};
  auto   bc     = injamm::engine<BcUser>("{{ name | format(\"<6\") }}");
  auto   result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "hi    ");
}

TEST_CASE("string: format right align", "[filter][format]") {
  BcUser data{"hi", 0};
  auto   bc     = injamm::engine<BcUser>("{{ name | format(\">6\") }}");
  auto   result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "    hi");
}

TEST_CASE("string: format center fill", "[filter][format]") {
  BcUser data{"hi", 0};
  auto   bc     = injamm::engine<BcUser>("{{ name | format(\"*^8\") }}");
  auto   result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "***hi***");
}

// ---- ループ内配列名束縛（複数配列の並行アクセス） ----



TEST_CASE("zip: nested scalar arrays bind to current element", "[injamm][zip]") {
  BcZipData d{{1, 2}, {3, 4}, {}};
  auto      bc = injamm::engine<BcZipData>("{{#row}}{{#col}}{{row}}×{{col}} {{/col}}{{/row}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "1×3 1×4 2×3 2×4 ");
}

TEST_CASE("zip: outer binding visible from inner loop", "[injamm][zip]") {
  BcZipData d{{1, 2}, {9}, {}};
  auto      bc = injamm::engine<BcZipData>("{{#row}}{{#col}}{{row}}{{col}}{{/col}}{{/row}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "1929");
}

TEST_CASE("zip: binding in if truthiness", "[injamm][zip][if]") {
  BcZipData d{{0, 5}, {}, {}};
  auto      bc = injamm::engine<BcZipData>("{{#row}}{{#if row}}X{{/if}}{{/row}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "X");
}

TEST_CASE("zip: reflectable element field access via binding", "[injamm][zip]") {
  BcZipData d{{}, {}, {{"Alice", 30}, {"Bob", 25}}};
  auto      bc = injamm::engine<BcZipData>("{{#users}}{{users.name}}{{/users}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "AliceBob");
}

// ---- C1/C2: ルート型と要素型で field_index 不整合によるバグ再現 ----













TEST_CASE("section: key with misaligned index between root and element type (C1-a)", "[injamm][bug]") {
  BcC1Root d{{{"apple", 100}}, "site"};
  auto     bc = injamm::engine<BcC1Root>("{{#items}}{{name}}{{/items}}");
  auto     r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "apple");
}

TEST_CASE("binding: non-dot key hijacked by indexed path in struct element (C2-a)", "[injamm][bug]") {
  BcC2Data d{{"a", "b"}, {{"X"}}};
  auto     bc = injamm::engine<BcC2Data>("{{#row}}{{#col}}{{row}}|{{/col}}{{/row}}");
  auto     r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "a|b|");
}

TEST_CASE("binding: unknown_key error preempts binding resolution (C2-b)", "[injamm][bug]") {
  BcC2bData d{{{"X"}}, {"a", "b"}};
  auto      bc = injamm::engine<BcC2bData>("{{#row}}{{#dummy}}{{row}}{{/dummy}}{{/row}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "ab");
}

// ---- E2/E3: {{& var}} 生出力 / {{this}} の別名としての {{.}} ----



TEST_CASE("ampersand raw output ({{&var}})", "[injamm][feature][e2]") {
  BcEscRoot d{"hello & <world>"};
  auto      bc = injamm::engine<BcEscRoot>("{{name}} vs {{{name}}} vs {{& name}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "hello &amp; &lt;world&gt; vs hello & <world> vs hello & <world>");
}

TEST_CASE("ampersand raw with filtered var", "[injamm][feature][e2]") {
  BcEscRoot d{"hello"};
  auto      bc = injamm::engine<BcEscRoot>("{{& name | upper}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "HELLO");
}

TEST_CASE("bc_struct_field_json_escaped_via_var", "[injamm][struct_var]") {
  BcEscRoot d{"hello & <world>"};
  auto      bc = injamm::engine<BcEscRoot>("{{name}}|{{this}}");
  auto      r  = bc.render(d);
  REQUIRE(r.has_value());
  // {{name}} は HTML エスケープ、{{this}} は JSON へシリアライズした上で文字列全体をエスケープする
  REQUIRE(*r == "hello &amp; &lt;world&gt;|{&quot;name&quot;:&quot;hello &amp; &lt;world&gt;&quot;}");
}

TEST_CASE("dot alias for this ({{.}})", "[injamm][feature][e3]") {
  BcEscRoot d{"<test>"};
  auto      bc = injamm::engine<BcEscRoot>("{{.}} == {{this}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "{&quot;name&quot;:&quot;&lt;test&gt;&quot;} == {&quot;name&quot;:&quot;&lt;test&gt;&quot;}");
}

// ---- バイトコード保存・読み込みテスト ----

/** @brief 単純変数を含むテンプレートを保存・読込し、レンダリング結果が一致することを確認 */
TEST_CASE("bytecode save/load round-trip: simple variable", "[bytecode_io]") {
  auto eng      = injamm::engine<BcRootData>("Hello {{app_name}} v{{info.version}}");
  auto expected = eng.render(BcRootData{});
  REQUIRE(expected.has_value());

  std::stringstream ss;
  auto              save_result = injamm::save_bytecode(eng.get_bytecode(), ss);
  REQUIRE(save_result == injamm::error_code::none);

  auto loaded = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE(loaded.has_value());

  injamm::engine<BcRootData> loaded_eng(std::move(*loaded));
  auto                       result = loaded_eng.render(BcRootData{});
  REQUIRE(result.has_value());
  REQUIRE(*result == *expected);
}

/** @brief セクション + if/else を含むテンプレートの保存・読込 */
TEST_CASE("bytecode save/load round-trip: section + if/else", "[bytecode_io]") {
  auto        eng = injamm::engine<BcUsersData>("{{#users}}{{name}}{{#if age > 20}}(old){{/if}} {{/users}}");
  BcUsersData data{{{"Alice", 20}, {"Bob", 25}}};
  auto        expected = eng.render(data);
  REQUIRE(expected.has_value());

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);

  auto loaded = injamm::load_bytecode<BcUsersData>(ss);
  REQUIRE(loaded.has_value());

  injamm::engine<BcUsersData> loaded_eng(std::move(*loaded));
  auto                        result = loaded_eng.render(data);
  REQUIRE(result.has_value());
  REQUIRE(*result == *expected);
}

/** @brief partial を含むテンプレートの保存・読込 */
TEST_CASE("bytecode save/load round-trip: partials", "[bytecode_io]") {
  auto      eng = injamm::engine<BcCompany>("{{#partialdef card}}{{name}}{{/partialdef}}{{>card}}");
  BcCompany data{.name = "Acme", .founder = {"John", {"NYC", "USA"}}};
  auto      expected = eng.render(data);
  REQUIRE(expected.has_value());

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);

  auto loaded = injamm::load_bytecode<BcCompany>(ss);
  REQUIRE(loaded.has_value());

  injamm::engine<BcCompany> loaded_eng(std::move(*loaded));
  auto                      result = loaded_eng.render(data);
  REQUIRE(result.has_value());
  REQUIRE(*result == *expected);
}

/** @brief フィルターを含むテンプレートの保存・読込 */
TEST_CASE("bytecode save/load round-trip: filters", "[bytecode_io]") {
  auto eng      = injamm::engine<BcRootData>("{{app_name|upper}}");
  auto expected = eng.render(BcRootData{});
  REQUIRE(expected.has_value());

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);

  auto loaded = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE(loaded.has_value());

  injamm::engine<BcRootData> loaded_eng(std::move(*loaded));
  auto                       result = loaded_eng.render(BcRootData{});
  REQUIRE(result.has_value());
  REQUIRE(*result == *expected);
}

/** @brief 重複リテラルは先頭インデックスを維持し、stream/vector 出力が一致する */
TEST_CASE("bytecode io: duplicate literal index and stream/vector parity", "[bytecode_io]") {
  injamm::detail::bytecode bc;
  bc.literals.reserve(20);
  for (int i = 0; i < 20; ++i) {
    if (i == 0 || i == 17) bc.literals.emplace_back("dup");
    else bc.literals.emplace_back("lit" + std::to_string(i));
  }
  for (auto const& lit : bc.literals) bc.literal_total_size += lit.size();
  bc.var_refs.emplace_back();
  auto& ref = bc.var_refs.back();
  ref.key = "name";
  ref.section_op_count = 1;
  ref.section_ops[0].kind = injamm::detail::section_filter_op_kind::join;
  ref.section_ops[0].str_arg1 = "dup";
  injamm::detail::string_filter_entry filter{};
  filter.filter = injamm::detail::string_filter::replace;
  filter.str_arg1 = "dup";
  filter.str_arg2 = "dup";
  ref.filters.push_back(filter);
  ref.filter_order.push_back(0);
  bc.add_instruction(injamm::detail::bc_opcode::emit_var, 0);
  bc.add_instruction(injamm::detail::bc_opcode::halt);

  std::vector<std::uint8_t> bytes;
  REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
  std::ostringstream os;
  REQUIRE(injamm::save_bytecode(bc, os) == injamm::error_code::none);
  std::string const stream_bytes = os.str();
  REQUIRE(bytes.size() == stream_bytes.size());
  CHECK(std::equal(bytes.begin(), bytes.end(), reinterpret_cast<unsigned char const*>(stream_bytes.data())));

  auto loaded = injamm::load_bytecode<BcUser>(std::span<std::uint8_t const>(bytes.data(), bytes.size()));
  REQUIRE(loaded.has_value());
  REQUIRE(loaded->var_refs.size() == 1);
  auto const& loaded_ref = loaded->var_refs[0];
  REQUIRE(loaded_ref.section_op_count == 1);
  CHECK(loaded_ref.section_ops[0].str_arg1 == "dup");
  CHECK(loaded_ref.section_ops[0].str_arg1_idx == 0u);
  REQUIRE(loaded_ref.filters.size() == 1);
  CHECK(loaded_ref.filters[0].str_arg1 == "dup");
  CHECK(loaded_ref.filters[0].str_arg1_idx == 0u);
  CHECK(loaded_ref.filters[0].str_arg2 == "dup");
  CHECK(loaded_ref.filters[0].str_arg2_idx == 0u);
}

/** @brief 重複リテラルを 16 件未満でも線形探索で先頭一致を維持する */
TEST_CASE("bytecode io: small literal table first-match", "[bytecode_io]") {
  injamm::detail::bytecode bc;
  bc.literals = {"dup", "x", "dup"};
  for (auto const& lit : bc.literals) bc.literal_total_size += lit.size();
  bc.var_refs.emplace_back();
  auto& ref = bc.var_refs.back();
  ref.key = "name";
  injamm::detail::string_filter_entry filter{};
  filter.filter = injamm::detail::string_filter::replace;
  filter.str_arg1 = "dup";
  filter.str_arg2 = "dup";
  ref.filters.push_back(filter);
  ref.filter_order.push_back(0);
  bc.add_instruction(injamm::detail::bc_opcode::emit_var, 0);
  bc.add_instruction(injamm::detail::bc_opcode::halt);

  std::vector<std::uint8_t> bytes;
  REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
  auto loaded = injamm::load_bytecode<BcUser>(std::span<std::uint8_t const>(bytes.data(), bytes.size()));
  REQUIRE(loaded.has_value());
  REQUIRE(loaded->var_refs.size() == 1);
  REQUIRE(loaded->var_refs[0].filters.size() == 1);
  CHECK(loaded->var_refs[0].filters[0].str_arg1_idx == 0u);
  CHECK(loaded->var_refs[0].filters[0].str_arg2_idx == 0u);
}

/** @brief ループ変数を含むテンプレートの保存・読込 */
