#include "injamm.hpp"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <climits>
#include <forward_list>
#include <memory>
#include <string>
#include <glaze/glaze.hpp>
#include <map>
#include <optional>
#include <set>
#include <vector>

#include "test_injamm_ct_shared.hpp"

TEST_CASE("ct_partial_literal_only", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string("|{{#partialdef greeting}}HELLO{{/partialdef}}{{#partial greeting}}|");
  auto r              = injamm::render<tmpl>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "|HELLO|");
}

TEST_CASE("ct_partial_with_vars", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef greeting}}{{name}}-{{age}}{{/partialdef}}{{#partial greeting}}|");
  auto r              = injamm::render<tmpl>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice-30|");
}

TEST_CASE("ct_partial_multiple_uses", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef nameplate}}{{name}}({{age}}){{/partialdef}}"
                                             "{{#partial nameplate}} {{#partial nameplate}} {{#partial nameplate}}");
  auto r              = injamm::render<tmpl>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice(30) Alice(30) Alice(30)");
}

TEST_CASE("ct_partial_forward_reference", "[injamm][ct][partial]") {
  CtUser user{"Bob", 25};
  auto constexpr tmpl = injamm::fixed_string("before {{#partial info}} after{{#partialdef info}}{{name}}({{age}}){{/partialdef}}");
  auto r              = injamm::render<tmpl>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "before Bob(25) after");
}

TEST_CASE("ct_partial_with_loop", "[injamm][ct][partial]") {
  CtUsersData data{};
  data.users.push_back(CtUser{"Bob", 25});
  data.users.push_back(CtUser{"Charlie", 35});
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef card}}{{name}}({{age}})/{{/partialdef}}"
                                             "{{#users}}{{#partial card}}{{/users}}");
  auto r              = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Bob(25)/Charlie(35)/");
}

TEST_CASE("ct_partial_with_loop_resolves_all_reference_forms", "[injamm][ct][partial]") {
  CtPartialScopeData data{"root", true, 30, {"ROOT"}, {{{"ITEM-A"}}, {{"ITEM-B"}}}};
  auto constexpr tmpl =
    injamm::fixed_string("{{#partialdef scope}}{{root_only}}|{{profile.name}}|{{root_only | upper}}|"
                         "{{#if active}}T{{else}}F{{/if}}|{{#if age > 18}}G{{else}}S{{/if}}|"
                         "{{#if active && age}}A{{else}}B{{/if}}{{/partialdef}}"
                         "{{#items}}[{{>scope}}]{{/items}}");
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "[root|ITEM-A|ROOT|T|G|A][root|ITEM-B|ROOT|T|G|A]");

  data.active = false;
  r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "[root|ITEM-A|ROOT|F|G|B][root|ITEM-B|ROOT|F|G|B]");
}

TEST_CASE("ct_simple_partial_with_loop_uses_value_then_root", "[injamm][ct][partial]") {
  CtPartialScopeData data{"root", true, 30, {"ROOT"}, {{{"ITEM-A"}}, {{"ITEM-B"}}}};
  auto constexpr tmpl =
    injamm::fixed_string("{{#partialdef scope}}{{root_only}}|{{profile.name}}{{/partialdef}}"
                         "{{#items}}[{{>scope}}]{{/items}}");
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "[root|ITEM-A][root|ITEM-B]");
}

TEST_CASE("ct_partial_explicit_root_not_shadowed", "[injamm][ct][partial][root][v7]") {
  CtPartialScopeData data{"root", true, 30, {"ROOT"}, {{{"ITEM-A"}}, {{"ITEM-B"}}}};

  /** 明示 root.X は partial 内でも値側を走査しない */
  auto constexpr t1 = injamm::fixed_string(
    "{{#partialdef scope}}{{root.profile.name}}{{/partialdef}}{{#items}}[{{>scope}}]{{/items}}");
  auto r1 = injamm::render<t1>(data);
  REQUIRE(r1.has_value());
  CHECK(*r1 == "[ROOT][ROOT]");

  /** 比較 RHS の root.X も要素で影にならない */
  auto constexpr t2 = injamm::fixed_string(
    "{{#partialdef scope}}{{#if profile.name == root.profile.name}}Y{{else}}N{{/if}}{{/partialdef}}"
    "{{#items}}[{{>scope}}]{{/items}}");
  auto r2 = injamm::render<t2>(data);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "[N][N]");
}

TEST_CASE("ct_partial_render_by_name", "[injamm][ct][partial]") {
  CtUser user{"Dave", 40};
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef sidebar}}{{name}}'s page{{/partialdef}}full: {{#partial sidebar}}|end");
  auto full           = injamm::render<tmpl>(user);
  REQUIRE(full.has_value());
  CHECK(*full == "full: Dave's page|end");

  auto side = injamm::render_partial<tmpl>(user, "sidebar");
  REQUIRE(side.has_value());
  CHECK(*side == "Dave's page");
}

TEST_CASE("ct_partial_unknown_name_error", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef greeting}}HELLO{{/partialdef}}"
                                             "{{#partial missing}}");
  auto r              = injamm::render<tmpl>(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("ct_partial_circular_reference_forms", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  {
    auto r = injamm::render<injamm::fixed_string("{{#partialdef a}}{{#partial a}}{{/partialdef}}{{> a}}")>(user);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().ec == injamm::error_code::syntax_error);
    CHECK(r.error().custom_error_message == "circular partial reference");
  }
  {
    auto r = injamm::render<injamm::fixed_string("{{#partialdef a}}{{>a}}{{/partialdef}}{{>a}}")>(user);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().ec == injamm::error_code::syntax_error);
  }
}

TEST_CASE("ct_partial_undefined_include_error", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string("X{{> missing}}Y");
  auto r              = injamm::render<tmpl>(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
  CHECK(r.error().custom_error_message == "missing");
}

TEST_CASE("ct_partial_include_from_registry", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  using Reg = injamm::ct_partials<"header", "<h1>{{name}}({{age}})</h1>">;
  auto constexpr tmpl = injamm::fixed_string("{{> header}} {{name}}");
  auto r              = injamm::render<tmpl, Reg>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "<h1>Alice(30)</h1> Alice");
}

TEST_CASE("ct_partial_include_registry_shared", "[injamm][ct][partial]") {
  CtUser user{"Bob", 25};
  using Reg = injamm::ct_partials<"header", "[{{name}}]", "footer", "({{age}})">;
  auto constexpr tmplA = injamm::fixed_string("{{> header}}|");
  auto constexpr tmplB = injamm::fixed_string("{{> footer}}|");
  auto a = injamm::render<tmplA, Reg>(user);
  auto b = injamm::render<tmplB, Reg>(user);
  REQUIRE(a.has_value());
  REQUIRE(b.has_value());
  CHECK(*a == "[Bob]|");
  CHECK(*b == "(25)|");
}

TEST_CASE("ct_partial_include_registry_with_partialdef", "[injamm][ct][partial]") {
  CtUser user{"Bob", 25};
  using Reg = injamm::ct_partials<"header", "[{{name}}]">;
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef inline}}{{name}}{{/partialdef}}"
                                             "{{> header}}{{#partial inline}}");
  auto r              = injamm::render<tmpl, Reg>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "[Bob]Bob");
}

