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

  auto out3 = injamm::engine<FlIntData>("{{#if fl}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(out3);
  CHECK(*out3 == "N");
}

struct HoistChild {
  std::vector<int> vals;
};
template <>
struct glz::meta<HoistChild> {
  static constexpr auto value = glz::object("vals", &HoistChild::vals);
};

/** @brief rbegin/rend を持たない map_like（bwd フォールバックの temp 経路を決定的に通す） */
struct NoRbeginMap {
  using key_type    = std::string;
  using mapped_type = int;
  using value_type  = std::pair<const std::string, int>;
  std::map<std::string, int> data{{"a", 1}, {"b", 2}, {"c", 3}};
  std::size_t                size() const noexcept { return data.size(); }
  bool                       empty() const noexcept { return data.empty(); }
  auto                       begin() const noexcept { return data.begin(); }
  auto                       end() const noexcept { return data.end(); }
};

/** @brief rbegin/rend を持たない set_like（bwd フォールバックの temp 経路を決定的に通す） */
struct NoRbeginSet {
  using value_type = int;
  std::set<int> data{1, 2, 3};
  std::size_t   size() const noexcept { return data.size(); }
  bool          empty() const noexcept { return data.empty(); }
  auto          begin() const noexcept { return data.begin(); }
  auto          end() const noexcept { return data.end(); }
};

struct HoistRefl {
  int a{1};
  int b{2};
  int c{3};
};
template <>
struct glz::meta<HoistRefl> {
  static constexpr auto value = glz::object("a", &HoistRefl::a, "b", &HoistRefl::b, "c", &HoistRefl::c);
};

struct HoistSectionData {
  std::map<std::string, int>          mp{{"a", 1}, {"b", 2}, {"c", 3}};
  std::set<int>                       st{1, 2, 3};
  std::forward_list<int>              fl{1, 2, 3};
  std::vector<int>                    vec{1, 2, 3};
  std::map<std::string, HoistChild>   nested{{"x", {{1, 2}}}, {"y", {{3}}}};
  std::map<std::string, int>          empty_mp{};
  NoRbeginMap                         nordmap{};
  NoRbeginSet                         nordset{};
  HoistRefl                           refl{};
};
template <>
struct glz::meta<HoistSectionData> {
  static constexpr auto value = glz::object("mp", &HoistSectionData::mp, "st", &HoistSectionData::st, "fl", &HoistSectionData::fl,
                                            "vec", &HoistSectionData::vec, "nested", &HoistSectionData::nested,
                                            "empty_mp", &HoistSectionData::empty_mp, "nordmap", &HoistSectionData::nordmap,
                                            "nordset", &HoistSectionData::nordset, "refl", &HoistSectionData::refl);
};

