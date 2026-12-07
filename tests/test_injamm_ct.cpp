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

struct CtSectionFilterData {
  std::vector<int> items{1, 2, 3, 4};
};

template <>
struct glz::meta<CtSectionFilterData> {
  static constexpr auto value = glz::object("items", &CtSectionFilterData::items);
};

struct CtSectionFilterData5 {
  std::vector<int> items{1, 2, 3, 4, 5};
};

template <>
struct glz::meta<CtSectionFilterData5> {
  static constexpr auto value = glz::object("items", &CtSectionFilterData5::items);
};

// ---- NTTP テスト用データ型 ----

struct CtUser {
  std::string name;
  int         age{};
};

template <>
struct glz::meta<CtUser> {
  static constexpr auto value = glz::object("name", &CtUser::name, "age", &CtUser::age);
};

struct CtUsersData {
  std::vector<CtUser> users;
};

template <>
struct glz::meta<CtUsersData> {
  static constexpr auto value = glz::object("users", &CtUsersData::users);
};

struct CtPartialProfile {
  std::string name;
};

struct CtPartialScopeItem {
  CtPartialProfile profile;
};

struct CtPartialScopeData {
  std::string                     root_only;
  bool                            active{};
  int                             age{};
  CtPartialProfile                profile;
  std::vector<CtPartialScopeItem> items;
};

struct CtBoolData {
  bool flag{};
};

template <>
struct glz::meta<CtBoolData> {
  static constexpr auto value = glz::object("flag", &CtBoolData::flag);
};

struct CtNested {
  std::string inner;
};

struct CtOuter {
  std::vector<CtNested> items;
};

template <>
struct glz::meta<CtNested> {
  static constexpr auto value = glz::object("inner", &CtNested::inner);
};

template <>
struct glz::meta<CtOuter> {
  static constexpr auto value = glz::object("items", &CtOuter::items);
};

struct CtAddress {
  std::string city;
  std::string country;
};

struct CtFounder {
  std::string name;
  CtAddress   address;
};

struct CtCompany {
  std::string name;
  CtFounder   founder;
};

template <>
struct glz::meta<CtAddress> {
  static constexpr auto value = glz::object("city", &CtAddress::city, "country", &CtAddress::country);
};

template <>
struct glz::meta<CtFounder> {
  static constexpr auto value = glz::object("name", &CtFounder::name, "address", &CtFounder::address);
};

template <>
struct glz::meta<CtCompany> {
  static constexpr auto value = glz::object("name", &CtCompany::name, "founder", &CtCompany::founder);
};

struct CtIfData {
  std::string name;
  int         age{};
};

template <>
struct glz::meta<CtIfData> {
  static constexpr auto value = glz::object("name", &CtIfData::name, "age", &CtIfData::age);
};

struct CtOptionalData {
  std::optional<std::string> opt_str;
};

template <>
struct glz::meta<CtOptionalData> {
  static constexpr auto value = glz::object("opt_str", &CtOptionalData::opt_str);
};

/** @brief セクション＋後続コンテンツの結合テスト用データ型 */
struct CtSectionWithPostData {
  std::vector<CtUser> users;
  std::string         title{};
};

struct CtFloatData {
  double value{};
};

template <>
struct glz::meta<CtFloatData> {
  static constexpr auto value = glz::object("value", &CtFloatData::value);
};

struct CtLlData {
  long long val{};
};

template <>
struct glz::meta<CtLlData> {
  static constexpr auto value = glz::object("val", &CtLlData::val);
};

struct CtRootData {
  std::string app_name{"injamm"};
  struct Inner {
    std::string version{"1.0"};
  } info{.version = "1.0"};
};

template <>
struct glz::meta<CtRootData> {
  static constexpr auto value = glz::object("app_name", &CtRootData::app_name, "info", &CtRootData::info);
};

template <>
struct glz::meta<CtRootData::Inner> {
  static constexpr auto value = glz::object("version", &CtRootData::Inner::version);
};

struct CtMapData {
  std::string host{"localhost"};
  int         port{8080};
};

template <>
struct glz::meta<CtMapData> {
  static constexpr auto value = glz::object("host", &CtMapData::host, "port", &CtMapData::port);
};

struct CtMapWrapper {
  CtMapData config;
};

template <>
struct glz::meta<CtMapWrapper> {
  static constexpr auto value = glz::object("config", &CtMapWrapper::config);
};

struct CtChronoData {
  std::chrono::system_clock::time_point ts;
};

template <>
struct glz::meta<CtChronoData> {
  static constexpr auto value = glz::object("ts", &CtChronoData::ts);
};

// ---- リテラル ----

TEST_CASE("ct_literal", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("hello world");
  auto r              = injamm::render<tmpl>(CtBoolData{true});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hello world");
}

// ---- 変数展開 ----

TEST_CASE("ct_var_string", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name}}");
  auto r              = injamm::render<tmpl>(CtUser{"alice", 30});
  REQUIRE(r.has_value());
  REQUIRE(*r == "alice");
}

TEST_CASE("ct_var_int", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age}}");
  auto r              = injamm::render<tmpl>(CtUser{"alice", 30});
  REQUIRE(r.has_value());
  REQUIRE(*r == "30");
}

TEST_CASE("ct_multiple_vars", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name}}:{{age}}");
  auto r              = injamm::render<tmpl>(CtUser{"alice", 30});
  REQUIRE(r.has_value());
  REQUIRE(*r == "alice:30");
}

TEST_CASE("ct_var_mixed_literal", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("Hello {{name}}! You are {{age}}.");
  auto r              = injamm::render<tmpl>(CtUser{"Bob", 25});
  REQUIRE(r.has_value());
  REQUIRE(*r == "Hello Bob! You are 25.");
}

// ---- HTML エスケープ ----

TEST_CASE("ct_escaped_output", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name}}");
  auto r              = injamm::render<tmpl>(CtUser{"<b>alice</b>", 30});
  REQUIRE(r.has_value());
  REQUIRE(*r == "&lt;b&gt;alice&lt;/b&gt;");
}

TEST_CASE("ct_raw_output", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{{name}}}");
  auto r              = injamm::render<tmpl>(CtUser{"<b>alice</b>", 30});
  REQUIRE(r.has_value());
  REQUIRE(*r == "<b>alice</b>");
}

// ---- {{this}} ----（構造体を JSON 化してレンダリング）

TEST_CASE("ct_this", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{this}}");
  auto r              = injamm::render<tmpl>(CtUser{"alice", 30});
  REQUIRE(r.has_value());
  // 構造体に対する {{this}} は JSON へシリアライズされ、HTML エスケープされた上で出力される
  REQUIRE(*r == "{&quot;name&quot;:&quot;alice&quot;,&quot;age&quot;:30}");
}

TEST_CASE("ct_this_struct", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("[{{this}}]");
  auto r              = injamm::render<tmpl>(CtUser{"alice", 30});
  REQUIRE(r.has_value());
  REQUIRE(*r == "[{&quot;name&quot;:&quot;alice&quot;,&quot;age&quot;:30}]");
}

// ---- セクション ----

TEST_CASE("ct_section", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{name}}-{{age}}/{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"alice", 30});
  data.users.push_back(CtUser{"bob", 25});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  CHECK(*r == "alice-30/bob-25/");
}

// ---- {{! コメント}} ----

TEST_CASE("ct_bang_comment_basic", "[injamm][ct][bang_comment]") {
  CtUser user{"Alice", 30};
  auto   r = injamm::render<"before{{! this is a comment }}after">(user);
  REQUIRE(r.has_value());
  CHECK(*r == "beforeafter");
}

