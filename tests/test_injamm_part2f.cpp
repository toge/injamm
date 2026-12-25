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

/** 単一パス前方レンジの回帰検証用（begin() は 1 回しか呼べない・sentinel 型 end） */
struct SinglePassRange {
  using value_type = int;
  std::vector<int> values{1, 2, 3};
  mutable int begin_calls = 0;
  mutable int advance_calls = 0;
  struct sentinel {
    std::vector<int>::const_iterator end{};
  };
  struct iterator {
    std::vector<int>::const_iterator it{};
    int* advance_calls = nullptr;
    int const& operator*() const { return *it; }
    iterator& operator++() {
      ++it;
      if (advance_calls) ++(*advance_calls);
      return *this;
    }
    bool operator!=(sentinel const& s) const { return it != s.end; }
  };
  iterator begin() const {
    ++begin_calls;
    return iterator{values.begin(), &advance_calls};
  }
  sentinel end() const { return sentinel{values.end()}; }
};
struct SinglePassRangeData {
  SinglePassRange sp;
};
struct SinglePassSizedRange {
  using value_type = int;
  std::vector<int> values{1, 2, 3};
  mutable int begin_calls = 0;
  mutable int advance_calls = 0;
  struct sentinel {
    std::vector<int>::const_iterator end{};
  };
  struct iterator {
    std::vector<int>::const_iterator it{};
    int* advance_calls = nullptr;
    int const& operator*() const { return *it; }
    iterator& operator++() {
      ++it;
      if (advance_calls) ++(*advance_calls);
      return *this;
    }
    bool operator!=(sentinel const& s) const { return it != s.end; }
  };
  iterator begin() const {
    ++begin_calls;
    return iterator{values.begin(), &advance_calls};
  }
  sentinel end() const { return sentinel{values.end()}; }
  std::size_t size() const noexcept { return values.size(); }
};
struct SinglePassSizedRangeData {
  SinglePassSizedRange sp;
};
struct SinglePassOuterData {
  std::vector<SinglePassRangeData> rows;
};
struct SinglePassRootCmpElem {
  int x = 3;
  std::vector<int> local_only{1, 2, 3};
};
struct SinglePassRootCmpData {
  std::vector<SinglePassRootCmpElem> rows;
};
namespace injamm::detail {
template <>
inline constexpr bool is_single_pass_range_v<SinglePassRange> = true;
template <>
inline constexpr bool is_single_pass_range_v<SinglePassSizedRange> = true;
} // namespace injamm::detail

