/**
 * @file test_codegen_live.cpp
 * @brief injamm_codegen のライブテスト: 生成 → コンパイル → 実行 → VM と比較
 *
 * @details 各ケースのヘッダは CMake のビルド時に injamm_codegen で生成される
 *          (CMakeLists.txt の add_codegen_case)。生成ヘッダがコンパイル不能な
 *          場合はこの実行ファイルのビルド自体が失敗するため、
 *          「壊れたヘッダを exit 0 で書き出す」回帰を ctest で検出できる。
 *          同梱 render*.hpp をリンクする既存 test_codegen とは異なり、
 *          常に最新の codegen 出力を検証する。
 *
 *          partial を含むケースは render_partial 定義の分離のため
 *          test_codegen_live_partials.cpp（別 TU）で検証する。
 */

#include <bit>
#include <iostream>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>

#include "codegen_live_check.hpp"

// ビルド時に生成された各ケースのヘッダ（namespace generated / 関数 case_<name>）
#include "case_inv_bool.hpp"
#include "case_inv_int.hpp"
#include "case_inv_opt.hpp"
#include "case_inv_container.hpp"
#include "case_inv_loop_rootkey.hpp"
#include "case_inv_loop_elemkey.hpp"
#include "case_inv_else.hpp"
#include "case_sec_else_container.hpp"
#include "case_sec_else_scalar.hpp"
#include "case_sec_else_int.hpp"
#include "case_sec_else_in_loop.hpp"
#include "case_sec_else_if_break.hpp"
#include "case_sec_else_nested.hpp"
#include "case_opt_section.hpp"
#include "case_opt_else.hpp"
#include "case_at_else.hpp"
#include "case_take_else.hpp"
#include "case_cmp_eq_var.hpp"
#include "case_cmp_ne_var.hpp"
#include "case_cmp_gt_literal.hpp"
#include "case_cmp_gte_literal.hpp"
#include "case_cmp_lt_literal.hpp"
#include "case_cmp_lte_literal.hpp"
#include "case_cmp_string_var.hpp"
#include "case_cmp_int_numeric_string.hpp"
#include "case_join_comma_sep.hpp"
#include "case_join_continue_after_output.hpp"
#include "case_size_filtered.hpp"
#include "case_size_dotted_in_loop.hpp"
#include "case_cmp_string_literal.hpp"
#include "case_cmp_string_order_embedded.hpp"
#include "case_cmp_string_order_var.hpp"
#include "case_cmp_string_embedded_true.hpp"
#include "case_cmp_string_binding_order.hpp"
#include "case_cmp_empty_string.hpp"
#include "case_cmp_float_rhs.hpp"
#include "case_cmp_size_rhs.hpp"
#include "case_bind_self.hpp"
#include "case_bind_ancestor.hpp"
#include "case_size_root.hpp"
#include "case_filter_mixed_order.hpp"
#include "case_filter_negative_arg.hpp"
#include "case_root_paths.hpp"
#include "case_root_placeholder.hpp"
#include "case_constfold_mixed.hpp"
#include "case_filter_literal_format.hpp"
#include "case_filter_literal_json.hpp"
#include "case_substr_one_arg.hpp"
#include "case_substr_huge_len.hpp"
#include "case_substr_neg_len.hpp"
#include "case_substr_zero_len.hpp"
#include "case_struct_section.hpp"
#include "case_struct_section_loop.hpp"
#include "case_struct_section_reverse.hpp"
#include "case_struct_section_join.hpp"
#include "case_struct_section_break.hpp"
#include "case_reflect_struct_ops.hpp"
#include "case_reflect_struct_control.hpp"
#include "case_reflect_empty_struct.hpp"
#include "case_iterable_reflect_priority.hpp"
#include "case_truthy_struct.hpp"
#include "case_inverted_struct.hpp"
#include "case_truthy_unique_ptr.hpp"
#include "case_inverted_unique_ptr.hpp"
#include "case_truthy_forward_list.hpp"
#include "case_inverted_forward_list.hpp"
#include "case_filter_truncate_neg.hpp"
#include "case_filter_mod_zero.hpp"
#include "case_cased_upper.hpp"
#include "case_cased_lower_raw.hpp"
#include "case_filter_trim_left.hpp"
#include "case_filter_trim_left_chars.hpp"
#include "case_filter_numify_precision.hpp"
#include "case_if_filter_negated.hpp"
#include "case_filter_div_zero.hpp"
#include "case_filter_format_invalid.hpp"
#include "case_filter_mod_zero_in_loop.hpp"
#include "case_filter_mod_zero_in_else.hpp"
#include "case_filter_format_invalid_in_else.hpp"
#include "case_filter_charptr_format_invalid.hpp"
#include "case_filter_charptr_format_valid.hpp"
#include "case_filter_precision_huge.hpp"
#include "case_filter_repeat_huge.hpp"
#include "case_filter_pad_huge.hpp"
#include "case_filter_indent_huge.hpp"
#include "case_cmp_unsigned_mix.hpp"
#include "case_cmp_optional_u64.hpp"
#include "case_cmp_u64_literal_near.hpp"
#include "case_cmp_u64_literal_lt.hpp"
#include "case_cmp_str_u64_literal.hpp"
#include "case_cmp_i64_literal_min.hpp"
#include "case_logic_root.hpp"
#include "case_logic_not_root.hpp"
#include "case_pluralize_empty.hpp"
#include "case_pluralize_float.hpp"
#include "case_cmp_double_u64.hpp"
#include "case_cmp_string_u64.hpp"
#include "case_cmp_u64_dynamic_str.hpp"
#include "case_cmp_u64_float_string.hpp"
#include "case_cmp_enum_u64_string.hpp"
#include "case_cmp_exponent.hpp"
#include "case_cmp_huge_string.hpp"
#include "case_cmp_float_str_precision.hpp"
#include "case_cmp_exponent_308.hpp"
#include "case_cmp_subnormal_literals.hpp"
#include "case_size_if.hpp"
#include "case_size_cmp.hpp"
#include "case_size_section.hpp"
#include "case_cmp_this_string.hpp"
#include "case_cmp_loop_index.hpp"
#include "case_cmp_loop_index1.hpp"
#include "case_cmp_loop_size.hpp"
#include "case_cmp_loop_roots.hpp"
#include "case_cmp_loop_value_rhs.hpp"
#include "case_cmp_loop_bool.hpp"
#include "case_cmp_rhs_loop_index.hpp"
#include "case_cmp_rhs_this_numeric.hpp"
#include "case_cmp_rhs_loop_index1.hpp"
#include "case_cmp_rhs_loop_size.hpp"
#include "case_cmp_rhs_this_string.hpp"
#include "case_cmp_rhs_loop_parent_index.hpp"
#include "case_cmp_rhs_loop_parent_index1.hpp"
#include "case_cmp_rhs_loop_parent_size.hpp"
#include "case_cmp_lhs_loop_parent_index.hpp"
#include "case_loop_parent_emit_index.hpp"
#include "case_loop_parent_emit_index1.hpp"
#include "case_loop_parent_emit_size.hpp"
#include "case_loop_parent_emit_no_grandparent.hpp"
#include "case_loop_parent_emit_nonmeta.hpp"
#include "case_loop_parent_emit_bare.hpp"
#include "case_loop_unknown_emit.hpp"
#include "case_loop_parent_if_bare.hpp"
#include "case_loop_unknown_if.hpp"
#include "case_loop_unknown_section.hpp"
#include "case_loop_parent_section_bare.hpp"
#include "case_loop_unknown_inverted.hpp"
#include "case_loop_parent_inverted_bare.hpp"
#include "case_loop_parent_if_index.hpp"
#include "case_loop_parent_if_size.hpp"
#include "case_loop_parent_section_first.hpp"
#include "case_loop_parent_inverted_first.hpp"
#include "case_loop_real_emit.hpp"
#include "case_loop_real_raw.hpp"
#include "case_loop_real_size.hpp"
#include "case_loop_real_section.hpp"
#include "case_loop_real_inverted.hpp"
#include "case_loop_unknown_map_if.hpp"
#include "case_loop_unknown_nested_if.hpp"
#include "case_loop_unknown_top_else_break.hpp"
#include "case_loop_real_break_else.hpp"
#include "case_loop_real_continue_else.hpp"
#include "case_loop_root_only_emit.hpp"
#include "case_loop_root_only_section.hpp"
#include "case_loop_root_only_inverted.hpp"
#include "case_loop_root_only_size.hpp"
#include "case_loop_map_emit.hpp"
#include "case_loop_map_section.hpp"
#include "case_loop_filt_upper.hpp"
#include "case_loop_filt_absent.hpp"
#include "case_map_meta_index.hpp"
#include "case_list_meta_index.hpp"
#include "case_list_filtered_meta.hpp"
#include "case_map_filtered_value.hpp"
#include "case_raw_loop_meta.hpp"
#include "case_raw_parent_meta.hpp"
#include "case_filter_loop_meta_absent.hpp"
#include "case_filter_parent_meta_absent.hpp"
#include "case_vector_pair_loop_field.hpp"
#include "case_parent_size_root_field.hpp"
#include "case_parent_size_root_field_filtered.hpp"
#include "case_scalar_section_parent_meta.hpp"
#include "case_optional_section_parent_meta.hpp"
#include "case_string_section_parent_meta.hpp"
#include "case_optional_section_loop_index.hpp"
#include "case_nested_section_parent_meta.hpp"
#include "case_lps_section_real.hpp"
#include "case_lps_inverted_real.hpp"
#include "case_mo_plain.hpp"
#include "case_mo_join.hpp"
#include "case_mo_reverse.hpp"
#include "case_mo_take.hpp"
#include "case_mo_stride.hpp"
#include "case_neg_take.hpp"
#include "case_dbl_stride.hpp"
#include "case_fl_indexed.hpp"
#include "case_fl_take.hpp"
#include "case_fl_join.hpp"
#include "case_at_section_index1.hpp"
#include "case_at_section_size.hpp"
#include "case_at_section_index1_inverted.hpp"
#include "case_at_section_else.hpp"
#include "case_at_section_inverted_else.hpp"
#include "case_lp_section_first.hpp"
#include "case_lp_inverted_first.hpp"
#include "case_fl_rev_take_last.hpp"
#include "case_fl_size.hpp"
#include "case_fl_size_in_loop.hpp"
#include "case_stride_zero.hpp"
#include "case_join_continue_last.hpp"
#include "case_cmp_string_int.hpp"
#include "case_cmp_invalid_string.hpp"
#include "case_cmp_string_float.hpp"
#include "case_cmp_int_string.hpp"
#include "case_cmp_float_vars.hpp"
#include "case_float_emit.hpp"
#include "case_cmp_optional_rhs.hpp"
#include "case_cmp_optional_lhs.hpp"
#include "case_cmp_enum_literal.hpp"
#include "case_cmp_enum_var.hpp"
#include "case_two_stage_nested_take.hpp"
#include "case_two_stage_nested_index.hpp"
#include "case_if_loop_active.hpp"
#include "case_if_loop_not_active.hpp"
#include "case_if_loop_and.hpp"
#include "case_if_loop_or.hpp"
#include "case_if_loop_filtered.hpp"
#include "case_cmp_bool_section_loop.hpp"
#include "case_cmp_optional_section_loop.hpp"
#include "case_cmp_number_section_loop.hpp"
#include "case_cmp_inherited_bool_loop.hpp"
#include "case_cmp_inherited_optional_loop.hpp"
#include "case_size_loop_root_fallback.hpp"
#include "case_size_loop_current_item.hpp"
#include "case_size_root_items_from_tags.hpp"
#include "case_size_loop_vs_root.hpp"
#include "case_size_scalar_age.hpp"
#include "case_size_enum_level.hpp"
#include "case_size_optional_opt.hpp"
#include "case_size_reflectable_profile.hpp"
#include "case_size_scalar_name.hpp"
#include "case_size_container_items.hpp"
#include "case_size_cstring_text_ptr.hpp"
#include "case_partial_compare_loop.hpp"
#include "case_control_break.hpp"
#include "case_control_continue.hpp"
#include "case_control_section_else_break.hpp"
#include "case_control_section_else_continue.hpp"
#include "case_control_inverted_else_break.hpp"
#include "case_control_inverted_else_continue.hpp"
#include "case_control_nested_container_break.hpp"
#include "case_control_nested_container_continue.hpp"
#include "case_control_scalar_break.hpp"
#include "case_control_scalar_continue.hpp"
#include "case_control_optional_break.hpp"
#include "case_control_optional_continue.hpp"
#include "case_control_inverted_break.hpp"
#include "case_control_inverted_continue.hpp"
#include "case_control_top_break.hpp"
#include "case_control_top_continue.hpp"
#include "case_control_join_break.hpp"
#include "case_control_join_continue.hpp"
#include "case_control_reverse_break.hpp"
#include "case_control_stride_continue.hpp"
#include "case_control_take_break.hpp"
#include "case_control_number_section.hpp"
#include "case_control_enum_section.hpp"
#include "case_control_syntax_break.hpp"
#include "case_control_scalar_break_trailing.hpp"
#include "case_control_scalar_continue_trailing.hpp"
#include "case_control_optional_break_trailing.hpp"
#include "case_control_optional_continue_trailing.hpp"
#include "case_control_inverted_body_break_trailing.hpp"
#include "case_control_inverted_body_continue_trailing.hpp"
#include "case_control_inverted_else_break_trailing.hpp"
#include "case_control_inverted_else_continue_trailing.hpp"
#include "case_control_partial_break_trailing.hpp"
#include "case_control_partial_continue_trailing.hpp"
#include "case_string_section.hpp"
#include "case_string_this_section.hpp"
#include "case_string_view_scope.hpp"
#include "case_string_filtered_section.hpp"
#include "case_string_reverse_section.hpp"
#include "case_string_stride_section.hpp"
#include "case_string_index_section.hpp"
#include "case_string_at_section.hpp"
#include "case_string_view_section.hpp"
#include "case_string_ptr_section.hpp"
#include "case_json_optional.hpp"
#include "case_string_control_guard.hpp"
#include "case_string_continue_guard.hpp"
#include "case_string_take_control_guard.hpp"
#include "case_string_reverse_control_guard.hpp"
#include "case_string_stride_control_guard.hpp"
#include "case_stride_skip_pipeline.hpp"
#include "case_stride_skip_rev_pipeline.hpp"
#include "case_join_empty_sep.hpp"
#include "case_if_loop_foo_real_field.hpp"
#include "case_cmp_loop_index_self.hpp"
#include "case_cmp_score_target_var_rhs.hpp"
#include "case_cmp_parent_index_eq_zero.hpp"