TEST_CASE("ct_bang_comment_between_tags", "[injamm][ct][bang_comment]") {
  CtUser user{"Alice", 30};
  auto   r = injamm::render<"Hello {{! comment }}{{name}}!">(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Hello Alice!");
}

TEST_CASE("ct_bang_comment_ignore_inner_tags", "[injamm][ct][bang_comment]") {
  CtUser user{"Alice", 30};
  auto   r = injamm::render<"{{name}}{{! {{inner}} should be ignored }}!">(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice!");
}

TEST_CASE("ct_bang_comment_multiple", "[injamm][ct][bang_comment]") {
  CtUser user{"Alice", 30};
  auto   r = injamm::render<"{{!c1}}a{{!c2}}b{{!c3}}c">(user);
  REQUIRE(r.has_value());
  CHECK(*r == "abc");
}

// ---- {{#exists var}} / {{^exists var}} ----（存在チェックのセクション／逆セクション）

TEST_CASE("ct_exists_section_truthy", "[injamm][ct][exists]") {
  CtIfData data{"hello", 42};
  auto     r = injamm::render<"{{#exists name}}YES{{else}}NO{{/exists name}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "YES");
}

TEST_CASE("ct_exists_section_falsy", "[injamm][ct][exists]") {
  CtIfData data{"", 42};
  auto     r = injamm::render<"{{#exists name}}YES{{else}}NO{{/exists name}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

TEST_CASE("ct_exists_inverted_falsy", "[injamm][ct][exists]") {
  CtIfData data{"", 42};
  auto     r = injamm::render<"{{^exists name}}MISSING{{/exists name}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "MISSING");
}

TEST_CASE("ct_exists_inverted_truthy", "[injamm][ct][exists]") {
  CtIfData data{"hello", 42};
  auto     r = injamm::render<"{{^exists name}}MISSING{{/exists name}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

// ---- {{root}} ----（ルートコンテキストへのアクセス）

TEST_CASE("ct_root_placeholder", "[injamm][ct][root]") {
  CtRootData data;
  auto       r = injamm::render<"app={{root}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "app=");
}

TEST_CASE("ct_root_field_works_as_before", "[injamm][ct][root]") {
  CtRootData data;
  auto       r = injamm::render<"{{root.app_name}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "injamm");
}

// ---- {{#if !X}} 否定 ----

TEST_CASE("ct_if_not_var_truthy", "[injamm][ct][if_not]") {
  CtBoolData data{true};
  auto       r = injamm::render<"{{#if !flag}}YES{{else}}NO{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

TEST_CASE("ct_if_not_var_falsy", "[injamm][ct][if_not]") {
  CtBoolData data{false};
  auto       r = injamm::render<"{{#if !flag}}YES{{else}}NO{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "YES");
}

TEST_CASE("ct_if_not_int_nonzero", "[injamm][ct][if_not]") {
  CtIfData data{"x", 42};
  auto     r = injamm::render<"{{#if !age}}ZERO{{else}}NONZERO{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NONZERO");
}

TEST_CASE("ct_if_not_int_zero", "[injamm][ct][if_not]") {
  CtIfData data{"x", 0};
  auto     r = injamm::render<"{{#if !age}}ZERO{{else}}NONZERO{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "ZERO");
}

TEST_CASE("ct_if_not_string_nonempty", "[injamm][ct][if_not]") {
  CtUser data{"hello", 0};
  auto   r = injamm::render<"{{#if !name}}EMPTY{{else}}NONEMPTY{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NONEMPTY");
}

TEST_CASE("ct_if_not_string_empty", "[injamm][ct][if_not]") {
  CtUser data{"", 0};
  auto   r = injamm::render<"{{#if !name}}EMPTY{{else}}NONEMPTY{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "EMPTY");
}

// ---- {{#if name == "hello"}} 文字列比較 ----

TEST_CASE("ct_if_string_eq_true", "[injamm][ct][string_cmp]") {
  CtUser data{"hello", 0};
  auto   r = injamm::render<"{{#if name == \"hello\"}}YES{{else}}NO{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "YES");
}

TEST_CASE("ct_if_string_eq_false", "[injamm][ct][string_cmp]") {
  CtUser data{"world", 0};
  auto   r = injamm::render<"{{#if name == \"hello\"}}YES{{else}}NO{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

TEST_CASE("ct_if_string_ne_true", "[injamm][ct][string_cmp]") {
  CtUser data{"hello", 0};
  auto   r = injamm::render<"{{#if name != \"world\"}}YES{{else}}NO{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "YES");
}

TEST_CASE("ct_if_string_ne_false", "[injamm][ct][string_cmp]") {
  CtUser data{"hello", 0};
  auto   r = injamm::render<"{{#if name != \"hello\"}}YES{{else}}NO{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

TEST_CASE("ct_if_string_eq_with_else", "[injamm][ct][string_cmp]") {
  CtUser data{"hello", 42};
  auto   r = injamm::render<"{{#if name == \"hello\"}}{{age}}{{else}}no{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "42");
}

// ---- {{~...~}} チルダによる空白制御 ----

TEST_CASE("ct_tilde_stripped_from_inner", "[injamm][ct][tilde]") {
  CtBoolData data{true};
  auto       r = injamm::render<"{{~#if flag~}}yes{{~/if~}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("ct_tilde_leading_only", "[injamm][ct][tilde]") {
  CtBoolData data{true};
  auto       r = injamm::render<"before{{~#if flag}}yes{{/if}}after">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "beforeyesafter");
}

TEST_CASE("ct_tilde_trailing_only", "[injamm][ct][tilde]") {
  CtBoolData data{true};
  auto       r = injamm::render<"before{{#if flag~}}yes{{/if}}after">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "beforeyesafter");
}

TEST_CASE("ct_section_empty", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{name}}{{/users}}none");
  CtUsersData data;
  auto        r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "none");
}

TEST_CASE("ct_section_bool_true", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#flag}}yes{{/flag}}");
  auto r              = injamm::render<tmpl>(CtBoolData{true});
  REQUIRE(r.has_value());
  REQUIRE(*r == "yes");
}

TEST_CASE("ct_section_bool_false", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#flag}}yes{{/flag}}");
  auto r              = injamm::render<tmpl>(CtBoolData{false});
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("ct_section_else_truthy", "[injamm][ct][else]") {
  auto constexpr tmpl = injamm::fixed_string("{{#flag}}yes{{else}}no{{/flag}}");
  auto r              = injamm::render<tmpl>(CtBoolData{true});
  REQUIRE(r.has_value());
  REQUIRE(*r == "yes");
}

TEST_CASE("ct_section_else_falsy", "[injamm][ct][else]") {
  auto constexpr tmpl = injamm::fixed_string("{{#flag}}yes{{else}}no{{/flag}}");
  auto r              = injamm::render<tmpl>(CtBoolData{false});
  REQUIRE(r.has_value());
  REQUIRE(*r == "no");
}

TEST_CASE("ct_inverted_else_falsy", "[injamm][ct][else]") {
  auto constexpr tmpl = injamm::fixed_string("{{^flag}}inverted{{else}}truthy{{/flag}}");
  auto r              = injamm::render<tmpl>(CtBoolData{false});
  REQUIRE(r.has_value());
  REQUIRE(*r == "inverted");
}

TEST_CASE("ct_inverted_else_truthy", "[injamm][ct][else]") {
  auto constexpr tmpl = injamm::fixed_string("{{^flag}}inverted{{else}}truthy{{/flag}}");
  auto r              = injamm::render<tmpl>(CtBoolData{true});
  REQUIRE(r.has_value());
  REQUIRE(*r == "truthy");
}

TEST_CASE("ct_section_else_empty_vector", "[injamm][ct][else]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}body{{else}}empty{{/users}}");
  auto r              = injamm::render<tmpl>(CtUsersData{});
  REQUIRE(r.has_value());
  REQUIRE(*r == "empty");
}

TEST_CASE("ct_section_else_non_empty_vector", "[injamm][ct][else]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{name}}{{else}}empty{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"alice", 30});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "alice");
}

// ── セクション＋else ＋ 前後コンテンツ（回帰テスト） ──

TEST_CASE("ct_section_else_empty_with_post_content", "[injamm][ct][else][regression]") {
  auto constexpr tmpl = injamm::fixed_string("before{{#users}}name={{name}}{{else}}empty{{/users}}after");
  CtSectionWithPostData data;
  data.title = "Users";
  auto r     = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "beforeemptyafter");
}

TEST_CASE("ct_section_else_non_empty_with_post_content", "[injamm][ct][else][regression]") {
  auto constexpr tmpl = injamm::fixed_string("before{{#users}}name={{name}}{{else}}empty{{/users}}after");
  CtSectionWithPostData data;
  data.users.push_back(CtUser{"alice", 30});
  data.title = "Users";
  auto r     = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "beforename=aliceafter");
}

TEST_CASE("ct_section_else_empty_post_scope", "[injamm][ct][else][regression]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{name}}{{else}}empty{{/users}} title={{title}}");
  CtSectionWithPostData data;
  data.title = "Users";
  auto r     = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "empty title=Users");
}