TEST_CASE("ct_partial_render_by_name_from_registry", "[injamm][ct][partial]") {
  CtUser user{"Dave", 40};
  using Reg = injamm::ct_partials<"sidebar", "{{name}}'s page">;
  auto constexpr tmpl = injamm::fixed_string("full: {{> sidebar}}|end");
  auto full           = injamm::render<tmpl, Reg>(user);
  REQUIRE(full.has_value());
  CHECK(*full == "full: Dave's page|end");

  auto side = injamm::render_partial<tmpl, Reg>(user, "sidebar");
  REQUIRE(side.has_value());
  CHECK(*side == "Dave's page");
}

TEST_CASE("ct_partial_include_unknown_name_error", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  using Reg = injamm::ct_partials<"header", "x">;
  auto constexpr tmpl = injamm::fixed_string("{{> missing}}");
  auto r              = injamm::render<tmpl, Reg>(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("ct_partial_in_partial", "[injamm][ct][partial]") {
  CtUsersData data{};
  data.users.push_back(CtUser{"Bob", 25});
  data.users.push_back(CtUser{"Charlie", 35});
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef name}}{{name}}{{/partialdef}}"
                                              "{{#partialdef card}}{{#partial name}}({{age}})/{{/partialdef}}"
                                              "{{#users}}{{#partial card}}{{/users}}");
  auto r              = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Bob(25)/Charlie(35)/");
}

TEST_CASE("ct_partialdef_now_basic", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string("|{{#partialdef greeting now}}Hi {{name}}{{/partialdef}}|");
  auto r              = injamm::render<tmpl>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "|Hi Alice|");
}

TEST_CASE("ct_partialdef_now_then_reuse", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef greeting now}}{{name}}{{/partialdef}} and {{#partial greeting}}");
  auto r              = injamm::render<tmpl>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice and Alice");
}

TEST_CASE("ct_partialdef_now_in_loop", "[injamm][ct][partial]") {
  CtUsersData data{};
  data.users.push_back(CtUser{"Bob", 25});
  data.users.push_back(CtUser{"Charlie", 35});
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{#partialdef name now}}{{name}}{{/partialdef}}{{/users}}");
  auto r              = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "BobCharlie");
}

TEST_CASE("ct_partialdef_local_basic", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string("|{{#partialdef greeting local}}Hi {{name}}{{/partialdef}}|");
  auto r              = injamm::render<tmpl>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "|Hi Alice|");
}

TEST_CASE("ct_partialdef_local_in_loop", "[injamm][ct][partial]") {
  CtUsersData data{};
  data.users.push_back(CtUser{"Bob", 25});
  data.users.push_back(CtUser{"Charlie", 35});
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{#partialdef name local}}{{name}}{{/partialdef}}{{/users}}");
  auto r              = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "BobCharlie");
}

TEST_CASE("ct_partialdef_local_not_reusable", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef greeting local}}{{name}}{{/partialdef}}{{#partial greeting}}");
  auto r              = injamm::render<tmpl>(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("ct_partialdef_local_not_referenced_by_include", "[injamm][ct][partial]") {
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef greeting local}}{{name}}{{/partialdef}}{{> greeting}}");
  auto r              = injamm::render<tmpl>(CtUser{"Alice", 30});
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);

  auto constexpr tmpl_now = injamm::fixed_string("{{#partialdef greeting now local}}{{name}}{{/partialdef}}{{> greeting}}");
  auto r_now              = injamm::render<tmpl_now>(CtUser{"Alice", 30});
  REQUIRE_FALSE(r_now.has_value());
  CHECK(r_now.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("ct_partialdef_local_does_not_shadow_nonlocal", "[injamm][ct][partial]") {
  auto constexpr tmpl = injamm::fixed_string(
    "{{#partialdef greeting local}}L{{name}}{{/partialdef}}|"
    "{{#partialdef greeting}}G{{name}}{{/partialdef}}{{> greeting}}");
  auto r = injamm::render<tmpl>(CtUser{"Alice", 30});
  REQUIRE(r.has_value());
  CHECK(*r == "LAlice|GAlice");
}

TEST_CASE("ct_partialdef_local_does_not_shadow_external_partial", "[injamm][ct][partial]") {
  using Reg = injamm::ct_partials<"greeting", "EXT">;
  auto constexpr tmpl = injamm::fixed_string(
    "{{#partialdef greeting local}}L{{name}}{{/partialdef}}|{{> greeting}}");
  CtUser user{"Alice", 30};
  auto   r = injamm::render<tmpl, Reg>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "LAlice|EXT");

  auto named = injamm::render_partial<tmpl, Reg>(user, "greeting");
  REQUIRE(named.has_value());
  CHECK(*named == "EXT");
}

TEST_CASE("ct_partialdef_now_local_combined", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  // now + local: 即時描画し、外部からは参照不可
  auto constexpr tmpl = injamm::fixed_string("|{{#partialdef greeting now local}}Hi {{name}}{{/partialdef}}|{{#partial greeting}}");
  auto r              = injamm::render<tmpl>(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("ct_partialdef_local_now_combined_order", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef greeting local now}}Hi {{name}}{{/partialdef}}");
  auto r              = injamm::render<tmpl>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Hi Alice");
}

TEST_CASE("ct_partialdef_nested_basic", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string(
    "{{#partialdef outer}}"
    "{{#partialdef inner}}{{name}}{{/partialdef}}"
    "x{{#partial inner}}y"
    "{{/partialdef}}"
    "|{{#partial outer}}|");
  auto r = injamm::render<tmpl>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "|xAlicey|");
}

TEST_CASE("ct_partialdef_nested_three_levels", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string(
    "{{#partialdef l1}}"
    "{{#partialdef l2}}"
    "{{#partialdef l3}}{{name}}{{/partialdef}}"
    "{{#partial l3}}"
    "{{/partialdef}}"
    "{{#partial l2}}"
    "{{/partialdef}}"
    "{{#partial l1}}");
  auto r = injamm::render<tmpl>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice");
}

TEST_CASE("ct_partialdef_nested_with_now", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string(
    "{{#partialdef outer}}"
    "{{#partialdef inner now}}{{name}}{{/partialdef}}"
    "{{/partialdef}}"
    "{{#partial outer}}");
  auto r = injamm::render<tmpl>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice");
}

// ---- render_partial<Tmpl, PartialName>（使う partial だけをコンパイル）----

TEST_CASE("ct_partial_render_selected_transitive", "[injamm][ct][partial]") {
  CtUser user{"Bob", 25};
  // card が name を推移参照。unused はいずれにも依存されない。
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef name}}{{name}}{{/partialdef}}"
                                             "{{#partialdef card}}{{#partial name}}:{{age}}/{{/partialdef}}"
                                             "{{#partialdef unused}}NEVER{{/partialdef}}");
  // 指定 partial とその推移的依存（card -> name）だけがコンパイルされる。
  // unused は byte コードから捨てられる。
  auto card = injamm::render_partial<tmpl, "card">(user);
  REQUIRE(card.has_value());
  CHECK(*card == "Bob:25/");

  auto name = injamm::render_partial<tmpl, "name">(user);
  REQUIRE(name.has_value());
  CHECK(*name == "Bob");
}

TEST_CASE("ct_partial_render_selected_skip_unrelated", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  // unused を参照しない leaf partial を指定 → 他はコンパイルされない
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef leaf}}LEAF:{{name}}{{/partialdef}}"
                                             "{{#partialdef unused}}UNUSED:{{age}}{{/partialdef}}");
  auto leaf = injamm::render_partial<tmpl, "leaf">(user);
  REQUIRE(leaf.has_value());
  CHECK(*leaf == "LEAF:Alice");
}

