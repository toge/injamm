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

struct PartialFastLeaf {
  std::string label;
  int         qty = 0;
};

struct PartialFastRoot {
  std::string                  title;
  std::vector<PartialFastLeaf> leaves;
};

struct PartialBindMid {
  std::vector<std::string> tags;
};

struct PartialBindRoot {
  std::vector<PartialBindMid> mids;
};

struct PartialRuntimeMapRoot {
  int         dummy = 0;
  std::string find(std::string_view key) const {
    if (key == "dyn") return "FROM_ROOT";
    return {};
  }
};

template <>
struct glz::meta<PartialFastLeaf> {
  using T                     = PartialFastLeaf;
  static constexpr auto value = glz::object("label", &T::label, "qty", &T::qty);
};

template <>
struct glz::meta<PartialFastRoot> {
  using T                     = PartialFastRoot;
  static constexpr auto value = glz::object("title", &T::title, "leaves", &T::leaves);
};

template <>
struct glz::meta<PartialBindMid> {
  using T                     = PartialBindMid;
  static constexpr auto value = glz::object("tags", &T::tags);
};

template <>
struct glz::meta<PartialBindRoot> {
  using T                     = PartialBindRoot;
  static constexpr auto value = glz::object("mids", &T::mids);
};

template <>
struct glz::meta<PartialRuntimeMapRoot> {
  using T                     = PartialRuntimeMapRoot;
  static constexpr auto value = glz::object("dummy", &T::dummy);
};

TEST_CASE("partial_keeps_is_simple_when_keys_absent_from_root", "[injamm][partial]") {
  PartialFastRoot data{"ROOT", {{"A", 1}, {"B", 2}}};

  // 要素専用キーのみ参照するインライン partial は is_simple と root_fb_none を維持する
  auto inline_eng = injamm::engine<PartialFastRoot>{
    "{{#partialdef leaf}}{{label}}={{qty}};{{/partialdef}}"
    "{{#partialdef wrap}}[{{>leaf}}]{{/partialdef}}"
    "{{#leaves}}{{>wrap}}{{/leaves}}"};
  auto const& entries = inline_eng.get_bytecode().partial_entries;
  auto leaf_it = std::find_if(entries.begin(), entries.end(), [](auto const& e) { return e.name == "leaf"; });
  REQUIRE(leaf_it != entries.end());
  REQUIRE(leaf_it->bc != nullptr);
  CHECK(leaf_it->bc->is_simple);
  REQUIRE(leaf_it->bc->var_refs.size() == 2);
  for (auto const& ref : leaf_it->bc->var_refs) {
    CHECK(ref.root_fallback == injamm::detail::root_fb_none);
  }
  auto r = inline_eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "[A=1;][B=2;]");

  // 外部 make_partial でも is_simple と root_fb_none を維持する
  auto ext_entry = injamm::make_partial<PartialFastRoot>("leaf", "{{label}}:{{qty}};");
  REQUIRE(ext_entry.bc != nullptr);
  CHECK(ext_entry.bc->is_simple);
  auto ext_eng = injamm::engine<PartialFastRoot>{"{{#leaves}}{{>leaf}}{{/leaves}}", {ext_entry}};
  REQUIRE(ext_eng.get_bytecode().partial_entries.size() == 1);
  CHECK(ext_eng.get_bytecode().partial_entries[0].bc->is_simple);
  auto ext_r = ext_eng.render(data);
  REQUIRE(ext_r.has_value());
  CHECK(*ext_r == "A:1;B:2;");

  // シリアライズ→デシリアライズ後も is_simple を維持する
  std::ostringstream oss;
  REQUIRE(injamm::save_bytecode(inline_eng.get_bytecode(), oss) == injamm::error_code::none);
  std::istringstream iss(oss.str());
  auto loaded = injamm::load_bytecode<PartialFastRoot>(iss);
  REQUIRE(loaded.has_value());
  auto reloaded_eng = injamm::engine<PartialFastRoot>{std::move(*loaded)};
  auto const& r_entries = reloaded_eng.get_bytecode().partial_entries;
  auto r_leaf_it = std::find_if(r_entries.begin(), r_entries.end(), [](auto const& e) { return e.name == "leaf"; });
  REQUIRE(r_leaf_it != r_entries.end());
  REQUIRE(r_leaf_it->bc != nullptr);
  CHECK(r_leaf_it->bc->is_simple);
  auto reloaded_r = reloaded_eng.render(data);
  REQUIRE(reloaded_r.has_value());
  CHECK(*reloaded_r == "[A=1;][B=2;]");
}