TEST_CASE("single-pass range streams once", "[section][single-pass]") {
  auto render_ok = [](std::string_view tmpl, std::string_view expected, int advances) {
    SinglePassRangeData d;
    auto r = injamm::engine<SinglePassRangeData>(tmpl).render(d);
    REQUIRE(r.has_value());
    CHECK(*r == expected);
    CHECK(d.sp.begin_calls == 1);
    CHECK(d.sp.advance_calls == advances);
  };

  render_ok("{{#sp}}{{this}}{{/sp}}", "123", 3);
  render_ok("{{#sp | take(2)}}{{this}}{{/sp}}", "12", 1);
  render_ok("{{#sp | skip(1)}}{{this}}{{/sp}}", "23", 3);
  render_ok("{{#sp | stride(1,1)}}{{this}}{{/sp}}", "13", 3);
  render_ok("{{#sp | join(\",\")}}{{this}}{{/sp}}", "1,2,3", 3);
  render_ok("{{#sp | take(2) | stride(1,1)}}{{this}}{{/sp}}", "1", 1);
  render_ok("{{#sp | take(1) | skip(1)}}{{this}}{{/sp}}", "", 0);

  SinglePassRangeData nonempty;
  auto if_nonempty = injamm::engine<SinglePassRangeData>("{{#if sp}}T{{else}}F{{/if}}").render(nonempty);
  REQUIRE(if_nonempty.has_value());
  CHECK(*if_nonempty == "T");
  CHECK(nonempty.sp.begin_calls == 1);

  SinglePassRangeData negated;
  auto if_not = injamm::engine<SinglePassRangeData>("{{#if !sp}}T{{else}}F{{/if}}").render(negated);
  REQUIRE(if_not.has_value());
  CHECK(*if_not == "F");
  CHECK(negated.sp.begin_calls == 1);

  SinglePassRangeData root_truthy;
  auto if_root = injamm::engine<SinglePassRangeData>("{{#if root.sp}}T{{else}}F{{/if}}").render(root_truthy);
  REQUIRE(if_root.has_value());
  CHECK(*if_root == "T");
  CHECK(root_truthy.sp.begin_calls == 1);

  SinglePassRootCmpData root_cmp;
  root_cmp.rows.emplace_back();
  auto r_root_cmp = injamm::engine<SinglePassRootCmpData>("{{#rows}}{{#if x == root.local_only.size}}Y{{else}}N{{/if}}{{/rows}}").render(root_cmp);
  REQUIRE(r_root_cmp.has_value());
  CHECK(*r_root_cmp == "N");

  SinglePassRangeData nonempty_inv;
  auto inv_nonempty = injamm::engine<SinglePassRangeData>("{{^sp}}EMPTY{{else}}NON{{/sp}}").render(nonempty_inv);
  REQUIRE(inv_nonempty.has_value());
  CHECK(*inv_nonempty == "NON");
  CHECK(nonempty_inv.sp.begin_calls == 1);

  SinglePassRangeData empty;
  empty.sp.values.clear();
  auto sec_empty = injamm::engine<SinglePassRangeData>("{{#sp}}{{this}}{{else}}EMPTY{{/sp}}").render(empty);
  REQUIRE(sec_empty.has_value());
  CHECK(*sec_empty == "EMPTY");
  CHECK(empty.sp.begin_calls == 1);

  std::vector<SinglePassRange> rows_with_empty(1);
  rows_with_empty[0].values.clear();
  auto r_bind_truthy = injamm::engine<std::vector<SinglePassRange>>("{{#.}}{{#if this}}T{{else}}F{{/if}}{{/.}}").render(rows_with_empty);
  REQUIRE(r_bind_truthy.has_value());
  CHECK(*r_bind_truthy == "F");

  SinglePassRangeData empty2;
  empty2.sp.values.clear();
  auto inv_empty = injamm::engine<SinglePassRangeData>("{{^sp}}EMPTY{{else}}NON{{/sp}}").render(empty2);
  REQUIRE(inv_empty.has_value());
  CHECK(*inv_empty == "EMPTY");
  CHECK(empty2.sp.begin_calls == 1);
}

TEST_CASE("single-pass range rejects reverse/take_last/skip_last and .size", "[section][single-pass]") {
  for (std::string_view tmpl : {"{{#sp | reverse}}{{this}}{{/sp}}", "{{#sp | take_last(2)}}{{this}}{{/sp}}", "{{#sp | skip_last(1)}}{{this}}{{/sp}}",
                                "{{#sp | take(2) | reverse}}{{this}}{{/sp}}"}) {
    SinglePassRangeData d;
    auto r = injamm::engine<SinglePassRangeData>(tmpl).render(d);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().ec == injamm::error_code::type_mismatch);
    CHECK(d.sp.begin_calls == 0);
  }
  for (std::string_view tmpl : {"{{sp.size}}", "{{#sp.size}}x{{/sp.size}}", "{{^sp.size}}x{{/sp.size}}", "{{sp.size | add(1)}}",
                                "{{#if sp.size}}x{{/if}}", "{{#if !sp.size}}x{{/if}}", "{{#if sp.size == 3}}x{{/if}}",
                                "{{#if 3 == sp.size}}x{{/if}}"}) {
    SinglePassRangeData d;
    auto r = injamm::engine<SinglePassRangeData>(tmpl).render(d);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().ec == injamm::error_code::type_mismatch);
    CHECK(d.sp.begin_calls == 0);
  }
  SinglePassOuterData outer;
  outer.rows.emplace_back();
  auto r_bind = injamm::engine<SinglePassOuterData>("{{#rows}}{{rows.sp.size}}{{/rows}}").render(outer);
  REQUIRE_FALSE(r_bind.has_value());
  CHECK(r_bind.error().ec == injamm::error_code::type_mismatch);
  CHECK(outer.rows[0].sp.begin_calls == 0);
}