TEST_CASE("ct_partial_render_selected_unknown_name", "[injamm][ct][partial]") {
  // 存在しない partial 名を指定 → コンパイル時 static_assert で検出されるため、
  // こちらは実行時名前版（全コンパイル）の既存エラー挙動を確認する。
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef greets}}{{name}}{{/partialdef}}");
  auto r              = injamm::render_partial<tmpl>(user, "nope");
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("ct_partial_render_selected_simple_body_uses_unrolled_path", "[injamm][ct][partial]") {
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef name}}{{name}}{{/partialdef}}");
  using D            = injamm::detail::nttp_render_data<tmpl, false, false, CtUser>;
  using ClosureD     = injamm::detail::nttp_partial_closure_data<D, injamm::fixed_string("name")>;
  constexpr auto const& closure = ClosureD::closure;
  constexpr auto body_start = closure.count > 0 ? D::parsed.partial_body_starts[closure.order[closure.count - 1]] : closure.nested_body_start;
  constexpr auto body_end   = closure.count > 0 ? D::parsed.partial_body_ends[closure.order[closure.count - 1]] : closure.nested_body_end;
  using BodyD               = injamm::detail::nttp_partial_body_data<tmpl, body_start, body_end, false, false, CtUser>;
  static_assert(injamm::detail::ct_can_unroll_nttp<BodyD, CtUser>());
  CtUser user{"Bob", 25};
  auto   r = injamm::render_partial<tmpl, "name">(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Bob");
}

TEST_CASE("ct_partial_render_selected_drops_unreachable", "[injamm][ct][partial]") {
  // broken は存在しない partial を参照する不正な定義。
  // それを参照しない ok を指定してレンダリングする場合、broken はコンパイルされず
  // エラーにならない（byte コードから捨てられることを証明）。
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef ok}}OK:{{name}}{{/partialdef}}"
                                             "{{#partialdef broken}}{{#partial ghost}}{{/partialdef}}");
  auto ok = injamm::render_partial<tmpl, "ok">(user);
  REQUIRE(ok.has_value());
  CHECK(*ok == "OK:Alice");

  // 対照: broken を指定（実行時名前版は全コンパイル）するとエラーになる
  auto broken = injamm::render_partial<tmpl>(user, "broken");
  REQUIRE_FALSE(broken.has_value());
  CHECK(broken.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("ct_partial_render_nested_inner_via_runtime_name", "[injamm][ct][partial]") {
  // テンプレート中に {{#partialdef row}} が {{#partialdef table}} の内側で定義されているケース。
  // row は事前スキャンで捕捉されない（ネスト定義）ため、bc_compiler 内で抽出されたエントリを
  // nttp_partial_bytecode_holder が昇格させる必要がある。
  // 実行時名前版（全コンパイル＋昇格）でのみアクセス可能。
  CtUser user{"Bob", 25};
  auto constexpr tmpl = injamm::fixed_string(
    "{{#partialdef table}}{{#partialdef row}}<tr><td>{{name}}</td></tr>{{/partialdef}}{{#partial row}}{{/partialdef}}"
    "BODY:{{#partial table}}");
  auto table = injamm::render_partial<tmpl>(user, "table");
  REQUIRE(table.has_value());
  CHECK(*table == "<tr><td>Bob</td></tr>");
  auto row = injamm::render_partial<tmpl>(user, "row");
  REQUIRE(row.has_value());
  CHECK(*row == "<tr><td>Bob</td></tr>");
  // 存在しない nested 名 → エラー
  auto nope = injamm::render_partial<tmpl>(user, "nope");
  REQUIRE_FALSE(nope.has_value());
}

TEST_CASE("promote_nested_partials_dedup_order_and_local", "[injamm][ct][partial]") {
  using namespace injamm::detail;

  auto const first_marker  = std::make_shared<bytecode>();
  auto const second_marker = std::make_shared<bytecode>();
  auto const local_marker  = std::make_shared<bytecode>();

  std::vector<partial_entry> entries;
  entries.reserve(1);
  for (int i = 0; i < 16; ++i) {
    auto child = std::make_shared<bytecode>();
    child->partial_entries.push_back({"n" + std::to_string(i), nullptr, false});
    entries.push_back({"p" + std::to_string(i), std::move(child), false});
  }
  entries[0].bc->partial_entries.push_back({"dup", first_marker, false});
  entries[1].bc->partial_entries.push_back({"dup", second_marker, false});
  entries[2].bc->partial_entries.push_back({"local_only", local_marker, true});

  promote_nested_partials(entries);
  REQUIRE(entries.size() == 33);
  CHECK(entries[16].name == "n0");
  CHECK(entries[17].name == "dup");
  CHECK(entries[17].bc == first_marker);
  CHECK(entries[18].name == "n1");
  CHECK(entries[32].name == "n15");
  CHECK(std::none_of(entries.begin(), entries.end(), [](auto const& e) { return e.name == "local_only"; }));

  // 閾値未満（線形経路）でも同じ重複判定・local 除外になる
  std::vector<partial_entry> small;
  auto                       parent = std::make_shared<bytecode>();
  parent->partial_entries.push_back({"dup", first_marker, false});
  parent->partial_entries.push_back({"dup", second_marker, false});
  parent->partial_entries.push_back({"local_only", local_marker, true});
  small.push_back({"p", parent, false});
  promote_nested_partials(small);
  REQUIRE(small.size() == 2);
  CHECK(small[1].name == "dup");
  CHECK(small[1].bc == first_marker);

  // 閾値の途中跨ぎ（15 件からネスト昇格で 16 件以上になる経路）
  std::vector<partial_entry> crossing;
  auto                       crossing_first = std::make_shared<bytecode>();
  crossing_first->partial_entries.push_back({"a", first_marker, false});
  crossing_first->partial_entries.push_back({"b", second_marker, false});
  crossing.push_back({"q0", crossing_first, false});
  auto crossing_second = std::make_shared<bytecode>();
  crossing_second->partial_entries.push_back({"a", local_marker, false});
  crossing_second->partial_entries.push_back({"local_cross", local_marker, true});
  crossing.push_back({"q1", crossing_second, false});
  for (int i = 2; i < 15; ++i) crossing.push_back({"q" + std::to_string(i), nullptr, false});
  promote_nested_partials(crossing);
  REQUIRE(crossing.size() == 17);
  CHECK(crossing[15].name == "a");
  CHECK(crossing[15].bc == first_marker);
  CHECK(crossing[16].name == "b");
  CHECK(std::none_of(crossing.begin(), crossing.end(), [](auto const& e) { return e.name == "local_cross"; }));
}

TEST_CASE("ct_partialdef_in_section_preserves_following_content", "[injamm][ct][partial]") {
  CtUsersData data{};
  data.users.push_back(CtUser{"Bob", 25});
  data.users.push_back(CtUser{"Charlie", 35});

  auto constexpr plain = injamm::fixed_string("{{#users}}{{#partialdef p}}P{{/partialdef}}tail{{/users}}");
  auto           r1    = injamm::render<plain>(data);
  REQUIRE(r1.has_value());
  CHECK(*r1 == "tailtail");

  auto constexpr now = injamm::fixed_string("{{#users}}{{#partialdef p now}}P{{/partialdef}}tail{{/users}}");
  auto           r2  = injamm::render<now>(data);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "PtailPtail");

  auto constexpr with_comment = injamm::fixed_string("{{#users}}{{#partialdef p}}P{{/partialdef}}{# c #}tail{{/users}}");
  auto           r3           = injamm::render<with_comment>(data);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "tailtail");
}