TEST_CASE("ct_section_else_non_empty_post_scope", "[injamm][ct][else][regression]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{name}}{{else}}empty{{/users}} title={{title}}");
  CtSectionWithPostData data;
  data.users.push_back(CtUser{"alice", 30});
  data.users.push_back(CtUser{"bob", 20});
  data.title = "Users";
  auto r     = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "alicebob title=Users");
}

TEST_CASE("ct_section_else_optional_present", "[injamm][ct][else]") {
  auto constexpr tmpl = injamm::fixed_string("{{#opt_str}}present{{else}}absent{{/opt_str}}");
  auto r              = injamm::render<tmpl>(CtOptionalData{std::optional<std::string>{"hello"}});
  REQUIRE(r.has_value());
  REQUIRE(*r == "present");
}

TEST_CASE("ct_section_else_optional_empty", "[injamm][ct][else]") {
  auto constexpr tmpl = injamm::fixed_string("{{#opt_str}}present{{else}}absent{{/opt_str}}");
  auto r              = injamm::render<tmpl>(CtOptionalData{std::nullopt});
  REQUIRE(r.has_value());
  REQUIRE(*r == "absent");
}

// ---- 逆セクション ----

TEST_CASE("ct_inverted_true", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{^flag}}no{{/flag}}");
  auto r              = injamm::render<tmpl>(CtBoolData{true});
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("ct_inverted_false", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{^flag}}no{{/flag}}");
  auto r              = injamm::render<tmpl>(CtBoolData{false});
  REQUIRE(r.has_value());
  REQUIRE(*r == "no");
}

TEST_CASE("ct_inverted_string_nonempty", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{^name}}empty{{/name}}");
  auto r              = injamm::render<tmpl>(CtUser{"Alice", 30});
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("ct_inverted_string_empty", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{^name}}empty{{/name}}");
  auto r              = injamm::render<tmpl>(CtUser{"", 30});
  REQUIRE(r.has_value());
  REQUIRE(*r == "empty");
}

TEST_CASE("ct_inverted_int_nonzero", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{^age}}zero{{/age}}");
  auto r              = injamm::render<tmpl>(CtUser{"Alice", 30});
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("ct_inverted_int_zero", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{^age}}zero{{/age}}");
  auto r              = injamm::render<tmpl>(CtUser{"Alice", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "zero");
}

// ---- @変数 ----

TEST_CASE("ct_at_index", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{loop.index}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  data.users.push_back(CtUser{"c", 3});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "012");
}

TEST_CASE("ct_at_index1", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{loop.index1}}:{{name}} {{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  data.users.push_back(CtUser{"c", 3});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "1:a 2:b 3:c ");
}

TEST_CASE("ct_at_index1_outside_loop", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("X{{loop.index1}}Y");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "XY");
}

TEST_CASE("ct_at_first", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{loop.is_first}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "truefalse");
}

TEST_CASE("ct_at_last", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{loop.is_last}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "falsetrue");
}

TEST_CASE("ct_at_even_odd_var", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{loop.is_even}}{{loop.is_odd}};{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "truefalse;falsetrue;");
}

TEST_CASE("ct_at_even_section", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{#loop.is_even}}<{{name}}>{{/loop.is_even}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  data.users.push_back(CtUser{"c", 3});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<a><c>");
}

TEST_CASE("ct_if_is_even", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{#if loop.is_even}}<{{name}}>{{/if}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  data.users.push_back(CtUser{"c", 3});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<a><c>");
}

TEST_CASE("ct_filter_urlencode", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | urlencode}}");
  CtUser data{"a b&c~"};
  auto   r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "a%20b%26c~");
}

TEST_CASE("ct_at_key_array", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{loop.key}}:{{name}},{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "0:a,1:b,");
}

TEST_CASE("ct_at_key_struct", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#config}}{{loop.key}}={{this}};{{/config}}");
  CtMapWrapper data;
  auto         r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "host=localhost;port=8080;");
}

// ---- @var セクション ----

TEST_CASE("ct_at_first_section", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{#loop.is_first}}<{{name}}>{{/loop.is_first}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  data.users.push_back(CtUser{"c", 3});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<a>");
}

TEST_CASE("ct_at_last_section", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{#loop.is_last}}<{{name}}>{{/loop.is_last}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<b>");
}

TEST_CASE("ct_at_first_inverted", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{^loop.is_first}}<{{name}}>{{/loop.is_first}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  data.users.push_back(CtUser{"c", 3});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<b><c>");
}

TEST_CASE("ct_at_last_inverted", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{^loop.is_last}}<{{name}}>{{/loop.is_last}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<a>");
}

TEST_CASE("ct_at_index_inverted", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{^loop.index}}<{{name}}>{{/loop.index}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  data.users.push_back(CtUser{"c", 3});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<a>");
}

// ---- ネストセクション ----

TEST_CASE("ct_nested_section", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#items}}{{inner}}{{/items}}");
  CtOuter data;
  data.items.push_back(CtNested{"x"});
  data.items.push_back(CtNested{"y"});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "xy");
}

// ---- ネストパス ----

TEST_CASE("ct_nested_path_simple", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{founder.name}}");
  CtCompany data{.name = "Acme", .founder = CtFounder{.name = "John", .address = {"NYC", "USA"}}};
  auto      r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "John");
}

TEST_CASE("ct_nested_path_deep", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{founder.address.city}}");
  CtCompany data{.name = "Acme", .founder = CtFounder{.name = "John", .address = {"NYC", "USA"}}};
  auto      r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "NYC");
}

TEST_CASE("ct_struct_field_json_via_var", "[injamm][ct][struct_var]") {
  CtCompany data{.name = "Acme", .founder = CtFounder{.name = "John", .address = {"NYC", "USA"}}};
  auto      r = injamm::render<"{{founder}}">(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "{&quot;name&quot;:&quot;John&quot;,&quot;address&quot;:{&quot;city&quot;:&quot;NYC&quot;,&quot;country&quot;:&quot;USA&quot;}}");
}

// ---- @root ----（ルートコンテキストへのアクセス）

TEST_CASE("ct_at_root_field_simple", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{root.app_name}}");
  CtRootData data;
  auto       r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "injamm");
}

TEST_CASE("ct_at_root_field_nested", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{root.info.version}}");
  CtRootData data;
  auto       r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "1.0");
}

// ---- if/else ----（条件分岐）

TEST_CASE("ct_if_true", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if age}}adult{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"alice", 20});
  REQUIRE(r.has_value());
  REQUIRE(*r == "adult");
}

TEST_CASE("ct_if_false", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if age}}adult{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"alice", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("ct_if_else_true", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if age}}A{{else}}B{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"alice", 20});
  REQUIRE(r.has_value());
  REQUIRE(*r == "A");
}

TEST_CASE("ct_if_else_false", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if age}}A{{else}}B{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"alice", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "B");
}

TEST_CASE("ct_if_with_at_last", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{name}}{{#if loop.is_last}}.{{/if}}{{/users}}");
  auto r              = injamm::render<tmpl>(CtUsersData{.users = {{"a", 1}, {"b", 2}}});
  REQUIRE(r.has_value());
  REQUIRE(*r == "ab.");
}

TEST_CASE("ct_if_else_with_section", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{name}}{{#if loop.is_last}}.{{else}},{{/if}}{{/users}}");
  auto r              = injamm::render<tmpl>(CtUsersData{.users = {{"a", 1}, {"b", 2}, {"c", 3}}});
  REQUIRE(r.has_value());
  REQUIRE(*r == "a,b,c.");
}

// ---- std::optional ----（nullopt 許容フィールド）

TEST_CASE("ct_optional_present", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#opt_str}}yes{{/opt_str}}");
  auto r              = injamm::render<tmpl>(CtOptionalData{std::optional<std::string>{"hello"}});
  REQUIRE(r.has_value());
  REQUIRE(*r == "yes");
}

TEST_CASE("ct_optional_empty", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#opt_str}}yes{{/opt_str}}");
  auto r              = injamm::render<tmpl>(CtOptionalData{std::nullopt});
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("ct_optional_var", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{opt_str}}");
  auto r              = injamm::render<tmpl>(CtOptionalData{std::optional<std::string>{"hello"}});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hello");
}

// ---- 文字列フィルタ ----

TEST_CASE("ct_filter_upper", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | upper}}");
  auto r              = injamm::render<tmpl>(CtUser{"hello", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "HELLO");
}

TEST_CASE("ct_filter_lower", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | lower}}");
  auto r              = injamm::render<tmpl>(CtUser{"HELLO", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hello");
}

TEST_CASE("ct_filter_capitalize", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | capitalize}}");
  auto r              = injamm::render<tmpl>(CtUser{"hello world", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "Hello world");
}

