#include "injamm.hpp"
#include "injamm/bytecode_debug.hpp"
#include "injamm/bytecode_exec.hpp"
#include "injamm/bytecode_io.hpp"
#include "injamm/compare_ops.hpp"
#include "injamm/types.hpp"
#include <array>
#include <bit>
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

TEST_CASE("compare huge numeric string is not infinity", "[injamm][compare][v7]") {
  CmpHugeStrData d{std::string(400, '9')};
  auto r = injamm::engine<CmpHugeStrData>("{{#if s > 0}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "N");  // 数値として解釈不能（inf 飽和）→ 比較は偽
}

TEST_CASE("compare string float precision 1e308 and underflow 1e-400", "[injamm][compare][v7]") {
  {
    CmpFloatPrecisionData d{1e308, "1e308"};
    auto r = injamm::engine<CmpFloatPrecisionData>("{{#if text == price}}Y{{else}}N{{/if}}").render(d);
    REQUIRE(r.has_value());
    CHECK(*r == "Y");
  }
  {
    CmpFloatPrecisionData d{0.0, "1e-400"};
    auto r = injamm::engine<CmpFloatPrecisionData>("{{#if text == price}}Y{{else}}N{{/if}}").render(d);
    REQUIRE(r.has_value());
    CHECK(*r == "N");  // アンダーフローは数値として扱わない
  }
  {
    CmpFloatPrecisionData d{0.1, "0.1"};
    auto r = injamm::engine<CmpFloatPrecisionData>("{{#if text == price}}Y{{else}}N{{/if}}").render(d);
    REQUIRE(r.has_value());
    CHECK(*r == "Y");
  }
}

consteval bool subnormal_consteval_path_ok() {
  double v = 0.0;
  if (!injamm::detail::parse_float_strict("5e-324", v) || std::bit_cast<std::uint64_t>(v) != 0x1ULL) return false;
  if (!injamm::detail::parse_float_strict("-5e-324", v) || std::bit_cast<std::uint64_t>(v) != 0x8000000000000001ULL) return false;
  if (injamm::detail::parse_float_strict("2.4703282292062327e-324", v)) return false;
  if (injamm::detail::parse_float_strict("-2.4703282292062327e-324", v)) return false;
  return injamm::detail::parse_float_strict("2.2250738585072012e-308", v) &&
         std::bit_cast<std::uint64_t>(v) == 0x0010000000000000ULL;
}
static_assert(subnormal_consteval_path_ok());

TEST_CASE("compare subnormal float runtime vs constexpr parity", "[injamm][compare][v7]") {
  constexpr double min_sub  = std::bit_cast<double>(std::uint64_t{0x1});
  constexpr double min_norm = std::bit_cast<double>(std::uint64_t{0x0010000000000000ULL});
  constexpr double max_sub  = std::bit_cast<double>(std::uint64_t{0x000FFFFFFFFFFFFFULL});

  struct parse_case {
    std::string_view text;
    bool             ok;
    std::uint64_t    bits;
  };
  constexpr parse_case cases[] = {
      {"5e-324", true, 0x0000000000000001ULL},
      {"4.9406564584124654e-324", true, 0x0000000000000001ULL},
      {"2.4703282292062327e-324", false, 0},  // 最小非正規化数の半分未満 -> 0 へアンダーフロー
      {"2.4703282292062328e-324", true, 0x0000000000000001ULL},
      // ちょうど min_sub / 2（最近接偶数丸めで 0）
      {"2.47032822920623272088284396434110686182529901307162382212792841250337753635104375932649918180817996"
       "1898982823477228588654633283551779698981993873980053909390631503565951557022639229085839244910518443"
       "5931802849936536152500319370457678249219365623669863658480757001585769269903706311928279558551332927"
       "8343384093519780155312465972635795746227664652728272200563740064854999770965994704540208281662262378"
       "5739345073633900796776193057750674017632467360096895134053553745851666113422376667860416215968046191"
       "4467291840300530057530849048765391711386591646239524912623653881879636239373280423891018672348497668"
       "2350898633885879256283027559956575244555072551893136908362547791869486679949683240497058210285131854"
       "51396213837722826145437693412532098591327667236328125e-324",
       false, 0},
      {"-2.4703282292062327e-324", false, 0},
      {"-2.4703282292062328e-324", true, 0x8000000000000001ULL},
      {"9.8813129168249309e-324", true, 0x0000000000000002ULL},
      {"1e-323", true, 0x0000000000000002ULL},
      {"1e-320", true, 0x00000000000007E8ULL},
      {"2.2250738585072009e-308", true, 0x000FFFFFFFFFFFFFULL},
      {"2.2250738585072011e-308", true, 0x000FFFFFFFFFFFFFULL},
      {"2.2250738585072012e-308", true, 0x0010000000000000ULL},
      {"2.2250738585072014e-308", true, 0x0010000000000000ULL},
      {"-5e-324", true, 0x8000000000000001ULL},
      {"0", true, 0x0000000000000000ULL},
      {"-0", true, 0x8000000000000000ULL},
      {"1e-400", false, 0},
  };
  for (auto const& c : cases) {
    double rt = 0.0, ex = 0.0;
    bool const r = injamm::detail::parse_float_strict(c.text, rt);
    bool const e = injamm::detail::parse_float_strict_exact(c.text, ex);
    INFO("input=" << c.text);
    REQUIRE(r == c.ok);
    REQUIRE(e == c.ok);
    if (c.ok) {
      REQUIRE(std::bit_cast<std::uint64_t>(rt) == c.bits);
      REQUIRE(std::bit_cast<std::uint64_t>(ex) == c.bits);
    }
  }

  auto check = [&](std::string_view tmpl, CmpFloatPrecisionData d, std::string_view expected) {
    auto r = injamm::engine<CmpFloatPrecisionData>(std::string{tmpl}).render(d);
    INFO("tmpl=" << tmpl);
    REQUIRE(r.has_value());
    CHECK(*r == expected);
  };
  check("{{#if price == 5e-324}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{min_sub, ""}, "Y");
  check("{{#if price == 2.4703282292062328e-324}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{min_sub, ""}, "Y");
  check("{{#if price == 2.4703282292062327e-324}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{0.0, ""}, "N");
  check("{{#if price == 2.2250738585072009e-308}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{max_sub, ""}, "Y");
  check("{{#if price == 2.2250738585072012e-308}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{min_norm, ""}, "Y");
  check("{{#if price == -5e-324}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{-min_sub, ""}, "Y");
  check("{{#if price == -2.4703282292062328e-324}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{-min_sub, ""}, "Y");
  check("{{#if price == -2.4703282292062327e-324}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{0.0, ""}, "N");
  check("{{#if price != 5e-324}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{0.0, ""}, "Y");
  check("{{#if price != 5e-324}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{min_sub, ""}, "N");

  check("{{#if text == price}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{min_sub, "5e-324"}, "Y");
  check("{{#if text == price}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{0.0, "2.4703282292062327e-324"}, "N");
  check("{{#if text == price}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{max_sub, "2.2250738585072009e-308"}, "Y");
  check("{{#if text == price}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{min_norm, "2.2250738585072012e-308"}, "Y");
  check("{{#if text == price}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{-min_sub, "-5e-324"}, "Y");
  check("{{#if text != price}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{0.0, "2.4703282292062327e-324"}, "Y");
  check("{{#if text != price}}Y{{else}}N{{/if}}", CmpFloatPrecisionData{min_sub, "5e-324"}, "N");
}

TEST_CASE("compare exponent optional and unsigned64 precision", "[injamm][compare][v7]") {
  CmpWideData d;
  auto check = [&](std::string_view tmpl, std::string_view expected) {
    auto r = injamm::engine<CmpWideData>(tmpl).render(d);
    REQUIRE(r.has_value());
    CHECK(*r == expected);
  };
  check("{{#if ratio == 1.5e1}}Y{{else}}N{{/if}}", "Y");
  check("{{#if ratio != 1.5E+1}}Y{{else}}N{{/if}}", "N");

  /** optional<unsigned 64bit> RHS は UINT64_MAX を 0/-1 に潰さない */
  check("{{#if umax == opt_umax}}Y{{else}}N{{/if}}", "Y");

  /** double/文字列 LHS と UINT64_MAX RHS は double(LLONG_MIN) で比較しない */
  check("{{#if dmax == umax}}Y{{else}}N{{/if}}", "Y");
  check("{{#if smax == umax}}Y{{else}}N{{/if}}", "Y");
  check("{{#if smax > umax}}Y{{else}}N{{/if}}", "N");

  /** 動的な u64 文字列 RHS は int64 失敗後に uint64 として保持し、double に丸めない */
  check("{{#if umax == smax2}}Y{{else}}N{{/if}}", "N");
  check("{{#if umax > smax2}}Y{{else}}N{{/if}}", "Y");
  check("{{#if smax2 < umax}}Y{{else}}N{{/if}}", "Y");
  check("{{#if near_u64 == rounded_u64}}Y{{else}}N{{/if}}", "Y");
  check("{{#if near_u64 == 12724082419301259838.0}}Y{{else}}N{{/if}}", "Y");
  check("{{#if color < smax2}}Y{{else}}N{{/if}}", "Y");

  /** UINT64_MAX 近傍の整数リテラルを double に丸めない */
  check("{{#if umax2 == 18446744073709551615}}Y{{else}}N{{/if}}", "N");
  check("{{#if umax2 < 18446744073709551615}}Y{{else}}N{{/if}}", "Y");
  check("{{#if smax2 < 18446744073709551615}}Y{{else}}N{{/if}}", "Y");
  /** int64 リテラル（LLONG_MIN）も double 経由にしない */
  check("{{#if lmin == -9223372036854775808}}Y{{else}}N{{/if}}", "Y");

  /** 論理 if も root. と .size を通常参照と同じ規則で解決する */
  check("{{#if root.flag && root.qty}}Y{{else}}N{{/if}}", "N");
  check("{{#if root.items.size && root.qty}}Y{{else}}N{{/if}}", "Y");
  check("{{#if !root.flag}}Y{{else}}N{{/if}}", "Y");
  d.flag = true;
  check("{{#if root.flag && root.qty}}Y{{else}}N{{/if}}", "Y");
  check("{{#if !root.flag}}Y{{else}}N{{/if}}", "N");

  /** 空 str1 の pluralize も str2 を失わない */
  check("{{qty | pluralize(\"\", \"items\")}}", "items");
}


TEST_CASE("root reference is not shadowed by element", "[injamm][root][v7]") {
  RootShadowData d;
  auto r1 = injamm::engine<RootShadowData>("{{#items}}{{root.name}}{{/items}}").render(d);
  REQUIRE(r1.has_value());
  CHECK(*r1 == "rootroot");

  auto r2 = injamm::engine<RootShadowData>("{{#items}}{{root.name | upper}}{{/items}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "ROOTROOT");

  auto r3 = injamm::engine<RootShadowData>("{{#items}}{{#if root.name == \"root\"}}Y{{else}}N{{/if}}{{/items}}").render(d);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "YY");

  auto r4 = injamm::engine<RootShadowData>("{{#items}}{{#root.tags}}[{{.}}]{{/root.tags}}{{/items}}").render(d);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "[rt][rt]");

  /** 比較 RHS の root.X も要素で影にならない（値側走査を skip） */
  auto r5 = injamm::engine<RootShadowData>("{{#items}}{{#if name == root.name}}Y{{else}}N{{/if}}{{/items}}").render(d);
  REQUIRE(r5.has_value());
  CHECK(*r5 == "NN");
}

/** @brief partial 内の明示 root.X は要素で影にならない（比較 RHS 含む） */
TEST_CASE("explicit root in partial is not shadowed", "[injamm][root][partial][v7]") {
  RootShadowData d;

  auto r1 = injamm::engine<RootShadowData>(
                "{{#partialdef p}}{{root.name}}{{/partialdef}}{{#items}}{{>p}}{{/items}}")
                .render(d);
  REQUIRE(r1.has_value());
  CHECK(*r1 == "rootroot");

  auto r2 = injamm::engine<RootShadowData>(
                "{{#partialdef p}}{{#if name == root.name}}Y{{else}}N{{/if}}{{/partialdef}}"
                "{{#items}}{{>p}}{{/items}}")
                .render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "NN");
}

/** @brief root.X を filter / if / 比較 / section 経路でも解決する */
TEST_CASE("root reference across paths", "[injamm][root][v7]") {  DotSizeData d;  // items = 2 件、info.tags = 2 件
  auto r = injamm::engine<DotSizeData>("{{#items}}{{root.items.size}}{{/items}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "22");

  auto r2 = injamm::engine<DotSizeData>("{{root.items.size | add(10)}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "12");

  auto r3 = injamm::engine<DotSizeData>("{{#items}}{{#if root.items.size == 2}}Y{{else}}N{{/if}}{{/items}}").render(d);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "YY");

  auto r4 = injamm::engine<DotSizeData>("{{#items}}{{#if root.info.tags.size == 2}}Y{{else}}N{{/if}}{{/items}}").render(d);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "YY");

  auto r5 = injamm::engine<DotSizeData>("{{#items}}{{#root.info.tags}}{{.}}{{/root.info.tags}}{{/items}}").render(d);
  REQUIRE(r5.has_value());
  CHECK(*r5 == "abab");
}

/** @brief 文字列定数畳み込みでも混在フィルタは記述順 */
TEST_CASE("constant fold mixed filter order", "[injamm][filter][constfold][v7]") {
  BcUser data{"", 0};
  auto r = injamm::engine<BcUser>("{{ \"3\" | add(1) | repeat(2) }}").render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "44");
}

namespace {

struct LocalConflictSub {
  std::string              name;
  std::vector<std::string> children;
};

struct LocalConflictItem {
  std::string              name;
  std::string              label;
  std::vector<std::string> children;
  LocalConflictSub         items;
};

struct LocalConflictData {
  std::vector<LocalConflictItem> items;
};

struct LoopBindItem {
  std::string              name;
  std::vector<std::string> children;
  std::vector<std::string> empty_children;
  bool                     active = false;
};

struct LoopBindGroup {
  std::string               title;
  std::vector<std::string>  tags;
  std::vector<LoopBindItem> items;
};

struct LoopBindData {
  std::vector<LoopBindItem>  items;
  std::vector<LoopBindGroup> groups;
};

}  // namespace

template <>
struct glz::meta<LocalConflictSub> {
  static constexpr auto value = glz::object("name", &LocalConflictSub::name, "children", &LocalConflictSub::children);
};

template <>
struct glz::meta<LocalConflictItem> {
  static constexpr auto value = glz::object("name", &LocalConflictItem::name, "label", &LocalConflictItem::label,
                                            "children", &LocalConflictItem::children, "items", &LocalConflictItem::items);
};

template <>
struct glz::meta<LocalConflictData> {
  static constexpr auto value = glz::object("items", &LocalConflictData::items);
};

template <>
struct glz::meta<LoopBindItem> {
  static constexpr auto value = glz::object("name", &LoopBindItem::name, "children", &LoopBindItem::children,
                                            "empty_children", &LoopBindItem::empty_children, "active", &LoopBindItem::active);
};

template <>
struct glz::meta<LoopBindGroup> {
  static constexpr auto value = glz::object("title", &LoopBindGroup::title, "tags", &LoopBindGroup::tags,
                                            "items", &LoopBindGroup::items);
};

template <>
struct glz::meta<LoopBindData> {
  static constexpr auto value = glz::object("items", &LoopBindData::items, "groups", &LoopBindData::groups);
};

/** @brief ローカルパスとループ束縛の競合: 現在要素の items.* が最優先、無ければ束縛へフォールバック */
TEST_CASE("local path takes precedence over loop binding", "[injamm][binding][conflict]") {
  LocalConflictData d{{
      LocalConflictItem{"bound1", "lbl1", {"b1"}, LocalConflictSub{"local1", {"l1", "l2"}}},
      LocalConflictItem{"bound2", "lbl2", {"b2"}, LocalConflictSub{"local2", {}}},
  }};

  auto r1 = injamm::engine<LocalConflictData>("{{#items}}[{{items.name}}]{{/items}}").render(d);
  REQUIRE(r1.has_value());
  CHECK(*r1 == "[local1][local2]");

  auto r2 = injamm::engine<LocalConflictData>("{{#items}}[{{items.name | upper}}]{{/items}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "[LOCAL1][LOCAL2]");

  auto r3 = injamm::engine<LocalConflictData>("{{#items}}({{#items.children}}[{{this}}]{{else}}E{{/items.children}}){{/items}}").render(d);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "([l1][l2])(E)");

  auto r4 = injamm::engine<LocalConflictData>("{{#items}}({{^items.children}}E{{else}}N{{/items.children}}){{/items}}").render(d);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "(N)(E)");

  auto r5 = injamm::engine<LocalConflictData>("{{#items}}{{#if items.name == \"local1\"}}Y{{else}}N{{/if}}{{/items}}").render(d);
  REQUIRE(r5.has_value());
  CHECK(*r5 == "YN");

  /** ローカル items に label は存在しないため、ループ束縛 Item.label へフォールバック */
  auto r6 = injamm::engine<LocalConflictData>("{{#items}}[{{items.label}}|{{items.label | upper}}]{{/items}}").render(d);
  REQUIRE(r6.has_value());
  CHECK(*r6 == "[lbl1|LBL1][lbl2|LBL2]");
}

/** @brief filter・section・inverse section のループ束縛解決（単一ループ・ネスト外側ループ・callback_sink） */
TEST_CASE("loop binding resolved in filter, section, and inverse section", "[injamm][binding][filter][section][inverted]") {
  LoopBindData d;
  d.items = {
      LoopBindItem{"alpha", {"c1", "c2"}, {}, true},
      LoopBindItem{"beta", {}, {}, false},
  };
  d.groups = {
      LoopBindGroup{"grp1", {"t1", "t2"}, {LoopBindItem{"a", {"x"}, {}, true}}},
      LoopBindGroup{"grp2", {}, {LoopBindItem{"b", {}, {}, false}}},
  };

  auto rf = injamm::engine<LoopBindData>("{{#items}}[{{items.name | upper}}]{{/items}}").render(d);
  REQUIRE(rf.has_value());
  CHECK(*rf == "[ALPHA][BETA]");

  auto rs = injamm::engine<LoopBindData>("{{#items}}({{#items.children}}[{{this}}]{{else}}NONE{{/items.children}}){{/items}}").render(d);
  REQUIRE(rs.has_value());
  CHECK(*rs == "([c1][c2])(NONE)");

  auto ri = injamm::engine<LoopBindData>(
                "{{#items}}({{^items.children}}EMPTY{{else}}HAS{{/items.children}}/"
                "{{^items.empty_children}}E{{/items.empty_children}}/"
                "{{^items.active}}OFF{{else}}ON{{/items.active}}){{/items}}")
                .render(d);
  REQUIRE(ri.has_value());
  CHECK(*ri == "(HAS/E/ON)(EMPTY/E/OFF)");

  /** 外側ループ束縛に対する filter・section・inverse section */
  auto rn = injamm::engine<LoopBindData>(
                "{{#groups}}{{#items}}{{groups.title | upper}}:"
                "{{#groups.tags}}[{{this}}]{{else}}-{{/groups.tags}}:"
                "{{^groups.tags}}NO{{else}}YES{{/groups.tags}}|{{/items}}{{/groups}}")
                .render(d);
  REQUIRE(rn.has_value());
  CHECK(*rn == "GRP1:[t1][t2]:YES|GRP2:-:NO|");

  /** callback_sink（非 std::string Sink）経由でもループ束縛セクションが正しく出力される */
  std::string           collected;
  injamm::callback_sink sink([&](std::string_view sv) { collected.append(sv.data(), sv.size()); }, 4);
  auto                  eng = injamm::engine<LoopBindData>("{{#items}}({{#items.children}}[{{this}}]{{/items.children}}){{/items}}");
  auto                  rc  = eng.render(d, sink);
  REQUIRE(rc.has_value());
  sink.flush();
  CHECK(collected == "([c1][c2])()");
}

namespace {

struct RootLoopParentField {
  int index = 77;
};

struct RootLoopField {
  int                 index = 42;
  RootLoopParentField parent{};
};

struct RootLoopInnerItem {
  int tag = 0;
};

struct RootLoopOuterGroup {
  std::vector<RootLoopInnerItem> items;
};

struct RootLoopExplicitData {
  RootLoopField                   loop{};
  std::vector<RootLoopOuterGroup> groups;
};

struct CmpVecData {
  std::vector<std::string> items;
};

enum class VmFloatEnum : int { zero = 0, one = 1 };

struct VmEnumFloatData {
  VmFloatEnum level      = VmFloatEnum::one;
  double      ratio_one  = 1.0;
  double      ratio_half = 1.5;
};

struct CmpDotInner {
  int v{2};
};

struct CmpDotData {
  CmpDotInner      inner{};
  std::vector<int> nums{2, 3};
};

}  // namespace

template <>
struct glz::meta<CmpDotInner> {
  static constexpr auto value = glz::object("v", &CmpDotInner::v);
};

template <>
struct glz::meta<CmpDotData> {
  static constexpr auto value = glz::object("inner", &CmpDotData::inner, "nums", &CmpDotData::nums);
};

template <>
struct glz::meta<RootLoopParentField> {
  static constexpr auto value = glz::object("index", &RootLoopParentField::index);
};

template <>
struct glz::meta<RootLoopField> {
  static constexpr auto value = glz::object("index", &RootLoopField::index, "parent", &RootLoopField::parent);
};

template <>
struct glz::meta<RootLoopInnerItem> {
  static constexpr auto value = glz::object("tag", &RootLoopInnerItem::tag);
};

template <>
struct glz::meta<RootLoopOuterGroup> {
  static constexpr auto value = glz::object("items", &RootLoopOuterGroup::items);
};

template <>
struct glz::meta<RootLoopExplicitData> {
  static constexpr auto value = glz::object("loop", &RootLoopExplicitData::loop, "groups", &RootLoopExplicitData::groups);
};

template <>
struct glz::meta<CmpVecData> {
  static constexpr auto value = glz::object("items", &CmpVecData::items);
};

template <>
struct glz::meta<VmEnumFloatData> {
  static constexpr auto value = glz::object("level", &VmEnumFloatData::level,
                                            "ratio_one", &VmEnumFloatData::ratio_one,
                                            "ratio_half", &VmEnumFloatData::ratio_half);
};

/** @brief 明示 root.loop.index / root.loop.parent.index は実フィールドを参照し、loop メタへ再分類されない */
TEST_CASE("explicit root.loop metadata resolves real root fields", "[injamm][root][loop]") {
  RootLoopExplicitData d;
  d.groups = {RootLoopOuterGroup{{RootLoopInnerItem{42}, RootLoopInnerItem{0}}}};

  auto const tmpl =
      "{{#groups}}{{#items}}[{{root.loop.index}},{{root.loop.parent.index}},"
      "{{#if root.loop.index}}T{{else}}F{{/if}},"
      "{{#if root.loop.index == 42}}E{{else}}X{{/if}},"
      "{{#if root.loop.parent.index == 77}}P{{else}}Q{{/if}},"
      "{{#if tag == root.loop.index}}M{{else}}N{{/if}},"
      "{{root.loop.index | add(1)}}]{{/items}}{{/groups}}";
  auto eng = injamm::engine<RootLoopExplicitData>(tmpl);
  auto r   = eng.render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "[42,77,T,E,P,M,43][42,77,T,E,P,N,43]");

  // シリアライズ→リロード後も同じ結果になる（re_resolve_var_ref が special を再分類しない）
  std::vector<std::uint8_t> bytes;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), bytes) == injamm::error_code::none);
  auto loaded = injamm::load_bytecode<RootLoopExplicitData>(std::span<std::uint8_t const>{bytes});
  REQUIRE(loaded.has_value());
  auto r2 = injamm::engine<RootLoopExplicitData>(std::move(*loaded)).render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == *r);
}

/** @brief 比較 RHS の this == items 解決順・loop.index.size エラー・enum vs float 比較 */
TEST_CASE("vm compare rhs precedence, loop.index.size error, and enum float compare", "[injamm][compare][enum]") {
  CmpVecData vd{{"a", "b", "c"}};
  auto r_eq = injamm::engine<CmpVecData>("{{#items}}{{#if this == items}}Y{{else}}N{{/if}}{{/items}}").render(vd);
  REQUIRE(r_eq.has_value());
  CHECK(*r_eq == "NNN");

  auto r_sz = injamm::engine<CmpVecData>("{{#items}}{{loop.index.size}}{{/items}}").render(vd);
  REQUIRE_FALSE(r_sz.has_value());
  CHECK(r_sz.error().ec == injamm::error_code::unknown_key);

  VmEnumFloatData ed;
  auto r_ef = injamm::engine<VmEnumFloatData>(
                  "{{#if level == 1.0}}A{{else}}a{{/if}}{{#if level == 1.5}}B{{else}}b{{/if}}"
                  "{{#if level == ratio_one}}C{{else}}c{{/if}}{{#if level == ratio_half}}D{{else}}d{{/if}}")
                  .render(ed);
  REQUIRE(r_ef.has_value());
  CHECK(*r_ef == "AbCd");
}

/** @brief 比較 RHS の事前パース／特殊変数／.size／パスヒントキャッシュと .bc 往復の再構築 */
TEST_CASE("compare rhs precomputed cache and bytecode roundtrip", "[injamm][compare][bytecode_io][v7]") {
  auto render_roundtrip = [&]<class T>(injamm::engine<T> const& eng, T const& d, std::string_view expected) {
    auto direct = eng.render(d);
    REQUIRE(direct.has_value());
    CHECK(*direct == expected);

    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(eng.get_bytecode(), bytes) == injamm::error_code::none);
    auto loaded = injamm::load_bytecode<T>(std::span<std::uint8_t const>{bytes});
    REQUIRE(loaded.has_value());
    auto from_loaded = injamm::engine<T>(std::move(*loaded)).render(d);
    REQUIRE(from_loaded.has_value());
    CHECK(*from_loaded == expected);
  };

  {
    CmpWideData d;
    d.items = {0, 1};
    d.qty   = 2;
    auto const tmpl =
        "{{#if umax == 18446744073709551615}}A{{else}}a{{/if}}"
        "{{#if umax2 == 18446744073709551615}}B{{else}}b{{/if}}"
        "{{#if lmin == -9223372036854775808}}C{{else}}c{{/if}}"
        "{{#if lmin == -9223372036854775807}}D{{else}}d{{/if}}"
        "{{#if items.size == qty}}E{{else}}e{{/if}}"
        "{{#if qty == items.size}}F{{else}}f{{/if}}"
        "{{#items}}{{#if this == loop.index}}L{{else}}n{{/if}}{{/items}}";
    auto eng = injamm::engine<CmpWideData>(tmpl);
    bool saw_int64 = false, saw_uint64 = false, saw_loop = false, saw_size = false;
    for (auto const& ref : eng.get_bytecode().var_refs) {
      if (ref.compare_rhs_kind == injamm::detail::compare_operand_kind::int64_literal &&
          ref.compare_rhs_int64 == std::numeric_limits<long long>::min())
        saw_int64 = true;
      if (ref.compare_rhs_kind == injamm::detail::compare_operand_kind::uint64_literal &&
          ref.compare_rhs_uint64 == std::numeric_limits<unsigned long long>::max())
        saw_uint64 = true;
      if (ref.compare_rhs_kind == injamm::detail::compare_operand_kind::loop_special &&
          ref.compare_rhs_special == injamm::detail::special_var_kind::loop_index)
        saw_loop = true;
      if (ref.compare_rhs_is_size && ref.compare_rhs_field_index != UINT32_MAX) saw_size = true;
    }
    CHECK(saw_int64);
    CHECK(saw_uint64);
    CHECK(saw_loop);
    CHECK(saw_size);
    render_roundtrip(eng, d, "AbCdEFLL");

    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(eng.get_bytecode(), bytes) == injamm::error_code::none);
    auto loaded = injamm::load_bytecode<CmpWideData>(std::span<std::uint8_t const>{bytes});
    REQUIRE(loaded.has_value());
    bool reloaded_int64 = false, reloaded_uint64 = false, reloaded_loop = false, reloaded_size = false;
    for (auto const& ref : loaded->var_refs) {
      if (ref.compare_rhs_kind == injamm::detail::compare_operand_kind::int64_literal &&
          ref.compare_rhs_int64 == std::numeric_limits<long long>::min())
        reloaded_int64 = true;
      if (ref.compare_rhs_kind == injamm::detail::compare_operand_kind::uint64_literal &&
          ref.compare_rhs_uint64 == std::numeric_limits<unsigned long long>::max())
        reloaded_uint64 = true;
      if (ref.compare_rhs_kind == injamm::detail::compare_operand_kind::loop_special &&
          ref.compare_rhs_special == injamm::detail::special_var_kind::loop_index)
        reloaded_loop = true;
      if (ref.compare_rhs_is_size && ref.compare_rhs_field_index != UINT32_MAX) reloaded_size = true;
    }
    CHECK(reloaded_int64);
    CHECK(reloaded_uint64);
    CHECK(reloaded_loop);
    CHECK(reloaded_size);
  }

  {
    DotSizeData const d;
    auto eng = injamm::engine<DotSizeData>("{{#items}}{{#if items.size == info.tags.size}}Y{{else}}N{{/if}}{{/items}}");
    bool saw_dot_hint = false;
    for (auto const& ref : eng.get_bytecode().var_refs) {
      if (ref.compare_rhs_is_size && ref.compare_rhs_path_hint_len >= 2) saw_dot_hint = true;
    }
    CHECK(saw_dot_hint);
    render_roundtrip(eng, d, "YY");
  }

  {
    CmpDotData const d;
    auto eng = injamm::engine<CmpDotData>("{{#nums}}{{#if this == inner.v}}Y{{else}}N{{/if}}{{/nums}}");
    bool saw_dot_hint = false;
    for (auto const& ref : eng.get_bytecode().var_refs) {
      if (ref.compare_rhs_kind == injamm::detail::compare_operand_kind::variable && ref.compare_rhs_path_hint_len == 2)
        saw_dot_hint = true;
    }
    CHECK(saw_dot_hint);
    render_roundtrip(eng, d, "YN");
  }

  {
    RootShadowData d;
    d.items            = {{"it", {"it", "x"}}};
    auto eng = injamm::engine<RootShadowData>(
        "{{#items}}{{#tags}}{{#if this == items.name}}Y{{else}}N{{/if}}{{/tags}}{{/items}}");
    render_roundtrip(eng, d, "YN");
  }
}

/** @brief NTTP の to_bytecode キャッシュ・loop.parent RHS・root.X.size の往復 */
TEST_CASE("compare rhs cache NTTP to_bytecode and parent/root size roundtrip", "[injamm][compare][bytecode_io][v7]") {
  {
    CmpWideData d;
    d.items = {0, 1};
    d.qty   = 2;
    auto constexpr tmpl = injamm::fixed_string(
        "{{#if umax == 18446744073709551615}}A{{else}}a{{/if}}"
        "{{#if lmin == -9223372036854775808}}B{{else}}b{{/if}}"
        "{{#if qty == root.items.size}}C{{else}}c{{/if}}"
        "{{#items}}{{#if this == loop.index}}D{{else}}d{{/if}}{{/items}}");
    auto ct_r = injamm::render<tmpl>(d);
    REQUIRE(ct_r.has_value());
    CHECK(*ct_r == "ABCDD");

    using D = injamm::detail::nttp_render_data<tmpl, false, false, CmpWideData>;
    auto bc = injamm::detail::to_bytecode(D::ct_bc);
    bool saw_int64 = false, saw_uint64 = false, saw_loop = false, saw_size = false;
    for (auto const& ref : bc.var_refs) {
      if (ref.compare_rhs_kind == injamm::detail::compare_operand_kind::int64_literal &&
          ref.compare_rhs_int64 == std::numeric_limits<long long>::min())
        saw_int64 = true;
      if (ref.compare_rhs_kind == injamm::detail::compare_operand_kind::uint64_literal &&
          ref.compare_rhs_uint64 == std::numeric_limits<unsigned long long>::max())
        saw_uint64 = true;
      if (ref.compare_rhs_kind == injamm::detail::compare_operand_kind::loop_special &&
          ref.compare_rhs_special == injamm::detail::special_var_kind::loop_index)
        saw_loop = true;
      if (ref.compare_rhs_is_size && ref.compare_rhs_root) saw_size = true;
    }
    CHECK(saw_int64);
    CHECK(saw_uint64);
    CHECK(saw_loop);
    CHECK(saw_size);

    auto eng = injamm::engine<CmpWideData>(std::move(bc));
    auto direct = eng.render(d);
    REQUIRE(direct.has_value());
    CHECK(*direct == "ABCDD");
    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(eng.get_bytecode(), bytes) == injamm::error_code::none);
    auto loaded = injamm::load_bytecode<CmpWideData>(std::span<std::uint8_t const>{bytes});
    REQUIRE(loaded.has_value());
    auto from_loaded = injamm::engine<CmpWideData>(std::move(*loaded)).render(d);
    REQUIRE(from_loaded.has_value());
    CHECK(*from_loaded == "ABCDD");
  }

  {
    RootLoopExplicitData d;
    d.groups = {RootLoopOuterGroup{{RootLoopInnerItem{0}, RootLoopInnerItem{1}}}};
    auto eng = injamm::engine<RootLoopExplicitData>(
        "{{#groups}}{{#items}}{{#if tag == loop.parent.index}}Y{{else}}N{{/if}}{{/items}}{{/groups}}");
    bool saw_parent = false;
    for (auto const& ref : eng.get_bytecode().var_refs) {
      if (ref.compare_rhs_kind == injamm::detail::compare_operand_kind::parent_loop_special &&
          ref.compare_rhs_special == injamm::detail::special_var_kind::lp_index)
        saw_parent = true;
    }
    CHECK(saw_parent);
    auto direct = eng.render(d);
    REQUIRE(direct.has_value());
    CHECK(*direct == "YN");
    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(eng.get_bytecode(), bytes) == injamm::error_code::none);
    auto loaded = injamm::load_bytecode<RootLoopExplicitData>(std::span<std::uint8_t const>{bytes});
    REQUIRE(loaded.has_value());
    bool reloaded_parent = false;
    for (auto const& ref : loaded->var_refs) {
      if (ref.compare_rhs_kind == injamm::detail::compare_operand_kind::parent_loop_special &&
          ref.compare_rhs_special == injamm::detail::special_var_kind::lp_index)
        reloaded_parent = true;
    }
    CHECK(reloaded_parent);
    auto from_loaded = injamm::engine<RootLoopExplicitData>(std::move(*loaded)).render(d);
    REQUIRE(from_loaded.has_value());
    CHECK(*from_loaded == "YN");
  }

  {
    CmpWideData d;
    d.qty = 2;
    auto eng = injamm::engine<CmpWideData>("{{#if qty == root.items.size}}Y{{else}}N{{/if}}");
    bool saw_root_size = false;
    for (auto const& ref : eng.get_bytecode().var_refs) {
      if (ref.compare_rhs_is_size && ref.compare_rhs_root) saw_root_size = true;
    }
    CHECK(saw_root_size);
    auto direct = eng.render(d);
    REQUIRE(direct.has_value());
    CHECK(*direct == "Y");
    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(eng.get_bytecode(), bytes) == injamm::error_code::none);
    auto loaded = injamm::load_bytecode<CmpWideData>(std::span<std::uint8_t const>{bytes});
    REQUIRE(loaded.has_value());
    bool reloaded_root_size = false;
    for (auto const& ref : loaded->var_refs) {
      if (ref.compare_rhs_is_size && ref.compare_rhs_root) reloaded_root_size = true;
    }
    CHECK(reloaded_root_size);
    auto from_loaded = injamm::engine<CmpWideData>(std::move(*loaded)).render(d);
    REQUIRE(from_loaded.has_value());
    CHECK(*from_loaded == "Y");
  }
}