TEST_CASE("ct_partialdef_trim_blocks_prescan_reuse", "[injamm][ct][partial]") {
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef p}}\nP\n{{/partialdef}}\ntail");
  auto r              = injamm::render<tmpl, true, false>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "tail");
}

TEST_CASE("ct_partial_render_nested_deep", "[injamm][ct][partial]") {
  // 3 段階のトップレベル partial: wrap > table > row
  CtUser user{"Alice", 30};
  auto constexpr tmpl = injamm::fixed_string(
    "{{#partialdef wrap}}<wrap>{{#partial table}}</wrap>{{/partialdef}}"
    "{{#partialdef table}}<table>{{#partial row}}</table>{{/partialdef}}"
    "{{#partialdef row}}<tr><td>{{name}}</td></tr>{{/partialdef}}"
    "{{#partialdef unused}}NEVER{{/partialdef}}"
    "{{#partial wrap}}");
  auto wrap = injamm::render_partial<tmpl>(user, "wrap");
  REQUIRE(wrap.has_value());
  CHECK(*wrap == "<wrap><table><tr><td>Alice</td></tr></table></wrap>");
  auto table = injamm::render_partial<tmpl>(user, "table");
  REQUIRE(table.has_value());
  CHECK(*table == "<table><tr><td>Alice</td></tr></table>");
  auto row = injamm::render_partial<tmpl>(user, "row");
  REQUIRE(row.has_value());
  CHECK(*row == "<tr><td>Alice</td></tr>");
  // NTTP 版（トップレベルのみ対応）
  auto wrap_nttp = injamm::render_partial<tmpl, "wrap">(user);
  REQUIRE(wrap_nttp.has_value());
  CHECK(*wrap_nttp == "<wrap><table><tr><td>Alice</td></tr></table></wrap>");
}

TEST_CASE("ct_partial_nttp_nested", "[injamm][ct][partial]") {
  // {{#partialdef row}} が {{#partialdef table}} の内側で定義されているケース。
  // NTTP 名でもアクセスできることを確認する。
  CtUser user{"Bob", 25};
  auto constexpr tmpl = injamm::fixed_string(
    "{{#partialdef table}}{{#partialdef row}}<tr><td>{{name}}</td></tr>{{/partialdef}}{{#partial row}}{{/partialdef}}"
    "BODY:{{#partial table}}");
  auto row = injamm::render_partial<tmpl, "row">(user);
  REQUIRE(row.has_value());
  CHECK(*row == "<tr><td>Bob</td></tr>");

  auto table = injamm::render_partial<tmpl, "table">(user);
  REQUIRE(table.has_value());
  CHECK(*table == "<tr><td>Bob</td></tr>");

  // now 修飾子が付いたネスト partial も NTTP 名でアクセス可能
  auto constexpr tmpl2 = injamm::fixed_string(
    "{{#partialdef table}}{{#partialdef cell now}}<td>{{name}}</td>{{/partialdef}}{{/partialdef}}"
    "{{#partial table}}");
  auto cell = injamm::render_partial<tmpl2, "cell">(user);
  REQUIRE(cell.has_value());
  CHECK(*cell == "<td>Bob</td>");
}



TEST_CASE("ct_partial_nttp_nested_realistic", "[injamm][ct][partial]") {
  // test13.cpp のユースケースを模した現実的なテンプレート：
  // {{#partialdef 外側 now}} ... {{#partialdef 内側}} ... {{/partialdef}} ... {{/partialdef}}
  // 内側の partial を NTTP 名でレンダリングする。
  CtItem item{42, "Buy milk"};
  auto constexpr tmpl = injamm::fixed_string(
    "{{#partialdef row now}}<tr><td class='px-4 py-2'>{{id}}</td>"
    "{{#partialdef name_cell}}<td class='px-4 py-2'>{{name}}</td>{{/partialdef}}"
    "{{#partial name_cell}}</tr>{{/partialdef}}"
    "{{#partial row}}");
  std::string const expected_row =
    "<tr><td class='px-4 py-2'>42</td><td class='px-4 py-2'>Buy milk</td></tr>";
  std::string const expected_cell = "<td class='px-4 py-2'>Buy milk</td>";

  // 実行時名前（全コンパイル+昇格）
  auto row = injamm::render_partial<tmpl>(item, "row");
  REQUIRE(row.has_value());
  CHECK(*row == expected_row);
  auto name_cell = injamm::render_partial<tmpl>(item, "name_cell");
  REQUIRE(name_cell.has_value());
  CHECK(*name_cell == expected_cell);

  // NTTP 名（選択的コンパイル）
  auto row_nttp = injamm::render_partial<tmpl, "row">(item);
  REQUIRE(row_nttp.has_value());
  CHECK(*row_nttp == expected_row);
  auto name_cell_nttp = injamm::render_partial<tmpl, "name_cell">(item);
  REQUIRE(name_cell_nttp.has_value());
  CHECK(*name_cell_nttp == expected_cell);
}

// ---- C1: ルート型と要素型で field_index 不整合によるバグ再現 (NTTP) ----





TEST_CASE("ct: section key with misaligned index between root and element type (C1-a)", "[injamm][ct][bug]") {
  CtC1Root d{{{"apple", 100}}, "site"};
  auto     r = injamm::render<"{{#items}}{{name}}{{/items}}">(d);
  REQUIRE(r);
  CHECK(*r == "apple");
}

// ---- E2/E3: {{& var}} 生出力 / {{this}} の別名としての {{.}} （NTTP） ----



TEST_CASE("ct_ampersand raw output ({{&var}})", "[injamm][ct][feature][e2]") {
  CtEscTest d{"a & b <c>"};
  auto      r = injamm::render<"{{text}} vs {{{text}}} vs {{& text}}">(d);
  REQUIRE(r);
  CHECK(*r == "a &amp; b &lt;c&gt; vs a & b <c> vs a & b <c>");
}

TEST_CASE("ct_ampersand raw with filtered var", "[injamm][ct][feature][e2]") {
  CtEscTest d{"hello"};
  auto      r = injamm::render<"{{& text | upper}}">(d);
  REQUIRE(r);
  CHECK(*r == "HELLO");
}

TEST_CASE("ct_dot alias for this ({{.}})", "[injamm][ct][feature][e3]") {
  CtUser d{"<test>", 25};
  auto   r = injamm::render<"{{this}} vs {{.}}">(d);
  REQUIRE(r);
  CHECK(*r == "{&quot;name&quot;:&quot;&lt;test&gt;&quot;,&quot;age&quot;:25} vs {&quot;name&quot;:&quot;&lt;test&gt;&quot;,&quot;age&quot;:25}");
}

TEST_CASE("ct section reverse", "[ct][section][filter]") {
  CtSectionFilterData data{};
  data.items = {1, 2, 3};
  auto constexpr tmpl = injamm::fixed_string("{{#items | reverse}}{{this}} {{/items}}");
  auto out = injamm::render<tmpl>(data);
  REQUIRE(out);
  CHECK(*out == "3 2 1 ");
}

TEST_CASE("ct section take", "[ct][section][filter]") {
  CtSectionFilterData data{};
  data.items = {1, 2, 3, 4};
  auto constexpr tmpl = injamm::fixed_string("{{#items | take(3)}}{{this}} {{/items}}");
  auto out = injamm::render<tmpl>(data);
  REQUIRE(out);
  CHECK(*out == "1 2 3 ");
}