TEST_CASE("ct_filter_title", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | title}}");
  auto r              = injamm::render<tmpl>(CtUser{"hello world", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "Hello World");
}

TEST_CASE("ct_filter_trim", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | trim}}");
  auto r              = injamm::render<tmpl>(CtUser{"  hello  ", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hello");
}

TEST_CASE("ct_filter_strip", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | strip}}");
  auto r              = injamm::render<tmpl>(CtUser{" \n\t hello \r ", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hello");
}

TEST_CASE("ct_filter_lstrip", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | lstrip}}");
  auto r              = injamm::render<tmpl>(CtUser{" \n\t hello \r ", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hello \r ");
}

TEST_CASE("ct_filter_rstrip", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | rstrip}}");
  auto r              = injamm::render<tmpl>(CtUser{" \n\t hello \r ", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == " \n\t hello");
}

TEST_CASE("ct_filter_strip_chars", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | strip(\"xy\")}}");
  auto r              = injamm::render<tmpl>(CtUser{"xxhello worldyy", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hello world");
}

TEST_CASE("ct_filter_rstrip_chars", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | rstrip(\"xy\")}}");
  auto r              = injamm::render<tmpl>(CtUser{"xxhello worldyy", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "xxhello world");
}

TEST_CASE("ct_constfold_strip", "[injamm][ct][constfold]") {
  auto constexpr tmpl = injamm::fixed_string("{{ \"  \nhi \t \" | strip }}");
  auto r              = injamm::render<tmpl>(CtUser{"", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hi");
}

// ---- strip / lstrip / rstrip エッジケース (CT) ----

TEST_CASE("ct_filter_lstrip_chars", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | lstrip(\"xy\")}}");
  auto r              = injamm::render<tmpl>(CtUser{"xxhello worldyy", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hello worldyy");
}

TEST_CASE("ct_filter_trim_chars", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | trim(\"xy\")}}");
  auto r              = injamm::render<tmpl>(CtUser{"xyhello yx", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hello ");
}

TEST_CASE("ct_filter_strip_empty", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | strip}}");
  auto r              = injamm::render<tmpl>(CtUser{"", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("ct_filter_strip_all_whitespace", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | strip}}");
  auto r              = injamm::render<tmpl>(CtUser{" \t\n\r\v\f ", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("ct_filter_strip_no_match", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | strip}}");
  auto r              = injamm::render<tmpl>(CtUser{"hello", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hello");
}

TEST_CASE("ct_constfold_lstrip", "[injamm][ct][constfold]") {
  auto constexpr tmpl = injamm::fixed_string("{{ \"  \nhi \t \" | lstrip }}");
  auto r              = injamm::render<tmpl>(CtUser{"", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hi \t ");
}

TEST_CASE("ct_constfold_rstrip", "[injamm][ct][constfold]") {
  auto constexpr tmpl = injamm::fixed_string("{{ \"  \nhi \t \" | rstrip }}");
  auto r              = injamm::render<tmpl>(CtUser{"", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "  \nhi");
}

TEST_CASE("ct_constfold_strip_chars", "[injamm][ct][constfold]") {
  // CT path では {{ "..." | strip("...") }} は constexpr 制約で評価できないため、
  // ランタイム経由で確認（test_injamm.cpp "filter: strip chars" でカバー）
  REQUIRE(true);
}

TEST_CASE("ct_filter_left", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | left(5)}}");
  auto r              = injamm::render<tmpl>(CtUser{"hi", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "   hi");
}

TEST_CASE("ct_filter_right", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | right(5)}}");
  auto r              = injamm::render<tmpl>(CtUser{"hi", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hi   ");
}

TEST_CASE("ct_filter_repeat", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | repeat(3)}}");
  auto r              = injamm::render<tmpl>(CtUser{"abc", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "abcabcabc");
}

TEST_CASE("ct_filter_repeat_zero", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | repeat(0)}}");
  auto r              = injamm::render<tmpl>(CtUser{"abc", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("ct_constfold_repeat", "[injamm][ct][constfold]") {
  auto constexpr tmpl = injamm::fixed_string("{{ \"-\" | repeat(3) }}");
  auto r              = injamm::render<tmpl>(CtUser{"", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "---");
}

TEST_CASE("ct_constfold_upper", "[injamm][ct][constfold]") {
  auto constexpr tmpl = injamm::fixed_string("{{ \"hello\" | upper }}");
  auto r              = injamm::render<tmpl>(CtUser{"", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "HELLO");
}

TEST_CASE("ct_constfold_repeat_zero", "[injamm][ct][constfold]") {
  auto constexpr tmpl = injamm::fixed_string("{{ \"abc\" | repeat(0) }}");
  auto r              = injamm::render<tmpl>(CtUser{"", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("ct_constfold_raw", "[injamm][ct][constfold]") {
  auto constexpr tmpl = injamm::fixed_string("{{{ \"x\" | repeat(3) }}}");
  auto r              = injamm::render<tmpl>(CtUser{"", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "xxx");
}

TEST_CASE("ct_constfold_mixed_filter_order", "[injamm][ct][constfold]") {
  /** 記述順（add → repeat）で畳み込む。逆順だと "12" になる */
  auto constexpr tmpl = injamm::fixed_string("{{ \"3\" | add(1) | repeat(2) }}");
  auto r              = injamm::render<tmpl>(CtUser{"", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "44");
}

TEST_CASE("ct_root_reference_paths", "[injamm][ct][root]") {
  CtSectionFilterData d{};  // items = {1,2,3,4}
  auto constexpr t1 = injamm::fixed_string("{{root.items.size}}");
  auto r1 = injamm::render<t1>(d);
  REQUIRE(r1.has_value());
  REQUIRE(*r1 == "4");

  auto constexpr t2 = injamm::fixed_string("{{#items}}{{root.items.size}}{{/items}}");
  auto r2 = injamm::render<t2>(d);
  REQUIRE(r2.has_value());
  REQUIRE(*r2 == "4444");

  auto constexpr t3 = injamm::fixed_string("{{root.items.size | add(10)}}");
  auto r3 = injamm::render<t3>(d);
  REQUIRE(r3.has_value());
  REQUIRE(*r3 == "14");

  auto constexpr t4 = injamm::fixed_string("{{#root.items}}[{{.}}]{{/root.items}}");
  auto r4 = injamm::render<t4>(d);
  REQUIRE(r4.has_value());
  REQUIRE(*r4 == "[1][2][3][4]");

  auto constexpr t5 = injamm::fixed_string("{{#items}}{{#if root.items.size == 4}}Y{{else}}N{{/if}}{{/items}}");
  auto r5 = injamm::render<t5>(d);
  REQUIRE(r5.has_value());
  REQUIRE(*r5 == "YYYY");
}

struct CtUnsignedData {
  long long          zero{0};
  unsigned long long umax{~0ull};
};

template <>
struct glz::meta<CtUnsignedData> {
  static constexpr auto value = glz::object("zero", &CtUnsignedData::zero, "umax", &CtUnsignedData::umax);
};

TEST_CASE("ct_compare_signed_vs_unsigned_max", "[injamm][ct][compare]") {
  CtUnsignedData d;
  auto r = injamm::render<"{{#if zero < umax}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r.has_value());
  REQUIRE(*r == "Y");

  auto r2 = injamm::render<"{{#if umax > zero}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r2.has_value());
  REQUIRE(*r2 == "Y");

  /** unsigned 64bit 同士（両方 LLONG_MAX 超）も桁落ちしない */
  auto r3 = injamm::render<"{{#if umax == umax}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r3.has_value());
  REQUIRE(*r3 == "Y");
}

struct CtHugeStrData {
  std::string s;
};

template <>
struct glz::meta<CtHugeStrData> {
  static constexpr auto value = glz::object("s", &CtHugeStrData::s);
};

TEST_CASE("ct_compare_huge_numeric_string", "[injamm][ct][compare]") {
  CtHugeStrData d{std::string(400, '9')};
  auto r = injamm::render<"{{#if s > 0}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r.has_value());
  REQUIRE(*r == "N");
}

enum class CtWideLevel : int { zero = 0 };

struct CtWideData {
  unsigned long long                umax     = ~0ull;
  unsigned long long                umax2    = ~0ull - 1;
  std::optional<unsigned long long> opt_umax = ~0ull;
  double                            dmax     = 18446744073709551616.0;
  std::string                       smax     = "18446744073709551615";
  std::string                       smax2    = "18446744073709551614";
  long long                         lmin     = -9223372036854775807LL - 1;
  double                            ratio    = 15.0;
  double                            rounded_u64 = 12724082419301259838.0;
  std::string                       near_u64    = "12724082419301259838";
  CtWideLevel                       color       = CtWideLevel::zero;
  bool                              flag     = false;
  int                               qty      = 3;
  std::vector<int>                  items{1, 2};
};

template <>
struct glz::meta<CtWideData> {
  static constexpr auto value = glz::object("umax", &CtWideData::umax, "umax2", &CtWideData::umax2,
                                            "opt_umax", &CtWideData::opt_umax, "dmax", &CtWideData::dmax,
                                            "smax", &CtWideData::smax, "smax2", &CtWideData::smax2,
                                            "lmin", &CtWideData::lmin, "ratio", &CtWideData::ratio,
                                            "rounded_u64", &CtWideData::rounded_u64, "near_u64", &CtWideData::near_u64,
                                            "color", &CtWideData::color,
                                            "flag", &CtWideData::flag, "qty", &CtWideData::qty,
                                            "items", &CtWideData::items);
};

TEST_CASE("ct_compare_exponent_optional_unsigned64", "[injamm][ct][compare][v7]") {
  CtWideData d;
  auto r = injamm::render<"{{#if ratio == 1.5e1}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r.has_value());
  CHECK(*r == "Y");

  auto r2 = injamm::render<"{{#if umax == opt_umax}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "Y");

  auto r3 = injamm::render<"{{#if dmax == umax}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "Y");

  auto r4 = injamm::render<"{{#if smax == umax}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "Y");

  /** 動的な u64 文字列 RHS も double へ丸めず、近傍値を区別する */
  auto r4a = injamm::render<"{{#if umax == smax2}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r4a.has_value());
  CHECK(*r4a == "N");
  auto r4b = injamm::render<"{{#if umax > smax2}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r4b.has_value());
  CHECK(*r4b == "Y");
  auto r4c = injamm::render<"{{#if smax2 < umax}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r4c.has_value());
  CHECK(*r4c == "Y");
  auto r4d = injamm::render<"{{#if near_u64 == rounded_u64}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r4d.has_value());
  CHECK(*r4d == "Y");
  auto r4d2 =
      injamm::render<"{{#if near_u64 == 12724082419301259838.0}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r4d2.has_value());
  CHECK(*r4d2 == "N");
  auto r4e = injamm::render<"{{#if color < smax2}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r4e.has_value());
  CHECK(*r4e == "Y");

  /** UINT64_MAX 近傍の整数リテラルを double に丸めない */
  auto r5 = injamm::render<"{{#if umax2 == 18446744073709551615}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r5.has_value());
  CHECK(*r5 == "N");
  auto r6 = injamm::render<"{{#if umax2 < 18446744073709551615}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r6.has_value());
  CHECK(*r6 == "Y");
  auto r7 = injamm::render<"{{#if smax2 < 18446744073709551615}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r7.has_value());
  CHECK(*r7 == "Y");
  auto r8 = injamm::render<"{{#if lmin == -9223372036854775808}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r8.has_value());
  CHECK(*r8 == "Y");

  /** 論理 if も root. と .size を通常参照と同じ規則で解決する */
  auto r9 = injamm::render<"{{#if root.flag && root.qty}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r9.has_value());
  CHECK(*r9 == "N");
  auto r10 = injamm::render<"{{#if root.items.size && root.qty}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r10.has_value());
  CHECK(*r10 == "Y");
  auto r11 = injamm::render<"{{#if !root.flag}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r11.has_value());
  CHECK(*r11 == "Y");

  d.flag = true;
  auto r12 = injamm::render<"{{#if root.flag && root.qty}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r12.has_value());
  CHECK(*r12 == "Y");
  auto r13 = injamm::render<"{{#if !root.flag}}Y{{else}}N{{/if}}">(d);
  REQUIRE(r13.has_value());
  CHECK(*r13 == "N");

  /** 空 str1 の pluralize も str2 を失わない */
  auto r14 = injamm::render<"{{qty | pluralize(\"\", \"items\")}}">(d);
  REQUIRE(r14.has_value());
  CHECK(*r14 == "items");
}

TEST_CASE("ct_constfold_no_filter", "[injamm][ct][constfold]") {
  auto constexpr tmpl = injamm::fixed_string("{{ \"hello\" }}");
  auto r              = injamm::render<tmpl>(CtUser{"", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hello");
}

TEST_CASE("ct_filter_truncate", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | truncate(8)}}");
  auto r              = injamm::render<tmpl>(CtUser{"hello world", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hello...");
}

TEST_CASE("ct_filter_substr", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | substr(1,3)}}");
  auto r              = injamm::render<tmpl>(CtUser{"hello", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "ell");
}

TEST_CASE("ct_filter_chaining", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | trim | upper}}");
  auto r              = injamm::render<tmpl>(CtUser{"  hello  ", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "HELLO");
}

TEST_CASE("ct_filter_raw_output", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{{name | trim}}}");
  auto r              = injamm::render<tmpl>(CtUser{"  <script>  ", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "<script>");
}

TEST_CASE("ct_filter_replace_newlines", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | replace}}");
  CtUser data{"line1\nline2\nline3", 0};
  auto   r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "line1 line2 line3");
}

TEST_CASE("ct_filter_replace_args", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | replace(world, injamm)}}");
  CtUser data{"hello world!", 0};
  auto   r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "hello injamm!");
}

// ---- 整数フィルタ ----

TEST_CASE("ct_int_filter_abs_pos", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | abs}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 42});
  REQUIRE(r.has_value());
  REQUIRE(*r == "42");
}

TEST_CASE("ct_int_filter_abs_neg", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | abs}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", -42});
  REQUIRE(r.has_value());
  REQUIRE(*r == "42");
}

TEST_CASE("ct_int_filter_hex", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | hex}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 255});
  REQUIRE(r.has_value());
  REQUIRE(*r == "ff");
}

TEST_CASE("ct_int_filter_bin", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | bin}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 10});
  REQUIRE(r.has_value());
  REQUIRE(*r == "1010");
}

TEST_CASE("ct_int_filter_mod", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | mod(4)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 10});
  REQUIRE(r.has_value());
  REQUIRE(*r == "2");
}

TEST_CASE("ct_int_filter_mod_by_zero", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | mod(0)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 17});
  REQUIRE(!r.has_value());
  REQUIRE(r.error().ec == injamm::error_code::division_by_zero);
}