TEST_CASE("single-pass range with size() keeps single-pass protections", "[section][single-pass]") {
  SinglePassSizedRangeData d;
  auto r_take = injamm::engine<SinglePassSizedRangeData>("{{#sp | take(2)}}{{this}}{{/sp}}").render(d);
  REQUIRE(r_take.has_value());
  CHECK(*r_take == "12");
  CHECK(d.sp.begin_calls == 1);
  CHECK(d.sp.advance_calls == 1);

  SinglePassSizedRangeData d_size;
  auto r_size = injamm::engine<SinglePassSizedRangeData>("{{sp.size}}").render(d_size);
  REQUIRE(r_size.has_value());
  CHECK(*r_size == "3");
  CHECK(d_size.sp.begin_calls == 0);

  SinglePassSizedRangeData d_rev;
  auto r_rev = injamm::engine<SinglePassSizedRangeData>("{{#sp | reverse}}{{this}}{{/sp}}").render(d_rev);
  REQUIRE_FALSE(r_rev.has_value());
  CHECK(r_rev.error().ec == injamm::error_code::type_mismatch);
  CHECK(d_rev.sp.begin_calls == 0);

  SinglePassSizedRangeData d_if;
  auto r_if = injamm::engine<SinglePassSizedRangeData>("{{#if sp}}T{{else}}F{{/if}}").render(d_if);
  REQUIRE(r_if.has_value());
  CHECK(*r_if == "T");
  CHECK(d_if.sp.begin_calls == 0);

  SinglePassSizedRangeData d_loop;
  auto r_loop = injamm::engine<SinglePassSizedRangeData>("{{#sp}}{{loop.size}}{{#if loop.is_last}}L{{else}}N{{/if}}{{/sp}}").render(d_loop);
  REQUIRE(r_loop.has_value());
  CHECK(*r_loop == "3N3N3L");
  CHECK(d_loop.sp.begin_calls == 1);
}

TEST_CASE("compare inactive loop metadata rhs is not zero", "[injamm][compare][v7]") {
  /** ループ外での loop.index 比較は未解決（値 0 と比較しない）→ age == 30 でも 0 と等しくない */
  auto r = injamm::engine<BcUsersData>("{{#if age == loop.index}}Y{{else}}N{{/if}}").render(BcUsersData{});
  REQUIRE(r.has_value());
  CHECK(*r == "N");

  /** ループ内なら loop.index と比較できる（age 20/25 は index 0/1 と一致しない） */
  BcUsersData d{{{"Alice", 20}, {"Bob", 25}}};
  auto r2 = injamm::engine<BcUsersData>("{{#users}}{{#if age == loop.index}}I{{else}}-{{/if}}{{/users}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "--");

  BcUsersData d3{{{"Alice", 0}, {"Bob", 1}}};
  auto r3 = injamm::engine<BcUsersData>("{{#users}}{{#if age == loop.index}}I{{else}}-{{/if}}{{/users}}").render(d3);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "II");
}