TEST_CASE("ct section take zero", "[ct][section][filter]") {
  CtSectionFilterData data{};
  data.items = {1, 2, 3, 4};
  auto constexpr tmpl = injamm::fixed_string("{{#items | take(0)}}X{{/items}}");
  auto out = injamm::render<tmpl>(data);
  REQUIRE(out);
  CHECK(*out == "");
}

TEST_CASE("ct section reverse take chain", "[ct][section][filter]") {
  CtSectionFilterData5 data{};
  data.items = {1, 2, 3, 4, 5};
  auto constexpr tmpl = injamm::fixed_string("{{#items | reverse | take(2)}}[{{loop.index}}:{{loop.is_first}}:{{loop.is_last}}={{this}}]{{/items}}");
  auto out = injamm::render<tmpl>(data);
  REQUIRE(out);
  CHECK(*out == "[0:true:false=5][1:false:true=4]");
}

TEST_CASE("ct section take loop.size", "[ct][section][filter]") {
  CtSectionFilterData data{};
  data.items = {1, 2, 3, 4};
  auto constexpr tmpl = injamm::fixed_string("{{#items | take(2)}}size={{loop.size}} {{/items}}");
  auto out = injamm::render<tmpl>(data);
  REQUIRE(out);
  CHECK(*out == "size=2 size=2 ");
}

TEST_CASE("ct section stride", "[ct][section][filter]") {
  CtSectionFilterData5 data{};
  data.items = {1, 2, 3, 4, 5};
  auto constexpr tmpl = injamm::fixed_string("{{#items | stride(3,1)}}{{this}} {{/items}}");
  auto out = injamm::render<tmpl>(data);
  REQUIRE(out);
  CHECK(*out == "1 2 3 5 ");
}

TEST_CASE("ct section stride reverse", "[ct][section][filter]") {
  CtSectionFilterData5 data{};
  data.items = {1, 2, 3, 4, 5};
  auto constexpr tmpl = injamm::fixed_string("{{#items | reverse | stride(3,1)}}{{this}} {{/items}}");
  auto out = injamm::render<tmpl>(data);
  REQUIRE(out);
  CHECK(*out == "5 4 3 1 ");
}

TEST_CASE("ct section stride pipeline", "[ct][section][filter]") {
  CtSectionFilterData5 data{};
  data.items = {1, 2, 3, 4, 5};
  auto constexpr tmpl = injamm::fixed_string("{{#items | take(4) | stride(3,1)}}{{this}} {{/items}}");
  auto out = injamm::render<tmpl>(data);
  REQUIRE(out);
  CHECK(*out == "1 2 3 ");
}

// ---- セクションフィルタ skip / take_last / skip_last (CT) ----

TEST_CASE("ct section skip", "[ct][section][filter]") {
  CtSectionFilterData data{};
  data.items = {1, 2, 3, 4};
  auto constexpr tmpl = injamm::fixed_string("{{#items | skip(2)}}{{this}} {{/items}}");
  auto out = injamm::render<tmpl>(data);
  REQUIRE(out);
  CHECK(*out == "3 4 ");
}

TEST_CASE("ct section take_last", "[ct][section][filter]") {
  CtSectionFilterData data{};
  data.items = {1, 2, 3, 4};
  auto constexpr tmpl = injamm::fixed_string("{{#items | take_last(2)}}{{this}} {{/items}}");
  auto out = injamm::render<tmpl>(data);
  REQUIRE(out);
  CHECK(*out == "3 4 ");
}

TEST_CASE("ct section skip_last", "[ct][section][filter]") {
  CtSectionFilterData data{};
  data.items = {1, 2, 3, 4};
  auto constexpr tmpl = injamm::fixed_string("{{#items | skip_last(2)}}{{this}} {{/items}}");
  auto out = injamm::render<tmpl>(data);
  REQUIRE(out);
  CHECK(*out == "1 2 ");
}

TEST_CASE("ct section skip take pipeline", "[ct][section][filter]") {
  CtSectionFilterData5 data{};
  data.items = {1, 2, 3, 4, 5};
  auto constexpr tmpl = injamm::fixed_string("{{#items | skip(1) | take(2)}}{{this}} {{/items}}");
  auto out = injamm::render<tmpl>(data);
  REQUIRE(out);
  CHECK(*out == "2 3 ");
}

TEST_CASE("ct section reverse skip take pipeline", "[ct][section][filter]") {
  CtSectionFilterData5 data{};
  data.items = {1, 2, 3, 4, 5};
  auto constexpr tmpl = injamm::fixed_string("{{#items | reverse | skip(1) | take(2)}}[{{loop.index}}:{{this}}]{{/items}}");
  auto out = injamm::render<tmpl>(data);
  REQUIRE(out);
  CHECK(*out == "[0:4][1:3]");
}

// ---- 実行時文字列値の数値比較 (CT) ----



TEST_CASE("ct if_numeric_compare_on_string_field", "[injamm][ct][compare]") {
  CtNumericStrData data{"20"};
  auto constexpr tmpl_gt = injamm::fixed_string("{{#if age > 18}}GT{{else}}LE{{/if}}");
  auto r = injamm::render<tmpl_gt>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "GT");

  auto constexpr tmpl_lt = injamm::fixed_string("{{#if age < 18}}LT{{else}}GE{{/if}}");
  auto r2 = injamm::render<tmpl_lt>(data);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "GE");

  auto constexpr tmpl_eq = injamm::fixed_string("{{#if age == 20}}EQ{{/if}}");
  auto r3 = injamm::render<tmpl_eq>(data);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "EQ");

  CtNumericStrData non_num{"abc"};
  auto constexpr tmpl_non = injamm::fixed_string("{{#if age > 1}}GT{{else}}NO{{/if}}");
  auto r4 = injamm::render<tmpl_non>(non_num);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "NO");
}



// ---- loop.* セクション: else 対応 / loop.key / loop.parent.* メタデータ（NTTP 経路） ----

TEST_CASE("ct_at_section_else", "[injamm][ct][loop]") {
  auto constexpr tmpl  = injamm::fixed_string("{{#users}}{{#loop.is_first}}F{{else}}N{{/loop.is_first}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "FN");

  auto constexpr tmpl_inv = injamm::fixed_string("{{#users}}{{^loop.is_first}}N{{else}}F{{/loop.is_first}}{{/users}}");
  auto r2 = injamm::render<tmpl_inv>(data);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "FN");
}

TEST_CASE("ct_at_key_section_else", "[injamm][ct][loop]") {
  auto constexpr tmpl = injamm::fixed_string("{{#config}}{{#loop.key}}K{{else}}E{{/loop.key}}{{/config}}");
  CtMapWrapper data;
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "KK");

  auto constexpr tmpl_v = injamm::fixed_string("{{#users}}{{#loop.key}}K{{else}}E{{/loop.key}}{{/users}}");
  CtUsersData vd;
  vd.users.push_back(CtUser{"a", 1});
  auto r2 = injamm::render<tmpl_v>(vd);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "E");
}


