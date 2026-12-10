/**
 * @file test_codegen_live_bindings.cpp
 * @brief ローカルパス vs ループ束縛の競合および filter/section/inverted ループ束縛の 3 バックエンド整合テスト（別 TU）
 */

#include "codegen_live_check.hpp"

#include "case_bind_conflict_var.hpp"
#include "case_bind_conflict_filter.hpp"
#include "case_bind_conflict_section.hpp"
#include "case_bind_conflict_inverted.hpp"
#include "case_bind_conflict_fallback.hpp"
#include "case_bind_loop_filter.hpp"
#include "case_bind_loop_section.hpp"
#include "case_bind_loop_inverted.hpp"
#include "case_bind_loop_nested.hpp"
#include "case_cmp_rhs_this_vs_items.hpp"
#include "case_cmp_rhs_this_ne_items.hpp"
#include "case_cmp_rhs_loop_bind_subkey.hpp"
#include "case_loop_unknown_cmp_lhs.hpp"
#include "case_loop_unknown_cmp_rhs.hpp"
#include "case_loop_index_size_err.hpp"
#include "case_loop_parent_index_size_err.hpp"
#include "case_root_explicit_loop_meta.hpp"
#include "case_enum_float_cmp.hpp"
#include "case_cmp_rhs_this_enum.hpp"
#include "case_cmp_rhs_loop_index_only.hpp"
#include "case_cmp_lhs_loop_is_first.hpp"
#include "case_enum_this_float.hpp"
#include "case_enum_signed_u64_cmp.hpp"
#include "case_glz_alias_fields.hpp"
#include "case_enum_emit_output.hpp"
#include "case_raw_this_tags.hpp"
#include "case_raw_this_vals.hpp"
#include "case_opt_enum_filter.hpp"
#include "case_u64_enum_name_cmp.hpp"

struct CaseCmpRhsVecData {
  std::vector<std::string> items{"a", "b", "c"};
};

struct CaseLoopCmpInfo {
  std::string foo = "REAL";
  int         n   = 2;
};

struct CaseLoopCmpItem {
  std::string     name;
  CaseLoopCmpInfo loop{"REAL", 2};
};

struct CaseLoopCmpData {
  std::vector<CaseLoopCmpItem> items{{"REAL"}, {"OTHER"}};
  CaseLoopCmpInfo              loop{"REAL", 2};
};

struct CaseRootExplicitLoopParent {
  int index = 77;
};

struct CaseRootExplicitLoop {
  int                        index = 42;
  CaseRootExplicitLoopParent parent{};
};

struct CaseRootExplicitItem {
  int tag = 0;
};

struct CaseRootExplicitGroup {
  std::vector<CaseRootExplicitItem> items;
};

struct CaseRootExplicitData {
  CaseRootExplicitLoop               loop{};
  std::vector<CaseRootExplicitGroup> groups{
      CaseRootExplicitGroup{{CaseRootExplicitItem{42}, CaseRootExplicitItem{0}}},
  };
};

struct CaseEnumFloatData {
  CaseLevel level         = ready;
  CaseLevel unknown_level = static_cast<CaseLevel>(42);
  double    ratio_one     = 1.0;
  double    ratio_half    = 1.5;
};

enum class CaseSignedNegEnum : int { neg = -1, zero = 0, one = 1 };
enum class CaseU64Enum : unsigned long long { zero = 0, near_max = ~0ull - 1, max = ~0ull };

#ifndef INJAMM_NO_ENUM_REGISTRY
namespace enchantum {
template <>
struct enum_traits<CaseU64Enum> {
  static constexpr unsigned long long min = ~0ull - 1;
  static constexpr unsigned long long max = ~0ull;
};
} // namespace enchantum
#endif

struct CaseCmpRhsLoopData {
  CaseLevel           level  = ready;
  int                 target = 1;
  std::vector<int>    vals{1, 2, 0};
  std::vector<double> dvals{1.0, 1.1, 1.5};
};

struct CaseEnumSignedU64Data {
  CaseSignedNegEnum  neg_enum = CaseSignedNegEnum::neg;
  unsigned long long umax     = ~0ull;
  CaseU64Enum        u64_enum = CaseU64Enum::max;
  CaseU64Enum        u64_zero = CaseU64Enum::zero;
  std::string        max_name = "max";
  long long          neg_i    = -1LL;
};

struct CaseRawThisTagsData {
  std::vector<std::string> tags{"<b>", "a&b"};
};

