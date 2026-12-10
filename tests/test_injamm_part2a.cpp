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

TEST_CASE("compare_loop_index_self_is_always_true", "[injamm][loop][compare]") {
  /** loop.index == loop.index は恒真（両辺とも現在ループの index） */
  auto bc = injamm::engine<CmpLoopData>("{{#items}}{{#if loop.index == loop.index}}Y{{else}}N{{/if}}{{/items}}");
  CmpLoopData d;
  auto r = bc.render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "YY");
}





TEST_CASE("compare_non_root_variable_rhs", "[injamm][compare]") {
  /** 変数 RHS は value → root の順で実行時解決される（要素 score と root target の比較） */
  auto bc = injamm::engine<CmpScoreData>("{{#items}}{{#if score == target}}Y{{else}}N{{/if}}{{/items}}");
  CmpScoreData d;
  auto r = bc.render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "NYN");
}

TEST_CASE("loop_parent_is_last_in_nested_if", "[injamm][loop]") {
  BcNestedLoopData data{.groups = {{.items = {1}}, {.items = {2}}}};
  auto             bc = injamm::engine<BcNestedLoopData>("{{#groups}}{{#items}}{{#if loop.parent.is_last}}L{{else}}N{{/if}}{{/items}}{{/groups}}");
  auto             r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NL");
}

TEST_CASE("loop_parent_is_even_var", "[injamm][loop]") {
  BcNestedLoopData data{.groups = {{.items = {1, 2}}, {.items = {3}}}};
  auto             bc = injamm::engine<BcNestedLoopData>("{{#groups}}{{#items}}({{loop.parent.is_even}}/{{loop.is_odd}}){{/items}}{{/groups}}");
  auto             r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "(true/false)(true/true)(false/false)");
}

// ---- enum テスト ----










#ifndef INJAMM_NO_ENUM_REGISTRY
TEST_CASE("enum_basic_output", "[injamm][enum]") {
  /** {{status}} → "Active" (HTMLエスケープあり) */
  BcEnumData data{.status = BcStatus::Active};
  auto       bc = injamm::engine<BcEnumData>("{{status}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Active");
}

TEST_CASE("enum_raw_output", "[injamm][enum]") {
  /** {{{status}}} → "Active" (生出力、名前に特殊文字なし) */
  BcEnumData data{.status = BcStatus::Active};
  auto       bc = injamm::engine<BcEnumData>("{{{status}}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Active");
}

TEST_CASE("enum_pending_output", "[injamm][enum]") {
  /** {{status}} → "Pending" を返す */
  BcEnumData data{.status = BcStatus::Pending};
  auto       bc = injamm::engine<BcEnumData>("Status: {{status}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Status: Pending");
}
#endif