TEST_CASE("ct_loop_parent_metadata_section", "[injamm][ct][loop]") {
  auto constexpr tmpl = injamm::fixed_string(
      "{{#tags}}{{#elems}}{{#loop.parent.is_first}}P{{else}}E{{/loop.parent.is_first}}{{name}}{{/elems}}{{/tags}}");
  CtNestData data;
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "PxPyEz");

  auto constexpr tmpl_inv = injamm::fixed_string(
      "{{#tags}}{{#elems}}{{^loop.parent.is_first}}N{{/loop.parent.is_first}}{{name}}{{/elems}}{{/tags}}");
  auto r2 = injamm::render<tmpl_inv>(data);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "xyNz");
}

// ---- NTTP の比較式: special 左辺（loop.*）でも真偽参照へ脱落しない ----

TEST_CASE("ct_cmp_loop_index", "[injamm][ct][if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{#if loop.index == 1}}M{{else}}-{{/if}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  data.users.push_back(CtUser{"c", 3});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "-M-");
}

TEST_CASE("ct_cmp_loop_index_gt", "[injamm][ct][if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{#if loop.index > 0}}+{{else}}.{{/if}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  data.users.push_back(CtUser{"c", 3});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == ".++");
}

TEST_CASE("ct_cmp_loop_index1_gte", "[injamm][ct][if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{#if loop.index1 >= 2}}G{{else}}-{{/if}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  data.users.push_back(CtUser{"c", 3});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "-GG");
}

// ---- NTTP join / forward_list ----

TEST_CASE("ct_section_join", "[injamm][ct][filter]") {
  auto constexpr tmpl = injamm::fixed_string("{{#items | join(\",\")}}{{this}}{{/items}}");
  CtSectionFilterData data;
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "1,2,3,4");
}


TEST_CASE("ct_forward_list_reverse_take_last", "[injamm][ct][filter]") {
  auto constexpr tmpl = injamm::fixed_string("{{#fl | reverse | take_last(2)}}{{this}}{{/fl}}");
  CtFwdIntData data;
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "21");
}

TEST_CASE("ct_forward_list_size", "[injamm][ct][size]") {
  auto constexpr tmpl = injamm::fixed_string("{{fl.size}}");
  CtFwdIntData data;
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "3");
}

// ---- NTTP 回帰: フィルタ合成・join("")・未知 loop.*・比較変数 RHS ----















TEST_CASE("ct_stride_skip_pipeline_left_to_right", "[injamm][ct][filter]") {
  /** stride(1,1) → [1,3,5] → skip(1) → [3,5]（左から右の畳み込み） */
  auto constexpr tmpl = injamm::fixed_string("{{#items | stride(1,1) | skip(1)}}{{this}}{{/items}}");
  CtSectionFilterData5 data;
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "35");

  auto constexpr tmpl_rev = injamm::fixed_string("{{#items | reverse | stride(1,1) | skip(1)}}{{this}}{{/items}}");
  auto r2 = injamm::render<tmpl_rev>(data);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "31");
}

TEST_CASE("ct_join_empty_separator", "[injamm][ct][filter]") {
  auto constexpr tmpl = injamm::fixed_string("{{#items | join(\"\")}}{{this}}{{/items}}");
  CtSectionFilterData data;
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "1234");
}

TEST_CASE("ct_if_loop_foo_real_field", "[injamm][ct][loop][if]") {
  /** 未知 loop.*（loop.foo）は実在フィールド走査にフォールバックする */
  auto constexpr tmpl = injamm::fixed_string("{{#items}}{{#if loop.foo}}[{{name}}]{{else}}N{{/if}}{{/items}}");
  CtLoopData d;
  auto r = injamm::render<tmpl>(d);
  REQUIRE(r.has_value());
  CHECK(*r == "[a][b]");
}


TEST_CASE("ct_unknown_loop_member_root_fallback", "[injamm][ct][loop]") {
  auto constexpr tmpl = injamm::fixed_string("{{#items}}[{{loop.foo}}]{{/items}}");
  CtRootOnlyLoopData d;
  auto r = injamm::render<tmpl>(d);
  REQUIRE(r.has_value());
  CHECK(*r == "[ROOT][ROOT]");

  auto constexpr tmpl_if = injamm::fixed_string("{{#items}}{{#if loop.foo}}Y{{else}}N{{/if}}{{/items}}");
  auto r2 = injamm::render<tmpl_if>(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "YY");
}

/** @brief 区切りに '|' を含む join（引用符内のパイプはフィルタ区切りにしない） */
TEST_CASE("ct_join_pipe_separator", "[injamm][ct][filter]") {
  auto constexpr tmpl = injamm::fixed_string("{{#items | join(\"|\")}}{{this}}{{/items}}");
  CtSectionFilterData data;
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "1|2|3|4");
}

TEST_CASE("ct_join_continue_after_output", "[injamm][ct][filter]") {
  /** 出力後に continue した要素は出力も区切りも破棄される */
  auto constexpr tmpl = injamm::fixed_string("{{#items | join(\", \")}}<{{this}}>{{#if loop.index == 1}}{{#continue}}{{/if}}{{/items}}");
  CtSectionFilterData data;
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "<1>, <3>, <4>");
}


TEST_CASE("ct_cmp_numeric_lhs_with_numeric_string_var", "[injamm][ct][compare]") {
  CtIntStrVarData d;
  auto constexpr tmpl_eq = injamm::fixed_string("{{#if target == numstr}}Y{{else}}N{{/if}}");
  auto r = injamm::render<tmpl_eq>(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");

  auto constexpr tmpl_ne_word = injamm::fixed_string("{{#if target != word}}Y{{else}}N{{/if}}");
  auto r2 = injamm::render<tmpl_ne_word>(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "Y");
}


#ifndef INJAMM_NO_ENUM_REGISTRY
TEST_CASE("ct_cmp_element_enum_name_literal", "[injamm][ct][compare]") {
  CtColorData d;
  auto constexpr tmpl_g = injamm::fixed_string("{{#items}}{{#if color == \"green\"}}G{{else}}-{{/if}}{{/items}}");
  auto r = injamm::render<tmpl_g>(d);
  REQUIRE(r.has_value());
  CHECK(*r == "-G-");

  auto constexpr tmpl_b = injamm::fixed_string("{{#items}}{{#if color == \"blue\"}}B{{else}}-{{/if}}{{/items}}");
  auto r2 = injamm::render<tmpl_b>(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "--B");
}
#endif


TEST_CASE("ct_dotted_and_filtered_size", "[injamm][ct][size]") {
  CtDotSizeData d;
  auto constexpr tmpl_loop = injamm::fixed_string("{{#items}}[{{info.tags.size}}]{{/items}}");
  auto r = injamm::render<tmpl_loop>(d);
  REQUIRE(r.has_value());
  CHECK(*r == "[2][2]");

  auto constexpr tmpl_filt = injamm::fixed_string("{{items.size | add(10)}}");
  auto r2 = injamm::render<tmpl_filt>(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "12");

  auto constexpr tmpl_filt_dotted = injamm::fixed_string("{{info.tags.size | add(10)}}");
  auto r3 = injamm::render<tmpl_filt_dotted>(d);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "12");
}

TEST_CASE("ct_cmp_loop_index_self", "[injamm][ct][if]") {
  /** loop.index == loop.index は恒真（RHS が変数でも比較チャンクに落とす） */
  auto constexpr tmpl = injamm::fixed_string("{{#items}}{{#if loop.index == loop.index}}Y{{else}}N{{/if}}{{/items}}");
  CtSectionFilterData5 data;
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "YYYYY");
}

