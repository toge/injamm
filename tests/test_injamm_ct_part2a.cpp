#include "injamm.hpp"
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <climits>
#include <forward_list>
#include <glaze/glaze.hpp>
#include <map>
#include <optional>
#include <set>
#include <vector>

#include "test_injamm_ct_shared.hpp"

TEST_CASE("ct_trim_blocks removes newline after }}", "[injamm][ct][whitespace]") {
  CtUser user{"Alice", 30};
  auto   r = injamm::render<"a{{name}}\nb", true>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "aAliceb");
}

TEST_CASE("ct_trim_blocks does nothing when no newline follows", "[injamm][ct][whitespace]") {
  CtUser user{"Alice", 30};
  auto   r = injamm::render<"{{name}}{{age}}", true>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice30");
}

TEST_CASE("ct_trim_blocks with section open/close", "[injamm][ct][whitespace]") {
  CtBoolData data{true};
  auto       r = injamm::render<"x{{#flag}}\ny\n{{/flag}}z", true>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "xy\nz");
}

struct CtTrimElseData {
  bool flag = false;
  std::vector<int> items{1, 2};
};

template <>
struct glz::meta<CtTrimElseData> {
  static constexpr auto value = glz::object("flag", &CtTrimElseData::flag, "items", &CtTrimElseData::items);
};

TEST_CASE("trim_blocks after else matches the VM", "[injamm][ct][whitespace]") {
  CtTrimElseData data;
  auto check = [&]<injamm::fixed_string Tmpl, bool Trim = true, bool Lstrip = false>(std::string_view expected) {
    auto vm = injamm::engine<CtTrimElseData>(Tmpl.data, Trim, Lstrip).render(data);
    auto ct = injamm::render<Tmpl, Trim, Lstrip>(data);
    REQUIRE(vm.has_value());
    REQUIRE(ct.has_value());
    CHECK(*vm == expected);
    CHECK(*ct == *vm);
  };
  check.operator()<"{{#if flag}}A{{else}}\nB{{/if}}">("B");
  check.operator()<"{{#flag}}A{{else}}\r\nB{{/flag}}">("B");
  check.operator()<"{{#flag}}A{{else}}\rB{{/flag}}">("B");

  check.operator()<"{{#exists flag}}A{{else}}\nB{{/exists}}">("B");

  check.operator()<"{{#items}}{{#loop.is_first}}A{{else}}\nB{{/loop.is_first}}{{/items}}">("AB");
  check.operator()<"{{#items}}{{^loop.is_first}}A{{else}}\nB{{/loop.is_first}}{{/items}}">("BA");
  check.operator()<"{{#if flag}}A{{else}}\nB{{/if}}", false>("\nB");
  check.operator()<"{{#flag}}A{{else}}B{{/flag}}">("B");
  check.operator()<"{{#flag}}A{{else}} \nB{{/flag}}">(" \nB");
  check.operator()<"{{#flag}}A{{else}}\n\nB{{/flag}}">("\nB");
  check.operator()<"{{#flag}}A{{else}}\n  B\n  {{/flag}}", true, true>("  B\n");
  data.flag = true;
  check.operator()<"{{^flag}}A{{else}}\nB{{/flag}}">("B");
}

TEST_CASE("ct_lstrip_blocks strips whitespace before section open", "[injamm][ct][whitespace]") {
  CtBoolData data{true};
  auto       r = injamm::render<"a\n  {{#flag}}y{{/flag}}", false, true>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "a\ny");
}

TEST_CASE("ct_lstrip_blocks strips whitespace before section close", "[injamm][ct][whitespace]") {
  CtBoolData data{true};
  auto       r = injamm::render<"{{#flag}}y\n  {{/flag}}", false, true>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "y\n");
}

TEST_CASE("ct_lstrip_blocks does not affect expression tags", "[injamm][ct][whitespace]") {
  CtUser user{"Alice", 30};
  auto   r = injamm::render<"  {{name}}  {{age}}", false, true>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "  Alice  30");
}

TEST_CASE("ct_trim_lstrip_blocks combined", "[injamm][ct][whitespace]") {
  CtBoolData data{true};
  auto       r = injamm::render<"{{#flag}}\n  y\n{{/flag}}", true, true>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "  y\n");
}

// ---- FrozenString NTTP テスト（frozenchars 利用時のみ）----

#ifdef INJAMM_HAS_FROZENCHARS
#include <frozenchars/literals.hpp>

TEST_CASE("FrozenString basic placeholder (constexpr variable)", "[injamm][ct][frozen]") {
  using namespace frozenchars::literals;
  auto constexpr tmpl = "{{name}}"_fs;
  CtUser user{"alice", 30};
  auto   r = injamm::render<tmpl>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "alice");
}

TEST_CASE("FrozenString literal NTTP", "[injamm][ct][frozen]") {
  using namespace frozenchars::literals;
  auto constexpr tmpl = "Hello {{name}}! You are {{age}}."_fs;
  CtUser user{"Bob", 25};
  auto   r = injamm::render<tmpl>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Hello Bob! You are 25.");
}