struct CaseOptEnumFilterData {
  std::optional<CaseLevel> opt_level = ready;
  std::optional<CaseLevel> opt_empty = std::nullopt;
  std::optional<int>       opt_num   = 7;
};

struct CaseGlzAliasSub {
  std::string raw_display = "INNER_DISP";
};

struct CaseGlzAliasItem {
  std::string raw_item_alias;
};

/** @brief glz::meta で全メンバ名を別名オーバーライドした構造体（C++ メンバ名 alias/nested/items は存在しない） */
struct CaseGlzAliasData {
  std::string                   internal_alias = "ROOT_ALIAS";
  CaseGlzAliasSub               internal_nested{};
  std::vector<CaseGlzAliasItem> internal_items{{"i1"}, {"i2"}};
};

template <>
struct glz::meta<CaseBindConflictSub> {
  static constexpr auto value = glz::object("name", &CaseBindConflictSub::name,
                                            "children", &CaseBindConflictSub::children);
};

template <>
struct glz::meta<CaseBindConflictItem> {
  static constexpr auto value = glz::object("name", &CaseBindConflictItem::name,
                                            "label", &CaseBindConflictItem::label,
                                            "children", &CaseBindConflictItem::children,
                                            "items", &CaseBindConflictItem::items);
};

template <>
struct glz::meta<CaseBindConflictData> {
  static constexpr auto value = glz::object("items", &CaseBindConflictData::items);
};

template <>
struct glz::meta<CaseBindLoopItem> {
  static constexpr auto value = glz::object("name", &CaseBindLoopItem::name,
                                            "children", &CaseBindLoopItem::children,
                                            "active", &CaseBindLoopItem::active);
};

template <>
struct glz::meta<CaseBindLoopGroup> {
  static constexpr auto value = glz::object("title", &CaseBindLoopGroup::title,
                                            "tags", &CaseBindLoopGroup::tags,
                                            "items", &CaseBindLoopGroup::items);
};

template <>
struct glz::meta<CaseBindLoopData> {
  static constexpr auto value = glz::object("items", &CaseBindLoopData::items,
                                            "groups", &CaseBindLoopData::groups);
};

template <>
struct glz::meta<CaseCmpRhsVecData> {
  static constexpr auto value = glz::object("items", &CaseCmpRhsVecData::items);
};

template <>
struct glz::meta<CaseLoopCmpInfo> {
  static constexpr auto value = glz::object("foo", &CaseLoopCmpInfo::foo, "n", &CaseLoopCmpInfo::n);
};

template <>
struct glz::meta<CaseLoopCmpItem> {
  static constexpr auto value = glz::object("name", &CaseLoopCmpItem::name, "loop", &CaseLoopCmpItem::loop);
};

template <>
struct glz::meta<CaseLoopCmpData> {
  static constexpr auto value = glz::object("items", &CaseLoopCmpData::items, "loop", &CaseLoopCmpData::loop);
};

template <>
struct glz::meta<CaseRootExplicitLoopParent> {
  static constexpr auto value = glz::object("index", &CaseRootExplicitLoopParent::index);
};

template <>
struct glz::meta<CaseRootExplicitLoop> {
  static constexpr auto value = glz::object("index", &CaseRootExplicitLoop::index,
                                            "parent", &CaseRootExplicitLoop::parent);
};

template <>
struct glz::meta<CaseRootExplicitItem> {
  static constexpr auto value = glz::object("tag", &CaseRootExplicitItem::tag);
};

template <>
struct glz::meta<CaseRootExplicitGroup> {
  static constexpr auto value = glz::object("items", &CaseRootExplicitGroup::items);
};

template <>
struct glz::meta<CaseRootExplicitData> {
  static constexpr auto value = glz::object("loop", &CaseRootExplicitData::loop,
                                            "groups", &CaseRootExplicitData::groups);
};

template <>
struct glz::meta<CaseEnumFloatData> {
  static constexpr auto value = glz::object("level", &CaseEnumFloatData::level,
                                            "unknown_level", &CaseEnumFloatData::unknown_level,
                                            "ratio_one", &CaseEnumFloatData::ratio_one,
                                            "ratio_half", &CaseEnumFloatData::ratio_half);
};

template <>
struct glz::meta<CaseCmpRhsLoopData> {
  static constexpr auto value = glz::object("level", &CaseCmpRhsLoopData::level,
                                            "target", &CaseCmpRhsLoopData::target,
                                            "vals", &CaseCmpRhsLoopData::vals,
                                            "dvals", &CaseCmpRhsLoopData::dvals);
};