TEST_CASE("ct_cmp_score_target_variable_rhs", "[injamm][ct][if]") {
  /** 非ルート変数 RHS（要素 score == root target）は実行時解決される */
  auto constexpr tmpl = injamm::fixed_string("{{#items}}{{#if score == target}}Y{{else}}N{{/if}}{{/items}}");
  CtScoreData d;
  auto r = injamm::render<tmpl>(d);
  REQUIRE(r.has_value());
  CHECK(*r == "NYN");
}

TEST_CASE("ct_cmp_loop_parent_index_eq_zero", "[injamm][ct][loop][if]") {
  /** loop.parent.index == 0 は親ループの index メタ値と比較される */
  auto constexpr tmpl = injamm::fixed_string("{{#items}}{{#tags}}{{#if loop.parent.index == 0}}P{{else}}N{{/if}}{{/tags}}{{/items}}");
  CtNestedData d;
  auto r = injamm::render<tmpl>(d);
  REQUIRE(r.has_value());
  CHECK(*r == "PPNN");
}

// ---- 型付き比較オペランド（v7）: float / 空文字 / inactive メタ ----


TEST_CASE("ct_cmp_float_literal_rhs", "[injamm][ct][compare][v7]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if price == 19.99}}Y{{else}}N{{/if}}");
  CtCmpFloatData d;
  auto r = injamm::render<tmpl>(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");

  CtCmpFloatData d2{20.0};
  auto r2 = injamm::render<tmpl>(d2);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "N");
}

TEST_CASE("ct_cmp_float_precision 1e308 and underflow 1e-400", "[injamm][ct][compare][v7]") {
  {
    auto constexpr tmpl = injamm::fixed_string("{{#if text == price}}Y{{else}}N{{/if}}");
    auto r              = injamm::render<tmpl>(CtCmpFloatPrecisionData{1e308, "1e308"});
    REQUIRE(r.has_value());
    CHECK(*r == "Y");
    auto ru = injamm::render<tmpl>(CtCmpFloatPrecisionData{0.0, "1e-400"});
    REQUIRE(ru.has_value());
    CHECK(*ru == "N");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{#if price == 1e308}}Y{{else}}N{{/if}}");
    auto r              = injamm::render<tmpl>(CtCmpFloatData{1e308});
    REQUIRE(r.has_value());
    CHECK(*r == "Y");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{#if price == 1e-400}}Y{{else}}N{{/if}}");
    auto r              = injamm::render<tmpl>(CtCmpFloatData{0.0});
    REQUIRE(r.has_value());
    CHECK(*r == "N");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{#if price == e1}}Y{{else}}N{{/if}}");
    auto r              = injamm::render<tmpl>(CtCmpFloatVarRhsData{0.0, 5.0});
    REQUIRE(r.has_value());
    CHECK(*r == "N");
    auto r2 = injamm::render<tmpl>(CtCmpFloatVarRhsData{5.0, 5.0});
    REQUIRE(r2.has_value());
    CHECK(*r2 == "Y");
  }
}


TEST_CASE("ct_cmp_empty_string_literal_rhs", "[injamm][ct][compare][v7]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if name == \"\"}}Y{{else}}N{{/if}}");
  CtEmptyStrData d;
  auto r = injamm::render<tmpl>(d);
  REQUIRE(r.has_value());
  CHECK(*r == "N");

  CtEmptyStrData d2{""};
  auto r2 = injamm::render<tmpl>(d2);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "Y");
}

TEST_CASE("ct_cmp_inactive_loop_meta_rhs", "[injamm][ct][compare][v7]") {
  /** ループ外の loop.index RHS は未解決（0 と比較しない） */
  auto constexpr tmpl = injamm::fixed_string("{{#if age == loop.index}}Y{{else}}N{{/if}}");
  CtEmptyStrData d;  // name フィールドのみ → age は未解決だが inactive RHS でも N
  auto r = injamm::render<injamm::fixed_string("{{#if name == loop.index}}Y{{else}}N{{/if}}")>(d);
  REQUIRE(r.has_value());
  CHECK(*r == "N");
}

// ---- .size 専用オペランド（v7）: if / 比較 / セクション ----


TEST_CASE("ct_size_in_if", "[injamm][ct][size][v7]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if items.size}}Y{{else}}N{{/if}}");
  CtSizeData d;
  auto r = injamm::render<tmpl>(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");
}

TEST_CASE("ct_size_in_compare", "[injamm][ct][size][v7]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if items.size == 2}}Y{{else}}N{{/if}}");
  CtSizeData d;
  auto r = injamm::render<tmpl>(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");
}

TEST_CASE("ct_size_in_section", "[injamm][ct][size][v7]") {
  auto constexpr tmpl = injamm::fixed_string("{{#items.size}}Y{{else}}N{{/items.size}}");
  CtSizeData d;
  auto r = injamm::render<tmpl>(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");
}


TEST_CASE("ct_cmp_size_rhs", "[injamm][ct][compare][size][v7]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if qty == tags.size}}Y{{else}}N{{/if}}");
  CtCmpSizeRhsData d;
  auto r = injamm::render<tmpl>(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");

  CtCmpSizeRhsData d2{2};
  auto r2 = injamm::render<tmpl>(d2);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "N");
}

namespace {

struct CtLocalConflictSub {
  std::string              name;
  std::vector<std::string> children;
};

struct CtLocalConflictItem {
  std::string              name;
  std::string              label;
  std::vector<std::string> children;
  CtLocalConflictSub       items;
};

struct CtLocalConflictData {
  std::vector<CtLocalConflictItem> items;
};

struct CtLoopBindItem {
  std::string              name;
  std::vector<std::string> children;
  std::vector<std::string> empty_children;
  bool                     active = false;
};

struct CtLoopBindGroup {
  std::string                 title;
  std::vector<std::string>    tags;
  std::vector<CtLoopBindItem> items;
};

struct CtLoopBindData {
  std::vector<CtLoopBindItem>  items;
  std::vector<CtLoopBindGroup> groups;
};

}  // namespace

template <>
struct glz::meta<CtLocalConflictSub> {
  static constexpr auto value = glz::object("name", &CtLocalConflictSub::name, "children", &CtLocalConflictSub::children);
};

template <>
struct glz::meta<CtLocalConflictItem> {
  static constexpr auto value = glz::object("name", &CtLocalConflictItem::name, "label", &CtLocalConflictItem::label,
                                            "children", &CtLocalConflictItem::children, "items", &CtLocalConflictItem::items);
};

template <>
struct glz::meta<CtLocalConflictData> {
  static constexpr auto value = glz::object("items", &CtLocalConflictData::items);
};

template <>
struct glz::meta<CtLoopBindItem> {
  static constexpr auto value = glz::object("name", &CtLoopBindItem::name, "children", &CtLoopBindItem::children,
                                            "empty_children", &CtLoopBindItem::empty_children, "active", &CtLoopBindItem::active);
};

template <>
struct glz::meta<CtLoopBindGroup> {
  static constexpr auto value = glz::object("title", &CtLoopBindGroup::title, "tags", &CtLoopBindGroup::tags,
                                            "items", &CtLoopBindGroup::items);
};

template <>
struct glz::meta<CtLoopBindData> {
  static constexpr auto value = glz::object("items", &CtLoopBindData::items, "groups", &CtLoopBindData::groups);
};

TEST_CASE("ct_local_path_precedence_over_loop_binding", "[injamm][ct][binding][conflict]") {
  CtLocalConflictData d{{
      CtLocalConflictItem{"bound1", "lbl1", {"b1"}, CtLocalConflictSub{"local1", {"l1", "l2"}}},
      CtLocalConflictItem{"bound2", "lbl2", {"b2"}, CtLocalConflictSub{"local2", {}}},
  }};

  auto r1 = injamm::render<injamm::fixed_string("{{#items}}[{{items.name}}]{{/items}}")>(d);
  REQUIRE(r1.has_value());
  CHECK(*r1 == "[local1][local2]");

  auto r2 = injamm::render<injamm::fixed_string("{{#items}}[{{items.name | upper}}]{{/items}}")>(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "[LOCAL1][LOCAL2]");

  auto r3 = injamm::render<injamm::fixed_string("{{#items}}({{#items.children}}[{{this}}]{{else}}E{{/items.children}}){{/items}}")>(d);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "([l1][l2])(E)");

  auto r4 = injamm::render<injamm::fixed_string("{{#items}}({{^items.children}}E{{else}}N{{/items.children}}){{/items}}")>(d);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "(N)(E)");

  auto r5 = injamm::render<injamm::fixed_string("{{#items}}[{{items.label}}|{{items.label | upper}}]{{/items}}")>(d);
  REQUIRE(r5.has_value());
  CHECK(*r5 == "[lbl1|LBL1][lbl2|LBL2]");
}