TEST_CASE("compare this rhs", "[injamm][compare][v7]") {
  AtSectionElseData d;  // items = {"a", "b", "c"}
  auto r = injamm::engine<AtSectionElseData>("{{#items}}{{#if this == \"a\"}}A{{else}}B{{/if}}{{/items}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "ABB");
}

TEST_CASE("compare loop.index rhs self", "[injamm][compare][v7]") {
  AtSectionElseData d;
  auto r = injamm::engine<AtSectionElseData>("{{#items}}{{#if loop.index == loop.index}}S{{else}}D{{/if}}{{/items}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "SSS");
}

TEST_CASE("compare float field with float string variable", "[injamm][compare][v7]") {
  /** 浮動小数フィールドと数値（小数）文字列変数の比較（整数・浮動小数の変換分離） */
  CmpFloatStrData d;
  auto r = injamm::engine<CmpFloatStrData>("{{#if price == text}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");

  CmpFloatStrData d2{1.0, "1.5"};
  auto r2 = injamm::engine<CmpFloatStrData>("{{#if price == text}}Y{{else}}N{{/if}}").render(d2);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "N");
}



TEST_CASE("dotted and filtered size", "[injamm][size]") {
  DotSizeData d;
  /** ドット付き base の .size（ループ内）は値 → ルートの順で解決される */
  auto r = injamm::engine<DotSizeData>("{{#items}}[{{info.tags.size}}]{{/items}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "[2][2]");

  /** フィルタ付き .size はサイズを値としてフィルタに渡す */
  auto r2 = injamm::engine<DotSizeData>("{{items.size | add(10)}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "12");

  auto r3 = injamm::engine<DotSizeData>("{{info.tags.size | add(10)}}").render(d);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "12");
}

// ---- .size 専用オペランド（v7）: if / 比較 / セクション / 逆セクション / partial ----

TEST_CASE("size in if condition", "[injamm][size][v7]") {
  SectionFilterData d;  // items = {1,2,3,4}
  auto r = injamm::engine<SectionFilterData>("{{#if items.size}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");

  JoinEmptyData e;  // items = {}
  auto r2 = injamm::engine<JoinEmptyData>("{{#if items.size}}Y{{else}}N{{/if}}").render(e);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "N");
}

TEST_CASE("size in compare", "[injamm][size][v7]") {
  SectionFilterData d;
  auto r = injamm::engine<SectionFilterData>("{{#if items.size == 4}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");

  auto r2 = injamm::engine<SectionFilterData>("{{#if items.size > 3}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "Y");

  auto r3 = injamm::engine<SectionFilterData>("{{#if items.size == 5}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "N");
}

TEST_CASE("size in section and inverted", "[injamm][size][v7]") {
  SectionFilterData d;
  auto r = injamm::engine<SectionFilterData>("{{#items.size}}Y{{else}}N{{/items.size}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");

  JoinEmptyData e;
  auto r2 = injamm::engine<JoinEmptyData>("{{#items.size}}Y{{else}}N{{/items.size}}").render(e);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "N");

  auto r3 = injamm::engine<JoinEmptyData>("{{^items.size}}E{{/items.size}}").render(e);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "E");

  auto r4 = injamm::engine<SectionFilterData>("{{^items.size}}E{{/items.size}}").render(d);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "");
}

TEST_CASE("size in partial", "[injamm][size][v7]") {
  /** partial 内の .size（root_fb_unproven でもルート型から解決される） */
  auto r = injamm::engine<SectionFilterData>(
               "{{#partialdef p}}{{items.size}}{{/partialdef}}{{>p}}")
               .render(SectionFilterData{});
  REQUIRE(r.has_value());
  CHECK(*r == "4");
}

TEST_CASE("size of size ref with dotted base in if", "[injamm][size][v7]") {
  DotSizeData d;
  auto r = injamm::engine<DotSizeData>("{{#if info.tags.size == 2}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");
}


