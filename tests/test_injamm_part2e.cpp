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

TEST_CASE("bc_filter_int64_edges", "[injamm][filter][regression]") {
  BcInt64Data data{std::numeric_limits<long long>::min()};

  SECTION("bin keeps all 65 chars") {
    auto bc = injamm::engine<BcInt64Data>("{{n | bin}}");
    auto r  = bc.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "-1000000000000000000000000000000000000000000000000000000000000000");
  }
  SECTION("mod -1 avoids LLONG_MIN overflow") {
    auto bc = injamm::engine<BcInt64Data>("{{n | mod(-1)}}");
    auto r  = bc.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "0");
  }
  SECTION("div -1 avoids LLONG_MIN overflow") {
    auto bc = injamm::engine<BcInt64Data>("{{n | div(-1)}}");
    auto r  = bc.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "9223372036854775808");
  }
}




// ---- loop.* セクション: else 対応 / loop.key / loop.parent.* メタデータ（VM 経路） ----



TEST_CASE("at_section supports else", "[injamm][loop]") {
  AtSectionElseData d;
  auto out = injamm::engine<AtSectionElseData>("{{#items}}{{#loop.is_first}}F{{else}}N{{/loop.is_first}}{{/items}}").render(d);
  REQUIRE(out.has_value());
  CHECK(*out == "FNN");

  auto out2 = injamm::engine<AtSectionElseData>("{{#items}}{{^loop.is_first}}N{{else}}F{{/loop.is_first}}{{/items}}").render(d);
  REQUIRE(out2.has_value());
  CHECK(*out2 == "FNN");
}

TEST_CASE("at_key_section supports else", "[injamm][loop]") {
  AtSectionElseMapData m;
  auto out = injamm::engine<AtSectionElseMapData>("{{#config}}{{#loop.key}}K{{else}}E{{/loop.key}}{{/config}}").render(m);
  REQUIRE(out.has_value());
  CHECK(*out == "KK");

  AtSectionElseData v;
  auto out2 = injamm::engine<AtSectionElseData>("{{#items}}{{#loop.key}}K{{else}}E{{/loop.key}}{{/items}}").render(v);
  REQUIRE(out2.has_value());
  CHECK(*out2 == "EEE");
}


TEST_CASE("loop.parent metadata section", "[injamm][loop]") {
  AtParentMetaData d;
  auto out = injamm::engine<AtParentMetaData>(
                 "{{#tags}}{{#elems}}{{#loop.parent.is_first}}P{{else}}E{{/loop.parent.is_first}}{{name}}{{/elems}}{{/tags}}")
                 .render(d);
  REQUIRE(out.has_value());
  CHECK(*out == "PxPyEz");

  auto out2 = injamm::engine<AtParentMetaData>(
                  "{{#tags}}{{#elems}}{{^loop.parent.is_first}}N{{/loop.parent.is_first}}{{name}}{{/elems}}{{/tags}}")
                  .render(d);
  REQUIRE(out2.has_value());
  CHECK(*out2 == "xyNz");
}

// ---- join + continue: 区切り文字は末尾要素でも二重にならない ----

TEST_CASE("section join with continue", "[section][filter]") {
  JoinBreakData d;
  /** 末尾要素が continue しても trailing delimiter は出力されない */
  auto out = injamm::engine<JoinBreakData>(
                 R"({{#items | join(", ")}}{{#if loop.is_last}}{{#continue}}{{/if}}{{this}}{{/items}}Z)")
                 .render(d);
  REQUIRE(out);
  CHECK(*out == "a, bZ");

  /** 中間要素の continue でも同様 */
  auto out2 = injamm::engine<JoinBreakData>(
                  R"({{#items | join(", ")}}{{#if loop.index == 1}}{{#continue}}{{/if}}{{this}}{{/items}})")
                  .render(d);
  REQUIRE(out2);
  CHECK(*out2 == "a, c");
}

TEST_CASE("section join empty separator", "[section][filter]") {
  /** join("") は空区切りでも有効な join（要素連結。区切りなしと区別しない） */
  auto out = injamm::engine<JoinBreakData>(R"({{#items | join("")}}{{this}}{{/items}})").render(JoinBreakData{});
  REQUIRE(out);
  CHECK(*out == "abc");

  auto out2 = injamm::engine<JoinBreakData>(R"({{#items | join("")}}{{this}}{{/items}}Z)").render(JoinBreakData{});
  REQUIRE(out2);
  CHECK(*out2 == "abcZ");
}