TEST_CASE("FrozenString HTML escape", "[injamm][ct][frozen]") {
  using namespace frozenchars::literals;
  auto constexpr tmpl = "{{name}}"_fs;
  CtUser user{"<b>alice</b>", 30};
  auto   r = injamm::render<tmpl>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "&lt;b&gt;alice&lt;/b&gt;");
}

TEST_CASE("FrozenString raw output {{{var}}}", "[injamm][ct][frozen]") {
  using namespace frozenchars::literals;
  auto constexpr tmpl = "{{{name}}}"_fs;
  CtUser user{"<b>alice</b>", 30};
  auto   r = injamm::render<tmpl>(user);
  REQUIRE(r.has_value());
  CHECK(*r == "<b>alice</b>");
}

TEST_CASE("FrozenString section", "[injamm][ct][frozen]") {
  using namespace frozenchars::literals;
  auto constexpr tmpl = "{{#users}}{{name}}-{{age}}/{{/users}}"_fs;
  CtUsersData data{{{"a", 1}, {"b", 2}}};
  auto        r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "a-1/b-2/");
}

TEST_CASE("FrozenString inverted section", "[injamm][ct][frozen]") {
  using namespace frozenchars::literals;
  auto constexpr tmpl = "{{^flag}}no{{/flag}}"_fs;
  auto r1             = injamm::render<tmpl>(CtBoolData{false});
  REQUIRE(r1.has_value());
  CHECK(*r1 == "no");
  auto r2 = injamm::render<tmpl>(CtBoolData{true});
  REQUIRE(r2.has_value());
  CHECK(*r2 == "");
}

TEST_CASE("FrozenString @index loop", "[injamm][ct][frozen]") {
  using namespace frozenchars::literals;
  auto constexpr tmpl = "{{#users}}{{loop.index}}{{/users}}"_fs;
  CtUsersData data{{{"a", 1}, {"b", 2}}};
  auto        r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "01");
}

TEST_CASE("FrozenString nested path", "[injamm][ct][frozen]") {
  using namespace frozenchars::literals;
  auto constexpr tmpl = "{{founder.name}}"_fs;
  CtCompany ctx{"Acme", {"Alice", {"NYC", "USA"}}};
  auto      r = injamm::render<tmpl>(ctx);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice");
}

TEST_CASE("FrozenString if/else", "[injamm][ct][frozen]") {
  using namespace frozenchars::literals;
  auto constexpr tmpl = "{{#if age}}A{{else}}B{{/if}}"_fs;
  auto r1             = injamm::render<tmpl>(CtIfData{"t", 20});
  REQUIRE(r1.has_value());
  CHECK(*r1 == "A");
  auto r2 = injamm::render<tmpl>(CtIfData{"t", 0});
  REQUIRE(r2.has_value());
  CHECK(*r2 == "B");
}

TEST_CASE("FrozenString @var expansion", "[injamm][ct][frozen][atvar]") {
  using namespace frozenchars::literals;
  auto constexpr tmpl = "Hello {{@var(f)}}!"_fs;
  auto constexpr vk   = "f"_fs;
  auto constexpr vv   = "name"_fs;
  CtUser user{"alice", 30};
  auto   result = injamm::render<tmpl, vk, vv>(user);
  REQUIRE(result.has_value());
  CHECK(*result == "Hello alice!");
}

TEST_CASE("FrozenString @var recursive expansion", "[injamm][ct][frozen][atvar]") {
  using namespace frozenchars::literals;
  auto constexpr tmpl = "{{@var(a)}}"_fs;
  auto constexpr ka   = "a"_fs;
  auto constexpr va   = "@var(b)"_fs;
  auto constexpr kb   = "b"_fs;
  auto constexpr vb   = "name"_fs;
  CtUser user{"alice", 30};
  auto   result = injamm::render<tmpl, ka, va, kb, vb>(user);
  REQUIRE(result.has_value());
  CHECK(*result == "alice");
}

#endif  // INJAMM_HAS_FROZENCHARS

// ---- CT 配列インデックステスト用データ型 ----





TEST_CASE("ct_array_index_first", "[injamm][ct][array_index]") {
  auto constexpr tmpl = injamm::fixed_string("{{guests.0}}");
  CtParty data{{"Jeff", "Tom", "Patrick"}, {}, "Party"};
  auto    r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Jeff");
}

TEST_CASE("ct_array_index_mid", "[injamm][ct][array_index]") {
  auto constexpr tmpl = injamm::fixed_string("{{guests.1}}");
  CtParty data{{"Jeff", "Tom", "Patrick"}, {}, "Party"};
  auto    r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Tom");
}

TEST_CASE("ct_array_index_last", "[injamm][ct][array_index]") {
  auto constexpr tmpl = injamm::fixed_string("{{guests.2}}");
  CtParty data{{"Jeff", "Tom", "Patrick"}, {}, "Party"};
  auto    r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Patrick");
}