TEST_CASE("unknown loop member falls back to root field", "[injamm][loop]") {
  /** 要素に loop フィールドが無くても、ルート型に loop.foo があれば解決される */
  RootOnlyLoopData d;
  auto r = injamm::engine<RootOnlyLoopData>("{{#items}}[{{loop.foo}}]{{/items}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "[ROOT][ROOT]");

  auto r2 = injamm::engine<RootOnlyLoopData>("{{#items}}{{#if loop.foo}}Y{{else}}N{{/if}}{{/items}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "YY");
}

TEST_CASE("if loop.foo resolves real field", "[injamm][loop][if]") {
  /** 未知 loop.* メンバーは実在フィールド走査にフォールバックする（要素内 loop.foo） */
  auto bc = injamm::engine<CmpLoopData>("{{#items}}{{#if loop.foo}}[{{name}}]{{else}}N{{/if}}{{/items}}");
  CmpLoopData d;
  auto r = bc.render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "[a][b]");

  CmpLoopData d2;
  d2.items[0].loop.foo.clear();
  d2.items[1].loop.foo.clear();
  auto r2 = injamm::engine<CmpLoopData>("{{#items}}{{#if loop.foo}}[{{name}}]{{else}}N{{/if}}{{/items}}").render(d2);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "NN");
}

// ---- forward_list（size() を持たないコンテナ）----


TEST_CASE("forward_list reverse take_last", "[section][filter]") {
  FlIntData d;
  /** reverse した列 (3,2,1) の末尾 2 要素 → 2,1 */
  auto out = injamm::engine<FlIntData>("{{#fl | reverse | take_last(2)}}{{this}}{{/fl}}").render(d);
  REQUIRE(out);
  CHECK(*out == "21");

  auto out2 = injamm::engine<FlIntData>("{{#fl | take_last(2)}}{{this}}{{/fl}}").render(d);
  REQUIRE(out2);
  CHECK(*out2 == "23");
}

TEST_CASE("forward_list size placeholder", "[injamm][size]") {
  FlIntData d;
  auto out = injamm::engine<FlIntData>("{{fl.size}}").render(d);
  REQUIRE(out);
  CHECK(*out == "3");

  auto out2 = injamm::engine<FlIntData>("{{#fl}}[{{fl.size}}]{{/fl}}").render(d);
  REQUIRE(out2);
  CHECK(*out2 == "[3][3][3]");
}

TEST_CASE("unordered containers with move-only elements", "[injamm]") {
  MoveOnlyMapData md;
  md.m.emplace("k1", MoveOnlyValue{"v1", nullptr});
  md.m.emplace("k2", MoveOnlyValue{"v2", nullptr});
  MoveOnlySetData sd;
  sd.s.insert(MoveOnlyValue{"s1", nullptr});
  sd.s.insert(MoveOnlyValue{"s2", nullptr});

  SECTION("forward map section compiles with move-only mapped value") {
    auto bc = injamm::engine<MoveOnlyMapData>("{{#m}}[{{name}}]{{/m}}");
    auto r  = bc.render(md);
    REQUIRE(r.has_value());
    REQUIRE(r->find("v1") != std::string::npos);
    REQUIRE(r->find("v2") != std::string::npos);
  }
  SECTION("reverse map section materializes iterators instead of copies") {
    auto bc = injamm::engine<MoveOnlyMapData>("{{#m | reverse}}[{{name}}]{{/m}}");
    auto r  = bc.render(md);
    REQUIRE(r.has_value());
    REQUIRE(r->find("v1") != std::string::npos);
    REQUIRE(r->find("v2") != std::string::npos);
  }
  SECTION("reverse set section materializes iterators instead of copies") {
    auto bc = injamm::engine<MoveOnlySetData>("{{#s}}[{{name}}]{{/s}}");
    auto r  = bc.render(sd);
    REQUIRE(r.has_value());
    REQUIRE(r->find("s1") != std::string::npos);
    REQUIRE(r->find("s2") != std::string::npos);
  }
}

// ---- join の NUL・制御文字区切り（固定長エスケープ → 明示バイト長出力）----