TEST_CASE("section stride skip pipeline composes left to right", "[section][filter]") {
  /** フィルタは左から右に畳み込まれる: stride(1,1) → [1,3,5] → skip(1) → [3,5] */
  auto out = injamm::engine<SectionFilterData5>("{{#items | stride(1,1) | skip(1)}}{{this}}{{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "35");

  auto out2 = injamm::engine<SectionFilterData5>("{{#items | reverse | stride(1,1) | skip(1)}}{{this}}{{/items}}").render(SectionFilterData5{});
  REQUIRE(out2);
  /** reverse → [5,4,3,2,1] → stride(1,1) → [5,3,1] → skip(1) → [3,1] */
  CHECK(*out2 == "31");
}

/** @brief join 区切りに '|' を含むケース（引用符内のパイプはフィルタ区切りにしない） */
TEST_CASE("section join pipe separator", "[section][filter]") {
  SectionFilterData5 d;
  auto out = injamm::engine<SectionFilterData5>(R"({{#items | join("|")}}{{this}}{{/items}})").render(d);
  REQUIRE(out);
  CHECK(*out == "1|2|3|4|5");
}

/** @brief 出力後に continue した要素は出力も区切りも破棄される */
TEST_CASE("section join continue after output", "[section][filter]") {
  SectionFilterData5 d;
  auto out = injamm::engine<SectionFilterData5>(
                 R"({{#items | join(", ")}}<{{this}}>{{#if loop.index == 1}}{{#continue}}{{/if}}{{/items}})")
                 .render(d);
  REQUIRE(out);
  CHECK(*out == "<1>, <3>, <4>, <5>");
}


TEST_CASE("section join on map with continue", "[section][filter]") {
  JoinMapData d;
  auto out = injamm::engine<JoinMapData>(
                 R"({{#m | join(", ")}}{{#if loop.index == 1}}{{#continue}}{{/if}}{{this}}{{/m}})")
                 .render(d);
  REQUIRE(out);
  CHECK(*out == "1, 3");
}


TEST_CASE("compare binding key rhs does not double strip", "[injamm][compare]") {
  /** items.n はループ束縛（現在要素）の n に解決される。旧実装は key を二重に
   *  除去して範囲外参照（SIGSEGV）していた */
  BindCmpData d;
  auto r = injamm::engine<BindCmpData>("{{#items}}{{#if n == items.n}}Y{{else}}N{{/if}}{{/items}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "YY");
}


TEST_CASE("compare numeric lhs with numeric string variable", "[injamm][compare]") {
  CmpIntStrVarData d;
  auto r = injamm::engine<CmpIntStrVarData>("{{#if target == numstr}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");

  /** 非数値文字列との等値比較は常に偽、不等値比較は真 */
  auto r2 = injamm::engine<CmpIntStrVarData>("{{#if target == word}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "N");

  auto r3 = injamm::engine<CmpIntStrVarData>("{{#if target != word}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "Y");
}


#ifndef INJAMM_NO_ENUM_REGISTRY
TEST_CASE("compare element enum with enumerator name literal", "[injamm][compare]") {
  BindEnumData d;
  auto r = injamm::engine<BindEnumData>("{{#items}}{{#if color == \"green\"}}G{{else}}-{{/if}}{{/items}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "-G-");

  auto r2 = injamm::engine<BindEnumData>("{{#items}}{{#if color == \"blue\"}}B{{else}}-{{/if}}{{/items}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "--B");
}
#endif

// ---- 型付き比較オペランド（v7）: float / 空文字 / inactive メタ / this / loop メタ ----



TEST_CASE("compare float literal rhs", "[injamm][compare][v7]") {
  CmpFloatData d;
  auto r = injamm::engine<CmpFloatData>("{{#if price == 19.99}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");

  CmpFloatData d2{20.0};
  auto r2 = injamm::engine<CmpFloatData>("{{#if price == 19.99}}Y{{else}}N{{/if}}").render(d2);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "N");

  auto r3 = injamm::engine<CmpFloatData>("{{#if price != 19.99}}Y{{else}}N{{/if}}").render(d2);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "Y");

  auto r4 = injamm::engine<CmpFloatData>("{{#if price > 19.5}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "Y");
}

TEST_CASE("compare empty string literal rhs", "[injamm][compare][v7]") {
  BcRootData d;  // app_name = "injamm"
  auto r = injamm::engine<BcRootData>("{{#if app_name == \"\"}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "N");

  BcRootData d2;
  d2.app_name = "";
  auto r2 = injamm::engine<BcRootData>("{{#if app_name == \"\"}}Y{{else}}N{{/if}}").render(d2);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "Y");
}