TEST_CASE("ct_array_index_out_of_bounds", "[injamm][ct][array_index]") {
  auto constexpr tmpl = injamm::fixed_string("{{guests.99}}");
  CtParty data{{"Jeff", "Tom", "Patrick"}, {}, "Party"};
  auto    r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("ct_array_index_nested_field", "[injamm][ct][array_index]") {
  auto constexpr tmpl = injamm::fixed_string("{{members.1.name}}");
  CtParty data{{}, {{"Alice"}, {"Bob"}, {"Charlie"}}, ""};
  auto    r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Bob");
}

TEST_CASE("ct_array_index_raw", "[injamm][ct][array_index]") {
  auto constexpr tmpl = injamm::fixed_string("{{{guests.0}}}");
  CtParty data{{"<Jeff>", "<Tom>"}, {}, ""};
  auto    r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "<Jeff>");
}

TEST_CASE("ct_array_index_with_literal", "[injamm][ct][array_index]") {
  auto constexpr tmpl = injamm::fixed_string("Hello {{guests.1}}!");
  CtParty data{{"Jeff", "Tom", "Patrick"}, {}, "Party"};
  auto    r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Hello Tom!");
}

TEST_CASE("ct_array_index_empty_vec", "[injamm][ct][array_index]") {
  auto constexpr tmpl = injamm::fixed_string("{{guests.0}}");
  CtParty data{{}, {}, ""};
  auto    r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("ct_array_index_nested_deep", "[injamm][ct][array_index]") {
  auto constexpr tmpl = injamm::fixed_string("{{members.0.name}}-{{members.1.name}}");
  CtParty data{{}, {{"Alice"}, {"Bob"}}, ""};
  auto    r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice-Bob");
}

TEST_CASE("ct_array_index_in_if", "[injamm][ct][array_index]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if guests.1}}has_second{{/if}}");
  CtParty data{{"Jeff", "Tom", "Patrick"}, {}, "Party"};
  auto    r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "has_second");
}

TEST_CASE("ct_array_index_in_if_empty", "[injamm][ct][array_index]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if guests.0}}has_first{{/if}}");
  CtParty data{{}, {}, ""};
  auto    r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("ct_string_size", "[injamm][ct][string_size]") {
  auto constexpr tmpl = injamm::fixed_string("Title length: {{title.size}}");
  CtParty data{{"Jeff", "Tom"}, {}, "Party"};
  auto    r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Title length: 5");
}

TEST_CASE("ct_string_size_mixed", "[injamm][ct][string_size]") {
  auto constexpr tmpl = injamm::fixed_string("{{title.size}} vs {{guests.size}}");
  CtParty data{{"Jeff", "Tom", "Patrick"}, {}, "Party"};
  auto    r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "5 vs 3");
}

TEST_CASE("ct_trim_blocks single var with no newline", "[injamm][ct][whitespace]") {
  CtUser user{"Alice", 30};
  SECTION("single var only") {
    auto r = injamm::render<"{{name}}", true>(user);
    REQUIRE(r.has_value());
    CHECK(*r == "Alice");
  }
  SECTION("two vars with no newlines, explicit false flags") {
    auto r = injamm::render<"{{name}}{{age}}", false, false>(user);
    REQUIRE(r.has_value());
    CHECK(*r == "Alice30");
  }
  SECTION("two vars with trim_blocks=true") {
    auto r = injamm::render<"{{name}}{{age}}", true>(user);
    REQUIRE(r.has_value());
    CHECK(*r == "Alice30");
  }
  SECTION("two vars with trim_blocks=true, explicit false lstrip") {
    auto r = injamm::render<"{{name}}{{age}}", true, false>(user);
    REQUIRE(r.has_value());
    CHECK(*r == "Alice30");
  }
}

// ---- bind（コンテナ直接バインド）テスト ----

TEST_CASE("CT: bind - vector of strings", "[injamm][ct][bind]") {
  std::vector<std::string> items = {"apple", "banana", "cherry"};
  auto                     res   = injamm::render<"{{#items}}{{this}} {{/items}}">(injamm::bind<"items">(items));
  REQUIRE(res);
  CHECK(*res == "apple banana cherry ");
}

TEST_CASE("CT: bind - vector of structs", "[injamm][ct][bind]") {
  std::vector<CtUser> users = {{"Alice", 30}, {"Bob", 25}};
  auto                res   = injamm::render<"{{#users}}{{name}}:{{age}} {{/users}}">(injamm::bind<"users">(users));
  REQUIRE(res);
  CHECK(*res == "Alice:30 Bob:25 ");
}

TEST_CASE("CT: bind - map", "[injamm][ct][bind]") {
  std::map<std::string, int> scores = {{"math", 90}, {"english", 85}};
  auto                       res    = injamm::render<"{{#scores}}{{loop.key}}={{this}} {{/scores}}">(injamm::bind<"scores">(scores));
  REQUIRE(res);
  CHECK(*res == "english=85 math=90 ");
}

TEST_CASE("CT: bind - multiple containers", "[injamm][ct][bind]") {
  std::vector<CtUser>      users = {{"Hello", 0}};
  std::vector<std::string> items = {"a", "b"};
  auto                     res   = injamm::render<"{{#users}}{{name}}{{/users}}: {{#items}}{{this}} {{/items}}">(injamm::bind<"users", "items">(users, items));
  REQUIRE(res);
  CHECK(*res == "Hello: a b ");
}