TEST_CASE("enum_unknown_value_fallback", "[injamm][enum]") {
  /** 未知の enum 値 → underlying 整数を10進で出力 */
  BcEnumData data{.status = static_cast<BcStatus>(42)};
  auto       bc = injamm::engine<BcEnumData>("{{status}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "42");
}

TEST_CASE("enum_truthiness_truthy", "[injamm][enum]") {
  /** {{#if status}} → 非0 なら真 (Active=1) */
  BcEnumData data{.status = BcStatus::Active};
  auto       bc = injamm::engine<BcEnumData>("{{#if status}}YES{{else}}NO{{/if}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "YES");
}

TEST_CASE("enum_truthiness_falsy", "[injamm][enum]") {
  /** {{#if status}} → 0 (Unknown) は偽 */
  BcEnumData data{.status = BcStatus::Unknown};
  auto       bc = injamm::engine<BcEnumData>("{{#if status}}YES{{else}}NO{{/if}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

TEST_CASE("enum_inverted_section_truthy", "[injamm][enum]") {
  /** {{^status}} → 非0 なら逆セクションは描画されない */
  BcEnumData data{.status = BcStatus::Active};
  auto       bc = injamm::engine<BcEnumData>("{{^status}}EMPTY{{/status}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("enum_inverted_section_falsy", "[injamm][enum]") {
  /** {{^status}} → 0 (Unknown) なら逆セクションが描画される */
  BcEnumData data{.status = BcStatus::Unknown};
  auto       bc = injamm::engine<BcEnumData>("{{^status}}EMPTY{{/status}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "EMPTY");
}

#ifndef INJAMM_NO_ENUM_REGISTRY
TEST_CASE("enum_compare_eq_string_literal_true", "[injamm][enum]") {
  /** {{#if status == "Pending"}} → Pending のとき真 */
  BcEnumData data{.status = BcStatus::Pending};
  auto       bc = injamm::engine<BcEnumData>("{{#if status == \"Pending\"}}YES{{else}}NO{{/if}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "YES");
}

TEST_CASE("enum_compare_eq_string_literal_false", "[injamm][enum]") {
  /** {{#if status == "Active"}} → Pending のとき偽 */
  BcEnumData data{.status = BcStatus::Pending};
  auto       bc = injamm::engine<BcEnumData>("{{#if status == \"Active\"}}YES{{else}}NO{{/if}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

TEST_CASE("enum_compare_ne_string_literal_true", "[injamm][enum]") {
  /** {{#if status != "Active"}} → Pending のとき真 */
  BcEnumData data{.status = BcStatus::Pending};
  auto       bc = injamm::engine<BcEnumData>("{{#if status != \"Active\"}}YES{{else}}NO{{/if}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "YES");
}

TEST_CASE("enum_compare_ne_string_literal_false", "[injamm][enum]") {
  /** {{#if status != "Pending"}} → Pending のとき偽 */
  BcEnumData data{.status = BcStatus::Pending};
  auto       bc = injamm::engine<BcEnumData>("{{#if status != \"Pending\"}}YES{{else}}NO{{/if}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

TEST_CASE("enum_optional_empty", "[injamm][enum]") {
  /** std::optional<BcStatus> が空の場合は何も出力しない */
  BcEnumData data{.opt_status = std::nullopt};
  auto       bc = injamm::engine<BcEnumData>("{{opt_status}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("enum_optional_value", "[injamm][enum]") {
  /** std::optional<BcStatus> に値がある場合は列挙子名を出力する */
  BcEnumData data{.opt_status = BcStatus::Inactive};
  auto       bc = injamm::engine<BcEnumData>("{{opt_status}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Inactive");
}

TEST_CASE("enum_nested_path", "[injamm][enum]") {
  /** {{user.status}} → ネストパス経由で enum を出力 */
  BcEnumNested data{.user = {.status = BcStatus::Pending}};
  auto         bc = injamm::engine<BcEnumNested>("{{user.status}}");
  auto         r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Pending");
}

TEST_CASE("enum_special_escaped", "[injamm][enum]") {
  /** {{special_enum}} → HTMLエスケープあり (Alert に特殊文字はないが両方のコードパスを検証) */
  BcSpecialEnumData data{.special_enum = BcSpecialEnum::Alert};
  auto              bc = injamm::engine<BcSpecialEnumData>("{{special_enum}}");
  auto              r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Alert");
}

TEST_CASE("enum_special_raw", "[injamm][enum]") {
  /** {{{special_enum}}} → 生出力 */
  BcSpecialEnumData data{.special_enum = BcSpecialEnum::Alert};
  auto              bc = injamm::engine<BcSpecialEnumData>("{{{special_enum}}}");
  auto              r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Alert");
}

TEST_CASE("enum_special_html_chars_escaped", "[injamm][enum]") {
  /** {{html_chars}} → HTMLエスケープされる */
  BcSpecialEnumData data{.special_enum = BcSpecialEnum::Alert, .html_chars = "<>&"};
  auto              bc = injamm::engine<BcSpecialEnumData>("{{html_chars}}");
  auto              r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "&lt;&gt;&amp;");
}

TEST_CASE("enum_special_html_chars_raw", "[injamm][enum]") {
  /** {{{html_chars}}} → 生出力 */
  BcSpecialEnumData data{.special_enum = BcSpecialEnum::Alert, .html_chars = "<>&"};
  auto              bc = injamm::engine<BcSpecialEnumData>("{{{html_chars}}}");
  auto              r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "<>&");
}

TEST_CASE("enum_special_escaped_vs_raw_differ", "[injamm][enum]") {
  /** {{x}} と {{{x}}} で出力が異なることを検証 */
  BcSpecialEnumData data{.special_enum = BcSpecialEnum::Alert, .html_chars = "<>&"};
  auto              bc_esc = injamm::engine<BcSpecialEnumData>("{{html_chars}}");
  auto              r_esc  = bc_esc.render(data);
  REQUIRE(r_esc.has_value());
  auto bc_raw = injamm::engine<BcSpecialEnumData>("{{{html_chars}}}");
  auto r_raw  = bc_raw.render(data);
  REQUIRE(r_raw.has_value());
  CHECK(*r_esc != *r_raw);
  CHECK(*r_esc == "&lt;&gt;&amp;");
  CHECK(*r_raw == "<>&");
}
#endif

TEST_CASE("enum_compare_unknown_string_no_match", "[injamm][enum]") {
  /** 存在しない列挙子名での比較は常に偽 */
  BcEnumData data{.status = BcStatus::Active};
  auto       bc = injamm::engine<BcEnumData>("{{#if status == \"Nonexistent\"}}YES{{else}}NO{{/if}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

TEST_CASE("bc_const_if_0_no_else", "[injamm][const_if]") {
  /** if 0 は常に偽なので then 節が出力されない */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if 0}}yes{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("bc_const_if_1_no_else", "[injamm][const_if]") {
  /** if 1 は常に真なので then 節が出力される */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if 1}}yes{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("bc_const_if_0_with_else", "[injamm][const_if]") {
  /** if 0 は常に偽なので else 節が出力される */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if 0}}yes{{else}}no{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "no");
}

TEST_CASE("bc_const_if_1_with_else", "[injamm][const_if]") {
  /** if 1 は常に真なので then 節が出力され else 節はスキップ */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if 1}}yes{{else}}no{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("bc_const_if_neg0", "[injamm][const_if]") {
  /** !0 は常に真 */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if !0}}yes{{else}}no{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("bc_const_if_neg1", "[injamm][const_if]") {
  /** !1 は常に偽 */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if !1}}yes{{else}}no{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "no");
}

TEST_CASE("bc_const_if_nested", "[injamm][const_if]") {
  /** if 0 の中身がスキップされても外側の else 節が正しく動作する */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if 0}}never{{else}}outer{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "outer");
}

TEST_CASE("bc_const_if_42", "[injamm][const_if]") {
  /** 非ゼロリテラルは常に真 */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("{{#if 42}}yes{{else}}no{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("bc_const_if_negative", "[injamm][const_if]") {
  /** 負のリテラルは常に真 */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("{{#if -1}}yes{{else}}no{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("bc_const_if_surrounded_by_literal", "[injamm][const_if]") {
  /** 定数 if の前後にリテラルテキストがある場合 */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("pre{{#if 0}}mid{{/if}}post");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "prepost");
}

TEST_CASE("bc_const_if_else_with_literal", "[injamm][const_if]") {
  /** 定数 if の else 節にリテラルと変数の混在 */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if 0}}{{name}}{{else}}found{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "found");
}

TEST_CASE("bc_const_if_via_atvar_0", "[injamm][const_if][atvar]") {
  /** @var 展開で if 0 に解決され、then 節がスキップされる */
  BcIfData                                        data{"alice", 42};
  std::map<std::string, std::string, std::less<>> consts{{"flag", "0"}};
  auto                                            bc = injamm::engine<BcIfData>("{{#if @var(flag)}}yes{{else}}no{{/if}}", consts);
  auto                                            r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "no");
}

TEST_CASE("bc_const_if_via_atvar_1", "[injamm][const_if][atvar]") {
  /** @var 展開で if 1 に解決され、else 節がスキップされる */
  BcIfData                                        data{"alice", 42};
  std::map<std::string, std::string, std::less<>> consts{{"flag", "1"}};
  auto                                            bc = injamm::engine<BcIfData>("{{#if @var(flag)}}yes{{else}}no{{/if}}", consts);
  auto                                            r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("bc_const_if_0_inverted_in_skipped_body", "[injamm][const_if]") {
  /** 回帰: if 0 本体スキップ中に反転セクション {{^age}} があっても正しくスキップされる */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("{{#if 0}}{{^age}}inv{{/age}}never{{/if}}ok");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "ok");
}

TEST_CASE("bc_const_if_1_else_inverted_in_skipped_body", "[injamm][const_if]") {
  /** 回帰: if 1 の else 本体スキップ中に反転セクションがあっても正しくスキップされる */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("{{#if 1}}A{{else}}{{^age}}inv{{/age}}B{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "A");
}

TEST_CASE("bc_const_if_0_else_inverted_renders", "[injamm][const_if]") {
  /** if 0 の else 本体に反転セクションがある場合は通常どおり描画される */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("{{#if 0}}never{{else}}{{^age}}inv{{/age}}{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "inv");
}

TEST_CASE("bc_mismatched_close_section_error", "[injamm][syntax]") {
  /** {{#a}}...{{/b}} のような閉じタグ取り違えは構文エラー */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("{{#name}}x{{/age}}");
  auto     r  = bc.render(data);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bc_mismatched_close_if_error", "[injamm][syntax]") {
  /** {{#if ...}} を別名で閉じるのは構文エラー */
  BcIfData data{"alice", 1};
  auto     bc = injamm::engine<BcIfData>("{{#if age}}x{{/name}}");
  auto     r  = bc.render(data);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bc_mismatched_close_inverted_error", "[injamm][syntax]") {
  /** {{^a}} を別名で閉じるのは構文エラー */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("{{^age}}x{{/name}}");
  auto     r  = bc.render(data);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bc_section_with_filter_close_matches_base", "[injamm][syntax]") {
  /** {{#users | take(1)}}...{{/users}} はベース名で閉じられれば従来どおり有効 */
  BcUsersData data;
  data.users.push_back(BcUser{"Alice", 30});
  data.users.push_back(BcUser{"Bob", 25});
  auto bc = injamm::engine<BcUsersData>("{{#users | take(1)}}{{name}}{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice");
}

// ---- partials テスト用データ型 ----








TEST_CASE("partial_self_cycle_compile_error", "[injamm][partial][syntax]") {
  /** 自己参照 partial はコンパイル時に構文エラー（実行時エラーにしない） */
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef a}}{{#partial a}}{{/partialdef}}{{> a}}"};
  auto          r   = eng.render(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("partial_mutual_cycle_compile_error", "[injamm][partial][syntax]") {
  /** a→b→a の相互参照 partial もコンパイル時に構文エラー */
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef a}}{{#partial b}}{{/partialdef}}"
                                                    "{{#partialdef b}}{{#partial a}}{{/partialdef}}{{> a}}"};
  auto          r   = eng.render(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("partial_mustache_cycle_compile_error", "[injamm][partial][syntax]") {
  /** {{> a}} 形式の自己参照もコンパイル時に検出する */
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef a}}{{> a}}{{/partialdef}}{{> a}}"};
  auto          r   = eng.render(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("partial_nested_no_cycle_still_works", "[injamm][partial]") {
  /** 非循環の入れ子 partial はトポロジカル順で従来どおり動作する */
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef outer}}[{{#partial inner}}]{{/partialdef}}"
                                                    "{{#partialdef inner}}I{{/partialdef}}{{> outer}}"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "[I]");
}

TEST_CASE("simple_partial_literal_only", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"|{{#partialdef greeting}}HELLO{{/partialdef}}{{#partial greeting}}|"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "|HELLO|");
}

TEST_CASE("simple_partial_with_vars", "[injamm][partial]") {
  // BcPartialUser をそのままコンテキストに使う（{{#user}} は構造体のフィールドを反復し、要素としては扱わない）
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef greeting}}{{name}}-{{age}}{{/partialdef}}{{#partial greeting}}|"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice-30|");
}

TEST_CASE("partial_multiple_uses", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef nameplate}}{{name}}({{age}}){{/partialdef}}"
                                                    "{{#partial nameplate}} {{#partial nameplate}} {{#partial nameplate}}"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice(30) Alice(30) Alice(30)");
}

TEST_CASE("partial_forward_reference", "[injamm][partial]") {
  BcPartialUser user{"Bob", 25};
  auto          eng = injamm::engine<BcPartialUser>{"before {{#partial info}} after{{#partialdef info}}{{name}}({{age}}){{/partialdef}}"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "before Bob(25) after");
}

TEST_CASE("partial_with_loop", "[injamm][partial]") {
  BcPartialUsers data{{{"Bob", 25}, {"Charlie", 35}}};
  auto           eng = injamm::engine<BcPartialUsers>{"{{#partialdef card}}{{name}}({{age}})/{{/partialdef}}"
                                                      "{{#users}}{{#partial card}}{{/users}}"};
  auto           r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Bob(25)/Charlie(35)/");
}

TEST_CASE("partial_with_loop_resolves_all_reference_forms", "[injamm][partial]") {
  BcPartialScopeData data{"root", true, 30, {"ROOT"}, {{{"ITEM-A"}}, {{"ITEM-B"}}}};
  auto eng = injamm::engine<BcPartialScopeData>{
    "{{#partialdef scope}}{{root_only}}|{{profile.name}}|{{root_only | upper}}|"
    "{{#if active}}T{{else}}F{{/if}}|{{#if age > 18}}G{{else}}S{{/if}}|"
    "{{#if active && age}}A{{else}}B{{/if}}{{/partialdef}}"
    "{{#items}}[{{>scope}}]{{/items}}"};
  auto r = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "[root|ITEM-A|ROOT|T|G|A][root|ITEM-B|ROOT|T|G|A]");

  data.active = false;
  r = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "[root|ITEM-A|ROOT|F|G|B][root|ITEM-B|ROOT|F|G|B]");
}

TEST_CASE("simple_partial_with_loop_uses_value_then_root", "[injamm][partial]") {
  BcPartialScopeData data{"root", true, 30, {"ROOT"}, {{{"ITEM-A"}}, {{"ITEM-B"}}}};
  auto inline_partial = injamm::engine<BcPartialScopeData>{
    "{{#partialdef scope}}{{root_only}}|{{profile.name}}{{/partialdef}}"
    "{{#items}}[{{>scope}}]{{/items}}"};
  auto inline_result = inline_partial.render(data);
  REQUIRE(inline_result.has_value());
  CHECK(*inline_result == "[root|ITEM-A][root|ITEM-B]");

  auto external_partial = injamm::engine<BcPartialScopeData>{
    "{{#items}}{{>scope}}{{/items}}",
    {injamm::make_partial<BcPartialScopeData>("scope", "{{root_only}}|{{profile.name}};")}};
  auto external_result = external_partial.render(data);
  REQUIRE(external_result.has_value());
  CHECK(*external_result == "root|ITEM-A;root|ITEM-B;");

  auto legacy_bc = inline_partial.get_bytecode();
  for (auto const& entry : legacy_bc.partial_entries) {
    if (!entry.bc) continue;
    entry.bc->is_simple = true;
    for (auto& ref : entry.bc->var_refs) {
      ref.root_fallback = injamm::detail::root_fb_none;
    }
  }
  auto legacy_partial = injamm::engine<BcPartialScopeData>{std::move(legacy_bc)};
  auto legacy_result  = legacy_partial.render(data);
  REQUIRE(legacy_result.has_value());
  CHECK(*legacy_result == "[root|ITEM-A][root|ITEM-B]");
}

TEST_CASE("partial_render_by_name", "[injamm][partial]") {
  BcPartialUser user{"Dave", 40};
  auto          eng  = injamm::engine<BcPartialUser>{"{{#partialdef sidebar}}{{name}}'s page{{/partialdef}}full: {{#partial sidebar}}|end"};
  auto          full = eng.render(user);
  REQUIRE(full.has_value());
  CHECK(*full == "full: Dave's page|end");

  auto side = eng.render(user, "sidebar");
  REQUIRE(side.has_value());
  CHECK(*side == "Dave's page");
}