TEST_CASE("section child_exec reuse parity for map/set/forward_list", "[injamm][section][hoist]") {
  HoistSectionData d;
  auto check = [&](std::string_view tmpl, std::string_view expected) {
    auto r = injamm::engine<HoistSectionData>(std::string(tmpl)).render(d);
    REQUIRE(r.has_value());
    CHECK(*r == expected);
  };
  check("{{#mp}}{{loop.index}}/{{loop.size}}:{{loop.key}}={{this}};{{/mp}}", "0/3:a=1;1/3:b=2;2/3:c=3;");
  check("{{#mp | reverse}}{{loop.index}}/{{loop.size}}:{{loop.key}}={{this}};{{/mp}}", "0/3:c=3;1/3:b=2;2/3:a=1;");
  check("{{#mp}}{{#if loop.index == 1}}{{#continue}}{{/if}}{{loop.key}}{{/mp}}", "ac");
  check("{{#mp | join(\"|\")}}{{loop.key}}={{this}}{{/mp}}", "a=1|b=2|c=3");
  check("{{#mp}}[{{mp}}]{{/mp}}", "[1][2][3]");
  check("{{#mp | take(0)}}X{{/mp}}", "");
  check("{{#empty_mp}}X{{/empty_mp}}", "");
  check("{{^empty_mp}}E{{/empty_mp}}", "E");
  check("{{#st}}{{loop.index}}/{{loop.size}}:{{this}};{{/st}}", "0/3:1;1/3:2;2/3:3;");
  check("{{#st | reverse}}{{loop.index}}/{{loop.size}}:{{this}};{{/st}}", "0/3:3;1/3:2;2/3:1;");
  check("{{#st | join(\",\")}}{{this}}{{/st}}", "1,2,3");
  check("{{#st}}[{{st}}]{{/st}}", "[1][2][3]");
  check("{{#st | take(0)}}X{{/st}}", "");
  check("{{#fl}}{{loop.index}}/{{loop.size}}:{{this}};{{/fl}}", "0/3:1;1/3:2;2/3:3;");
  check("{{#fl | reverse | take(2)}}{{loop.index}}/{{loop.size}}:{{this}};{{/fl}}", "0/2:3;1/2:2;");
  check("{{#fl}}{{#if loop.index == 1}}{{#continue}}{{/if}}{{this}}{{/fl}}", "13");
  check("{{#fl}}[{{fl}}]{{/fl}}", "[1][2][3]");
  check("{{#nested}}{{#vals}}{{loop.parent.key}}:{{nested.vals.size}}/{{this}};{{/vals}}{{/nested}}",
        "x:2/1;x:2/2;y:1/3;");
  check("{{#nordmap | reverse}}{{loop.key}}={{this}};{{/nordmap}}", "c=3;b=2;a=1;");
  check("{{#nordmap | take(0)}}X{{/nordmap}}", "");
  check("{{#nordset | reverse}}{{this}};{{/nordset}}", "3;2;1;");
  check("{{#nordset | take(0)}}X{{/nordset}}", "");
  check("{{#refl | reverse | join(\",\")}}{{this}}{{/refl}}", "3,2,1");
  check("{{#refl}}{{#if loop.index == 1}}{{#continue}}{{/if}}{{loop.key}}={{this}};{{/refl}}", "a=1;c=3;");
  check("{{#refl}}{{loop.index}}{{#if loop.index == 1}}{{#break}}{{/if}},{{/refl}}", "0,1");
  check("{{#refl | take(0)}}X{{/refl}}", "");
}

TEST_CASE("section simple body flag is precomputed and round-tripped", "[injamm][section][bytecode_io]") {
  HoistSectionData d;
  auto eng = injamm::engine<HoistSectionData>("{{#mp}}X{{/mp}}{{#mp}}{{#if loop.key}}Y{{/if}}{{/mp}}");
  auto simple_ops = [](injamm::detail::bytecode const& bc) {
    std::vector<bool> flags;
    for (auto const& ins : bc.instructions) {
      if (ins.op == injamm::detail::bc_opcode::emit_section) flags.push_back(ins.section_simple);
    }
    return flags;
  };
  auto flags = simple_ops(eng.get_bytecode());
  REQUIRE(flags.size() == 2);
  CHECK(flags[0]);
  CHECK_FALSE(flags[1]);

  auto r = eng.render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "XXXYYY");

  std::vector<std::uint8_t> bytes;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), bytes) == injamm::error_code::none);
  auto loaded = injamm::load_bytecode<HoistSectionData>(std::span<std::uint8_t const>{bytes});
  REQUIRE(loaded.has_value());
  auto loaded_flags = simple_ops(*loaded);
  REQUIRE(loaded_flags.size() == 2);
  CHECK(loaded_flags[0]);
  CHECK_FALSE(loaded_flags[1]);
  auto r2 = injamm::engine<HoistSectionData>(std::move(*loaded)).render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "XXXYYY");

  auto filtered = injamm::engine<HoistSectionData>("{{#mp | take(2)}}X{{/mp}}");
  auto fflags   = simple_ops(filtered.get_bytecode());
  REQUIRE(fflags.size() == 1);
  CHECK(fflags[0]);
  auto r3 = filtered.render(d);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "XX");

  // ct_is_vector_like の張る高速パス（literal + litvar）と非単純ボディ
  auto vec_simple = injamm::engine<HoistSectionData>("{{#vec}}[{{vec}}]{{/vec}}");
  auto vflags     = simple_ops(vec_simple.get_bytecode());
  REQUIRE(vflags.size() == 1);
  CHECK(vflags[0]);
  auto vr = vec_simple.render(d);
  REQUIRE(vr.has_value());
  CHECK(*vr == "[1][2][3]");
  auto vec_cond = injamm::engine<HoistSectionData>("{{#vec}}{{#if vec}}Y{{/if}}{{/vec}}");
  auto cflags   = simple_ops(vec_cond.get_bytecode());
  REQUIRE(cflags.size() == 1);
  CHECK_FALSE(cflags[0]);

  // NTTP to_bytecode でも同じフラグが再計算される
  {
    auto constexpr tmpl = injamm::fixed_string("{{#vec}}[{{vec}}]{{/vec}}");
    auto ct             = injamm::render<tmpl>(d);
    REQUIRE(ct.has_value());
    CHECK(*ct == "[1][2][3]");
    using D = injamm::detail::nttp_render_data<tmpl, false, false, HoistSectionData>;
    auto ct_bc = injamm::detail::to_bytecode(D::ct_bc);
    auto nflags = simple_ops(ct_bc);
    REQUIRE(nflags.size() == 1);
    CHECK(nflags[0]);
  }

  // partial 内の単純セクションもコンパイル時と .bc ロード後の両方でフラグが立つ
  {
    auto peng = injamm::engine<HoistSectionData>(
        "{{#partialdef p}}{{#vec}}[{{vec}}]{{/vec}}{{/partialdef}}{{>p}}");
    auto pr = peng.render(d);
    REQUIRE(pr.has_value());
    CHECK(*pr == "[1][2][3]");
    REQUIRE_FALSE(peng.get_bytecode().partial_entries.empty());
    auto pbc = peng.get_bytecode().partial_entries[0].bc;
    REQUIRE(pbc);
    auto pflags = simple_ops(*pbc);
    REQUIRE(pflags.size() == 1);
    CHECK(pflags[0]);

    std::vector<std::uint8_t> pbytes;
    REQUIRE(injamm::save_bytecode(peng.get_bytecode(), pbytes) == injamm::error_code::none);
    auto ploaded = injamm::load_bytecode<HoistSectionData>(std::span<std::uint8_t const>{pbytes});
    REQUIRE(ploaded.has_value());
    REQUIRE_FALSE(ploaded->partial_entries.empty());
    auto lpbc = ploaded->partial_entries[0].bc;
    REQUIRE(lpbc);
    auto lpflags = simple_ops(*lpbc);
    REQUIRE(lpflags.size() == 1);
    CHECK(lpflags[0]);
    auto pr2 = injamm::engine<HoistSectionData>(std::move(*ploaded)).render(d);
    REQUIRE(pr2.has_value());
    CHECK(*pr2 == "[1][2][3]");
  }
}