TEST_CASE("partial_explicit_root_and_leaf_keys_keep_is_simple", "[injamm][partial]") {
  PartialFastRoot data{"ROOT", {{"A", 1}, {"B", 2}}};
  auto eng = injamm::engine<PartialFastRoot>{
    "{{#partialdef row}}{{root.title}}/{{label}}={{qty}};{{/partialdef}}"
    "{{#leaves}}{{>row}}{{/leaves}}"};
  REQUIRE(eng.get_bytecode().partial_entries.size() == 1);
  auto const& pbc = eng.get_bytecode().partial_entries[0].bc;
  REQUIRE(pbc != nullptr);
  CHECK(pbc->is_simple);
  auto r = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "ROOT/A=1;ROOT/B=2;");
}

TEST_CASE("partial_marks_fallback_for_root_key_dot_path_and_runtime_root", "[injamm][partial]") {
  PartialFastRoot data{"ROOT", {{"A", 1}, {"B", 2}}};

  // ルート型に存在するキーを含む partial は is_simple = false / root_fb_unproven
  auto root_key_eng = injamm::engine<PartialFastRoot>{
    "{{#partialdef row}}{{title}}:{{label}};{{/partialdef}}"
    "{{#leaves}}{{>row}}{{/leaves}}"};
  REQUIRE(root_key_eng.get_bytecode().partial_entries.size() == 1);
  auto const& rk_bc = root_key_eng.get_bytecode().partial_entries[0].bc;
  REQUIRE(rk_bc != nullptr);
  CHECK_FALSE(rk_bc->is_simple);
  REQUIRE(rk_bc->var_refs.size() == 2);
  CHECK(rk_bc->var_refs[0].root_fallback == injamm::detail::root_fb_unproven);
  CHECK(rk_bc->var_refs[1].root_fallback == injamm::detail::root_fb_none);
  auto rk_r = root_key_eng.render(data);
  REQUIRE(rk_r.has_value());
  CHECK(*rk_r == "ROOT:A;ROOT:B;");

  // ドットパスを含む partial は保守的に is_simple = false
  auto dot_eng = injamm::engine<BcPartialScopeData>{
    "{{#partialdef p}}{{profile.name}}{{/partialdef}}{{#items}}{{>p}}{{/items}}"};
  REQUIRE(dot_eng.get_bytecode().partial_entries.size() == 1);
  CHECK_FALSE(dot_eng.get_bytecode().partial_entries[0].bc->is_simple);

  // 異型 make_partial<Leaf> を engine<Root> に渡した場合、Root のキーに合わせて昇格し元エントリは破壊しない
  // （title は Leaf に無いが Root に存在する）
  auto leaf_partial = injamm::make_partial<PartialFastLeaf>("p", "{{title}};");
  REQUIRE(leaf_partial.bc != nullptr);
  CHECK(leaf_partial.bc->is_simple);
  auto cross_eng = injamm::engine<PartialFastRoot>{"{{#leaves}}{{>p}}{{/leaves}}", {leaf_partial}};
  CHECK(leaf_partial.bc->is_simple);  // 元の partial_entry は非破壊
  REQUIRE(cross_eng.get_bytecode().partial_entries.size() == 1);
  CHECK_FALSE(cross_eng.get_bytecode().partial_entries[0].bc->is_simple);
  auto cross_r = cross_eng.render(data);
  REQUIRE(cross_r.has_value());
  CHECK(*cross_r == "ROOT;ROOT;");

  // runtime_field_accessible なルート型は保守的に root_fb_unproven / is_simple = false
  auto rt_eng = injamm::engine<PartialRuntimeMapRoot>{
    "{{#partialdef p}}{{dyn}}{{/partialdef}}{{>p}}"};
  REQUIRE(rt_eng.get_bytecode().partial_entries.size() == 1);
  CHECK_FALSE(rt_eng.get_bytecode().partial_entries[0].bc->is_simple);
  CHECK(rt_eng.get_bytecode().partial_entries[0].bc->var_refs[0].root_fallback == injamm::detail::root_fb_unproven);
  auto rt_r = rt_eng.render(PartialRuntimeMapRoot{});
  REQUIRE(rt_r.has_value());
  CHECK(*rt_r == "FROM_ROOT");
}

TEST_CASE("partial_is_simple_litvar_resolves_nested_loop_binding", "[injamm][partial]") {
  PartialBindRoot data{{PartialBindMid{{"a", "b"}}, PartialBindMid{{"c"}}}};
  auto eng = injamm::engine<PartialBindRoot>{
    "{{#partialdef p}}tag={{tags}};{{/partialdef}}"
    "{{#mids}}{{#tags}}{{>p}}{{/tags}}{{/mids}}"};
  REQUIRE(eng.get_bytecode().partial_entries.size() == 1);
  auto const& pbc = eng.get_bytecode().partial_entries[0].bc;
  REQUIRE(pbc != nullptr);
  CHECK(pbc->is_simple);
  auto r = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "tag=a;tag=b;tag=c;");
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