TEST_CASE("CT: bind - loop.index", "[injamm][ct][bind]") {
  std::vector<int> nums = {10, 20, 30};
  auto             res  = injamm::render<"{{#nums}}{{loop.index}}={{this}} {{/nums}}">(injamm::bind<"nums">(nums));
  REQUIRE(res);
  CHECK(*res == "0=10 1=20 2=30 ");
}

TEST_CASE("CT: bind - empty vector inverted section", "[injamm][ct][bind]") {
  std::vector<std::string> items;
  auto                     res = injamm::render<"{{^items}}empty{{/items}}">(injamm::bind<"items">(items));
  REQUIRE(res);
  CHECK(*res == "empty");
}

TEST_CASE("CT: bind - set", "[injamm][ct][bind]") {
  std::set<int> nums = {3, 1, 2};
  auto          res  = injamm::render<"{{#nums}}{{this}} {{/nums}}">(injamm::bind<"nums">(nums));
  REQUIRE(res);
  CHECK(*res == "1 2 3 ");
}

TEST_CASE("CT: bind - set with loop.is_first/is_last", "[injamm][ct][bind]") {
  std::set<int> nums = {10, 20};
  auto          res  = injamm::render<"{{#nums}}{{#if loop.is_first}}[{{/if}}{{this}}{{#if loop.is_last}}]{{/if}} {{/nums}}">(injamm::bind<"nums">(nums));
  REQUIRE(res);
  CHECK(*res == "[10 20] ");
}

TEST_CASE("CT: bind - loop.is_first/is_last with vector", "[injamm][ct][bind]") {
  std::vector<int> nums = {10, 20, 30};
  auto             res  = injamm::render<"{{#nums}}{{#if loop.is_first}}FIRST{{/if}}{{this}} {{#if loop.is_last}}LAST{{/if}}{{/nums}}">(injamm::bind<"nums">(nums));
  REQUIRE(res);
  CHECK(*res == "FIRST10 20 30 LAST");
}

TEST_CASE("CT: bind - title and items", "[injamm][ct][bind]") {
  std::vector<std::string> items = {"a", "b"};
  std::string              title = "Title";
  auto                     res   = injamm::render<"{{title}}: {{#items}}{{this}} {{/items}}">(injamm::bind<"title", "items">(title, items));
  REQUIRE(res);
  CHECK(*res == "Title: a b ");
}

TEST_CASE("CT: bind - string scalar", "[injamm][ct][bind]") {
  std::string name = "World";
  auto        res  = injamm::render<"Hello {{name}}!">(injamm::bind<"name">(name));
  REQUIRE(res);
  CHECK(*res == "Hello World!");
}

TEST_CASE("CT: bind - int scalar", "[injamm][ct][bind]") {
  int  count = 42;
  auto res   = injamm::render<"Count: {{count}}">(injamm::bind<"count">(count));
  REQUIRE(res);
  CHECK(*res == "Count: 42");
}

TEST_CASE("CT: bind - implicit value", "[injamm][ct][bind]") {
  int  val = 99;
  auto res = injamm::render<"Got {{_}}">(injamm::bind(val));
  REQUIRE(res);
  CHECK(*res == "Got 99");
}

TEST_CASE("CT: bind - implicit value string", "[injamm][ct][bind]") {
  std::string val = "hello";
  auto        res = injamm::render<"{{_}} world">(injamm::bind(val));
  REQUIRE(res);
  CHECK(*res == "hello world");
}

// ---- NTTP enum テスト ----




#ifndef INJAMM_NO_ENUM_REGISTRY
TEST_CASE("CT: enum basic output", "[injamm][ct][enum]") {
  /** NTTP render で enum 列挙子名を出力 */
  CtEnumData data{.status = CtStatus::Active};
  auto       r = injamm::render<"{{status}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Active");
}

TEST_CASE("CT: enum pending output", "[injamm][ct][enum]") {
  CtEnumData data{.status = CtStatus::Pending};
  auto       r = injamm::render<"Status: {{status}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Status: Pending");
}
#endif

TEST_CASE("CT: enum unknown value fallback", "[injamm][ct][enum]") {
  /** 未知 enum 値 → underlying 整数を10進出力 */
  CtEnumData data{.status = static_cast<CtStatus>(99)};
  auto       r = injamm::render<"{{status}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "99");
}

TEST_CASE("CT: enum truthiness truthy", "[injamm][ct][enum]") {
  CtEnumData data{.status = CtStatus::Active};
  auto       r = injamm::render<"{{#if status}}YES{{else}}NO{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "YES");
}