struct CopyFilterData {
  std::string              name{"alpha"};
  std::vector<std::string> items{"a", "b"};
};
template <>
struct glz::meta<CopyFilterData> {
  static constexpr auto value = glz::object("name", &CopyFilterData::name, "items", &CopyFilterData::items);
};

TEST_CASE("bytecode copy and move rebind filter and section views", "[injamm][bytecode_io][copy]") {
  CopyFilterData const d;
  std::string const     expected = "XlphX|a|b";
  auto make_eng = [] {
    return injamm::engine<CopyFilterData>("{{ name | replace(\"a\",\"X\") }}|{{#items | join(\"|\")}}{{this}}{{/items}}");
  };
  auto check = [&](auto const& r) {
    REQUIRE(r.has_value());
    CHECK(*r == expected);
  };

  {
    auto orig   = make_eng();
    auto copied = orig;
    auto moved  = std::move(orig);
    check(copied.render(d));
    check(moved.render(d));

    auto copy_assigned = make_eng();
    copy_assigned      = copied;
    check(copy_assigned.render(d));
    auto move_assigned = make_eng();
    move_assigned      = std::move(copy_assigned);
    check(move_assigned.render(d));
  }

  // copy/move 元を破棄した後も文字列ビューが元オブジェクトの旧ストレージを指さない
  {
    std::optional<injamm::engine<CopyFilterData>> copied_later;
    std::optional<injamm::engine<CopyFilterData>> moved_later;
    {
      auto orig = make_eng();
      copied_later.emplace(orig);
      moved_later.emplace(std::move(orig));
      REQUIRE(copied_later.has_value());
      REQUIRE(moved_later.has_value());
    }
    check(copied_later->render(d));
    check(moved_later->render(d));

    std::optional<injamm::engine<CopyFilterData>> copy_assigned_later;
    std::optional<injamm::engine<CopyFilterData>> move_assigned_later;
    {
      auto src = make_eng();
      copy_assigned_later.emplace(make_eng());
      *copy_assigned_later = src;
      move_assigned_later.emplace(make_eng());
      *move_assigned_later = std::move(src);
    }
    check(copy_assigned_later->render(d));
    check(move_assigned_later->render(d));
  }

  {
    auto peng  = injamm::engine<CopyFilterData>(
        "{{#partialdef p}}{{ name | replace(\"a\",\"X\") }}|{{#items | join(\"|\")}}{{this}}{{/items}}{{/partialdef}}{{>p}}");
    auto pcopy = peng;
    auto pmove = std::move(peng);
    check(pcopy.render(d));
    check(pmove.render(d));

    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(pmove.get_bytecode(), bytes) == injamm::error_code::none);
    auto loaded = injamm::load_bytecode<CopyFilterData>(std::span<std::uint8_t const>{bytes});
    REQUIRE(loaded.has_value());
    auto loaded_copy = *loaded;
    auto loaded_move = std::move(*loaded);
    check(injamm::engine<CopyFilterData>(std::move(loaded_copy)).render(d));
    check(injamm::engine<CopyFilterData>(std::move(loaded_move)).render(d));
  }

  {
    auto err_eng   = injamm::engine<CopyFilterData>("{{> missing}}");
    auto moved_err = std::move(err_eng);
    auto r         = moved_err.render(d);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().ec == injamm::error_code::unknown_key);
    CHECK(r.error().custom_error_message == "missing");
  }

  // 複数 join の区切り追加で literals が再確保されても先行ビューがダングリングしない
  {
    auto constexpr join_tmpl = injamm::fixed_string(
        "{{#items | join(\",\")}}{{this}}{{/items}}|{{#items | join(\"-\")}}{{this}}{{/items}}");
    auto ct = injamm::render<join_tmpl>(d);
    REQUIRE(ct.has_value());
    CHECK(*ct == "a,b|a-b");
    using JD = injamm::detail::nttp_render_data<join_tmpl, false, false, CopyFilterData>;
    auto jbc   = injamm::detail::to_bytecode(JD::ct_bc);
    auto moved = std::move(jbc);
    auto eng   = injamm::engine<CopyFilterData>(std::move(moved));
    auto r     = eng.render(d);
    REQUIRE(r.has_value());
    CHECK(*r == "a,b|a-b");
    auto copied = eng;
    auto r2     = copied.render(d);
    REQUIRE(r2.has_value());
    CHECK(*r2 == "a,b|a-b");
  }
}