/** test_codegen_live_partials.cpp（別 TU）で検証する partial ケースの数 */
int run_partial_loop_checks(CaseData const& d, CaseData const& d2);
int run_partial_root_checks(CaseData const& d, CaseData const& d2);
int run_partial_toplevel_checks(CaseData const& d, CaseData const& d2);
int run_partial_scope_ref_checks(CaseData const& d, CaseData const& d2);
int run_partial_loop_parent_checks(CaseData const& d, CaseData const& d2);
int run_partial_sec_else_checks(CaseData const& d, CaseData const& d2);
int run_partial_error_key_checks(CaseData const& d, CaseData const& d2);
int run_partial_local_dup_checks(CaseData const& d, CaseData const& d2);
int run_namespace_composition_checks(CaseData const& d);
int run_binding_regression_checks();

namespace {

/** @brief Glaze の指定済み型として reflectable でないアグリゲート（Glaze 有効/無効の value_empty 一致を検証） */
struct SpecifiedAggregateData {
  int value = 1;
};

/** @brief 非アグリゲートだが明示 glz::meta で reflectable な構造体 */
struct NonAggregateMetaData {
  std::string label{"x"};
  int         count = 1;
  NonAggregateMetaData() = default;
  NonAggregateMetaData(std::string l, int c) : label(std::move(l)), count(c) {}
};

}  // namespace

template <>
struct glz::specified<SpecifiedAggregateData> : std::true_type {};

template <>
struct glz::meta<NonAggregateMetaData> {
  static constexpr auto value = glz::object("label", &NonAggregateMetaData::label, "count", &NonAggregateMetaData::count);
};

static_assert(std::is_aggregate_v<SpecifiedAggregateData>);
static_assert(!injamm::detail::ct_glz_reflectable<SpecifiedAggregateData>);
static_assert(!value_empty(SpecifiedAggregateData{}), "non-reflectable aggregate struct must be non-empty with Glaze");
static_assert(!std::is_aggregate_v<NonAggregateMetaData>);
static_assert(injamm::detail::ct_glz_reflectable<NonAggregateMetaData>);
static_assert(!value_empty(NonAggregateMetaData{}), "non-aggregate reflectable struct must be non-empty with Glaze");