TEST_CASE("ct_int_filter_numify", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | numify}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 1234567});
  REQUIRE(r.has_value());
  REQUIRE(*r == "1,234,567");
}

TEST_CASE("ct_int_filter_zerofill", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | zerofill(5)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 42});
  REQUIRE(r.has_value());
  REQUIRE(*r == "00042");
}

TEST_CASE("ct_int_filter_zerofill_exact", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | zerofill(3)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 123});
  REQUIRE(r.has_value());
  REQUIRE(*r == "123");
}

TEST_CASE("ct_int_filter_zerofill_negative", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | zerofill(5)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", -42});
  REQUIRE(r.has_value());
  REQUIRE(*r == "-0042");
}

TEST_CASE("ct_int_filter_zerofill_zero", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | zerofill(4)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "0000");
}

// ---- LLONG_MIN UB 回避テスト ----

TEST_CASE("ct_int_filter_abs LLONG_MIN", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{val | abs}}");
  auto r              = injamm::render<tmpl>(CtLlData{LLONG_MIN});
  REQUIRE(r.has_value());
  REQUIRE(*r == "9223372036854775808");
}

TEST_CASE("ct_int_filter_neg LLONG_MIN", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{val | neg}}");
  auto r              = injamm::render<tmpl>(CtLlData{LLONG_MIN});
  REQUIRE(r.has_value());
  REQUIRE(*r == "9223372036854775808");
}