TEST_CASE("join separator with NUL and control chars", "[section][filter][v7]") {
  /** \0 \t \n を固定長エスケープで書ける。明示バイト長で append されるため
   *  NUL で出力が切断されないこと */
  auto r = injamm::engine<JoinStrData>("{{#items | join(\"a\\0b\")}}{{this}}{{/items}}").render(JoinStrData{});
  REQUIRE(r.has_value());
  std::string const nul_sep = std::string("a\0b", 3);
  CHECK(*r == (std::string("apple") + nul_sep + "banana" + nul_sep + "cherry"));

  auto r2 = injamm::engine<JoinStrData>("{{#items | join(\"\\t\")}}{{this}}{{/items}}").render(JoinStrData{});
  REQUIRE(r2.has_value());
  CHECK(*r2 == "apple\tbanana\tcherry");

  auto r3 = injamm::engine<JoinStrData>("{{#items | join(\"\\n\")}}{{this}}{{/items}}").render(JoinStrData{});
  REQUIRE(r3.has_value());
  CHECK(*r3 == "apple\nbanana\ncherry");
}

// ---- 参照解決の優先順位（canonical 頖）の衝突テスト ----

/** @brief 自己参照セクション内の同名変数は束縛（現在要素）を優先する（NTTP と同一） */
TEST_CASE("binding priority over root field", "[injamm][loop][v7]") {
  AtSectionElseData d;  // items = {"a", "b", "c"}
  auto r = injamm::engine<AtSectionElseData>("{{#items}}[{{items}}]{{/items}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "[a][b][c]");
}


TEST_CASE("loop metadata wins over user field collision", "[injamm][loop][v7]") {
  MetaShadowData d;
  /** loop.parent.index は親メタ（0/1）、loop.index は現メタ、index はユーザーフィールド */
  auto r = injamm::engine<MetaShadowData>(
               "{{#tags}}{{#elems}}[{{loop.parent.index}}:{{loop.index}}:{{index}}]{{/elems}}{{/tags}}")
               .render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "[0:0:USER][0:1:USER][1:0:A]");
}


TEST_CASE("compare with size rhs", "[injamm][compare][size][v7]") {
  CmpSizeRhsData d;
  auto r = injamm::engine<CmpSizeRhsData>("{{#if qty == tags.size}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");

  CmpSizeRhsData d2{2};
  auto r2 = injamm::engine<CmpSizeRhsData>("{{#if qty == tags.size}}Y{{else}}N{{/if}}").render(d2);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "N");

  auto r3 = injamm::engine<CmpSizeRhsData>("{{#if qty != tags.size}}Y{{else}}N{{/if}}").render(d2);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "Y");
}