template <>
struct glz::meta<CaseEnumSignedU64Data> {
  static constexpr auto value = glz::object("neg_enum", &CaseEnumSignedU64Data::neg_enum,
                                            "umax", &CaseEnumSignedU64Data::umax,
                                            "u64_enum", &CaseEnumSignedU64Data::u64_enum,
                                            "u64_zero", &CaseEnumSignedU64Data::u64_zero,
                                            "max_name", &CaseEnumSignedU64Data::max_name,
                                            "neg_i", &CaseEnumSignedU64Data::neg_i);
};

template <>
struct glz::meta<CaseRawThisTagsData> {
  static constexpr auto value = glz::object("tags", &CaseRawThisTagsData::tags);
};

template <>
struct glz::meta<CaseOptEnumFilterData> {
  static constexpr auto value = glz::object("opt_level", &CaseOptEnumFilterData::opt_level,
                                            "opt_empty", &CaseOptEnumFilterData::opt_empty,
                                            "opt_num", &CaseOptEnumFilterData::opt_num);
};

template <>
struct glz::meta<CaseGlzAliasSub> {
  static constexpr auto value = glz::object("display", &CaseGlzAliasSub::raw_display);
};

template <>
struct glz::meta<CaseGlzAliasItem> {
  static constexpr auto value = glz::object("alias", &CaseGlzAliasItem::raw_item_alias);
};

template <>
struct glz::meta<CaseGlzAliasData> {
  static constexpr auto value = glz::object("alias", &CaseGlzAliasData::internal_alias,
                                            "nested", &CaseGlzAliasData::internal_nested,
                                            "items", &CaseGlzAliasData::internal_items);
};

namespace {

template <injamm::fixed_string Tmpl, class Data, class GenFn>
void live_check_3backends(std::string_view label, std::string_view expected, Data const& data, GenFn&& gen_fn) {
  ++live_test_count;
  auto vm_res   = injamm::engine<Data>(std::string_view{Tmpl.data, Tmpl.size()}).render(data);
  auto nttp_res = injamm::render<Tmpl>(data);
  auto aot_res  = gen_fn(data);
  if (!vm_res || !nttp_res || !aot_res) {
    std::cerr << "FAIL [" << label << "] render error: vm=" << vm_res.has_value()
              << " nttp=" << nttp_res.has_value() << " aot=" << aot_res.has_value() << "\n";
    return;
  }
  if (*vm_res == expected && *nttp_res == expected && *aot_res == expected) {
    std::cout << "PASS [" << label << "]\n";
    ++live_pass_count;
  } else {
    std::cerr << "FAIL [" << label << "] expected=[" << expected
              << "] vm=[" << *vm_res << "] nttp=[" << *nttp_res << "] aot=[" << *aot_res << "]\n";
  }
}

template <injamm::fixed_string Tmpl, class Data, class GenFn>
void live_check_error_3backends(std::string_view label, injamm::error_code expected_ec, Data const& data, GenFn&& gen_fn) {
  ++live_test_count;
  auto vm_res   = injamm::engine<Data>(std::string_view{Tmpl.data, Tmpl.size()}).render(data);
  auto nttp_res = injamm::render<Tmpl>(data);
  auto aot_res  = gen_fn(data);
  bool const ok = !vm_res && vm_res.error().ec == expected_ec &&
                  !nttp_res && nttp_res.error().ec == expected_ec &&
                  !aot_res && aot_res.error().ec == expected_ec;
  if (ok) {
    std::cout << "PASS [" << label << "]\n";
    ++live_pass_count;
  } else {
    std::cerr << "FAIL [" << label << "] expected error=" << static_cast<int>(expected_ec)
              << " vm_ok=" << vm_res.has_value()
              << " nttp_ok=" << nttp_res.has_value()
              << " aot_ok=" << aot_res.has_value() << "\n";
  }
}

}  // namespace