TEST_CASE("ct_int_filter_numify LLONG_MIN", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{val | numify}}");
  auto r              = injamm::render<tmpl>(CtLlData{LLONG_MIN});
  REQUIRE(r.has_value());
  REQUIRE(*r == "-9,223,372,036,854,775,808");
}

TEST_CASE("ct_int_filter_zerofill LLONG_MIN", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{val | zerofill(25)}}");
  auto r              = injamm::render<tmpl>(CtLlData{LLONG_MIN});
  REQUIRE(r.has_value());
  REQUIRE(*r == "-000009223372036854775808");
}

TEST_CASE("ct_int_filter_add", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | add(5)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 10});
  REQUIRE(r.has_value());
  REQUIRE(*r == "15");
}

TEST_CASE("ct_int_filter_add_neg", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | add(-3)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 10});
  REQUIRE(r.has_value());
  REQUIRE(*r == "7");
}

TEST_CASE("ct_int_filter_sub", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | sub(5)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 10});
  REQUIRE(r.has_value());
  REQUIRE(*r == "5");
}

TEST_CASE("ct_int_filter_mul", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | mul(5)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 10});
  REQUIRE(r.has_value());
  REQUIRE(*r == "50");
}

TEST_CASE("ct_int_filter_mul_zero", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | mul(0)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 10});
  REQUIRE(r.has_value());
  REQUIRE(*r == "0");
}

TEST_CASE("ct_int_filter_div", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | div(3)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 10});
  REQUIRE(r.has_value());
  REQUIRE(*r == "3");
}

TEST_CASE("ct_int_filter_div_neg", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | div(2)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", -7});
  REQUIRE(r.has_value());
  REQUIRE(*r == "-3");
}

TEST_CASE("ct_int_filter_div_by_zero", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | div(0)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 10});
  REQUIRE(!r.has_value());
  REQUIRE(r.error().ec == injamm::error_code::division_by_zero);
}

// ---- 実数フィルタ ----

TEST_CASE("ct_float_filter_precision", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{value | precision(2)}}");
  auto r              = injamm::render<tmpl>(CtFloatData{3.14159});
  REQUIRE(r.has_value());
  REQUIRE(*r == "3.14");
}

// ---- if + フィルタ ----

TEST_CASE("ct_if_filter_is_neg", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if age | is_neg}}neg{{else}}pos{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", -5});
  REQUIRE(r.has_value());
  REQUIRE(*r == "neg");
}

TEST_CASE("ct_if_filter_eq", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if age | eq(25)}}yes{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 25});
  REQUIRE(r.has_value());
  REQUIRE(*r == "yes");
}

TEST_CASE("ct_if_filter_chain", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if age | mod(4) | eq(2)}}yes{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 10});
  REQUIRE(r.has_value());
  REQUIRE(*r == "yes");
}

// ---- 比較フィルタ CT テスト ----

TEST_CASE("ct_int_filter_ne", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | ne(10)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 42});
  REQUIRE(r.has_value());
  REQUIRE(*r == "true");
}

TEST_CASE("ct_int_filter_gt", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | gt(18)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 25});
  REQUIRE(r.has_value());
  REQUIRE(*r == "true");
}

TEST_CASE("ct_int_filter_gte_equal", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | gte(18)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 18});
  REQUIRE(r.has_value());
  REQUIRE(*r == "true");
}

TEST_CASE("ct_int_filter_lt", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | lt(10)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 5});
  REQUIRE(r.has_value());
  REQUIRE(*r == "true");
}

TEST_CASE("ct_int_filter_lte_equal", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{age | lte(10)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 10});
  REQUIRE(r.has_value());
  REQUIRE(*r == "true");
}

TEST_CASE("ct_int_filter_float_ne", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{value | ne(3)}}");
  auto r              = injamm::render<tmpl>(CtFloatData{2.5});
  REQUIRE(r.has_value());
  REQUIRE(*r == "true");
}

TEST_CASE("ct_int_filter_gt_float", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{value | gt(3)}}");
  auto r              = injamm::render<tmpl>(CtFloatData{3.14});
  REQUIRE(r.has_value());
  REQUIRE(*r == "true");
}

TEST_CASE("ct_int_filter_parse_failure_false", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | gt(0)}}");
  auto r              = injamm::render<tmpl>(CtIfData{"hello", 42});
  REQUIRE(r.has_value());
  REQUIRE(*r == "false");
}

TEST_CASE("ct_if_filter_gt", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if age | gt(18)}}adult{{else}}minor{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 25});
  REQUIRE(r.has_value());
  REQUIRE(*r == "adult");
}

TEST_CASE("ct_if_filter_lte", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if age | lte(10)}}small{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 5});
  REQUIRE(r.has_value());
  REQUIRE(*r == "small");
}

TEST_CASE("ct_if_filter_chain_ne", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if age | mod(4) | ne(0)}}not_divisible{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 5});
  REQUIRE(r.has_value());
  REQUIRE(*r == "not_divisible");
}

// ---- break / continue ----（ループ制御）

TEST_CASE("ct_break", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{name}}{{#if loop.is_last}}.{{else}}{{#break}}{{/if}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  data.users.push_back(CtUser{"c", 3});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "a");
}

TEST_CASE("ct_continue", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{#if loop.index}}{{#continue}}{{/if}}{{name}}{{/users}}");
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "a");
}

// ---- ネスト if/section ----

TEST_CASE("ct_nested_if_section", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if users}}{{#users}}{{name}},{{/users}}{{/if}}");
  CtUsersData data;
  data.users.push_back(CtUser{"alice", 30});
  data.users.push_back(CtUser{"bob", 25});
  auto r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "alice,bob,");
}

// ---- 構造体イテレーション ----

TEST_CASE("ct_struct_iteration", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{#config}}{{loop.key}}={{this}};{{/config}}");
  CtMapWrapper data;
  auto         r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  // config のフィールドメンバを反復して描画する
  REQUIRE(*r == "host=localhost;port=8080;");
}

// ---- エラーケース ----

TEST_CASE("ct_unknown_key", "[injamm][ct]") {
  auto constexpr tmpl = injamm::fixed_string("{{nonexistent}}");
  auto r              = injamm::render<tmpl>(CtBoolData{true});
  REQUIRE(!r.has_value());
  REQUIRE(r.error().ec == injamm::error_code::unknown_key);
}

// ---- std::map テスト用データ型 ----

struct CtMapIntData {
  std::map<std::string, int> values;
};

template <>
struct glz::meta<CtMapIntData> {
  static constexpr auto value = glz::object("values", &CtMapIntData::values);
};

struct CtMapStrData {
  std::map<std::string, std::string> labels;
};

template <>
struct glz::meta<CtMapStrData> {
  static constexpr auto value = glz::object("labels", &CtMapStrData::labels);
};

struct CtMapItem {
  std::string name;
  int         score{};
};

template <>
struct glz::meta<CtMapItem> {
  static constexpr auto value = glz::object("name", &CtMapItem::name, "score", &CtMapItem::score);
};

struct CtMapStructData {
  std::map<std::string, CtMapItem> items;
};

template <>
struct glz::meta<CtMapStructData> {
  static constexpr auto value = glz::object("items", &CtMapStructData::items);
};

// ---- std::map CT レンダリング テスト ----

TEST_CASE("ct_map_section_basic", "[injamm][ct][map]") {
  auto constexpr tmpl = injamm::fixed_string("{{#values}}{{loop.key}}={{this}} {{/values}}");
  CtMapIntData data{{{"a", 1}, {"b", 2}, {"c", 3}}};
  auto         r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "a=1 b=2 c=3 ");
}

TEST_CASE("ct_map_section_string_values", "[injamm][ct][map]") {
  auto constexpr tmpl = injamm::fixed_string("{{#labels}}{{loop.key}}:{{this}} {{/labels}}");
  CtMapStrData data{{{"color", "red"}, {"size", "large"}}};
  auto         r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "color:red size:large ");
}