TEST_CASE("CT: enum truthiness falsy", "[injamm][ct][enum]") {
  CtEnumData data{.status = CtStatus::Unknown};
  auto       r = injamm::render<"{{#if status}}YES{{else}}NO{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

#ifndef INJAMM_NO_ENUM_REGISTRY
TEST_CASE("CT: enum compare eq string literal true", "[injamm][ct][enum]") {
  CtEnumData data{.status = CtStatus::Pending};
  auto       r = injamm::render<"{{#if status == \"Pending\"}}YES{{else}}NO{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "YES");
}

TEST_CASE("CT: enum compare eq string literal false", "[injamm][ct][enum]") {
  CtEnumData data{.status = CtStatus::Pending};
  auto       r = injamm::render<"{{#if status == \"Active\"}}YES{{else}}NO{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

TEST_CASE("CT: enum optional value", "[injamm][ct][enum]") {
  CtEnumData data{.opt_status = CtStatus::Inactive};
  auto       r = injamm::render<"{{opt_status}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Inactive");
}
#endif

TEST_CASE("CT: enum optional empty", "[injamm][ct][enum]") {
  CtEnumData data{.opt_status = std::nullopt};
  auto       r = injamm::render<"{{opt_status}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

#ifndef INJAMM_NO_ENUM_REGISTRY
TEST_CASE("CT: enum raw output", "[injamm][ct][enum]") {
  CtEnumData data{.status = CtStatus::Active};
  auto       r = injamm::render<"{{{status}}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Active");
}

TEST_CASE("CT: enum inverted section truthy", "[injamm][ct][enum]") {
  CtEnumData data{.status = CtStatus::Active};
  auto       r = injamm::render<"{{^status}}EMPTY{{/status}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("CT: enum inverted section falsy", "[injamm][ct][enum]") {
  CtEnumData data{.status = CtStatus::Unknown};
  auto       r = injamm::render<"{{^status}}EMPTY{{/status}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "EMPTY");
}

TEST_CASE("CT: enum compare ne string literal true", "[injamm][ct][enum]") {
  CtEnumData data{.status = CtStatus::Pending};
  auto       r = injamm::render<"{{#if status != \"Active\"}}YES{{else}}NO{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "YES");
}

TEST_CASE("CT: enum compare ne string literal false", "[injamm][ct][enum]") {
  CtEnumData data{.status = CtStatus::Pending};
  auto       r = injamm::render<"{{#if status != \"Pending\"}}YES{{else}}NO{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

TEST_CASE("CT: enum compare unknown string no match", "[injamm][ct][enum]") {
  CtEnumData data{.status = CtStatus::Active};
  auto       r = injamm::render<"{{#if status == \"Nonexistent\"}}YES{{else}}NO{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}
#endif





#ifndef INJAMM_NO_ENUM_REGISTRY
TEST_CASE("CT: enum nested path", "[injamm][ct][enum]") {
  CtEnumWrapper data{.task = {CtStatus::Pending}};
  auto          r = injamm::render<"{{task.status}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Pending");
}
#endif

TEST_CASE("ct_const_if_0_no_else", "[injamm][ct][const_if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if 0}}yes{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"alice", 42});
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("ct_const_if_1_no_else", "[injamm][ct][const_if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if 1}}yes{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"alice", 42});
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("ct_const_if_0_with_else", "[injamm][ct][const_if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if 0}}yes{{else}}no{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"alice", 42});
  REQUIRE(r.has_value());
  CHECK(*r == "no");
}

TEST_CASE("ct_const_if_1_with_else", "[injamm][ct][const_if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if 1}}yes{{else}}no{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"alice", 42});
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("ct_const_if_neg0", "[injamm][ct][const_if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if !0}}yes{{else}}no{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"alice", 42});
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("ct_const_if_neg1", "[injamm][ct][const_if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if !1}}yes{{else}}no{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"alice", 42});
  REQUIRE(r.has_value());
  CHECK(*r == "no");
}

TEST_CASE("ct_const_if_surrounded", "[injamm][ct][const_if]") {
  auto constexpr tmpl = injamm::fixed_string("pre{{#if 0}}mid{{/if}}post");
  auto r              = injamm::render<tmpl>(CtIfData{"alice", 0});
  REQUIRE(r.has_value());
  CHECK(*r == "prepost");
}

TEST_CASE("ct_const_if_42", "[injamm][ct][const_if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if 42}}yes{{else}}no{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"alice", 0});
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("ct_const_if_negative", "[injamm][ct][const_if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if -1}}yes{{else}}no{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"alice", 0});
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("ct_const_if_else_with_var", "[injamm][ct][const_if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if 0}}{{name}}{{else}}found{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"alice", 42});
  REQUIRE(r.has_value());
  CHECK(*r == "found");
}

TEST_CASE("ct_const_if_via_atvar_0", "[injamm][ct][const_if][atvar]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if @var(flag)}}yes{{else}}no{{/if}}");
  auto r              = injamm::render<tmpl, "flag", "0">(CtIfData{"alice", 42});
  REQUIRE(r.has_value());
  CHECK(*r == "no");
}

TEST_CASE("ct_const_if_via_atvar_1", "[injamm][ct][const_if][atvar]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if @var(flag)}}yes{{else}}no{{/if}}");
  auto r              = injamm::render<tmpl, "flag", "1">(CtIfData{"alice", 42});
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("ct_render_into_basic", "[injamm][ct][buffer_reuse]") {
  auto constexpr tmpl = injamm::fixed_string("{{name}}:{{age}}");
  CtUser const user{"Alice", 30};
  std::string  buf;
  auto         r = injamm::render<tmpl>(user, buf);
  REQUIRE(r.has_value());
  CHECK(buf == "Alice:30");
}

TEST_CASE("ct_render_into_buffer_reuse", "[injamm][ct][buffer_reuse]") {
  auto constexpr tmpl = injamm::fixed_string("{{name}}:{{age}}");
  CtUser const user{"Alice", 30};
  std::string  buf;
  buf.reserve(128);
  auto r1 = injamm::render<tmpl>(user, buf);
  REQUIRE(r1.has_value());
  CHECK(buf == "Alice:30");
  CtUser const user2{"Bob", 25};
  auto         r2 = injamm::render<tmpl>(user2, buf);
  REQUIRE(r2.has_value());
  CHECK(buf == "Bob:25");
}

TEST_CASE("ct_render_into_atvar", "[injamm][ct][buffer_reuse][atvar]") {
  // @var(field) は "name" に展開され、続く {{name}} が構造体フィールド name に解決される
  auto constexpr tmpl = injamm::fixed_string("{{@var(field)}}:{{age}}");
  CtUser const user{"Alice", 30};
  // バッファ非再利用版
  auto r0 = injamm::render<tmpl, "field", "name">(user);
  REQUIRE(r0.has_value());
  CHECK(*r0 == "Alice:30");
  // バッファ再利用版
  std::string buf;
  auto        r = injamm::render<tmpl, "field", "name">(user, buf);
  REQUIRE(r.has_value());
  CHECK(buf == "Alice:30");
}

TEST_CASE("ct_render_into_error_propagated", "[injamm][ct][buffer_reuse][error]") {
  auto constexpr tmpl = injamm::fixed_string("{{nonexistent}}");
  CtUser const user{"Alice", 30};
  std::string  buf;
  auto         r = injamm::render<tmpl>(user, buf);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("fixed_string @var render uses unrolled and hybrid paths", "[injamm][ct][atvar]") {
  CtUser user{"Alice", 30};
  auto constexpr straight = injamm::fixed_string("Hello {{@var(f)}}!");
  static_assert(injamm::detail::ct_can_unroll_nttp<injamm::detail::nttp_atvar_data<straight, CtUser, injamm::fixed_string("f"), injamm::fixed_string("name")>, CtUser>());
  auto r1 = injamm::render<straight, "f", "name">(user);
  REQUIRE(r1.has_value());
  CHECK(*r1 == "Hello Alice!");

  CtUsersData users{{{"Alice", 30}, {"Bob", 25}}};
  auto constexpr hybrid = injamm::fixed_string("{{#@var(s)}}{{name}}:{{age}};{{/@var(s)}}");
  static_assert(injamm::detail::ct_can_hybrid_nttp<injamm::detail::nttp_atvar_data<hybrid, CtUsersData, injamm::fixed_string("s"), injamm::fixed_string("users")>, CtUsersData>());
  std::string out;
  auto r2 = injamm::render<hybrid, "s", "users">(users, out);
  REQUIRE(r2.has_value());
  CHECK(out == "Alice:30;Bob:25;");
}

TEST_CASE("ct_hybrid_accepts_delegated_blocks_and_vec_body_filters", "[injamm][ct][hybrid]") {
  {
    auto constexpr tmpl = injamm::fixed_string(
        "{{#if users}}HAS{{else}}NONE{{/if}}{{#users}}{{name | upper}};{{/users}}{{^users}}EMPTY{{/users}}");
    using D = injamm::detail::nttp_render_data<tmpl, false, false, CtUsersData>;
    static_assert(injamm::detail::ct_is_hybrid_eligible(D::ct_bc));
    static_assert(injamm::detail::ct_hybrid_has_unrollable_vec_section<D, CtUsersData>());
    static_assert(injamm::detail::ct_hybrid_needs_vm<D, CtUsersData>());
    static_assert(injamm::detail::ct_all_filters_one_pass<D, CtUsersData>());
    CtUsersData data{{{"<alice>", 1}, {"BoB", 2}}};
    auto        r  = injamm::render<tmpl>(data);
    auto        vm = injamm::engine<CtUsersData>(tmpl.data).render(data);
    REQUIRE(r.has_value());
    REQUIRE(vm.has_value());
    CHECK(*r == *vm);
    CHECK(*r == "HAS&lt;ALICE&gt;;BOB;");
    data.users.clear();
    auto r2 = injamm::render<tmpl>(data);
    REQUIRE(r2.has_value());
    CHECK(*r2 == "NONEEMPTY");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{#users}}{{name | lower}}|{{&name | upper}};{{/users}}");
    using D = injamm::detail::nttp_render_data<tmpl, false, false, CtUsersData>;
    static_assert(injamm::detail::ct_is_hybrid_eligible(D::ct_bc));
    static_assert(injamm::detail::ct_hybrid_has_unrollable_vec_section<D, CtUsersData>());
    static_assert(!injamm::detail::ct_hybrid_needs_vm<D, CtUsersData>());
    static_assert(injamm::detail::ct_all_filters_one_pass<D, CtUsersData>());
    static_assert(injamm::detail::ct_vec_body_estimate<D, CtUser, 0>() == 16 + 1 + 16 + 1);
    CtUsersData data{{{"Ab<c>", 1}}};
    auto        r  = injamm::render<tmpl>(data);
    auto        vm = injamm::engine<CtUsersData>(tmpl.data).render(data);
    REQUIRE(r.has_value());
    REQUIRE(vm.has_value());
    CHECK(*r == *vm);
    CHECK(*r == "ab&lt;c&gt;|AB<C>;");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{#if users}}{{#users}}{{name}}{{/users}}{{/if}}");
    using D = injamm::detail::nttp_render_data<tmpl, false, false, CtUsersData>;
    static_assert(!injamm::detail::ct_hybrid_has_unrollable_vec_section<D, CtUsersData>());
    CtUsersData data{{{"Alice", 1}}};
    auto        r  = injamm::render<tmpl>(data);
    auto        vm = injamm::engine<CtUsersData>(tmpl.data).render(data);
    REQUIRE(r.has_value());
    REQUIRE(vm.has_value());
    CHECK(*r == *vm);
    CHECK(*r == "Alice");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("1234567890{{name}}abcdefghij");
    using D = injamm::detail::nttp_render_data<tmpl, false, false, CtUser>;
    static_assert(injamm::detail::ct_estimate_for(D::ct_bc) == 20 + 32);
    auto u = injamm::render<tmpl>(CtUser{"x", 0});
    REQUIRE(u.has_value());
    CHECK(*u == "1234567890xabcdefghij");
  }
}

struct CtRootDepthData {
  std::string      name{"root"};
  std::vector<int> items{1};
};

template <>
struct glz::meta<CtRootDepthData> {
  static constexpr auto value = glz::object("name", &CtRootDepthData::name, "items", &CtRootDepthData::items);
};

TEST_CASE("ct_resolve_section_depth_matches_nested_boundaries", "[injamm][ct][root]") {
  auto constexpr tmpl = injamm::fixed_string("{{name}}{{#items}}{{name}}{{/items}}{{name}}");
  using D             = injamm::detail::nttp_render_data<tmpl, false, false, CtRootDepthData>;
  static_assert(D::resolved.size == 4);
  static_assert(D::resolved.root_fallbacks[0] == injamm::detail::root_fb_none);
  static_assert(D::resolved.root_fallbacks[2] == injamm::detail::root_fb_unproven);
  static_assert(D::resolved.root_fallbacks[3] == injamm::detail::root_fb_none);
  auto r = injamm::render<tmpl>(CtRootDepthData{});
  REQUIRE(r.has_value());
  CHECK(*r == "rootrootroot");
}

TEST_CASE("nttp_render_data shares type-independent parsed cache", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name}}");
  using D1            = injamm::detail::nttp_render_data<tmpl, false, false, CtUser>;
  using D2            = injamm::detail::nttp_render_data<tmpl, false, false, CtIfData>;
  using P             = injamm::detail::nttp_parsed_data<tmpl, false, false>;
  static_assert(std::is_base_of_v<P, D1>);
  static_assert(std::is_base_of_v<P, D2>);
  static_assert(&D1::parsed == &D2::parsed);
  static_assert(D1::cycle_err.ec == injamm::error_code::none);
  auto r1 = injamm::render<tmpl>(CtUser{"alice", 1});
  auto r2 = injamm::render<tmpl>(CtIfData{"bob", 2});
  REQUIRE(r1.has_value());
  REQUIRE(r2.has_value());
  CHECK(*r1 == "alice");
  CHECK(*r2 == "bob");
}

TEST_CASE("ct_append_case_raw_and_escaped_simd_boundaries", "[injamm][ct][filter][simd]") {
  auto ref_case = [](std::string_view s, bool upper) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
      if (upper) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
      } else {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
      }
      out.push_back(c);
    }
    return out;
  };
  auto ref_escaped = [&](std::string_view s, bool upper) {
    std::string out;
    out.reserve(s.size() + 32);
    for (char const c : ref_case(s, upper)) {
      switch (c) {
      case '&':  out += "&amp;"; break;
      case '<':  out += "&lt;"; break;
      case '>':  out += "&gt;"; break;
      case '"':  out += "&quot;"; break;
      case '\'': out += "&#x27;"; break;
      default:   out.push_back(c); break;
      }
    }
    return out;
  };
  auto check_all = [&](std::string_view src, bool check_raw = true) {
    for (bool upper : {true, false}) {
      if (check_raw) {
        std::string out = "PRE:";
        if (upper)
          injamm::detail::ct_append_case_raw<true>(out, src);
        else
          injamm::detail::ct_append_case_raw<false>(out, src);
        CHECK(out == "PRE:" + ref_case(src, upper));
      }
      std::string out = "PRE:";
      if (upper)
        injamm::detail::ct_append_case_escaped<true>(out, src);
      else
        injamm::detail::ct_append_case_escaped<false>(out, src);
      CHECK(out == "PRE:" + ref_escaped(src, upper));
    }
  };
  auto make_mixed = [](std::size_t n, bool with_escapes) {
    static constexpr unsigned char safe_pattern[] = {'a', 'Z', '0', '9', '!', '@', '{', '}', '[', ']', '~', ' ', '\t', 0x80, 0xC3, 0xA9, 0xFF, 'm', 'N'};
    static constexpr unsigned char esc_pattern[]  = {'&', '<', '>', '"', '\'', 'a', 'Z', ' ', 0x80, 0xFF};
    unsigned char const*           pattern        = with_escapes ? esc_pattern : safe_pattern;
    std::size_t const              plen           = with_escapes ? sizeof(esc_pattern) : sizeof(safe_pattern);
    std::string                    s;
    s.resize(n);
    for (std::size_t i = 0; i < n; ++i) s[i] = static_cast<char>(pattern[i % plen]);
    return s;
  };
  static constexpr std::size_t lengths[]   = {0, 1, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129, 255, 256, 257};
  static constexpr std::size_t esc_lens[]  = {16, 17, 32, 33, 64, 65, 100};
  static constexpr std::size_t positions[] = {0, 1, 15, 16, 17, 31, 32, 33, 63, 64};
  for (std::size_t const len : lengths) {
    check_all(make_mixed(len, false));
    check_all(make_mixed(len, true));
  }
  static constexpr char escapes[] = {'&', '<', '>', '"', '\''};
  for (std::size_t const len : esc_lens) {
    auto const safe = make_mixed(len, false);
    for (std::size_t const pos : positions) {
      if (pos >= len) continue;
      for (char const e : escapes) {
        std::string src = safe;
        src[pos]        = e;
        check_all(src, false);
      }
    }
    for (char const e : escapes) {
      std::string src = safe;
      src[len - 1]    = e;
      check_all(src, false);
    }
  }
  for (bool upper : {true, false}) {
    std::string const orig = make_mixed(300, false);
    {
      std::string out = orig;
      std::string_view const src{out};
      std::string const target{src.substr(5, 200)};
      if (upper)
        injamm::detail::ct_append_case_raw<true>(out, src.substr(5, 200));
      else
        injamm::detail::ct_append_case_raw<false>(out, src.substr(5, 200));
      CHECK(out == orig + ref_case(target, upper));
    }
    {
      std::string out = orig;
      std::string_view const src{out};
      std::string const target{src.substr(5, 200)};
      if (upper)
        injamm::detail::ct_append_case_escaped<true>(out, src.substr(5, 200));
      else
        injamm::detail::ct_append_case_escaped<false>(out, src.substr(5, 200));
      CHECK(out == orig + ref_escaped(target, upper));
    }
    {
      std::string out  = "aaaaa<bbbbb";
      std::string orig_sso = out;
      if (upper)
        injamm::detail::ct_append_case_escaped<true>(out, out);
      else
        injamm::detail::ct_append_case_escaped<false>(out, out);
      CHECK(out == orig_sso + ref_escaped(orig_sso, upper));
    }
  }
}

// ---- chrono format フィルタ（NTTP） ----

TEST_CASE("ct_chrono_format", "[injamm][ct][chrono]") {
  CtChronoData d{std::chrono::system_clock::from_time_t(1705312200)};
  auto         result = injamm::render<"{{ ts | format(\"%Y-%m-%d\") }}">(d);
  REQUIRE(result);
  CHECK(result->find("2024-01-") != std::string::npos);
}

TEST_CASE("ct_chrono_default", "[injamm][ct][chrono]") {
  CtChronoData d{std::chrono::system_clock::from_time_t(1705312200)};
  auto         result = injamm::render<"{{ ts }}">(d);
  REQUIRE(result);
  CHECK(result->find("2024-01-") != std::string::npos);
  CHECK(result->find("T") != std::string::npos);
}

// ---- ループ内配列名束縛（NTTP パス） ----



TEST_CASE("ct_zip: nested scalar arrays bind to current element", "[injamm][ct][zip]") {
  CtZipData d{{1, 2}, {3, 4}, {}};
  auto      r = injamm::render<"{{#row}}{{#col}}{{row}}×{{col}} {{/col}}{{/row}}">(d);
  REQUIRE(r);
  CHECK(*r == "1×3 1×4 2×3 2×4 ");
}

TEST_CASE("ct_zip: if truthiness via binding", "[injamm][ct][zip]") {
  CtZipData d{{0, 5}, {}, {}};
  auto      r = injamm::render<"{{#row}}{{#if row}}X{{/if}}{{/row}}">(d);
  REQUIRE(r);
  CHECK(*r == "X");
}

TEST_CASE("ct_zip: reflectable element field access", "[injamm][ct][zip]") {
  CtZipData d{{}, {}, {{"Alice", 30}, {"Bob", 25}}};
  auto      r = injamm::render<"{{#users}}{{users.name}}{{/users}}">(d);
  REQUIRE(r);
  CHECK(*r == "AliceBob");
}

// ---- partials ----（テンプレートの部分定義）