int run_binding_regression_checks() {
  CaseBindConflictData conflict_d;
  CaseBindLoopData     bind_d;

  // 1. ローカルパス vs ループ束縛の競合（現在要素の items.* が 3 バックエンドで優先される）
  live_check_3backends<"{{#items}}[{{items.name}}]{{/items}}">(
      "bind conflict var local precedence", "[local1][local2]", conflict_d,
      [](auto const& data) { return generated::case_bind_conflict_var(data); });
  live_check_3backends<"{{#items}}[{{items.name | upper}}]{{/items}}">(
      "bind conflict filter local precedence", "[LOCAL1][LOCAL2]", conflict_d,
      [](auto const& data) { return generated::case_bind_conflict_filter(data); });
  live_check_3backends<"{{#items}}({{#items.children}}[{{this}}]{{else}}E{{/items.children}}){{/items}}">(
      "bind conflict section local precedence", "([l1][l2])(E)", conflict_d,
      [](auto const& data) { return generated::case_bind_conflict_section(data); });
  live_check_3backends<"{{#items}}({{^items.children}}E{{else}}N{{/items.children}}){{/items}}">(
      "bind conflict inverted local precedence", "(N)(E)", conflict_d,
      [](auto const& data) { return generated::case_bind_conflict_inverted(data); });
  live_check_3backends<"{{#items}}[{{items.label}}|{{items.label | upper}}]{{/items}}">(
      "bind conflict fallback to loop binding when local subkey absent", "[lbl1|LBL1][lbl2|LBL2]", conflict_d,
      [](auto const& data) { return generated::case_bind_conflict_fallback(data); });

  // 2. filter・section・inverse section のループ束縛（3 バックエンド完全一致）
  live_check_3backends<"{{#items}}[{{items.name | upper}}]{{/items}}">(
      "loop binding in filter", "[ALPHA][BETA]", bind_d,
      [](auto const& data) { return generated::case_bind_loop_filter(data); });
  live_check_3backends<"{{#items}}({{#items.children}}[{{this}}]{{else}}NONE{{/items.children}}){{/items}}">(
      "loop binding in section", "([c1][c2])(NONE)", bind_d,
      [](auto const& data) { return generated::case_bind_loop_section(data); });
  live_check_3backends<"{{#items}}({{^items.children}}EMPTY{{else}}HAS{{/items.children}}/{{^items.active}}OFF{{else}}ON{{/items.active}}){{/items}}">(
      "loop binding in inverse section", "(HAS/ON)(EMPTY/OFF)", bind_d,
      [](auto const& data) { return generated::case_bind_loop_inverted(data); });
  live_check_3backends<"{{#groups}}{{#items}}{{groups.title | upper}}:{{#groups.tags}}[{{this}}]{{else}}-{{/groups.tags}}:{{^groups.tags}}NO{{else}}YES{{/groups.tags}}|{{/items}}{{/groups}}">(
      "outer loop binding in filter, section, and inverse section", "GRP1:[t1][t2]:YES|GRP2:-:NO|", bind_d,
      [](auto const& data) { return generated::case_bind_loop_nested(data); });

  // 3. 比較 RHS の束縛優先順位（value → root → loop binding の 3 バックエンド一致）
  CaseCmpRhsVecData cmp_vec_d;
  live_check_3backends<"{{#items}}{{#if this == items}}Y{{else}}N{{/if}}{{/items}}">(
      "compare rhs this == items resolves root vector (NNN)", "NNN", cmp_vec_d,
      [](auto const& data) { return generated::case_cmp_rhs_this_vs_items(data); });
  live_check_3backends<"{{#items}}{{#if this != items}}Y{{else}}N{{/if}}{{/items}}">(
      "compare rhs this != items resolves root vector (NNN)", "NNN", cmp_vec_d,
      [](auto const& data) { return generated::case_cmp_rhs_this_ne_items(data); });
  live_check_3backends<"{{#items}}{{#if name == items.name}}Y{{else}}N{{/if}}{{/items}}">(
      "compare rhs falls back to loop binding subkey when root lacks items.name", "YY", bind_d,
      [](auto const& data) { return generated::case_cmp_rhs_loop_bind_subkey(data); });

  // 4. 未知の loop.* 比較と loop.*.size の 3 バックエンド一致
  CaseLoopCmpData loop_rhs_d;
  live_check_3backends<"{{#items}}{{#if loop.foo == \"REAL\"}}Y{{else}}N{{/if}}{{/items}}">(
      "unknown loop.foo compare lhs resolves real field", "YY", loop_rhs_d,
      [](auto const& data) { return generated::case_loop_unknown_cmp_lhs(data); });
  live_check_3backends<"{{#items}}{{#if loop.foo == \"REAL\"}}Y{{else}}N{{/if}}{{/items}}">(
      "unknown loop.foo compare lhs absent yields false", "NN", bind_d,
      [](auto const& data) { return generated::case_loop_unknown_cmp_lhs(data); });
  live_check_3backends<"{{#items}}{{#if name == loop.foo}}Y{{else}}N{{/if}}{{/items}}">(
      "unknown loop.foo compare rhs resolves real field", "YN", loop_rhs_d,
      [](auto const& data) { return generated::case_loop_unknown_cmp_rhs(data); });
  live_check_3backends<"{{#items}}{{#if name == loop.foo}}Y{{else}}N{{/if}}{{/items}}">(
      "unknown loop.foo compare rhs absent yields false", "NN", bind_d,
      [](auto const& data) { return generated::case_loop_unknown_cmp_rhs(data); });
  live_check_error_3backends<"{{#items}}{{loop.index.size}}{{/items}}">(
      "loop.index.size returns unknown_key across all backends", injamm::error_code::unknown_key, bind_d,
      [](auto const& data) { return generated::case_loop_index_size_err(data); });
  live_check_error_3backends<"{{#groups}}{{#items}}{{loop.parent.index.size}}{{/items}}{{/groups}}">(
      "loop.parent.index.size returns unknown_key across all backends", injamm::error_code::unknown_key, bind_d,
      [](auto const& data) { return generated::case_loop_parent_index_size_err(data); });

  // 5. 明示 root.loop.index / root.loop.parent.index はループメタではなく実フィールドを参照
  CaseRootExplicitData root_loop_d;
  live_check_3backends<
      "{{#groups}}{{#items}}[{{root.loop.index}},{{root.loop.parent.index}},{{#if root.loop.index}}T{{else}}F{{/if}},"
      "{{#if root.loop.index == 42}}E{{else}}X{{/if}},{{#if root.loop.parent.index == 77}}P{{else}}Q{{/if}},"
      "{{#if tag == root.loop.index}}M{{else}}N{{/if}},{{root.loop.index | add(1)}}]{{/items}}{{/groups}}">(
      "explicit root.loop.index and root.loop.parent.index resolve real root fields",
      "[42,77,T,E,P,M,43][42,77,T,E,P,N,43]", root_loop_d,
      [](auto const& data) { return generated::case_root_explicit_loop_meta(data); });

  // 6. enum と浮動小数リテラル・浮動小数変数の比較（3 バックエンド一致）
  CaseEnumFloatData enum_flt_d;
  live_check_3backends<
      "{{#if level == 1.0}}A{{else}}a{{/if}}{{#if level == 1.5}}B{{else}}b{{/if}}"
      "{{#if level != 1.5}}C{{else}}c{{/if}}{{#if level < 1.5}}D{{else}}d{{/if}}"
      "{{#if level == ratio_one}}E{{else}}e{{/if}}{{#if level == ratio_half}}F{{else}}f{{/if}}">(
      "enum vs float literal and double variable comparison", "AbCDEf", enum_flt_d,
      [](auto const& data) { return generated::case_enum_float_cmp(data); });

  // 7. 比較 RHS のループコンテキスト取得（level == this / target == loop.index / loop.is_first == 1）
  CaseCmpRhsLoopData rhs_loop_d;
  live_check_3backends<"{{#vals}}{{#if level == this}}Y{{else}}N{{/if}}{{/vals}}">(
      "compare rhs this enables loop context for enum == this", "YNN", rhs_loop_d,
      [](auto const& data) { return generated::case_cmp_rhs_this_enum(data); });
  live_check_3backends<"{{#vals}}{{#if target == loop.index}}Y{{else}}N{{/if}}{{/vals}}">(
      "compare rhs loop.index enables loop context", "NYN", rhs_loop_d,
      [](auto const& data) { return generated::case_cmp_rhs_loop_index_only(data); });
  live_check_3backends<"{{#vals}}{{#if loop.is_first == 1}}F{{else}}O{{/if}}{{/vals}}">(
      "compare lhs loop.is_first enables loop context", "FOO", rhs_loop_d,
      [](auto const& data) { return generated::case_cmp_lhs_loop_is_first(data); });

  // 8. enum × double this（1.1 の丸め防止）および signed enum (-1) × UINT64_MAX 符号混在比較
  live_check_3backends<"{{#dvals}}{{#if level == this}}Y{{else}}N{{/if}}{{/dvals}}">(
      "enum == this with double 1.0, 1.1, 1.5 does not truncate to long long", "YNN", rhs_loop_d,
      [](auto const& data) { return generated::case_enum_this_float(data); });
  CaseEnumSignedU64Data enum_u64_d;
  live_check_3backends<
      "{{#if neg_enum == umax}}A{{else}}a{{/if}}{{#if neg_enum < umax}}B{{else}}b{{/if}}"
      "{{#if neg_enum != umax}}C{{else}}c{{/if}}{{#if umax == neg_enum}}D{{else}}d{{/if}}"
      "{{#if umax > neg_enum}}E{{else}}e{{/if}}{{#if u64_enum == neg_i}}F{{else}}f{{/if}}"
      "{{#if u64_enum > neg_i}}G{{else}}g{{/if}}">(
      "signed enum -1 vs UINT64_MAX and unsigned u64 enum vs -1 across 3 backends", "aBCdEfG", enum_u64_d,
      [](auto const& data) { return generated::case_enum_signed_u64_cmp(data); });

  // 9. Glaze メンバ名オーバーライド（glz::object("alias", &T::internal)）の 3 バックエンド一致
  CaseGlzAliasData alias_d;
  live_check_3backends<
      "{{alias}}|{{nested.display}}|{{#items}}[{{alias}}:{{items.alias}}:{{alias | upper}}]{{/items}}|"
      "{{#if alias == \"ROOT_ALIAS\"}}Y{{else}}N{{/if}}">(
      "glz::meta member name overrides resolved in VM, NTTP, and AOT",
      "ROOT_ALIAS|INNER_DISP|[i1:i1:I1][i2:i2:I2]|Y", alias_d,
      [](auto const& data) { return generated::case_glz_alias_fields(data); });

  // 10. enum 出力（escaped / raw / filter / 未知値）の VM / NTTP / AOT 3 バックエンド一致
#ifdef INJAMM_NO_ENUM_REGISTRY
  constexpr std::string_view expected_enum_emit = "1|1|1|42|42";
#else
  constexpr std::string_view expected_enum_emit = "ready|ready|READY|42|42";
#endif
  live_check_3backends<"{{level}}|{{{level}}}|{{level | upper}}|{{unknown_level}}|{{{unknown_level}}}">(
      "enum escaped, raw, filtered, and unknown output matches across 3 backends", expected_enum_emit, enum_flt_d,
      [](auto const& data) { return generated::case_enum_emit_output(data); });

  // 11. raw {{{this}}} / {{&this}} の 3 バックエンド一致
  CaseRawThisTagsData raw_tags_d;
  live_check_3backends<"{{#tags}}{{this}}|{{{this}}}|{{&this}};{{/tags}}">(
      "raw {{{this}}} and {{&this}} preserve HTML without escaping across 3 backends",
      "&lt;b&gt;|<b>|<b>;a&amp;b|a&b|a&b;", raw_tags_d,
      [](auto const& data) { return generated::case_raw_this_tags(data); });
  live_check_3backends<"{{#vals}}{{this}}|{{{this}}};{{/vals}}">(
      "raw {{{this}}} on arithmetic vector across 3 backends",
      "1|1;2|2;0|0;", rhs_loop_d,
      [](auto const& data) { return generated::case_raw_this_vals(data); });

  // 12. optional enum / optional int のフィルタ（Glaze 有効時を含む 3 バックエンド一致）
  CaseOptEnumFilterData opt_flt_d;
#ifdef INJAMM_NO_ENUM_REGISTRY
  constexpr std::string_view expected_opt_flt = "1|NONE|12";
#else
  constexpr std::string_view expected_opt_flt = "READY|NONE|12";
#endif
  live_check_3backends<"{{opt_level | upper}}|{{opt_empty | default(\"NONE\")}}|{{opt_num | add(5)}}">(
      "optional enum and optional int filters match across 3 backends", expected_opt_flt, opt_flt_d,
      [](auto const& data) { return generated::case_opt_enum_filter(data); });

  // 13. unsigned 64-bit enum 列挙子名（UINT64_MAX = "max"）の narrowing なし比較
#ifndef INJAMM_NO_ENUM_REGISTRY
  live_check_3backends<
      "{{#if u64_enum == \"max\"}}A{{else}}a{{/if}}{{#if u64_enum != \"near_max\"}}B{{else}}b{{/if}}"
      "{{#if u64_enum == max_name}}C{{else}}c{{/if}}{{#if u64_zero < \"max\"}}D{{else}}d{{/if}}">(
      "unsigned 64-bit enum name comparison without narrowing across 3 backends", "ABCD", enum_u64_d,
      [](auto const& data) { return generated::case_u64_enum_name_cmp(data); });
#endif

  return 0;
}