TEST_CASE("ct_map_section_struct_values", "[injamm][ct][map]") {
  auto constexpr tmpl = injamm::fixed_string("{{#items}}{{loop.key}}:{{name}}={{score}} {{/items}}");
  CtMapStructData data{{{"alice", {.name = "Alice", .score = 100}}, {"bob", {.name = "Bob", .score = 85}}}};
  auto            r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "alice:Alice=100 bob:Bob=85 ");
}

TEST_CASE("ct_map_section_empty", "[injamm][ct][map]") {
  auto constexpr tmpl = injamm::fixed_string("before{{#values}}NEVER{{/values}}after");
  CtMapIntData data;
  auto         r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "beforeafter");
}

TEST_CASE("ct_map_inverted_empty", "[injamm][ct][map]") {
  auto constexpr tmpl = injamm::fixed_string("{{^values}}empty{{/values}}");
  CtMapIntData data;
  auto         r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "empty");
}

TEST_CASE("ct_map_inverted_nonempty", "[injamm][ct][map]") {
  auto constexpr tmpl = injamm::fixed_string("{{^values}}empty{{/values}}");
  CtMapIntData data{{{"x", 1}}};
  auto         r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("ct_map_single_entry", "[injamm][ct][map]") {
  auto constexpr tmpl = injamm::fixed_string("{{#values}}{{loop.key}}={{this}}{{/values}}");
  CtMapIntData data{{{"only", 99}}};
  auto         r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "only=99");
}

// ---- std::set テスト ----

struct CtSetIntData {
  std::set<int> values;
};

template <>
struct glz::meta<CtSetIntData> {
  static constexpr auto value = glz::object("values", &CtSetIntData::values);
};

TEST_CASE("ct_set_section", "[injamm][ct][set]") {
  auto constexpr tmpl = injamm::fixed_string("{{#values}}[{{this}}]{{/values}}");
  CtSetIntData data{{{3, 1, 2}}};
  auto         r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "[1][2][3]");
}

TEST_CASE("ct_set_empty", "[injamm][ct][set]") {
  auto constexpr tmpl = injamm::fixed_string("{{#values}}[{{this}}]{{/values}}");
  CtSetIntData data{};
  auto         r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("ct_set_inverted_empty", "[injamm][ct][set]") {
  auto constexpr tmpl = injamm::fixed_string("{{^values}}empty{{/values}}");
  CtSetIntData data{};
  auto         r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "empty");
}

TEST_CASE("ct_set_inverted_nonempty", "[injamm][ct][set]") {
  auto constexpr tmpl = injamm::fixed_string("{{^values}}empty{{/values}}");
  CtSetIntData data{{1}};
  auto         r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("ct_set_if", "[injamm][ct][set]") {
  auto constexpr tmpl = injamm::fixed_string("{{#values}}[{{this}}]{{/values}}");
  CtSetIntData data{{{1, 2}}};
  auto         r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "[1][2]");
}