struct FilterEdgeData {
  std::string s;
};
template <>
struct glz::meta<FilterEdgeData> {
  static constexpr auto value = glz::object("s", &FilterEdgeData::s);
};

TEST_CASE("filter fast path edge semantics", "[injamm][filter]") {
  auto check = [](std::string_view tmpl, std::string input, std::string_view expected) {
    FilterEdgeData d{std::move(input)};
    auto           r = injamm::engine<FilterEdgeData>(std::string(tmpl)).render(d);
    REQUIRE(r.has_value());
    CHECK(*r == expected);
  };

  check("{{s | numify}}", "1.5e3", "1,500");
  check("{{s | numify}}", "-9223372036854775808", "-9,223,372,036,854,775,808");
  check("{{s | neg}}", "-9223372036854775808", "9223372036854775808");
  check("{{s | neg}}", "0", "-0");
  check("{{s | zerofill(25)}}", "-9223372036854775808", std::string("-") + std::string(5, '0') + "9223372036854775808");
  check("{{s | replace(\"\", \"X\")}}", "a\nb", "a b");
  check("{{s | replace(\"zz\", \"X\")}}", "abc", "abc");
  check("{{s | replace(\"ab\", \"X\")}}", "ababab", "XXX");
  check("{{s | urlencode}}", "abc-_.~", "abc-_.~");
  check("{{s | urlencode}}", "a b", "a%20b");
  check("{{s | indent(4)}}", "abc", "abc");
  check("{{s | repeat(7)}}", "ab", "ababababababab");
  check("{{s | repeat(0)}}", "ab", "");
  check("{{s | repeat(1)}}", "ab", "ab");
  {
    FilterEdgeData d{std::string("x")};
    auto           r = injamm::engine<FilterEdgeData>("{{s | repeat(10000)}}").render(d);
    REQUIRE(r.has_value());
    CHECK(r->size() == 10000);
    CHECK(r->front() == 'x');
    CHECK(r->back() == 'x');
  }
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


