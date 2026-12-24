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
#include "case_partial_local_dup.hpp"
#include "case_partial_local_dup_rev.hpp"
#include "case_partial_local_only.hpp"
#include "case_partial_local_external.hpp"
#include "case_partial_nested_siblings.hpp"
#include "case_partial_nested_local.hpp"
#include "case_partial_external_nested.hpp"
#include "case_partial_null_duplicate.hpp"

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

int run_partial_local_dup_checks(CaseData const& d, CaseData const& d2) {
  live_check("partial local then same-name nonlocal",
             "{{#partialdef greeting local}}L{{name}}{{/partialdef}}|"
             "{{#partialdef greeting}}G{{name}}{{/partialdef}}{{> greeting}}",
             d, d2,
    [](auto const& data) { return case_partial_local_dup::case_partial_local_dup(data); });
  live_check("partial nonlocal then same-name local",
             "{{#partialdef greeting}}G{{name}}{{/partialdef}}"
             "{{#partialdef greeting local}}L{{name}}{{/partialdef}}|{{> greeting}}",
             d, d2,
    [](auto const& data) { return case_partial_local_dup_rev::case_partial_local_dup_rev(data); });
  live_check("partial local only",
             "{{#partialdef greeting local}}L{{name}}{{/partialdef}}",
             d, d2,
    [](auto const& data) { return case_partial_local_only::case_partial_local_only(data); });
  live_check("partial nested siblings",
             "{{#partialdef a}}{{#partialdef x}}X{{/partialdef}}{{> x}}{{/partialdef}}"
             "{{#partialdef b}}{{#partialdef y}}Y{{/partialdef}}{{> y}}{{/partialdef}}{{> a}}|{{> b}}",
             d, d2,
    [](auto const& data) { return case_partial_nested_siblings::case_partial_nested_siblings(data); });
  live_check("partial nested local",
             "{{#partialdef outer}}O[{{#partialdef inner local}}I{{name}}{{/partialdef}}]{{/partialdef}}{{> outer}}",
             d, d2,
    [](auto const& data) { return case_partial_nested_local::case_partial_nested_local(data); });

  /* 外部 partial と同名 local partial（entry 順: 外部 0 / local 1） */
  std::string const ext_tmpl = "{{#partialdef greeting local}}L{{name}}{{/partialdef}}|{{> greeting}}";
  for (int variant = 0; variant < 2; ++variant) {
    ++live_test_count;
    auto const& data = (variant == 0) ? d : d2;
    auto const tag = std::string{"partial local then same-name external"} + (variant == 0 ? "" : "/falsy");
    injamm::engine<CaseData> eng{ext_tmpl, {injamm::make_partial<CaseData>("greeting", "G{{name}}")}};
    auto expected = eng.render(data);
    auto result = case_partial_local_external::case_partial_local_external(data);
    if (!expected) {
      std::cerr << "FAIL [" << tag << "] VM render failed: " << expected.error().custom_error_message << "\n";
    } else if (!result) {
      std::cerr << "FAIL [" << tag << "] generated render failed: " << result.error().custom_error_message << "\n";
    } else if (*expected == *result) {
      std::cout << "PASS [" << tag << "]\n";
      ++live_pass_count;
    } else {
      std::cerr << "FAIL [" << tag << "] expected: [" << *expected << "] got: [" << *result << "]\n";
    }
  }

  /* 外部 partial がネスト partial を持つケース（子 bytecode のローカル index） */
  std::string const ext_nested_tmpl = "{{#partialdef other}}O{{/partialdef}}{{> ext}}";
  for (int variant = 0; variant < 2; ++variant) {
    ++live_test_count;
    auto const& data = (variant == 0) ? d : d2;
    auto const tag = std::string{"partial external nested body"} + (variant == 0 ? "" : "/falsy");
    injamm::engine<CaseData> eng{
        ext_nested_tmpl,
        {injamm::make_partial<CaseData>("ext", "{{#partialdef sub}}S{{/partialdef}}{{> sub}}")}};
    auto expected = eng.render(data);
    auto result = case_partial_external_nested::case_partial_external_nested(data);
    if (!expected) {
      std::cerr << "FAIL [" << tag << "] VM render failed: " << expected.error().custom_error_message << "\n";
    } else if (!result) {
      std::cerr << "FAIL [" << tag << "] generated render failed: " << result.error().custom_error_message << "\n";
    } else if (*expected == *result) {
      std::cout << "PASS [" << tag << "]\n";
      ++live_pass_count;
    } else {
      std::cerr << "FAIL [" << tag << "] expected: [" << *expected << "] got: [" << *result << "]\n";
    }
  }

  /* 公開 API は !local の先頭一致のみ解決し、local 単体は unknown_key */
  auto check_named = [](std::string_view name, auto render, std::string_view expected) {
    ++live_test_count;
    std::string out;
    auto r = render(out);
    if (r && out == expected) {
      std::cout << "PASS [" << name << "]\n";
      ++live_pass_count;
    } else {
      std::cerr << "FAIL [" << name << "] got: [" << out << "]\n";
    }
  };
  auto check_unknown = [](std::string_view name, auto render) {
    ++live_test_count;
    std::string out;
    auto r = render(out);
    if (!r && r.error().ec == injamm::error_code::unknown_key) {
      std::cout << "PASS [" << name << "]\n";
      ++live_pass_count;
    } else {
      std::cerr << "FAIL [" << name << "] expected unknown_key\n";
    }
  };
  std::string const expected_nonlocal = "G" + d.name;
  check_named("public partial ignores same-name local",
              [&](auto& out) { return case_partial_local_dup::render_partial<"greeting">(d, out); },
              expected_nonlocal);
  check_named("public partial ignores same-name local reversed",
              [&](auto& out) { return case_partial_local_dup_rev::render_partial<"greeting">(d, out); },
              expected_nonlocal);
  check_named("prefixed partial ignores same-name local",
              [&](auto& out) { return case_partial_local_dup::case_partial_local_dup_partial<"greeting">(d, out); },
              expected_nonlocal);
  check_named("public partial resolves external over same-name local",
              [&](auto& out) { return case_partial_local_external::render_partial<"greeting">(d, out); },
              expected_nonlocal);
  check_named("prefixed partial resolves external over same-name local",
              [&](auto& out) { return case_partial_local_external::case_partial_local_external_partial<"greeting">(d, out); },
              expected_nonlocal);
  check_named("nested sibling partial x", [&](auto& out) {
    return case_partial_nested_siblings::render_partial<"x">(d, out);
  }, "X");
  check_named("nested sibling partial y", [&](auto& out) {
    return case_partial_nested_siblings::render_partial<"y">(d, out);
  }, "Y");
  check_unknown("public partial cannot access local only",
                [&](auto& out) { return case_partial_local_only::render_partial<"greeting">(d, out); });
  check_unknown("prefixed partial cannot access local only",
                [&](auto& out) { return case_partial_local_only::case_partial_local_only_partial<"greeting">(d, out); });
  check_unknown("public partial cannot access nested local",
                [&](auto& out) { return case_partial_nested_local::render_partial<"inner">(d, out); });
  {
    ++live_test_count;
    std::string out;
    auto r1 = case_partial_null_duplicate::render_partial<"p">(d, out);
    auto r2 = case_partial_null_duplicate::case_partial_null_duplicate_partial<"p">(d, out);
    if (!r1 && !r2 && r1.error().ec == injamm::error_code::syntax_error &&
        r2.error().ec == injamm::error_code::syntax_error) {
      std::cout << "PASS [public partial first null duplicate returns syntax_error]\n";
      ++live_pass_count;
    } else {
      std::cerr << "FAIL [public partial first null duplicate returns syntax_error]\n";
    }
  }
  return 0;
}