TEST_CASE("ct_set_if_empty", "[injamm][ct][set]") {
  auto constexpr tmpl = injamm::fixed_string("{{#values}}[{{this}}]{{/values}}");
  CtSetIntData data{};
  auto         r = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

// ---- @var NTTP expansion ----（NTTP での @var 展開）

// ---- @var NTTP expansion 用データ型 ----

struct CtAtVarItem {
  std::string val;
};

template <>
struct glz::meta<CtAtVarItem> {
  static constexpr auto value = glz::object("val", &CtAtVarItem::val);
};

struct CtAtVarItemsCtx {
  std::vector<CtAtVarItem> items;
};

template <>
struct glz::meta<CtAtVarItemsCtx> {
  static constexpr auto value = glz::object("items", &CtAtVarItemsCtx::items);
};

// ---- @var NTTP expansion ----（NTTP での @var 展開）

TEST_CASE("@var basic expansion in render (NTTP)", "[injamm][ct][atvar]") {
  CtUser ctx{"Alice", 30};
  auto   result = injamm::render<"Hello {{@var(f)}}!", "f", "name">(ctx);
  REQUIRE(result.has_value());
  CHECK(*result == "Hello Alice!");
}

TEST_CASE("@var with raw tag (NTTP)", "[injamm][ct][atvar]") {
  CtUser ctx{"Alice", 30};
  auto   result = injamm::render<"{{{@var(f)}}}", "f", "name">(ctx);
  REQUIRE(result.has_value());
  CHECK(*result == "Alice");
}

TEST_CASE("@var in section with NTTP", "[injamm][ct][atvar]") {
  CtAtVarItemsCtx ctx{{{"A"}, {"B"}}};
  auto            result = injamm::render<"{{#@var(s)}}{{val}}{{/@var(s)}}", "s", "items">(ctx);
  REQUIRE(result.has_value());
  CHECK(*result == "AB");
}

TEST_CASE("@var with filter (NTTP)", "[injamm][ct][atvar]") {
  CtUser ctx{"alice", 30};
  auto   result = injamm::render<"{{@var(f) | upper}}", "f", "name">(ctx);
  REQUIRE(result.has_value());
  CHECK(*result == "ALICE");
}

TEST_CASE("ct_comment_basic", "[injamm][ct][comment]") {
  CtUser user{"Alice", 30};
  auto   r = injamm::render<"Hello {# this is a comment #}{{name}}!">(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Hello Alice!");
}

TEST_CASE("ct_comment_multiline", "[injamm][ct][comment]") {
  CtUser user{"Alice", 30};
  auto   r = injamm::render<"Hello {# multi\nline\ncomment #}{{name}}!">(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Hello Alice!");
}

TEST_CASE("ct_comment_between_literals", "[injamm][ct][comment]") {
  CtUser user{"Alice", 30};
  auto   r = injamm::render<"Hello {# comment #}{{name}}!">(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Hello Alice!");
}

TEST_CASE("ct_comment_in_section", "[injamm][ct][comment]") {
  CtUsersData data{{{"Alice", 30}, {"Bob", 25}}};
  auto        r = injamm::render<"{{#users}}{# comment #}{{name}}{{/users}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "AliceBob");
}

TEST_CASE("ct_comment_in_if_body", "[injamm][ct][comment]") {
  CtIfData data{"test", 25};
  auto     r = injamm::render<"{{#if age}}{# age is nonzero #}yes{{/if}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("ct_comment_ignore_inner_tags", "[injamm][ct][comment]") {
  CtUser user{"Alice", 30};
  auto   r = injamm::render<"{{name}}{# {{age}} should be ignored #}!">(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice!");
}

TEST_CASE("ct_comment_multiple", "[injamm][ct][comment]") {
  CtUser user{"Alice", 30};
  auto   r = injamm::render<"{#c1#}before{{name}}{#c2#}after">(user);
  REQUIRE(r.has_value());
  CHECK(*r == "beforeAliceafter");
}

// ---- trim_blocks / lstrip_blocks テスト（CT 版） ----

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

#endif  // INJAMM_HAS_FROZENCHARS

// ---- CT 配列インデックステスト用データ型 ----

struct CtGuest {
  std::string name;
};

struct CtParty {
  std::vector<std::string> guests;
  std::vector<CtGuest>     members;
  std::string              title;
};

template <>
struct glz::meta<CtGuest> {
  static constexpr auto value = glz::object("name", &CtGuest::name);
};

template <>
struct glz::meta<CtParty> {
  static constexpr auto value = glz::object("guests", &CtParty::guests, "members", &CtParty::members, "title", &CtParty::title);
};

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

/** @brief NTTP enum テスト用のステータス列挙型 */
enum class CtStatus : int {
  Unknown  = 0,
  Active   = 1,
  Pending  = 2,
  Inactive = 3,
};

struct CtEnumData {
  CtStatus                status{CtStatus::Active};
  std::optional<CtStatus> opt_status{};
};

template <>
struct glz::meta<CtEnumData> {
  static constexpr auto value = glz::object("status", &CtEnumData::status, "opt_status", &CtEnumData::opt_status);
};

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

struct CtEnumTask {
  CtStatus status{CtStatus::Active};
};

template <>
struct glz::meta<CtEnumTask> {
  static constexpr auto value = glz::object("status", &CtEnumTask::status);
};

struct CtEnumWrapper {
  CtEnumTask task{};
};

template <>
struct glz::meta<CtEnumWrapper> {
  static constexpr auto value = glz::object("task", &CtEnumWrapper::task);
};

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

struct CtZipData {
  std::vector<int>    row;
  std::vector<int>    col;
  std::vector<CtUser> users;
};

template <>
struct glz::meta<CtZipData> {
  static constexpr auto value = glz::object("row", &CtZipData::row, "col", &CtZipData::col, "users", &CtZipData::users);
};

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

struct CtItem {
  int         id{};
  std::string name;
};

template <>
struct glz::meta<CtItem> {
  static constexpr auto value = glz::object("id", &CtItem::id, "name", &CtItem::name);
};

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

struct CtC1Item {
  std::string name;
  int         price{};
};

struct CtC1Root {
  std::vector<CtC1Item> items;
  std::string           name;
};

template <>
struct glz::meta<CtC1Item> {
  static constexpr auto value = glz::object("name", &CtC1Item::name, "price", &CtC1Item::price);
};

template <>
struct glz::meta<CtC1Root> {
  static constexpr auto value = glz::object("items", &CtC1Root::items, "name", &CtC1Root::name);
};

TEST_CASE("ct: section key with misaligned index between root and element type (C1-a)", "[injamm][ct][bug]") {
  CtC1Root d{{{"apple", 100}}, "site"};
  auto     r = injamm::render<"{{#items}}{{name}}{{/items}}">(d);
  REQUIRE(r);
  CHECK(*r == "apple");
}

// ---- E2/E3: {{& var}} 生出力 / {{this}} の別名としての {{.}} （NTTP） ----

struct CtEscTest {
  std::string text;
};

template <>
struct glz::meta<CtEscTest> {
  static constexpr auto value = glz::object("text", &CtEscTest::text);
};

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

/** @brief 数値文字列フィールドの比較テスト用データ型 */
struct CtNumericStrData {
  std::string age; /**< 数値を含む文字列 */
};

template <>
struct glz::meta<CtNumericStrData> {
  static constexpr auto value = glz::object("age", &CtNumericStrData::age);
};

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

struct CtNestItem {
  std::string name;
};
struct CtNestGroup {
  std::vector<CtNestItem> elems{{"x"}, {"y"}};
};
struct CtNestData {
  std::vector<CtNestGroup> tags{
      CtNestGroup{},
      CtNestGroup{std::vector<CtNestItem>{CtNestItem{"z"}}},
  };
};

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

struct CtFwdIntData {
  std::forward_list<int> fl{1, 2, 3};
};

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

/** @brief 未知 loop.* メンバー（loop.foo）の実在フィールド解決テスト用データ */
struct CtLoopInfo {
  std::string foo = "REAL";
};

template <>
struct glz::meta<CtLoopInfo> {
  using T                     = CtLoopInfo;
  static constexpr auto value = glz::object("foo", &T::foo);
};

struct CtLoopItem {
  std::string name;
  CtLoopInfo  loop{"REAL"};
};

template <>
struct glz::meta<CtLoopItem> {
  using T                     = CtLoopItem;
  static constexpr auto value = glz::object("name", &T::name, "loop", &T::loop);
};

struct CtLoopData {
  std::vector<CtLoopItem> items{{"a"}, {"b"}};
};

template <>
struct glz::meta<CtLoopData> {
  using T                     = CtLoopData;
  static constexpr auto value = glz::object("items", &T::items);
};

/** @brief 非ルート変数 RHS（要素 score と root target）比較テスト用データ */
struct CtScoreItem {
  int score = 0;
};

template <>
struct glz::meta<CtScoreItem> {
  using T                     = CtScoreItem;
  static constexpr auto value = glz::object("score", &T::score);
};

struct CtScoreData {
  std::vector<CtScoreItem> items{{10}, {20}, {30}};
  int                      target = 20;
};

template <>
struct glz::meta<CtScoreData> {
  using T                     = CtScoreData;
  static constexpr auto value = glz::object("items", &T::items, "target", &T::target);
};

/** @brief loop.parent.index 比較テスト用データ（ネストループ） */
struct CtTagsItem {
  std::vector<int> tags{1, 2};
};

template <>
struct glz::meta<CtTagsItem> {
  using T                     = CtTagsItem;
  static constexpr auto value = glz::object("tags", &T::tags);
};

struct CtNestedData {
  std::vector<CtTagsItem> items{{}, {}};
};

template <>
struct glz::meta<CtNestedData> {
  using T                     = CtNestedData;
  static constexpr auto value = glz::object("items", &T::items);
};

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

/** @brief ルート型にのみ実在する loop.foo（NTTP でも root フォールバック） */
struct CtRootOnlyLoopHolder {
  std::string foo{"ROOT"};
};
template <> struct glz::meta<CtRootOnlyLoopHolder> {
  using T                     = CtRootOnlyLoopHolder;
  static constexpr auto value = glz::object("foo", &T::foo);
};
struct CtRootOnlyLoopData {
  std::vector<std::string> items{"a", "b"};
  CtRootOnlyLoopHolder     loop{};
};
template <> struct glz::meta<CtRootOnlyLoopData> {
  using T                     = CtRootOnlyLoopData;
  static constexpr auto value = glz::object("items", &T::items, "loop", &T::loop);
};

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

/** @brief 数値 LHS と数値文字列変数 RHS の比較（NTTP） */
struct CtIntStrVarData {
  int         target{20};
  std::string numstr{"20"};
  std::string word{"abc"};
};
template <> struct glz::meta<CtIntStrVarData> {
  using T                     = CtIntStrVarData;
  static constexpr auto value =
    glz::object("target", &T::target, "numstr", &T::numstr, "word", &T::word);
};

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

/** @brief 要素型 enum と列挙子名リテラルの比較（NTTP は実行時の enum 名解決に委ねる） */
enum class CtColor { red = 0, green = 1, blue = 2 };
struct CtColorItem {
  CtColor color{CtColor::red};
};
template <> struct glz::meta<CtColorItem> {
  using T                     = CtColorItem;
  static constexpr auto value = glz::object("color", &T::color);
};
struct CtColorData {
  std::vector<CtColorItem> items{{CtColor::red}, {CtColor::green}, {CtColor::blue}};
};
template <> struct glz::meta<CtColorData> {
  using T                     = CtColorData;
  static constexpr auto value = glz::object("items", &T::items);
};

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

/** @brief ドット付き base / フィルタ付きの .size（NTTP） */
struct CtDotSizeInfo {
  std::vector<std::string> tags{"a", "b"};
};
template <> struct glz::meta<CtDotSizeInfo> {
  using T                     = CtDotSizeInfo;
  static constexpr auto value = glz::object("tags", &T::tags);
};
struct CtDotSizeItem {
  CtDotSizeInfo info{};
};
template <> struct glz::meta<CtDotSizeItem> {
  using T                     = CtDotSizeItem;
  static constexpr auto value = glz::object("info", &T::info);
};
struct CtDotSizeData {
  std::vector<CtDotSizeItem> items{{}, {}};
  CtDotSizeInfo              info{};
};
template <> struct glz::meta<CtDotSizeData> {
  using T                     = CtDotSizeData;
  static constexpr auto value = glz::object("items", &T::items, "info", &T::info);
};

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

/** @brief 浮動小数リテラル RHS */
struct CtCmpFloatData {
  double price{19.99};
};
template <> struct glz::meta<CtCmpFloatData> {
  static constexpr auto value = glz::object("price", &CtCmpFloatData::price);
};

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

/** @brief 空文字リテラル RHS（RHS なしと混同しない） */
struct CtEmptyStrData {
  std::string name{"x"};
};
template <> struct glz::meta<CtEmptyStrData> {
  static constexpr auto value = glz::object("name", &CtEmptyStrData::name);
};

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

/** @brief .size テスト用コンテナ型 */
struct CtSizeData {
  std::vector<int> items{1, 2};
};
template <> struct glz::meta<CtSizeData> {
  static constexpr auto value = glz::object("items", &CtSizeData::items);
};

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

/** @brief 比較右辺の .size（AOT 生成コードの ill-formed 回帰） */
struct CtCmpSizeRhsData {
  int                      qty{3};
  std::vector<std::string> tags{"a", "b", "c"};
};
template <> struct glz::meta<CtCmpSizeRhsData> {
  static constexpr auto value = glz::object("qty", &CtCmpSizeRhsData::qty, "tags", &CtCmpSizeRhsData::tags);
};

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
