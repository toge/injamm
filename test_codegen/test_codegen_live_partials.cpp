/**
 * @file test_codegen_live_partials.cpp
 * @brief partial を含む codegen ライブテストケース（別 TU）
 *
 * @details 各ケースは個別の名前空間へ生成してスコープ解決を分離し、
 *          同一 TU から VM と生成コードを比較する
 *          （CMakeLists.txt の add_codegen_case_partial）。
 *
 *          生成ヘッダは codegen_helpers.hpp をグローバル名前空間へ include するため、
 *          異なるケース名前空間を同じ TU で使用してもヘルパ定義が欠落しない。
 */

#include "codegen_live_check.hpp"

#include "case_partial_loop.hpp"
#include "case_partial_root.hpp"
#include "case_partial_root_explicit.hpp"
#include "case_partial_root_cmp.hpp"
#include "case_partial_toplevel.hpp"
#include "case_partial_scope_refs.hpp"
#include "case_partial_loop_parent.hpp"
#include "case_partial_sec_else.hpp"
#include "case_partial_error_key.hpp"

int run_partial_loop_checks(CaseData const& d, CaseData const& d2) {
  live_check("global partial in loop",
             "{{#partialdef g}}{{name}}{{/partialdef}}{{#items}}{{>g}}{{/items}}", d, d2,
    [](auto const& data) { return case_partial_loop::case_partial_loop(data); });
  return 0;
}

int run_partial_root_checks(CaseData const& d, CaseData const& d2) {
  live_check("global partial root ref in loop",
             "{{#partialdef h}}{{root.name}}-{{name}}{{/partialdef}}{{#items}}{{>h}}{{/items}}", d, d2,
    [](auto const& data) { return case_partial_root::case_partial_root(data); });
  /** 明示 root.X は partial 内でも要素で影にならない（VM/AOT とも明示期待値で検証） */
  live_expect_check("global partial explicit root not shadowed",
    "{{#partialdef h}}{{root.name}}{{/partialdef}}{{#items}}{{>h}}{{/items}}", "RR", d,
    [](auto const& data) { return case_partial_root_explicit::case_partial_root_explicit(data); });
  live_expect_check("global partial compare root rhs not shadowed",
    "{{#partialdef h}}{{#if name == root.name}}Y{{else}}N{{/if}}{{/partialdef}}{{#items}}{{>h}}{{/items}}", "NN", d,
    [](auto const& data) { return case_partial_root_cmp::case_partial_root_cmp(data); });
  return 0;
}

int run_partial_toplevel_checks(CaseData const& d, CaseData const& d2) {
  live_check("global partial at top level",
             "{{#partialdef t}}{{name}}{{/partialdef}}{{>t}}", d, d2,
    [](auto const& data) { return case_partial_toplevel::case_partial_toplevel(data); });
  return 0;
}

int run_partial_scope_ref_checks(CaseData const& d, CaseData const& d2) {
  live_check("global partial reference scope",
             "{{#partialdef s}}{{root_only}}|{{profile.name}}|{{profile_2E_name}}|{{root_only | upper}}|"
             "{{#if active}}T{{else}}F{{/if}}|{{#if age > 18}}G{{else}}S{{/if}}|"
             "{{#if active && age}}A{{else}}B{{/if}}|"
             "{{#items | take(1)}}S:{{name}}{{/items}}|"
             "{{#items}}I:{{loop.index}}{{/items}}{{/partialdef}}"
             "{{#items}}[{{>s}}]{{/items}}",
             d, d2,
    [](auto const& data) { return case_partial_scope_refs::case_partial_scope_refs(data); });
  return 0;
}

int run_partial_loop_parent_checks(CaseData const& d, CaseData const& d2) {
  live_check("global partial loop.parent in nested loop",
             "{{#partialdef inner}}{{#tags}}{{loop.parent.index}}/{{loop.parent.index1}}/{{/tags}}{{/partialdef}}"
             "{{#items}}[{{>inner}}]{{/items}}",
             d, d2,
    [](auto const& data) { return case_partial_loop_parent::case_partial_loop_parent(data); });
  return 0;
}

int run_partial_sec_else_checks(CaseData const& d, CaseData const& d2) {
  live_check("global partial in section else",
             "{{#partialdef p}}P{{/partialdef}}{{#active}}A{{else}}{{>p}}{{/active}}", d, d2,
    [](auto const& data) { return case_partial_sec_else::case_partial_sec_else(data); });
  return 0;
}

int run_partial_error_key_checks(CaseData const& d, CaseData const& d2) {
  (void)d2;
  /** partial 内の未解決 loop.* フィルタは VM も AOT も unknown_key エラーとしてルートまで伝播する */
  ++live_test_count;
  auto const tmpl = "{{#partialdef p}}{{loop.foo | upper}}{{/partialdef}}{{#items}}[{{>p}}]{{/items}}";
  injamm::engine<CaseData> eng{tmpl};
  auto vm_r = eng.render(d);
  auto cg_r = case_partial_error_key::case_partial_error_key(d);
  if (!vm_r && !cg_r && vm_r.error().ec == cg_r.error().ec &&
      cg_r.error().ec == injamm::error_code::unknown_key) {
    std::cout << "PASS [partial unknown_key error propagates]\n";
    ++live_pass_count;
  } else {
    std::cerr << "FAIL [partial unknown_key error propagates] vm_err=" << static_cast<bool>(vm_r)
              << " cg_err=" << static_cast<bool>(cg_r) << "\n";
  }
  return 0;
}