int main() {
  // truthy 側データセット
  CaseData d;
  // falsy 側データセット: active=false, age=0, opt=空, items=空
  CaseData d2;
  d2.active = false;
  d2.age    = 0;
  d2.opt.reset();
  d2.items.clear();
  d2.qty = 4;
  d2.limit = 3;
  d2.ratio = 3.0;
  d2.ceiling = 2.5;
  d2.name = "S";
  d2.alias = "4";
  d2.numeric = "31";
  d2.invalid_numeric = "0";
  d2.opt_limit.reset();
  d2.level = none;
  d2.other_level = ready;

  CaseData d_partial_falsy = d;
  d_partial_falsy.active   = false;
  CaseData d_empty = d;
  d_empty.name.clear();
  d_empty.items[0].name.clear();
  d_empty.items[1].name.clear();
  CaseLoopData loop_d;
  CaseLoopData loop_d2;
  for (auto& it : loop_d2.items) it.loop.foo.clear();
  loop_d2.loop.foo.clear();
  CaseMapData map_d;
  CaseMapData map_d2;
  map_d2.config.clear();
  CaseRootLoopData root_loop_d;
  CaseRootLoopData root_loop_d2;
  CaseListData list_d;
  CaseListData list_d2;
  list_d2.items.clear();
  CasePairData pair_d;
  CasePairData pair_d2;
  pair_d2.pairs.clear();
  CaseParentSizeData parent_size_d;
  CaseParentSizeData parent_size_d2;
  parent_size_d2.items.clear();
  CaseForwardData fwd_d;
  CaseForwardData fwd_d2;
  fwd_d2.items.clear();
  CaseScalarParentData scalar_parent_d;
  CaseScalarParentData scalar_parent_d2;
  scalar_parent_d2.items.clear();

  CaseStringViewData view_data;
  CaseStringViewData empty_view_data{.short_text = {}};
  CaseStringPointerData ptr_data;
  CaseStringPointerData empty_ptr_data{.text_ptr = ""};
  CaseStringPointerData null_ptr_data{.text_ptr = nullptr};
  CaseJsonData          json_data;
  CaseJsonData          json_data2;
  json_data2.ptr     = "a\"b";
  json_data2.opt_ptr = std::optional<const char*>("xyz");
  json_data2.opt_str = std::string{"ov"};
  json_data2.nums.clear();
  CaseData d_low = d;
  d_low.qty = 2;
  CaseData d_high = d;
  d_high.qty = 4;
  CaseData d_loop_false = d;
  d_loop_false.limit = 4;
  d_loop_false.items[0].count = 4;
  d_loop_false.items[1].count = 4;
  CaseData d_loop_size_false = d;
  d_loop_size_false.items.resize(1);
  CaseData d_numeric_zero = d;
  d_numeric_zero.numeric = "0";
  CaseData d_partial_numeric = d;
  d_partial_numeric.invalid_numeric = "30x";
  CaseData d_root_false = d;
  d_root_false.active = false;
  d_root_false.age = 0;
  CaseData d_items_inactive = d;
  d_items_inactive.active = false;

  std::cout << "=== injamm_codegen ライブテスト（生成→コンパイル→実行→VM 比較） ===\n\n";

  live_check("control break", "{{#items}}{{name}}{{#if loop.is_first}}{{else}}{{#break}}{{/if}}{{/items}}Z", d, d2,
    [](auto const& data) { return generated::case_control_break(data); });
  live_check("control continue", "{{#items}}{{#if loop.is_first}}{{else}}{{#continue}}{{/if}}{{name}}{{/items}}Z", d, d2,
    [](auto const& data) { return generated::case_control_continue(data); });
  live_check("control section else break", "{{#items}}{{#active}}{{name}}{{else}}{{#break}}{{/active}}{{/items}}Z", d, d_items_inactive,
    [](auto const& data) { return generated::case_control_section_else_break(data); });
  live_check("control section else continue", "{{#items}}{{#active}}{{name}}{{else}}{{#continue}}{{/active}}{{/items}}Z", d, d_items_inactive,
    [](auto const& data) { return generated::case_control_section_else_continue(data); });
  live_check("control inverted else break", "{{#items}}{{^active}}{{name}}{{else}}{{#break}}{{/active}}{{/items}}Z", d, d_items_inactive,
    [](auto const& data) { return generated::case_control_inverted_else_break(data); });
  live_check("control inverted else continue", "{{#items}}{{^active}}{{name}}{{else}}{{#continue}}{{/active}}{{/items}}Z", d, d_items_inactive,
    [](auto const& data) { return generated::case_control_inverted_else_continue(data); });
  live_check("control nested container break", "{{#items}}[{{#tags}}{{this}}{{#if loop.is_last}}{{else}}{{#break}}{{/if}}{{/tags}}]{{/items}}Z", d, d2,
    [](auto const& data) { return generated::case_control_nested_container_break(data); });
  live_check("control nested container continue", "{{#items}}[{{#tags}}{{#if loop.index}}{{#continue}}{{/if}}{{this}}{{/tags}}]{{/items}}Z", d, d2,
    [](auto const& data) { return generated::case_control_nested_container_continue(data); });
  live_check("control scalar break", "{{#items}}{{#active}}A{{#break}}{{/active}}{{/items}}Z", d, d_items_inactive,
    [](auto const& data) { return generated::case_control_scalar_break(data); });
  live_check("control scalar continue", "{{#items}}{{#active}}A{{#continue}}{{/active}}{{/items}}Z", d, d_items_inactive,
    [](auto const& data) { return generated::case_control_scalar_continue(data); });
  live_check("control optional break", "{{#items}}{{#opt_limit}}A{{#break}}{{/opt_limit}}{{/items}}Z", d, d_items_inactive,
    [](auto const& data) { return generated::case_control_optional_break(data); });
  live_check("control optional continue", "{{#items}}{{#opt_limit}}A{{#continue}}{{/opt_limit}}{{/items}}Z", d, d_items_inactive,
    [](auto const& data) { return generated::case_control_optional_continue(data); });
  live_check("control inverted break", "{{#items}}{{^active}}A{{#break}}{{/active}}{{/items}}Z", d, d_items_inactive,
    [](auto const& data) { return generated::case_control_inverted_break(data); });
  live_check("control inverted continue", "{{#items}}{{^active}}A{{#continue}}{{/active}}{{/items}}Z", d, d_items_inactive,
    [](auto const& data) { return generated::case_control_inverted_continue(data); });
  live_check("control top break", "A{{#break}}B", d, d2,
    [](auto const& data) { return generated::case_control_top_break(data); });
  live_check("control top continue", "A{{#continue}}B", d, d2,
    [](auto const& data) { return generated::case_control_top_continue(data); });
  live_check("control join break", "{{#items | join(\",\")}}{{name}}{{#if loop.is_first}}{{else}}{{#break}}{{/if}}{{/items}}Z", d, d2,
    [](auto const& data) { return generated::case_control_join_break(data); });
  live_check("control join continue", "{{#items | join(\",\")}}{{#if loop.is_first}}{{#continue}}{{/if}}{{name}}{{/items}}Z", d, d2,
    [](auto const& data) { return generated::case_control_join_continue(data); });
  live_check("control reverse break", "{{#items | reverse}}{{name}}{{#if loop.is_first}}{{else}}{{#break}}{{/if}}{{/items}}Z", d, d2,
    [](auto const& data) { return generated::case_control_reverse_break(data); });
  live_check("control stride continue", "{{#tags | stride(1,1)}}{{#if loop.index}}{{#continue}}{{/if}}{{this}}{{/tags}}Z", d, d2,
    [](auto const& data) { return generated::case_control_stride_continue(data); });
  live_check("control take break", "{{#items | take(2)}}{{name}}{{#break}}{{/items}}Z", d, d2,
    [](auto const& data) { return generated::case_control_take_break(data); });
  live_check("control number section", "{{#items}}{{#age}}A{{#continue}}{{/age}}{{/items}}Z", d, d_items_inactive,
    [](auto const& data) { return generated::case_control_number_section(data); });
  live_check("control enum section", "{{#items}}{{#level}}A{{#break}}{{/level}}{{/items}}Z", d, d_items_inactive,
    [](auto const& data) { return generated::case_control_enum_section(data); });
  live_check("SYNTAX break example", "{{#users}}{{name}}{{#if loop.is_last}}.{{else}}{{#break}}{{/if}}{{/users}}", d, d2,
    [](auto const& data) { return generated::case_control_syntax_break(data); });
  live_check("scalar break trailing output", "{{#active}}{{#break}}{{/active}}TAIL", d, d2,
    [](auto const& data) { return generated::case_control_scalar_break_trailing(data); });
  live_check("scalar continue trailing output", "{{#active}}{{#continue}}{{/active}}TAIL", d, d2,
    [](auto const& data) { return generated::case_control_scalar_continue_trailing(data); });
  live_check("optional break trailing output", "{{#opt_limit}}{{#break}}{{/opt_limit}}TAIL", d, d2,
    [](auto const& data) { return generated::case_control_optional_break_trailing(data); });
  live_check("optional continue trailing output", "{{#opt_limit}}{{#continue}}{{/opt_limit}}TAIL", d, d2,
    [](auto const& data) { return generated::case_control_optional_continue_trailing(data); });
  live_check("inverted body break trailing output", "{{^empty}}{{#break}}{{/empty}}TAIL", d, d2,
    [](auto const& data) { return generated::case_control_inverted_body_break_trailing(data); });
  live_check("inverted body continue trailing output", "{{^empty}}{{#continue}}{{/empty}}TAIL", d, d2,
    [](auto const& data) { return generated::case_control_inverted_body_continue_trailing(data); });
  live_check("inverted else break trailing output", "{{^active}}{{else}}{{#break}}{{/active}}TAIL", d, d2,
    [](auto const& data) { return generated::case_control_inverted_else_break_trailing(data); });
  live_check("inverted else continue trailing output", "{{^active}}{{else}}{{#continue}}{{/active}}TAIL", d, d2,
    [](auto const& data) { return generated::case_control_inverted_else_continue_trailing(data); });
  live_check("partial break trailing output", "{{#partialdef stop}}P{{#break}}{{/partialdef}}{{#items}}{{>stop}}TAIL{{/items}}Z", d, d2,
    [](auto const& data) { return generated::case_control_partial_break_trailing(data); });
  live_check("partial continue trailing output", "{{#partialdef skip}}P{{#continue}}{{/partialdef}}{{#items}}{{>skip}}TAIL{{/items}}Z", d, d2,
    [](auto const& data) { return generated::case_control_partial_continue_trailing(data); });

  // --- 逆セクション（{{^...}}）: スカラー / optional / コンテナ / ループ内 ---
  live_check("inverted bool", "{{^active}}x{{/active}}", d, d2,
    [](auto const& data) { return generated::case_inv_bool(data); });
  live_check("inverted int", "{{^age}}zero{{/age}}", d, d2,
    [](auto const& data) { return generated::case_inv_int(data); });
  live_check("inverted optional", "{{^opt}}none{{/opt}}", d, d2,
    [](auto const& data) { return generated::case_inv_opt(data); });
  live_check("inverted container", "{{^items}}E{{/items}}", d, d2,
    [](auto const& data) { return generated::case_inv_container(data); });
  // ループ内の逆セクション: 要素に無いキーはルートへフォールバック（VM と同じ二段解決）
  live_check("inverted in loop (root key)", "{{#items}}{{^active}}x{{/active}}{{/items}}", d, d2,
    [](auto const& data) { return generated::case_inv_loop_rootkey(data); });
  // ループ内の逆セクション: 要素自身の bool
  live_check("inverted in loop (elem key)", "{{#items}}{{^on}}y{{/on}}{{/items}}", d, d2,
    [](auto const& data) { return generated::case_inv_loop_elemkey(data); });
  live_check("inverted with else", "{{^active}}off{{else}}on{{/active}}", d, d2,
    [](auto const& data) { return generated::case_inv_else(data); });

  // --- セクションの {{else}}: コンテナ / スカラー / 空コンテナ / ループ内 ---
  live_check("section else (container)", "{{#items}}{{name}}{{else}}empty{{/items}}", d, d2,
    [](auto const& data) { return generated::case_sec_else_container(data); });
  live_check("section else (scalar bool)", "{{#active}}Y{{else}}N{{/active}}", d, d2,
    [](auto const& data) { return generated::case_sec_else_scalar(data); });
  live_check("section else (scalar int)", "{{#age}}N{{else}}Z{{/age}}", d, d2,
    [](auto const& data) { return generated::case_sec_else_int(data); });
  live_check("section else (in loop)", "{{#items}}{{#on}}T{{else}}F{{/on}}{{/items}}", d, d2,
    [](auto const& data) { return generated::case_sec_else_in_loop(data); });
  live_check("section else break inside if", "{{#active}}A{{else}}{{#if qty}}{{#break}}{{/if}}B{{/active}}TAIL", d, d2,
    [](auto const& data) { return generated::case_sec_else_if_break(data); });
  live_check("section else nested section", "{{#active}}A{{else}}{{#items}}{{name}}{{/items}}B{{/active}}TAIL", d, d2,
    [](auto const& data) { return generated::case_sec_else_nested(data); });
  live_check("section else (index loop)", "{{#items}}{{#loop.is_first}}F{{/loop.is_first}}{{else}}E{{/items}}", d, d2,
    [](auto const& data) { return generated::case_at_else(data); });
  live_check("section else (take)", "{{#items | take(1)}}{{name}}{{else}}E{{/items}}", d, d2,
    [](auto const& data) { return generated::case_take_else(data); });

  // --- std::optional のセクション ---
  live_check("optional section", "{{#opt}}[{{this}}]{{/opt}}", d, d2,
    [](auto const& data) { return generated::case_opt_section(data); });
  live_check("optional section with else", "{{#opt}}[{{this}}]{{else}}none{{/opt}}", d, d2,
    [](auto const& data) { return generated::case_opt_else(data); });

  live_check("string section", "{{#items}}{{#name}}[{{name}}]{{/name}}{{/items}}", d, d_empty,
    [](auto const& data) { return generated::case_string_section(data); });
  live_check("string this section", "{{#items}}{{#name}}[{{this}}]{{/name}}{{/items}}", d, d_empty,
    [](auto const& data) { return generated::case_string_this_section(data); });
  live_check("string filtered section", "{{#items}}{{#name | take(1)}}[{{this}}]{{/name}}{{/items}}", d, d_empty,
    [](auto const& data) { return generated::case_string_filtered_section(data); });
  live_check("string reverse section", "{{#items}}{{#name | reverse}}[{{name}}]{{/name}}{{/items}}", d, d_empty,
    [](auto const& data) { return generated::case_string_reverse_section(data); });
  live_check("string stride section", "{{#items}}{{#name | stride(1,1)}}[{{name}}]{{/name}}{{/items}}", d, d_empty,
    [](auto const& data) { return generated::case_string_stride_section(data); });
  live_check("string index section", "{{#items}}{{#name}}{{loop.index}}:{{loop.index1}}:{{loop.is_first}}:{{loop.is_last}}:{{loop.size}}:{{this}}{{/name}}{{/items}}", d, d_empty,
    [](auto const& data) { return generated::case_string_index_section(data); });
  live_check("string at section", "{{#items}}{{#name}}{{#loop.is_first}}F{{/loop.is_first}}{{^loop.is_last}}N{{/loop.is_last}}{{/name}}{{/items}}", d, d_empty,
    [](auto const& data) { return generated::case_string_at_section(data); });
  live_check("string_view section", "{{#short_text}}[{{this}}]{{/short_text}}", view_data, empty_view_data,
    [](auto const& data) { return generated::case_string_view_section(data); });
  live_check("string_view scope", "{{#short_text}}[{{this}}|{{short_text}}]{{/short_text}}", view_data, empty_view_data,
    [](auto const& data) { return generated::case_string_view_scope(data); });
  live_check("string_ptr section", "{{#text_ptr}}[{{this}}|{{text_ptr}}]{{/text_ptr}}", ptr_data, empty_ptr_data,
    [](auto const& data) { return generated::case_string_ptr_section(data); });
  live_expect_check("string_ptr section explicit",
                    "{{#text_ptr}}[{{this}}|{{text_ptr}}]{{/text_ptr}}",
                    "[{&quot;text_ptr&quot;:&quot;PTR&quot;}|PTR]",
                    ptr_data,
    [](auto const& data) { return generated::case_string_ptr_section(data); });
  live_expect_check("string_ptr null section",
                    "{{#text_ptr}}[{{this}}|{{text_ptr}}]{{/text_ptr}}",
                    "",
                    null_ptr_data,
    [](auto const& data) { return generated::case_string_ptr_section(data); });
  live_expect_check("json optional types",
                    "{{{ptr|json}}}|{{{null_ptr|json}}}|{{{opt_ptr|json}}}|{{{opt_str|json}}}|{{{nums|json}}}",
                    "\"abc\"|null|null|null|[1,2]",
                    json_data,
    [](auto const& data) { return generated::case_json_optional(data); });
  live_expect_check("json optional types engaged",
                    "{{{ptr|json}}}|{{{null_ptr|json}}}|{{{opt_ptr|json}}}|{{{opt_str|json}}}|{{{nums|json}}}",
                    "\"a\\\"b\"|null|\"xyz\"|\"ov\"|[]",
                    json_data2,
    [](auto const& data) { return generated::case_json_optional(data); });
  live_check("string control guard", "{{#items}}{{#name}}{{#break}}{{name}}{{/name}}X{{/items}}", d, d_empty,
    [](auto const& data) { return generated::case_string_control_guard(data); });
  live_check("string continue guard", "{{#items}}{{#name}}{{#continue}}{{name}}{{/name}}Y{{/items}}", d, d_empty,
    [](auto const& data) { return generated::case_string_continue_guard(data); });
  live_check("string take control guard", "{{#items}}{{#name | take(1)}}{{#break}}{{name}}{{/name}}T{{/items}}", d, d_empty,
    [](auto const& data) { return generated::case_string_take_control_guard(data); });
  live_check("string reverse control guard", "{{#items}}{{#name | reverse}}{{#continue}}{{name}}{{/name}}R{{/items}}", d, d_empty,
    [](auto const& data) { return generated::case_string_reverse_control_guard(data); });
  live_check("string stride control guard", "{{#items}}{{#name | stride(1,1)}}{{#break}}{{name}}{{/name}}S{{/items}}", d, d_empty,
    [](auto const& data) { return generated::case_string_stride_control_guard(data); });

  // --- 比較演算: VM の型付き比較、特殊変数、値→ルート二段解決 ---
  live_check("compare eq variable", "{{#if qty == limit}}Y{{else}}N{{/if}}", d, d_high,
    [](auto const& data) { return generated::case_cmp_eq_var(data); });
  live_check("compare ne variable", "{{#if qty != limit}}Y{{else}}N{{/if}}", d, d_high,
    [](auto const& data) { return generated::case_cmp_ne_var(data); });
  live_check("compare gt literal", "{{#if qty > 2}}Y{{else}}N{{/if}}", d, d_low,
    [](auto const& data) { return generated::case_cmp_gt_literal(data); });
  live_check("compare gte literal", "{{#if qty >= 3}}Y{{else}}N{{/if}}", d, d_low,
    [](auto const& data) { return generated::case_cmp_gte_literal(data); });
  live_check("compare lt literal", "{{#if qty < 4}}Y{{else}}N{{/if}}", d, d_high,
    [](auto const& data) { return generated::case_cmp_lt_literal(data); });
  live_check("compare lte literal", "{{#if qty <= 3}}Y{{else}}N{{/if}}", d, d_high,
    [](auto const& data) { return generated::case_cmp_lte_literal(data); });
  live_check("compare string variable", "{{#if name == alias}}Y{{else}}N{{/if}}", d, d2,
    [](auto const& data) { return generated::case_cmp_string_var(data); });
  live_check("compare string literal", "{{#if name == \"R\"}}Y{{else}}N{{/if}}", d, d2,
    [](auto const& data) { return generated::case_cmp_string_literal(data); });
  live_check("compare string order embedded operators", "{{#if name < \"R==bc\"}}Y{{else}}N{{/if}}", d, d2,
    [](auto const& data) { return generated::case_cmp_string_order_embedded(data); });
  live_check("compare string order variable and literal",
    "{{#if name > alias}}G{{else}}L{{/if}}|{{#if alias < name}}A{{else}}B{{/if}}|{{#if name <= \"R\"}}L{{else}}G{{/if}}|{{#if name >= \"R\"}}G{{else}}L{{/if}}",
    d, d2, [](auto const& data) { return generated::case_cmp_string_order_var(data); });
  {
    auto const tmpl = "{{#if name == \"R==bc\"}}1{{else}}0{{/if}}{{#if name != \"R==bc\"}}4{{else}}0{{/if}}"
                      "{{#if name == \"root.R\"}}5{{else}}0{{/if}}";
    CaseData emb = d;
    emb.name = "R==bc";
    live_expect_check("compare string embedded literal true", tmpl, "100", emb,
      [](auto const& data) { return generated::case_cmp_string_embedded_true(data); });
    emb.name = "root.R";
    live_expect_check("compare string root-prefixed literal", tmpl, "045", emb,
      [](auto const& data) { return generated::case_cmp_string_embedded_true(data); });
  }
  live_expect_check("compare binding string order",
    "{{#tags}}{{#if tags < \"t2\"}}Y{{else}}N{{/if}}{{/tags}}|{{#tags}}{{#items}}{{#if tags < \"t2\"}}Y{{else}}N{{/if}}{{/items}}{{/tags}}",
    "YNN|YYNNNN", d,
    [](auto const& data) { return generated::case_cmp_string_binding_order(data); });
  live_check("compare empty string", "{{#if name == \"\"}}Y{{else}}N{{/if}}", d, d_empty,
    [](auto const& data) { return generated::case_cmp_empty_string(data); });
  live_expect_check("compare float literal rhs/true", "{{#if ratio == 1.5}}Y{{else}}N{{/if}}", "Y", d, d,
    [](auto const& data) { return generated::case_cmp_float_rhs(data); });
  live_expect_check("compare size rhs/true", "{{#if qty == tags.size}}Y{{else}}N{{/if}}", "Y", d, d,
    [](auto const& data) { return generated::case_cmp_size_rhs(data); });
  live_check("binding self", "{{#items}}[{{items}}]{{/items}}", d, d2,
    [](auto const& data) { return generated::case_bind_self(data); });
  live_check("binding ancestor", "{{#tags}}{{#items}}<{{tags}}>{{/items}}{{/tags}}", d, d2,
    [](auto const& data) { return generated::case_bind_ancestor(data); });
  live_expect_check("root size", "{{root.items.size}}{{#items}} {{root.items.size}}{{/items}}", "2 2 2", d, d,
    [](auto const& data) { return generated::case_size_root(data); });
  /** d.qty=3 → add(1)=4 → repeat(2)="44"。逆順（repeat → add）だと "55" になるため順序検証になる */
  live_expect_check("mixed filter order", "{{qty | add(1) | repeat(2)}}", "44", d, d,
    [](auto const& data) { return generated::case_filter_mixed_order(data); });
  live_expect_check("mixed filter order/falsy", "{{qty | add(1) | repeat(2)}}", "55", d2, d2,
    [](auto const& data) { return generated::case_filter_mixed_order(data); });
  live_expect_check("negative filter arg", "{{qty | add(-1)}}", "2", d, d,
    [](auto const& data) { return generated::case_filter_negative_arg(data); });
  live_expect_check("root reference paths",
    "{{#items}}{{root.items.size}}{{/items}}|{{root.items.size | add(10)}}|{{#items}}{{#if root.items.size == 2}}Y{{else}}N{{/if}}{{/items}}|{{#items}}{{#root.tags}}{{.}}{{/root.tags}}{{/items}}|{{#items}}{{root.name}}{{/items}}",
    "22|12|YY|t1t2t3t1t2t3|RR", d, d,
    [](auto const& data) { return generated::case_root_paths(data); });
  live_expect_check("root placeholder struct empty", "{{root}}", "", d,
    [](auto const& data) { return generated::case_root_placeholder(data); });
  live_expect_check("root placeholder string escaped", "{{root}}", "&lt;a&gt;", std::string{"<a>"},
    [](auto const& data) { return generated::case_root_placeholder(data); });
  live_expect_check("root placeholder int", "{{root}}", "42", 42,
    [](auto const& data) { return generated::case_root_placeholder(data); });
  live_expect_check("constant fold mixed order", "{{ \"3\" | add(1) | repeat(2) }}", "44", d, d,
    [](auto const& data) { return generated::case_constfold_mixed(data); });
  live_expect_check("filter literal format", "{{ \"abc\" | format(\"5\") }}", "abc  ", d, d,
    [](auto const& data) { return generated::case_filter_literal_format(data); });
  live_check("filter literal json", "{{{ \"abc\" | json }}}", d, d,
    [](auto const& data) { return generated::case_filter_literal_json(data); });
  live_expect_check("substr one arg", "{{profile.name | substr(2)}}", "OT", d, d,
    [](auto const& data) { return generated::case_substr_one_arg(data); });
  live_expect_check("substr huge len", "{{profile.name | substr(1,2147483647)}}", "OOT", d, d,
    [](auto const& data) { return generated::case_substr_huge_len(data); });
  live_expect_check("substr neg len with space", "{{profile.name | substr(1, -1)}}", "OOT", d, d,
    [](auto const& data) { return generated::case_substr_neg_len(data); });
  live_expect_check("substr zero len", "{{profile.name | substr(0,0)}}", "", d, d,
    [](auto const& data) { return generated::case_substr_zero_len(data); });
  {
    CaseStructSectionData sd;
    live_expect_check("struct field section emit", "{{#sub}}Y{{/sub}}", "YY", sd, sd,
      [](auto const& data) { return generated::case_struct_section(data); });
    live_expect_check("struct field section loop index", "{{#sub}}{{loop.index}}Y{{/sub}}", "0Y1Y", sd, sd,
      [](auto const& data) { return generated::case_struct_section_loop(data); });
    live_expect_check("struct field section reverse", "{{#sub | reverse}}{{this}}{{/sub}}", "SF", sd, sd,
      [](auto const& data) { return generated::case_struct_section_reverse(data); });
    live_expect_check("struct field section join", "{{#sub | join(\",\")}}{{this}}{{/sub}}", "F,S", sd, sd,
      [](auto const& data) { return generated::case_struct_section_join(data); });
    live_expect_check("struct field section break", "{{#sub}}{{this}}{{#break}}{{/sub}}", "F", sd, sd,
      [](auto const& data) { return generated::case_struct_section_break(data); });
    CaseReflectSectionData rd;
    live_expect_check(
      "reflect struct ops",
      "{{#sub}}{{loop.index}}/{{loop.size}}:{{this}};{{/sub}}|"
      "{{#sub | take(3) | skip(1)}}{{loop.index}}:{{this}},{{/sub}}|"
      "{{#sub | reverse | take(2)}}{{loop.index}}={{this}};{{/sub}}|"
      "{{#sub | take_last(2)}}{{loop.index}}:{{this}},{{/sub}}|"
      "{{#sub | skip_last(2)}}{{loop.index}}:{{this}},{{/sub}}",
      "0/5:one;1/5:2;2/5:true;3/5:1.5;4/5:end;|0:2,1:true,|0=end;1=1.5;|0:1.5,1:end,|0:one,1:2,2:true,",
      rd, [](auto const& data) { return generated::case_reflect_struct_ops(data); });
    CaseReflectSectionData rd_changed;
    rd_changed.sub.first   = "changed";
    rd_changed.sub.count   = 42;
    rd_changed.sub.enabled = false;
    rd_changed.sub.ratio   = 2.25;
    rd_changed.sub.last    = "fin";
    live_expect_check(
      "reflect struct ops changed values",
      "{{#sub}}{{loop.index}}/{{loop.size}}:{{this}};{{/sub}}|"
      "{{#sub | take(3) | skip(1)}}{{loop.index}}:{{this}},{{/sub}}|"
      "{{#sub | reverse | take(2)}}{{loop.index}}={{this}};{{/sub}}|"
      "{{#sub | take_last(2)}}{{loop.index}}:{{this}},{{/sub}}|"
      "{{#sub | skip_last(2)}}{{loop.index}}:{{this}},{{/sub}}",
      "0/5:changed;1/5:42;2/5:false;3/5:2.25;4/5:fin;|0:42,1:false,|0=fin;1=2.25;|0:2.25,1:fin,|0:changed,1:42,2:false,",
      rd_changed, [](auto const& data) { return generated::case_reflect_struct_ops(data); });
    live_expect_check(
      "reflect struct control",
      "{{#sub}}{{#if loop.index == 1}}{{#continue}}{{/if}}{{loop.index}},{{/sub}}|"
      "{{#sub | join(\",\")}}{{this}}{{/sub}}|"
      "{{#sub}}{{loop.index}}{{#if loop.index == 1}}{{#break}}{{/if}},{{/sub}}",
      "0,2,3,4,|one,2,true,1.5,end|0,1",
      rd, [](auto const& data) { return generated::case_reflect_struct_control(data); });
    live_expect_check("reflect empty struct",
      "{{#empty}}X{{else}}E{{/empty}}|{{^empty}}I{{else}}N{{/empty}}|{{#if empty}}Y{{else}}N{{/if}}",
      "|N|N", rd,
      [](auto const& data) { return generated::case_reflect_empty_struct(data); });
    auto const iter_reflect_tmpl =
      "{{#iter}}{{loop.index}}:{{this}};{{/iter}}|{{#iter | take(2)}}{{this}}{{/iter}}|"
      "{{#if iter}}Y{{else}}N{{/if}}|{{^iter}}I{{else}}N{{/iter}}|{{iter.size}}|"
      "{{#vec}}{{loop.index}}:{{this}};{{/vec}}|{{#vec | take(2)}}{{this}}{{/vec}}|"
      "{{#if vec}}Y{{else}}N{{/if}}|{{^vec}}I{{else}}N{{/vec}}|{{vec.size}}";
    live_expect_check("iterable reflect priority", iter_reflect_tmpl,
      "0:a;1:b;2:c;|ab|N|N|3|0:x;1:y;2:z;|xy|Y|N|3", rd,
      [](auto const& data) { return generated::case_iterable_reflect_priority(data); });
    CaseReflectSectionData rd_empty;
    rd_empty.iter.elems.clear();
    rd_empty.vec.elems.clear();
    live_expect_check("iterable reflect priority empty", iter_reflect_tmpl,
      "||N|I|0|||N|I|0", rd_empty,
      [](auto const& data) { return generated::case_iterable_reflect_priority(data); });
    live_expect_check("if reflectable struct falsy", "{{#if sub}}Y{{else}}N{{/if}}", "N", sd, sd,
      [](auto const& data) { return generated::case_truthy_struct(data); });
    live_expect_check("inverted reflectable struct nonempty", "{{^sub}}E{{else}}N{{/sub}}", "N", sd, sd,
      [](auto const& data) { return generated::case_inverted_struct(data); });
    CaseTruthyPtrData np;
    CaseTruthyPtrData vp;
    vp.p = std::make_unique<int>(1);
    live_expect_check("if unique_ptr falsy null or nonnull", "{{#if p}}T{{else}}F{{/if}}", "F", np, vp,
      [](auto const& data) { return generated::case_truthy_unique_ptr(data); });
    live_expect_check("inverted unique_ptr empty null or nonnull", "{{^p}}E{{else}}N{{/p}}", "E", np, vp,
      [](auto const& data) { return generated::case_inverted_unique_ptr(data); });
    CaseForwardListData fl_nonempty;
    fl_nonempty.fl = {1, 2};
    CaseForwardListData fl_empty;
    live_expect_check("if forward_list falsy", "{{#if fl}}Y{{else}}N{{/if}}", "N", fl_nonempty, fl_empty,
      [](auto const& data) { return generated::case_truthy_forward_list(data); });
    live_expect_check("inverted forward_list nonempty", "{{^fl}}E{{else}}N{{/fl}}", "N", fl_nonempty, fl_nonempty,
      [](auto const& data) { return generated::case_inverted_forward_list(data); });
    live_expect_check("inverted forward_list empty", "{{^fl}}E{{else}}N{{/fl}}", "E", fl_empty, fl_empty,
      [](auto const& data) { return generated::case_inverted_forward_list(data); });
  }
  live_check("filter truncate negative", "{{name | truncate(-1)}}", d, d2,
    [](auto const& data) { return generated::case_filter_truncate_neg(data); });
  {
    CaseData cd = d;
    cd.name     = "aB<>&\"'z";
    live_expect_check("cased upper escape", "{{name | upper}}", "AB&lt;&gt;&amp;&quot;&#x27;Z", cd,
      [](auto const& data) { return generated::case_cased_upper(data); });
    live_expect_check("cased lower raw", "{{{name | lower}}}", "ab<>&\"'z", cd,
      [](auto const& data) { return generated::case_cased_lower_raw(data); });
    std::string long_name;
    for (std::size_t k = 0; k < 300; ++k) long_name.push_back(k == 256 ? '<' : static_cast<char>('a' + (k % 26)));
    cd.name = long_name;
    live_check("cased upper long escape", "{{name | upper}}", cd, cd,
      [](auto const& data) { return generated::case_cased_upper(data); });
    live_check("cased lower long raw", "{{{name | lower}}}", cd, cd,
      [](auto const& data) { return generated::case_cased_lower_raw(data); });
  }
  {
    CaseData fused = d;
    fused.name = "  hi  ";
    live_expect_check("filter trim_left", "{{name | trim | left(5)}}", "   hi", fused,
      [](auto const& data) { return generated::case_filter_trim_left(data); });
    CaseData fused_chars = d;
    fused_chars.name = "xxabxx";
    live_expect_check("filter trim_left chars", "{{name | trim(\"x\") | left(4)}}", "  ab", fused_chars,
      [](auto const& data) { return generated::case_filter_trim_left_chars(data); });
    live_expect_check("filter numify_precision", "{{numeric | numify | precision(1)}}", "30.0", d,
      [](auto const& data) { return generated::case_filter_numify_precision(data); });
  }
  {
    CaseData neg_true = d;
    neg_true.qty = 2;
    live_expect_check("if filter negated false", "{{#if !qty | eq(3)}}YES{{else}}NO{{/if}}", "NO", d,
      [](auto const& data) { return generated::case_if_filter_negated(data); });
    live_expect_check("if filter negated true", "{{#if !qty | eq(3)}}YES{{else}}NO{{/if}}", "YES", neg_true,
      [](auto const& data) { return generated::case_if_filter_negated(data); });
  }
  live_error_check("filter mod zero", "{{qty | mod(0)}}", d, injamm::error_code::division_by_zero,
    [](auto const& data) { return generated::case_filter_mod_zero(data); });
  live_error_check("filter div zero", "{{qty | div(0)}}", d, injamm::error_code::division_by_zero,
    [](auto const& data) { return generated::case_filter_div_zero(data); });
  live_error_check("filter format invalid", "{{qty | format(\".2z\")}}", d, injamm::error_code::invalid_format,
    [](auto const& data) { return generated::case_filter_format_invalid(data); });
  live_error_check("filter mod zero in loop", "{{#items}}{{count | mod(0)}}{{/items}}", d, injamm::error_code::division_by_zero,
    [](auto const& data) { return generated::case_filter_mod_zero_in_loop(data); });
  live_error_check("filter mod zero in section else",
    "{{#empty}}ok{{else}}{{#items}}{{qty | mod(0)}}{{/items}}{{/empty}}", d, injamm::error_code::division_by_zero,
    [](auto const& data) { return generated::case_filter_mod_zero_in_else(data); });
  live_error_check("filter format invalid in section else",
    "{{#empty}}ok{{else}}{{#items}}{{qty | format(\".2z\")}}{{/items}}{{/empty}}", d, injamm::error_code::invalid_format,
    [](auto const& data) { return generated::case_filter_format_invalid_in_else(data); });
  {
    CaseStringPointerData cstr;
    live_error_check("filter charptr format invalid", "{{text_ptr | format(\".2z\")}}", cstr,
      injamm::error_code::invalid_format,
      [](auto const& data) { return generated::case_filter_charptr_format_invalid(data); });
    live_expect_check("filter charptr format valid", "{{text_ptr | format(\".2\")}}", "PT", cstr, cstr,
      [](auto const& data) { return generated::case_filter_charptr_format_valid(data); });
  }
  live_check("filter precision huge", "{{ratio | precision(1000000000)}}", d, d2,
    [](auto const& data) { return generated::case_filter_precision_huge(data); });
  live_check("filter repeat huge", "{{name | repeat(2147483647)}}", d, d2,
    [](auto const& data) { return generated::case_filter_repeat_huge(data); });
  live_check("filter pad huge", "{{name | pad(100001)}}", d, d2,
    [](auto const& data) { return generated::case_filter_pad_huge(data); });
  {
    CaseData di  = d;
    di.name      = "A\nB";
    CaseData di2 = d2;
    di2.name     = "X\nY\nZ";
    live_check("filter indent huge", "{{name | indent(2147483647)}}", di, di2,
      [](auto const& data) { return generated::case_filter_indent_huge(data); });
  }
  {
    CaseUnsignedData u;
    live_expect_check("compare unsigned mix",
      "{{#if zero < umax}}Y{{else}}N{{/if}}{{#if umax > zero}}Y{{else}}N{{/if}}{{#if big > 0}}Y{{else}}N{{/if}}{{#if umax > big}}Y{{else}}N{{/if}}",
      "YYYY", u, [](auto const& data) { return generated::case_cmp_unsigned_mix(data); });
    live_expect_check("compare optional unsigned64",
      "{{#if umax == opt_umax}}Y{{else}}N{{/if}}", "Y", u,
      [](auto const& data) { return generated::case_cmp_optional_u64(data); });
    live_expect_check("compare double vs unsigned64",
      "{{#if dmax == umax}}Y{{else}}N{{/if}}", "Y", u,
      [](auto const& data) { return generated::case_cmp_double_u64(data); });
    live_expect_check("compare string vs unsigned64",
      "{{#if smax == umax}}Y{{else}}N{{/if}}", "Y", u,
      [](auto const& data) { return generated::case_cmp_string_u64(data); });
    live_expect_check("compare unsigned64 vs dynamic u64 string",
      "{{#if umax == smax2}}Y{{else}}N{{/if}}{{#if umax > smax2}}Y{{else}}N{{/if}}", "NY", u,
      [](auto const& data) { return generated::case_cmp_u64_dynamic_str(data); });
    live_expect_check("compare u64 string vs float",
      "{{#if near_u64 == rounded_u64}}Y{{else}}N{{/if}}{{#if near_u64 == 12724082419301259838.0}}Y{{else}}N{{/if}}", "YY", u,
      [](auto const& data) { return generated::case_cmp_u64_float_string(data); });
    live_expect_check("compare enum vs u64 string",
      "{{#if level_n < smax2}}Y{{else}}N{{/if}}", "Y", u,
      [](auto const& data) { return generated::case_cmp_enum_u64_string(data); });
    live_expect_check("compare uint64 literal near max",
      "{{#if umax2 == 18446744073709551615}}Y{{else}}N{{/if}}", "N", u,
      [](auto const& data) { return generated::case_cmp_u64_literal_near(data); });
    live_expect_check("compare uint64 literal less",
      "{{#if umax2 < 18446744073709551615}}Y{{else}}N{{/if}}", "Y", u,
      [](auto const& data) { return generated::case_cmp_u64_literal_lt(data); });
    live_expect_check("compare string vs uint64 literal",
      "{{#if smax2 < 18446744073709551615}}Y{{else}}N{{/if}}", "Y", u,
      [](auto const& data) { return generated::case_cmp_str_u64_literal(data); });
    live_expect_check("compare int64 literal min",
      "{{#if lmin == -9223372036854775808}}Y{{else}}N{{/if}}", "Y", u,
      [](auto const& data) { return generated::case_cmp_i64_literal_min(data); });
  }
  live_expect_check("logical if root &&", "{{#if root.active && root.qty}}Y{{else}}N{{/if}}", "Y", d,
    [](auto const& data) { return generated::case_logic_root(data); });
  live_expect_check("logical if !root", "{{#if !root.active}}Y{{else}}N{{/if}}", "N", d,
    [](auto const& data) { return generated::case_logic_not_root(data); });
  live_expect_check("pluralize empty str1", "{{qty | pluralize(\"\", \"items\")}}", "items", d,
    [](auto const& data) { return generated::case_pluralize_empty(data); });
  {
    char const* const tmpl = "{{ratio | pluralize(\"item\", \"items\")}}|{{numeric | pluralize(\"item\", \"items\")}}";
    live_expect_check("pluralize decimal and numeric string", tmpl, "items|items", d,
      [](auto const& data) { return generated::case_pluralize_float(data); });
    CaseData garbage = d;
    garbage.numeric = "1abc";
    live_expect_check("pluralize trailing garbage", tmpl, "items|1abc", garbage,
      [](auto const& data) { return generated::case_pluralize_float(data); });
    CaseData one = d;
    one.ratio = 1.0;
    one.numeric = "1.0";
    live_expect_check("pluralize decimal one", tmpl, "item|item", one,
      [](auto const& data) { return generated::case_pluralize_float(data); });
    CaseData inf = d;
    inf.numeric = "inf";
    live_expect_check("pluralize inf unchanged", tmpl, "items|inf", inf,
      [](auto const& data) { return generated::case_pluralize_float(data); });
  }
  live_expect_check("compare exponent literal", "{{#if ratio == 1.5e0}}Y{{else}}N{{/if}}", "Y", d, d,
    [](auto const& data) { return generated::case_cmp_exponent(data); });
  {
    CaseData huge = d;
    huge.invalid_numeric = std::string(400, '9');
    live_expect_check("compare huge numeric string", "{{#if invalid_numeric > 0}}Y{{else}}N{{/if}}", "N", huge,
      [](auto const& data) { return generated::case_cmp_huge_string(data); });
  }
  {
    CaseData prec = d;
    prec.ratio = 1e308;
    prec.numeric = "1e308";
    live_expect_check("compare string float 1e308", "{{#if numeric == ratio}}Y{{else}}N{{/if}}", "Y", prec,
      [](auto const& data) { return generated::case_cmp_float_str_precision(data); });
    CaseData under = d;
    under.ratio = 0.0;
    under.numeric = "1e-400";
    live_expect_check("compare string float underflow 1e-400", "{{#if numeric == ratio}}Y{{else}}N{{/if}}", "N", under,
      [](auto const& data) { return generated::case_cmp_float_str_precision(data); });
    CaseData lit = d;
    lit.ratio = 1e308;
    live_expect_check("compare exponent literal 1e308", "{{#if ratio == 1e308}}Y{{else}}N{{/if}}", "Y", lit,
      [](auto const& data) { return generated::case_cmp_exponent_308(data); });
  }
  {
    auto const sub_tmpl =
      "{{#if ratio == 5e-324}}A{{/if}}{{#if ratio == 2.4703282292062328e-324}}B{{/if}}"
      "{{#if ratio == 2.2250738585072009e-308}}C{{/if}}"
      "{{#if ratio == 2.2250738585072014e-308}}D{{/if}}{{#if ratio == -5e-324}}E{{/if}}"
      "{{#if ratio != 5e-324}}N{{/if}}";
    double const min_sub  = std::bit_cast<double>(std::uint64_t{0x1});
    double const max_sub  = std::bit_cast<double>(std::uint64_t{0x000FFFFFFFFFFFFFULL});
    double const min_norm = std::bit_cast<double>(std::uint64_t{0x0010000000000000ULL});
    CaseData sub = d;
    sub.ratio = min_sub;
    live_expect_check("compare subnormal literals min", sub_tmpl, "AB", sub,
      [](auto const& data) { return generated::case_cmp_subnormal_literals(data); });
    sub.ratio = 0.0;
    live_expect_check("compare subnormal literals underflow", sub_tmpl, "N", sub,
      [](auto const& data) { return generated::case_cmp_subnormal_literals(data); });
    sub.ratio = max_sub;
    live_expect_check("compare subnormal literals max", sub_tmpl, "CN", sub,
      [](auto const& data) { return generated::case_cmp_subnormal_literals(data); });
    sub.ratio = min_norm;
    live_expect_check("compare subnormal literals min normal", sub_tmpl, "DN", sub,
      [](auto const& data) { return generated::case_cmp_subnormal_literals(data); });
    sub.ratio = -min_sub;
    live_expect_check("compare subnormal literals negative", sub_tmpl, "EN", sub,
      [](auto const& data) { return generated::case_cmp_subnormal_literals(data); });

    CaseData s = d;
    s.ratio = min_sub;
    s.numeric = "5e-324";
    live_expect_check("compare string subnormal min", "{{#if numeric == ratio}}Y{{else}}N{{/if}}", "Y", s,
      [](auto const& data) { return generated::case_cmp_float_str_precision(data); });
    s.ratio = 0.0;
    s.numeric = "2.4703282292062327e-324";
    live_expect_check("compare string subnormal underflow", "{{#if numeric == ratio}}Y{{else}}N{{/if}}", "N", s,
      [](auto const& data) { return generated::case_cmp_float_str_precision(data); });
    s.ratio = max_sub;
    s.numeric = "2.2250738585072009e-308";
    live_expect_check("compare string subnormal max", "{{#if numeric == ratio}}Y{{else}}N{{/if}}", "Y", s,
      [](auto const& data) { return generated::case_cmp_float_str_precision(data); });
    s.ratio = min_norm;
    s.numeric = "2.2250738585072012e-308";
    live_expect_check("compare string subnormal rounds to min normal", "{{#if numeric == ratio}}Y{{else}}N{{/if}}", "Y",
      s, [](auto const& data) { return generated::case_cmp_float_str_precision(data); });
    s.ratio = -min_sub;
    s.numeric = "-5e-324";
    live_expect_check("compare string subnormal negative", "{{#if numeric == ratio}}Y{{else}}N{{/if}}", "Y", s,
      [](auto const& data) { return generated::case_cmp_float_str_precision(data); });
  }
  live_expect_check("compare size rhs/false", "{{#if qty == tags.size}}Y{{else}}N{{/if}}", "N", d2, d2,
    [](auto const& data) { return generated::case_cmp_size_rhs(data); });
  live_expect_check("compare float literal rhs/false", "{{#if ratio == 1.5}}Y{{else}}N{{/if}}", "N", d2, d2,
    [](auto const& data) { return generated::case_cmp_float_rhs(data); });
  live_expect_check("size in if/true", "{{#if items.size}}Y{{else}}N{{/if}}", "Y", d, d,
    [](auto const& data) { return generated::case_size_if(data); });
  live_expect_check("size in if/false", "{{#if items.size}}Y{{else}}N{{/if}}", "N", d2, d2,
    [](auto const& data) { return generated::case_size_if(data); });
  live_expect_check("size in compare/true", "{{#if items.size == 2}}Y{{else}}N{{/if}}", "Y", d, d,
    [](auto const& data) { return generated::case_size_cmp(data); });
  live_expect_check("size in compare/false", "{{#if items.size == 2}}Y{{else}}N{{/if}}", "N", d2, d2,
    [](auto const& data) { return generated::case_size_cmp(data); });
  live_expect_check("size in section/true", "{{#items.size}}Y{{else}}N{{/items.size}}", "Y", d, d,
    [](auto const& data) { return generated::case_size_section(data); });
  live_expect_check("size in section/false", "{{#items.size}}Y{{else}}N{{/items.size}}", "N", d2, d2,
    [](auto const& data) { return generated::case_size_section(data); });
  live_check("compare this string", "{{#tags}}{{#if this == \"t1\"}}Y{{else}}N{{/if}}{{/tags}}", d, d2,
    [](auto const& data) { return generated::case_cmp_this_string(data); });
  live_check("compare loop index", "{{#items}}{{#if loop.index == 0}}F{{else}}N{{/if}}{{/items}}", d, d2,
    [](auto const& data) { return generated::case_cmp_loop_index(data); });
  live_check("compare loop index1", "{{#items}}{{#if loop.index1 == 1}}F{{else}}N{{/if}}{{/items}}", d, d2,
    [](auto const& data) { return generated::case_cmp_loop_index1(data); });
  live_check("compare loop size", "{{#items}}{{#if loop.size == 2}}S{{else}}N{{/if}}{{/items}}", d, d_loop_size_false,
    [](auto const& data) { return generated::case_cmp_loop_size(data); });
  live_check("compare loop roots", "{{#items}}{{#if qty == limit}}Y{{else}}N{{/if}}{{/items}}", d, d_loop_false,
    [](auto const& data) { return generated::case_cmp_loop_roots(data); });
  live_check("compare loop value rhs", "{{#items}}{{#if qty == count}}Y{{else}}N{{/if}}{{/items}}", d, d_loop_false,
    [](auto const& data) { return generated::case_cmp_loop_value_rhs(data); });
  live_check("compare loop bool", "{{#items}}{{#if on == active}}Y{{else}}N{{/if}}{{/items}}", d, d_root_false,
    [](auto const& data) { return generated::case_cmp_loop_bool(data); });
  live_check("compare rhs loop index", "{{#items}}{{#if qty == loop.index}}Y{{else}}N{{/if}}{{/items}}", d, d2,
    [](auto const& data) { return generated::case_cmp_rhs_loop_index(data); });
  live_check("compare rhs this numeric", "{{#items}}{{#if loop.index == this}}Y{{else}}N{{/if}}{{/items}}", d, d2,
    [](auto const& data) { return generated::case_cmp_rhs_this_numeric(data); });
  live_check("compare rhs loop index1", "{{#items}}{{#if qty == loop.index1}}Y{{else}}N{{/if}}{{/items}}", d, d2,
    [](auto const& data) { return generated::case_cmp_rhs_loop_index1(data); });
  live_check("compare rhs loop size", "{{#items}}{{#if qty == loop.size}}Y{{else}}N{{/if}}{{/items}}", d, d2,
    [](auto const& data) { return generated::case_cmp_rhs_loop_size(data); });
  live_check("compare rhs this string", "{{#items}}{{#if name == this}}Y{{else}}N{{/if}}{{/items}}", d, d2,
    [](auto const& data) { return generated::case_cmp_rhs_this_string(data); });
  live_check("compare rhs loop.parent.index",
                       "{{#items}}{{#tags}}{{#if loop.index == loop.parent.index}}Y{{else}}N{{/if}}{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_cmp_rhs_loop_parent_index(data); });
  live_check("compare rhs loop.parent.index1",
                       "{{#items}}{{#tags}}{{#if loop.index1 == loop.parent.index1}}Y{{else}}N{{/if}}{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_cmp_rhs_loop_parent_index1(data); });
  live_check("compare rhs loop.parent.size",
                       "{{#items}}{{#tags}}{{#if loop.parent.size == 2}}Y{{else}}N{{/if}}{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_cmp_rhs_loop_parent_size(data); });
  live_check("compare lhs loop.parent.index",
                       "{{#items}}{{#tags}}{{#if loop.parent.index == loop.index}}Y{{else}}N{{/if}}{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_cmp_lhs_loop_parent_index(data); });
  live_check("emit loop.parent.index",
                       "{{#items}}{{#tags}}{{loop.parent.index}}/{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_parent_emit_index(data); });
  live_check("emit loop.parent.index1",
                       "{{#items}}{{#tags}}{{loop.parent.index1}}/{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_parent_emit_index1(data); });
  live_check("emit loop.parent.size",
                       "{{#items}}{{#tags}}{{loop.parent.size}}/{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_parent_emit_size(data); });
  live_check("emit loop.parent.index without grandparent",
                       "{{#items}}{{loop.parent.index}}|{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_parent_emit_no_grandparent(data); });
  live_check("emit non-meta loop.parent field",
                       "{{#items}}{{#tags}}{{loop.parent.name}}|{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_parent_emit_nonmeta(data); });
  live_check("emit bare loop.parent",
                       "{{#items}}{{#tags}}[{{loop.parent}}]{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_parent_emit_bare(data); });
  live_check("emit unknown loop attribute",
                       "{{#items}}[{{loop.foo}}]{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_unknown_emit(data); });
  live_check("if bare loop.parent",
                       "{{#items}}{{#tags}}{{#if loop.parent}}Y{{else}}N{{/if}}{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_parent_if_bare(data); });
  live_check("if unknown loop attribute",
                       "{{#items}}{{#if loop.foo}}Y{{else}}N{{/if}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_unknown_if(data); });
  live_check("section unknown loop attribute",
                       "{{#items}}{{#loop.foo}}X{{else}}E{{/loop.foo}}|{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_unknown_section(data); });
  live_check("section bare loop.parent",
                       "{{#items}}{{#tags}}{{#loop.parent}}X{{else}}E{{/loop.parent}}|{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_parent_section_bare(data); });
  live_check("inverted unknown loop attribute",
                       "{{#items}}{{^loop.foo}}X{{/loop.foo}}|{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_unknown_inverted(data); });
  live_check("inverted bare loop.parent",
                       "{{#items}}{{#tags}}{{^loop.parent}}X{{/loop.parent}}|{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_parent_inverted_bare(data); });
  live_check("if loop.parent.index",
                       "{{#items}}{{#tags}}{{#if loop.parent.index == 0}}P{{else}}N{{/if}}{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_parent_if_index(data); });
  live_check("if loop.parent.size",
                       "{{#items}}{{#tags}}{{#if loop.parent.size == 2}}P{{else}}N{{/if}}{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_parent_if_size(data); });
  live_check("section loop.parent.is_first",
                       "{{#items}}{{#tags}}{{#loop.parent.is_first}}F{{/loop.parent.is_first}}{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_parent_section_first(data); });
  live_check("inverted loop.parent.is_first",
                       "{{#items}}{{#tags}}{{^loop.parent.is_first}}N{{/loop.parent.is_first}}{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_parent_inverted_first(data); });
  live_check("emit real loop.foo field",
                       "{{#items}}[{{loop.foo}}]{{/items}}",
                       loop_d, loop_d2,
    [](auto const& data) { return generated::case_loop_real_emit(data); });
  live_check("raw emit real loop.foo field",
                       "{{#items}}[{{{loop.foo}}}]{{/items}}",
                       loop_d, loop_d2,
    [](auto const& data) { return generated::case_loop_real_raw(data); });
  live_check("size of real loop.foo field",
                       "{{#items}}[{{loop.foo.size}}]{{/items}}",
                       loop_d, loop_d2,
    [](auto const& data) { return generated::case_loop_real_size(data); });
  live_check("section real loop.foo field",
                       "{{#items}}{{#loop.foo}}X{{else}}E{{/loop.foo}}|{{/items}}",
                       loop_d, loop_d2,
    [](auto const& data) { return generated::case_loop_real_section(data); });
  live_check("inverted real loop.foo field",
                       "{{#items}}{{^loop.foo}}X{{else}}E{{/loop.foo}}|{{/items}}",
                       loop_d, loop_d2,
    [](auto const& data) { return generated::case_loop_real_inverted(data); });
  live_check("if unknown loop.foo on map section",
                       "{{#config}}{{#if loop.foo}}Y{{else}}N{{/if}}{{/config}}",
                       map_d, map_d2,
    [](auto const& data) { return generated::case_loop_unknown_map_if(data); });
  live_check("nested if unknown loop.foo on list",
                       "{{#items}}{{#tags}}{{#if loop.foo}}Y{{else}}N{{/if}}{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_unknown_nested_if(data); });
  live_check("unknown loop.foo section else with break",
                       "{{#loop.foo}}A{{else}}{{#break}}B{{/loop.foo}}TAIL",
                       d, d2,
    [](auto const& data) { return generated::case_loop_unknown_top_else_break(data); });
  live_check("break in else of real loop.foo propagates",
                       "{{#items}}[{{#loop.foo}}A{{else}}{{#break}}B{{/loop.foo}}]{{/items}}TAIL",
                       loop_d, loop_d2,
    [](auto const& data) { return generated::case_loop_real_break_else(data); });
  live_check("continue in else of real loop.foo propagates",
                       "{{#items}}[{{#loop.foo}}A{{else}}{{#continue}}B{{/loop.foo}}]{{/items}}TAIL",
                       loop_d, loop_d2,
    [](auto const& data) { return generated::case_loop_real_continue_else(data); });
  live_check("emit root-only loop.foo stays silent",
                       "{{#items}}[{{loop.foo}}]{{/items}}",
                       root_loop_d, root_loop_d2,
    [](auto const& data) { return generated::case_loop_root_only_emit(data); });
  live_check("size of root-only loop.foo stays silent",
                       "{{#items}}[{{loop.foo.size}}]{{/items}}",
                       root_loop_d, root_loop_d2,
    [](auto const& data) { return generated::case_loop_root_only_size(data); });
  live_check("section root-only loop.foo falls back to root",
                       "{{#items}}{{#loop.foo}}X{{else}}E{{/loop.foo}}{{/items}}",
                       root_loop_d, root_loop_d2,
    [](auto const& data) { return generated::case_loop_root_only_section(data); });
  live_check("inverted root-only loop.foo falls back to root",
                       "{{#items}}{{^loop.foo}}X{{else}}Y{{/loop.foo}}{{/items}}",
                       root_loop_d, root_loop_d2,
    [](auto const& data) { return generated::case_loop_root_only_inverted(data); });
  live_check("emit loop.foo on map mapped value",
                       "{{#config}}[{{loop.foo}}]{{/config}}",
                       map_d, map_d2,
    [](auto const& data) { return generated::case_loop_map_emit(data); });
  live_check("section loop.foo on map mapped value",
                       "{{#config}}{{#loop.foo}}X{{else}}E{{/loop.foo}}{{/config}}",
                       map_d, map_d2,
    [](auto const& data) { return generated::case_loop_map_section(data); });
  live_check("filter on real loop.foo",
                       "{{#items}}{{loop.foo | upper}}{{/items}}",
                       loop_d, loop_d2,
    [](auto const& data) { return generated::case_loop_filt_upper(data); });
  live_check("emit loop.parent.size",
                       "{{#items}}{{#tags}}{{loop.parent.size}}/{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_loop_parent_emit_size(data); });
  live_generated_check("emit loop.parent.size explicit value", "2/2/2/2/2/2/", d,
    [](auto const& data) { return generated::case_loop_parent_emit_size(data); });
  live_check("loop.index on map section",
                       "{{#config}}{{loop.index}}:{{name}} {{/config}}",
                       map_d, map_d2,
    [](auto const& data) { return generated::case_map_meta_index(data); });
  live_check("loop.index on list section",
                       "{{#items}}{{loop.index}}:{{name}} {{/items}}",
                       list_d, list_d2,
    [](auto const& data) { return generated::case_list_meta_index(data); });
  live_check("loop.index on filtered list section",
                       "{{#items | take(1)}}{{loop.index}}{{/items}}",
                       list_d, list_d2,
    [](auto const& data) { return generated::case_list_filtered_meta(data); });
  live_check("filtered map section yields mapped value",
                       "{{#config | take(1)}}{{name}}{{/config}}",
                       map_d, map_d2,
    [](auto const& data) { return generated::case_map_filtered_value(data); });
  live_check("raw emit of known loop metadata",
                       "{{#items}}{{{loop.index}}}{{/items}}",
                       list_d, list_d2,
    [](auto const& data) { return generated::case_raw_loop_meta(data); });
  live_check("raw emit of loop.parent.size",
                       "{{#items}}{{#tags}}{{{loop.parent.size}}}{{/tags}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_raw_parent_meta(data); });
  live_check("loop.foo on vector of pair stays silent",
                       "{{#pairs}}[{{loop.foo}}]{{/pairs}}",
                       pair_d, pair_d2,
    [](auto const& data) { return generated::case_vector_pair_loop_field(data); });
  live_check("loop.parent.size falls back to real root field",
                       "{{loop.parent.size}}",
                       parent_size_d, parent_size_d2,
    [](auto const& data) { return generated::case_parent_size_root_field(data); });
  live_generated_check("loop.parent.size root field explicit value", "REALSIZE", parent_size_d,
    [](auto const& data) { return generated::case_parent_size_root_field(data); });
  live_check("loop.parent.size filter falls back to real root field",
                       "{{loop.parent.size | lower}}",
                       parent_size_d, parent_size_d2,
    [](auto const& data) { return generated::case_parent_size_root_field_filtered(data); });
  live_generated_check("loop.parent.size filtered root field explicit value", "realsize", parent_size_d,
    [](auto const& data) { return generated::case_parent_size_root_field_filtered(data); });
  {
    /** NTTP (render<>) の回帰: ct コンパイラの loop.parent.* / .size 分類とネストセクション */
    ++live_test_count;
    CaseParentSizeData np;
    auto vm_n = injamm::engine<CaseParentSizeData>{"{{#items}}{{#tags}}[{{loop.parent.index}}:{{loop.parent.size}}]{{/tags}}{{/items}}"}.render(np);
    auto nt_n = injamm::render<"{{#items}}{{#tags}}[{{loop.parent.index}}:{{loop.parent.size}}]{{/tags}}{{/items}}">(np);
    auto vm_s = injamm::engine<CaseData>{"{{#active}}Y{{else}}N{{/active}}"}.render(d);
    auto nt_s = injamm::render<"{{#active}}Y{{else}}N{{/active}}">(d);
    auto vm_i = injamm::engine<CaseData>{"{{#items}}[{{loop.index}}:{{loop.size}}]{{/items}}"}.render(d);
    auto nt_i = injamm::render<"{{#items}}[{{loop.index}}:{{loop.size}}]{{/items}}">(d);
    bool const ok = vm_n && nt_n && *vm_n == *nt_n && vm_s && nt_s && *vm_s == *nt_s && vm_i && nt_i && *vm_i == *nt_i;
    if (ok) {
      std::cout << "PASS [NTTP nested/scalar loop metadata]\n";
      ++live_pass_count;
    } else {
      std::cerr << "FAIL [NTTP nested/scalar loop metadata] vm_n=" << (vm_n ? *vm_n : "ERR")
                << " nt_n=" << (nt_n ? *nt_n : "ERR") << "\n";
    }
  }
  live_check("scalar section keeps outer loop as parent",
                       "{{#items}}{{#on}}T{{else}}{{loop.parent.size}}{{/on}}{{/items}}",
                       scalar_parent_d, scalar_parent_d2,
    [](auto const& data) { return generated::case_scalar_section_parent_meta(data); });
  live_check("optional section keeps outer loop as parent",
                       "{{#items}}{{#opt_limit}}{{loop.parent.size}}{{/opt_limit}}{{/items}}",
                       scalar_parent_d, scalar_parent_d2,
    [](auto const& data) { return generated::case_optional_section_parent_meta(data); });
  live_check("string section creates child loop context",
                       "{{#items}}{{#name}}{{loop.parent.size}}{{/name}}{{/items}}",
                       scalar_parent_d, scalar_parent_d2,
    [](auto const& data) { return generated::case_string_section_parent_meta(data); });
  live_check("optional section inherits outer loop index",
                       "{{#items}}{{#opt_limit}}{{loop.index}}{{/opt_limit}}{{/items}}",
                       scalar_parent_d, scalar_parent_d2,
    [](auto const& data) { return generated::case_optional_section_loop_index(data); });
  live_check("nested sections resolve loop.parent metadata",
                       "{{#items}}{{#tags}}[{{loop.parent.index}}:{{loop.parent.size}}]{{/tags}}{{/items}}",
                       parent_size_d, parent_size_d2,
    [](auto const& data) { return generated::case_nested_section_parent_meta(data); });
  live_generated_check("nested loop.parent metadata explicit value", "[0:2][0:2][0:2][1:2][1:2][1:2]", parent_size_d,
    [](auto const& data) { return generated::case_nested_section_parent_meta(data); });
  live_check("section over real loop.parent.size field",
                       "{{#loop.parent.size}}X{{else}}E{{/loop.parent.size}}|",
                       parent_size_d, parent_size_d2,
    [](auto const& data) { return generated::case_lps_section_real(data); });
  live_check("inverted over real loop.parent.size field",
                       "{{^loop.parent.size}}X{{else}}Y{{/loop.parent.size}}|",
                       parent_size_d, parent_size_d2,
    [](auto const& data) { return generated::case_lps_inverted_real(data); });
  live_generated_check("section real loop.parent.size explicit value", "X|", parent_size_d,
    [](auto const& data) { return generated::case_lps_section_real(data); });
  live_generated_check("inverted real loop.parent.size explicit value", "Y|", parent_size_d,
    [](auto const& data) { return generated::case_lps_inverted_real(data); });
  live_generated_check("loop.index on map explicit value", "0:c1 1:c2 ", map_d,
    [](auto const& data) { return generated::case_map_meta_index(data); });
  live_check("negative take is clamped to zero",
                       "{{#items | take(-1)}}{{name}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_neg_take(data); });
  live_check("last stride op wins",
                       "{{#items | stride(2,1) | stride(1,1)}}{{name}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_dbl_stride(data); });
  live_check("forward_list indexed section uses pre-scanned size",
                       "{{#items}}{{loop.index}}:{{name}} {{/items}}",
                       fwd_d, fwd_d2,
    [](auto const& data) { return generated::case_fl_indexed(data); });
  live_check("forward_list filtered section",
                       "{{#items | take(2)}}{{name}}{{/items}}",
                       fwd_d, fwd_d2,
    [](auto const& data) { return generated::case_fl_take(data); });
  live_check("forward_list join section",
                       "{{#items | join(\",\")}}{{name}}{{/items}}",
                       fwd_d, fwd_d2,
    [](auto const& data) { return generated::case_fl_join(data); });
  live_generated_check("forward_list indexed explicit value", "0:f1 1:f2 2:f3 ", fwd_d,
    [](auto const& data) { return generated::case_fl_indexed(data); });
  live_check("loop.index1 section",
                       "{{#items}}{{#loop.index1}}A{{/loop.index1}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_at_section_index1(data); });
  live_check("loop.size section",
                       "{{#items}}{{#loop.size}}S{{/loop.size}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_at_section_size(data); });
  live_check("loop.index1 inverted section",
                       "{{#items}}{{^loop.index1}}X{{/loop.index1}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_at_section_index1_inverted(data); });
  live_check("loop.is_first section else",
                       "{{#items}}{{#loop.is_first}}F{{else}}N{{/loop.is_first}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_at_section_else(data); });
  live_check("loop.is_first inverted section else",
                       "{{#items}}{{^loop.is_first}}N{{else}}F{{/loop.is_first}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_at_section_inverted_else(data); });
  {
    CaseNestData nest_d;
    CaseNestData nest_d2;
    nest_d2.tags.clear();
    live_check("loop.parent metadata section",
                         "{{#tags}}{{#elems}}{{#loop.parent.is_first}}P{{else}}E{{/loop.parent.is_first}}{{name}}{{/elems}}{{/tags}}",
                         nest_d, nest_d2,
      [](auto const& data) { return generated::case_lp_section_first(data); });
    live_check("loop.parent metadata inverted section",
                         "{{#tags}}{{#elems}}{{^loop.parent.is_first}}N{{/loop.parent.is_first}}{{name}}{{/elems}}{{/tags}}",
                         nest_d, nest_d2,
      [](auto const& data) { return generated::case_lp_inverted_first(data); });
  }
  {
    CaseForwardData fwd_d;
    CaseForwardData fwd_d2;
    fwd_d2.items.clear();
    live_check("forward_list reverse take_last",
                         "{{#items | reverse | take_last(2)}}{{name}}{{/items}}",
                         fwd_d, fwd_d2,
      [](auto const& data) { return generated::case_fl_rev_take_last(data); });
    live_check("forward_list size",
                         "{{items.size}}",
                         fwd_d, fwd_d2,
      [](auto const& data) { return generated::case_fl_size(data); });
    live_check("forward_list size in loop",
                         "{{#items}}[{{items.size}}]{{/items}}",
                         fwd_d, fwd_d2,
      [](auto const& data) { return generated::case_fl_size_in_loop(data); });
  }
  live_check("stride(0,0) section",
                       "{{#items | stride(0,0)}}{{name}}{{/items}}",
                       d, d2,
    [](auto const& data) { return generated::case_stride_zero(data); });
  live_check("join continue last",
                       "{{#items | join(\",\")}}{{#if loop.is_last}}{{#continue}}{{/if}}{{name}}{{/items}}Z",
                       d, d2,
    [](auto const& data) { return generated::case_join_continue_last(data); });
  live_generated_check("loop.index1 section explicit value", "AA", d,
    [](auto const& data) { return generated::case_at_section_index1(data); });
  {
    /** フィルタは左から右に合成される（stride(1,1) で [1,3,5] → skip(1) で [3,5]）。
     *  VM/AOT が同時に誤る（旧実装の rel 基準 stride）のを明示期待値で検出する。 */
    CaseStrideData stride_d;
    live_expect_check("stride|skip pipeline explicit value", "{{#items | stride(1,1) | skip(1)}}{{this}}{{/items}}",
                      "35", stride_d,
      [](CaseStrideData const& data) { return generated::case_stride_skip_pipeline(data); });
    live_expect_check("reverse|stride|skip pipeline explicit value", "{{#items | reverse | stride(1,1) | skip(1)}}{{this}}{{/items}}",
                      "42", stride_d,
      [](CaseStrideData const& data) { return generated::case_stride_skip_rev_pipeline(data); });
    /** join("") 空区切り: 区切りなしだが join パス（VM と同一規則）で連結する */
    live_expect_check("join empty separator explicit value", "{{#items | join(\"\")}}{{name}}{{/items}}",
                      "ab", d,
      [](auto const& data) { return generated::case_join_empty_sep(data); });
    /** 未知 loop.*（loop.foo）は実在フィールド走査で解決する（要素内 loop.foo = "REAL"） */
    live_expect_check("if loop.foo real field explicit value", "{{#items}}{{#if loop.foo}}[{{name}}]{{else}}N{{/if}}{{/items}}",
                      "[a][b]", loop_d,
      [](CaseLoopData const& data) { return generated::case_if_loop_foo_real_field(data); });
    /** loop.index == loop.index は恒真（両辺ともループメタ数値化） */
    live_expect_check("cmp loop.index == loop.index explicit value", "{{#items}}{{#if loop.index == loop.index}}Y{{else}}N{{/if}}{{/items}}",
                      "YYYYYY", stride_d,
      [](CaseStrideData const& data) { return generated::case_cmp_loop_index_self(data); });
    /** 非ルート変数 RHS（要素 score == root target）は実行時解決 */
    CaseScoreData score_d;
    live_expect_check("cmp score == target (variable rhs) explicit value", "{{#items}}{{#if score == target}}Y{{else}}N{{/if}}{{/items}}",
                      "NYN", score_d,
      [](CaseScoreData const& data) { return generated::case_cmp_score_target_var_rhs(data); });
    /** loop.parent.index == 0 は親ループの index メタ値と比較 */
    CaseNestedTagsData nested_tags_d;
    live_expect_check("cmp loop.parent.index == 0 explicit value", "{{#items}}{{#tags}}{{#if loop.parent.index == 0}}P{{else}}N{{/if}}{{/tags}}{{/items}}",
                      "PPNN", nested_tags_d,
      [](CaseNestedTagsData const& data) { return generated::case_cmp_parent_index_eq_zero(data); });
  }
  {
    /** move-only 要素（list）の通常/join/reverse/take/stride セクション（VM・AOT・明示期待値）。
     *  join は全反復可能コンテナ（list を含む）で区切りを出力する（VM と同一規則）。 */
    struct mo_check_t {
      const char* name;
      const char* tmpl;
      const char* expect;
      std::expected<std::string, injamm::error_ctx> (*gen)(CaseMoveListData const&);
    };
    CaseMoveListData md;
    md.items.push_back(CaseMoveItem{"m1", nullptr});
    md.items.push_back(CaseMoveItem{"m2", nullptr});
    md.items.push_back(CaseMoveItem{"m3", nullptr});
    auto const checks = std::vector<mo_check_t>{
      {"move-only plain  ", "{{#items}}{{name}}{{/items}}", "m1m2m3",
       [](CaseMoveListData const& d) { return generated::case_mo_plain(d); }},
      {"move-only join   ", "{{#items | join(\",\")}}{{name}}{{/items}}", "m1,m2,m3",
       [](CaseMoveListData const& d) { return generated::case_mo_join(d); }},
      {"move-only reverse", "{{#items | reverse}}{{name}}{{/items}}", "m3m2m1",
       [](CaseMoveListData const& d) { return generated::case_mo_reverse(d); }},
      {"move-only take   ", "{{#items | take(1)}}{{name}}{{/items}}", "m1",
       [](CaseMoveListData const& d) { return generated::case_mo_take(d); }},
      {"move-only stride ", "{{#items | stride(1,1)}}{{name}}{{/items}}", "m1m3",
       [](CaseMoveListData const& d) { return generated::case_mo_stride(d); }},
    };
    for (auto const& c : checks) {
      ++live_test_count;
      auto vm_r = injamm::engine<CaseMoveListData>{std::string(c.tmpl)}.render(md);
      auto cg_r = c.gen(md);
      if (vm_r && cg_r && *vm_r == c.expect && *cg_r == c.expect) {
        std::cout << "PASS [" << c.name << " VM/AOT/explicit]\n";
        ++live_pass_count;
      } else {
        std::cerr << "FAIL [" << c.name << "] vm=" << (vm_r ? *vm_r : "ERR")
                  << " cg=" << (cg_r ? *cg_r : "ERR") << " expect=" << c.expect << "\n";
      }
    }
  }
  {
    /** VM と codegen の両方で既知 loop メタデータへフィルタを適用できる */
    ++live_test_count;
    injamm::engine<CaseData> eng{"{{#items}}{{loop.index | add(1)}}{{/items}}"};
    auto vm_r = eng.render(d);
    auto cg_r = generated::case_filter_loop_meta_absent(d);
    if (vm_r && cg_r && *vm_r == "12" && *vm_r == *cg_r) {
      std::cout << "PASS [filter on known loop metadata]\n";
      ++live_pass_count;
    } else {
      std::cerr << "FAIL [filter on known loop metadata] vm=" << (vm_r ? *vm_r : "ERR")
                << " cg=" << (cg_r ? *cg_r : "ERR") << "\n";
    }
  }
  {
    /** VM と codegen の両方で loop.parent.size へフィルタを適用できる */
    ++live_test_count;
    injamm::engine<CaseData> eng{"{{#items}}{{#tags}}{{loop.parent.size | add(1)}}{{/tags}}{{/items}}"};
    auto vm_r = eng.render(d);
    auto cg_r = generated::case_filter_parent_meta_absent(d);
    if (vm_r && cg_r && *vm_r == "333333" && *vm_r == *cg_r) {
      std::cout << "PASS [filter on loop.parent.size]\n";
      ++live_pass_count;
    } else {
      std::cerr << "FAIL [filter on loop.parent.size] vm=" << (vm_r ? *vm_r : "ERR")
                << " cg=" << (cg_r ? *cg_r : "ERR") << "\n";
    }
  }
  {
    /** NTTP (render<>) の回帰: ct コンパイラの .size / loop.parent.size 分類 */
    ++live_test_count;
    auto vm1 = injamm::engine<CaseData>{"{{name.size}}"}.render(d);
    auto nt1 = injamm::render<"{{name.size}}">(d);
    auto vm2 = injamm::engine<CaseData>{"{{loop.parent.size}}"}.render(d);
    auto nt2 = injamm::render<"{{loop.parent.size}}">(d);
    if (vm1 && nt1 && *vm1 == *nt1 && vm2 && nt2 && *vm2 == *nt2) {
      std::cout << "PASS [NTTP size and loop.parent.size classification]\n";
      ++live_pass_count;
    } else {
      std::cerr << "FAIL [NTTP size and loop.parent.size classification]\n";
    }
  }
  {
    /** VM も codegen も未解決 loop.* へのフィルタ適用は unknown_key エラー。
     *  ループ本体（void ラムダ）内では既存の partial と同じ規約でエラーを報告できないため、
     *  トップレベルのケースでエラー一致を検証する。 */
    ++live_test_count;
    injamm::engine<CaseData> eng{"{{loop.foo | upper}}"};
    auto vm_r = eng.render(d);
    auto cg_r = generated::case_loop_filt_absent(d);
    if (!vm_r && !cg_r) {
      std::cout << "PASS [filter on unknown loop.foo errors]\n";
      ++live_pass_count;
    } else {
      std::cerr << "FAIL [filter on unknown loop.foo errors] vm_err=" << static_cast<bool>(vm_r)
                << " cg_err=" << static_cast<bool>(cg_r) << "\n";
    }
  }
  live_check("compare string and integer variable", "{{#if numeric == age}}Y{{else}}N{{/if}}", d, d2,
    [](auto const& data) { return generated::case_cmp_string_int(data); });
  live_check("compare invalid numeric string", "{{#if invalid_numeric == age}}Y{{else}}N{{/if}}", d, d2,
    [](auto const& data) { return generated::case_cmp_invalid_string(data); });
  live_check("compare partial numeric string", "{{#if invalid_numeric == age}}Y{{else}}N{{/if}}", d2, d_partial_numeric,
    [](auto const& data) { return generated::case_cmp_invalid_string(data); });
  live_check("compare string and floating variable", "{{#if numeric == ratio}}Y{{else}}N{{/if}}", d, d_numeric_zero,
    [](auto const& data) { return generated::case_cmp_string_float(data); });
  live_check("compare integer and string variable", "{{#if qty == alias}}Y{{else}}N{{/if}}", d, d2,
    [](auto const& data) { return generated::case_cmp_int_string(data); });
  live_check("compare integer and numeric string variable", "{{#if qty == numeric}}Y{{else}}N{{/if}}", d, d2,
    [](auto const& data) { return generated::case_cmp_int_numeric_string(data); });
  live_expect_check("join comma separator", "{{#tags | join(\",\")}}{{this}}{{/tags}}", "t1,t2,t3", d,
    [](auto const& data) { return generated::case_join_comma_sep(data); });
  live_expect_check("join continue after output",
                    "{{#tags | join(\", \")}}<{{this}}>{{#if loop.index == 1}}{{#continue}}{{/if}}{{/tags}}",
                    "<t1>, <t3>", d,
    [](auto const& data) { return generated::case_join_continue_after_output(data); });
  live_expect_check("filtered .size", "{{tags.size | add(10)}}", "13", d,
    [](auto const& data) { return generated::case_size_filtered(data); });
  live_expect_check("dotted .size in loop", "{{#items}}{{profile.name.size}}{{/items}}", "44", d,
    [](auto const& data) { return generated::case_size_dotted_in_loop(data); });
  live_check("compare floating variables", "{{#if ratio >= ceiling}}Y{{else}}N{{/if}}", d, d2,
    [](auto const& data) { return generated::case_cmp_float_vars(data); });
  live_expect_check("float emit primitives", "{{ratio}}|{{ceiling}}", "1.5|2.5", d,
    [](auto const& data) { return generated::case_float_emit(data); });
  {
    auto check_float_emit = [&](std::string_view label, double ratio, double ceiling) {
      ++live_test_count;
      CaseData f = d;
      f.ratio = ratio;
      f.ceiling = ceiling;
      injamm::engine<CaseData> eng{"{{ratio}}|{{ceiling}}"};
      auto vm = eng.render(f);
      auto nttp = injamm::render<"{{ratio}}|{{ceiling}}">(f);
      auto cg = generated::case_float_emit(f);
      if (vm && nttp && cg && *vm == *nttp && *vm == *cg) {
        std::cout << "PASS [" << label << "]\n";
        ++live_pass_count;
      } else {
        std::cerr << "FAIL [" << label << "] vm=" << (vm ? *vm : "ERR")
                  << " nttp=" << (nttp ? *nttp : "ERR")
                  << " cg=" << (cg ? *cg : "ERR") << "\n";
      }
    };
    check_float_emit("float emit non-finite zmij parity",
                     std::numeric_limits<double>::quiet_NaN(),
                     -std::numeric_limits<double>::infinity());
    check_float_emit("float emit -0 and denormal parity", -0.0, 5e-324);
    check_float_emit("float emit huge and tiny parity", 1e308, 1e-308);
  }
  live_check("compare optional rhs", "{{#if qty == opt_limit}}Y{{else}}N{{/if}}", d, d2,
    [](auto const& data) { return generated::case_cmp_optional_rhs(data); });
  live_check("compare optional lhs", "{{#if opt_limit == qty}}Y{{else}}N{{/if}}", d, d2,
    [](auto const& data) { return generated::case_cmp_optional_lhs(data); });
  live_check("compare enum literal", "{{#if level == 1}}Y{{else}}N{{/if}}", d, d2,
    [](auto const& data) { return generated::case_cmp_enum_literal(data); });
  live_check("compare enum variable", "{{#if level == other_level}}Y{{else}}N{{/if}}", d, d2,
    [](auto const& data) { return generated::case_cmp_enum_var(data); });
  live_check("nested two-stage take", "{{#tags}}{{#items | take(1)}}{{name}}{{/items}}{{/tags}}", d, d2,
    [](auto const& data) { return generated::case_two_stage_nested_take(data); });
  live_check("nested two-stage index", "{{#tags}}{{#items}}{{loop.index}}{{name}}{{/items}}{{/tags}}", d, d2,
    [](auto const& data) { return generated::case_two_stage_nested_index(data); });
  live_check("if root active in loop", "{{#items}}{{#if active}}T{{else}}F{{/if}}{{/items}}", d, d_root_false,
    [](auto const& data) { return generated::case_if_loop_active(data); });
  live_check("if root not active in loop", "{{#items}}{{#if !active}}F{{else}}T{{/if}}{{/items}}", d, d_root_false,
    [](auto const& data) { return generated::case_if_loop_not_active(data); });
  live_check("if root and in loop", "{{#items}}{{#if active && age}}A{{else}}B{{/if}}{{/items}}", d, d_root_false,
    [](auto const& data) { return generated::case_if_loop_and(data); });
  live_check("if root or in loop", "{{#items}}{{#if active || age}}A{{else}}B{{/if}}{{/items}}", d, d_root_false,
    [](auto const& data) { return generated::case_if_loop_or(data); });
  live_check("if root filtered in loop", "{{#items}}{{#if age | gt(18)}}A{{else}}B{{/if}}{{/items}}", d, d_root_false,
    [](auto const& data) { return generated::case_if_loop_filtered(data); });
  live_check("bool section loop metadata at top level",
             "{{#active}}{{#if loop.index == 0}}F{{else}}N{{/if}}{{/active}}", d, d2,
    [](auto const& data) { return generated::case_cmp_bool_section_loop(data); });
  live_check("optional section loop metadata at top level",
             "{{#opt}}{{#if loop.index == 0}}F{{else}}N{{/if}}{{/opt}}", d, d2,
    [](auto const& data) { return generated::case_cmp_optional_section_loop(data); });
  live_check("number section loop metadata at top level",
             "{{#age}}{{#if loop.index == 0}}F{{else}}N{{/if}}{{/age}}", d, d2,
    [](auto const& data) { return generated::case_cmp_number_section_loop(data); });
  live_check("bool section inherits loop metadata",
             "{{#items}}{{#active}}{{#if loop.index == 0}}F{{else}}N{{/if}}{{/active}}{{/items}}",
             d, d_root_false,
    [](auto const& data) { return generated::case_cmp_inherited_bool_loop(data); });
  live_check("optional section inherits loop metadata",
             "{{#items}}{{#opt_limit}}{{#if loop.index == 0}}F{{else}}N{{/if}}{{/opt_limit}}{{/items}}",
             d, d_root_false,
    [](auto const& data) { return generated::case_cmp_inherited_optional_loop(data); });
  live_check("size loop root fallback",
             "{{#items}}{{tags.size}}{{/items}}",
             d, d2,
    [](auto const& data) { return generated::case_size_loop_root_fallback(data); });
  live_check("size loop current item",
             "{{#items}}{{name.size}}{{/items}}",
             d, d2,
    [](auto const& data) { return generated::case_size_loop_current_item(data); });
  live_check("size root items from tags",
             "{{#tags}}{{items.size}}{{/tags}}",
             d, d2,
    [](auto const& data) { return generated::case_size_root_items_from_tags(data); });
  live_check("size loop vs root",
             "{{#items}}{{name.size}}|{{root.name.size}}{{/items}}",
             d, d2,
    [](auto const& data) { return generated::case_size_loop_vs_root(data); });
  live_check("size scalar age",
             "{{age.size}}",
             d, d2,
    [](auto const& data) { return generated::case_size_scalar_age(data); });
  live_check("size enum level",
             "{{level.size}}",
             d, d2,
    [](auto const& data) { return generated::case_size_enum_level(data); });
  live_check("size optional opt",
             "{{opt.size}}",
             d, d2,
    [](auto const& data) { return generated::case_size_optional_opt(data); });
  live_check("size reflectable profile",
             "{{profile.size}}",
             d, d2,
    [](auto const& data) { return generated::case_size_reflectable_profile(data); });
  live_check("size scalar name",
             "{{name.size}}",
             d, d2,
    [](auto const& data) { return generated::case_size_scalar_name(data); });
  live_check("size container items",
             "{{items.size}}",
             d, d2,
    [](auto const& data) { return generated::case_size_container_items(data); });
  live_expect_check("size cstring pointer",
                    "{{text_ptr.size}}",
                    "3",
                    ptr_data,
    [](auto const& data) { return generated::case_size_cstring_text_ptr(data); });
  live_expect_check("size null cstring pointer",
                    "{{text_ptr.size}}",
                    "0",
                    null_ptr_data,
    [](auto const& data) { return generated::case_size_cstring_text_ptr(data); });

  // --- partial スコープ: ループ内のグローバル partial は value→root の二段解決 ---
  live_test_count += run_partial_loop_checks(d, d2);
  live_test_count += run_partial_root_checks(d, d2);
  live_test_count += run_partial_toplevel_checks(d, d2);
  live_test_count += run_partial_scope_ref_checks(d, d_partial_falsy);
  live_test_count += run_partial_loop_parent_checks(d, d2);
  live_test_count += run_partial_sec_else_checks(d, d2);
  live_test_count += run_partial_error_key_checks(d, d2);
  live_test_count += run_partial_local_dup_checks(d, d2);
  live_check(
    "nested partial comparison loop context",
    "{{#partialdef inner}}{{#if this == \"t1\"}}T{{else}}N{{/if}}:"
    "{{#if loop.index == 0}}F{{else}}L{{/if}}:"
    "{{#if loop.index1 == 1}}O{{else}}I{{/if}}:"
    "{{#if loop.size == 3}}S{{else}}X{{/if}}{{/partialdef}}"
    "{{#partialdef outer}}{{>inner}}{{/partialdef}}"
    "{{#tags}}[{{>outer}}]{{/tags}}|{{#items}}[{{>outer}}]{{/items}}",
    d, d2,
    [](auto const& data) { return case_partial_compare_loop::case_partial_compare_loop(data); });
  ++live_test_count;
  std::string public_partial_out;
  auto const public_partial_result =
    case_partial_compare_loop::render_partial<"outer">(d, public_partial_out);
  if (public_partial_result && public_partial_out == "N:L:I:X") {
    std::cout << "PASS [public partial comparison loop context]\n";
    ++live_pass_count;
  } else {
    std::cerr << "FAIL [public partial comparison loop context]\n";
  }
  live_test_count += run_namespace_composition_checks(d);
  live_test_count += run_binding_regression_checks();

  std::cout << "\n=== 結果: " << live_pass_count << "/" << live_test_count << " passed ===\n";
  return (live_pass_count == live_test_count) ? 0 : 1;
}