/** @brief 文字列 LHS と浮動小数リテラル RHS（VM/AOT 同一規則） */
TEST_CASE("compare string lhs with float literal rhs", "[injamm][compare][v7]") {
  CmpFloatStrData d;  // price=1.5, text="1.5"
  auto r = injamm::engine<CmpFloatStrData>("{{#if text != 2.5}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");

  auto r2 = injamm::engine<CmpFloatStrData>("{{#if text == 1.5}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "Y");
}

/** @brief 256 を超える block ネスト（深さ爆発 DoS）は拒否する */
TEST_CASE("bytecode v7 deep block nesting rejected", "[bytecode_io][v7][error]") {
  constexpr int         n = 300;
  std::stringstream     ss;
  constexpr char        magic[] = {'I', 'J', 'B', 'C'};
  ss.write(magic, 4);
  injamm::detail::write_u32_le(ss, injamm::detail::bytecode_version);
  ss.put(0);                            // is_simple
  injamm::detail::write_u64_le(ss, 0);  // literal_total_size
  injamm::detail::write_u64_le(ss, 2 * n + 1);  // instruction count
  for (int i = 0; i < n; ++i) {
    ss.put(static_cast<char>(injamm::detail::bc_opcode::emit_section));
    injamm::detail::write_u32_le(ss, static_cast<std::uint32_t>(2 * n));  // 前方ジャンプ（halt へ）
    injamm::detail::write_u32_le(ss, 0);                                  // var index 0
    injamm::detail::write_u32_le(ss, 0);
  }
  for (int i = 0; i < n; ++i) {
    ss.put(static_cast<char>(injamm::detail::bc_opcode::emit_end));
    injamm::detail::write_u32_le(ss, 0);
    injamm::detail::write_u32_le(ss, 0);
    injamm::detail::write_u32_le(ss, 0);
  }
  ss.put(static_cast<char>(injamm::detail::bc_opcode::halt));
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u64_le(ss, 0);  // literal count
  injamm::detail::write_u64_le(ss, 1);  // var_ref count
  injamm::detail::write_string(ss, "items");
  ss.put(0);  // has_dot
  ss.put(0);  // is_loop_parent
  ss.put(0);  // compare_rhs_kind
  injamm::detail::write_string(ss, "");
  ss.put(0);  // compare_rhs_has_dot
  ss.put(0);  // compare_rhs_root
  injamm::detail::write_u64_le(ss, 0);  // compare_rhs_float
  ss.put(0);  // filter_flags
  ss.put(0);  // is_size_ref
  ss.put(0);  // binding_first
  ss.put(0);  // is_explicit_root
  ss.put(0);  // section_op_count
  injamm::detail::write_u64_le(ss, 0);  // string filters
  injamm::detail::write_u64_le(ss, 0);  // int filters
  injamm::detail::write_u64_le(ss, 0);  // float filters
  injamm::detail::write_u64_le(ss, 0);  // filter order count
  ss.put(0);                            // root_fallback
  injamm::detail::write_u64_le(ss, 0);  // partial count
  auto data = ss.str();

  auto bytes = std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(data.data()), data.size());
  auto result = injamm::load_bytecode<BcRootData>(bytes);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}



TEST_CASE("compare optional lhs", "[injamm][compare][v7]") {
  CmpOptData d;
  auto r = injamm::engine<CmpOptData>("{{#if opt == 3}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");

  auto r2 = injamm::engine<CmpOptData>("{{#if opt == 4}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "N");

  auto r3 = injamm::engine<CmpOptData>("{{#if os == \"x\"}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "Y");

  auto r4 = injamm::engine<CmpOptData>("{{#if empty == 1}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "N");
}


TEST_CASE("compare unsigned lhs", "[injamm][compare][v7]") {
  CmpUnsignedData d;
  /** 2^63 は long long へのキャストで負になる → 旧実装は 0 より大きくないと誤判定 */
  auto r = injamm::engine<CmpUnsignedData>("{{#if big > 0}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");

  auto r2 = injamm::engine<CmpUnsignedData>("{{#if big == 9223372036854775808}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "Y");  // int 範囲外の正値は unsigned 64bit リテラルとして厳密比較する

  auto r3 = injamm::engine<CmpUnsignedData>("{{#if small == 3}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "Y");

  auto r4 = injamm::engine<CmpUnsignedData>("{{#if small != 4}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "Y");

  /** 符号付き 0 vs unsigned 64bit 最大値: 0 < UINT64_MAX は真（桁落ち防止） */
  auto r5 = injamm::engine<CmpUnsignedData>("{{#if zero < umax}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r5.has_value());
  CHECK(*r5 == "Y");

  auto r6 = injamm::engine<CmpUnsignedData>("{{#if umax > zero}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r6.has_value());
  CHECK(*r6 == "Y");

  /** unsigned 64bit 同士（両方 LLONG_MAX 超）も桁落ちしない */
  auto r7 = injamm::engine<CmpUnsignedData>("{{#if umax > big}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r7.has_value());
  CHECK(*r7 == "Y");

  auto r8 = injamm::engine<CmpUnsignedData>("{{#if umax == umax}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r8.has_value());
  CHECK(*r8 == "Y");
}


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

}  // namespace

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