TEST_CASE("ct_loop_binding_in_filter_section_inverted", "[injamm][ct][binding][filter][section][inverted]") {
  CtLoopBindData d;
  d.items = {
      CtLoopBindItem{"alpha", {"c1", "c2"}, {}, true},
      CtLoopBindItem{"beta", {}, {}, false},
  };
  d.groups = {
      CtLoopBindGroup{"grp1", {"t1", "t2"}, {CtLoopBindItem{"a", {"x"}, {}, true}}},
      CtLoopBindGroup{"grp2", {}, {CtLoopBindItem{"b", {}, {}, false}}},
  };

  auto rf = injamm::render<injamm::fixed_string("{{#items}}[{{items.name | upper}}]{{/items}}")>(d);
  REQUIRE(rf.has_value());
  CHECK(*rf == "[ALPHA][BETA]");

  auto rs = injamm::render<injamm::fixed_string("{{#items}}({{#items.children}}[{{this}}]{{else}}NONE{{/items.children}}){{/items}}")>(d);
  REQUIRE(rs.has_value());
  CHECK(*rs == "([c1][c2])(NONE)");

  auto ri = injamm::render<injamm::fixed_string(
                "{{#items}}({{^items.children}}EMPTY{{else}}HAS{{/items.children}}/"
                "{{^items.empty_children}}E{{/items.empty_children}}/"
                "{{^items.active}}OFF{{else}}ON{{/items.active}}){{/items}}")>(d);
  REQUIRE(ri.has_value());
  CHECK(*ri == "(HAS/E/ON)(EMPTY/E/OFF)");

  auto rn = injamm::render<injamm::fixed_string(
                "{{#groups}}{{#items}}{{groups.title | upper}}:"
                "{{#groups.tags}}[{{this}}]{{else}}-{{/groups.tags}}:"
                "{{^groups.tags}}NO{{else}}YES{{/groups.tags}}|{{/items}}{{/groups}}")>(d);
  REQUIRE(rn.has_value());
  CHECK(*rn == "GRP1:[t1][t2]:YES|GRP2:-:NO|");
}

namespace {

struct CtRootLoopParentField {
  int index = 77;
};

struct CtRootLoopField {
  int                   index = 42;
  CtRootLoopParentField parent{};
};

struct CtRootLoopInnerItem {
  int tag = 0;
};

struct CtRootLoopOuterGroup {
  std::vector<CtRootLoopInnerItem> items;
};

struct CtRootLoopExplicitData {
  CtRootLoopField                   loop{};
  std::vector<CtRootLoopOuterGroup> groups;
};

struct CtCmpVecData {
  std::vector<std::string> items;
};

enum class CtFloatEnum : int { zero = 0, one = 1 };

struct CtEnumFloatData {
  CtFloatEnum level      = CtFloatEnum::one;
  double      ratio_one  = 1.0;
  double      ratio_half = 1.5;
};

}  // namespace

template <>
struct glz::meta<CtRootLoopParentField> {
  static constexpr auto value = glz::object("index", &CtRootLoopParentField::index);
};

template <>
struct glz::meta<CtRootLoopField> {
  static constexpr auto value = glz::object("index", &CtRootLoopField::index, "parent", &CtRootLoopField::parent);
};

template <>
struct glz::meta<CtRootLoopInnerItem> {
  static constexpr auto value = glz::object("tag", &CtRootLoopInnerItem::tag);
};

template <>
struct glz::meta<CtRootLoopOuterGroup> {
  static constexpr auto value = glz::object("items", &CtRootLoopOuterGroup::items);
};

template <>
struct glz::meta<CtRootLoopExplicitData> {
  static constexpr auto value = glz::object("loop", &CtRootLoopExplicitData::loop, "groups", &CtRootLoopExplicitData::groups);
};

template <>
struct glz::meta<CtCmpVecData> {
  static constexpr auto value = glz::object("items", &CtCmpVecData::items);
};

template <>
struct glz::meta<CtEnumFloatData> {
  static constexpr auto value = glz::object("level", &CtEnumFloatData::level,
                                            "ratio_one", &CtEnumFloatData::ratio_one,
                                            "ratio_half", &CtEnumFloatData::ratio_half);
};

TEST_CASE("ct_explicit_root_loop_and_compare_regressions", "[injamm][ct][root][loop][compare][enum]") {
  CtRootLoopExplicitData d;
  d.groups = {CtRootLoopOuterGroup{{CtRootLoopInnerItem{42}, CtRootLoopInnerItem{0}}}};

  auto r_root = injamm::render<injamm::fixed_string(
                    "{{#groups}}{{#items}}[{{root.loop.index}},{{root.loop.parent.index}},"
                    "{{#if root.loop.index}}T{{else}}F{{/if}},"
                    "{{#if root.loop.index == 42}}E{{else}}X{{/if}},"
                    "{{#if root.loop.parent.index == 77}}P{{else}}Q{{/if}},"
                    "{{#if tag == root.loop.index}}M{{else}}N{{/if}},"
                    "{{root.loop.index | add(1)}}]{{/items}}{{/groups}}")>(d);
  REQUIRE(r_root.has_value());
  CHECK(*r_root == "[42,77,T,E,P,M,43][42,77,T,E,P,N,43]");

  CtCmpVecData vd{{"a", "b", "c"}};
  auto r_eq = injamm::render<injamm::fixed_string("{{#items}}{{#if this == items}}Y{{else}}N{{/if}}{{/items}}")>(vd);
  REQUIRE(r_eq.has_value());
  CHECK(*r_eq == "NNN");

  auto r_sz = injamm::render<injamm::fixed_string("{{#items}}{{loop.index.size}}{{/items}}")>(vd);
  REQUIRE_FALSE(r_sz.has_value());
  CHECK(r_sz.error().ec == injamm::error_code::unknown_key);

  CtEnumFloatData ed;
  auto r_ef = injamm::render<injamm::fixed_string(
                  "{{#if level == 1.0}}A{{else}}a{{/if}}{{#if level == 1.5}}B{{else}}b{{/if}}"
                  "{{#if level == ratio_one}}C{{else}}c{{/if}}{{#if level == ratio_half}}D{{else}}d{{/if}}")>(ed);
  REQUIRE(r_ef.has_value());
  CHECK(*r_ef == "AbCd");
}
