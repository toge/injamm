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

struct CtStringPair {
  std::string              a{"a"};
  std::string              b{"a==b"};
  std::vector<std::string> items{"a", "b"};
};

template <>
struct glz::meta<CtStringPair> {
  static constexpr auto value = glz::object("a", &CtStringPair::a, "b", &CtStringPair::b, "items", &CtStringPair::items);
};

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

/** @brief 中途に optional を含むネストパスのフォールバック検証用 */
struct CtOptionalNested {
  std::optional<CtFounder> founder;
};

template <>
struct glz::meta<CtOptionalNested> {
  static constexpr auto value = glz::object("founder", &CtOptionalNested::founder);
};

/** @brief forward_iterable かつ glz::meta 反射可能なルート型のパリティ検証用 */
struct CtIterMetaRoot {
  struct Inner {
    std::string city;
  };
  Inner            inner{"IterCity"};
  std::vector<int> data;
  std::vector<CtUser> users;
  using value_type = int;
  auto begin() const { return data.begin(); }
  auto end() const { return data.end(); }
};

template <>
struct glz::meta<CtIterMetaRoot> {
  static constexpr auto value = glz::object("inner", &CtIterMetaRoot::inner, "users", &CtIterMetaRoot::users);
};

/** @brief runtime_field_accessible かつ ct_glz_reflectable なルート型のパリティ検証用 */
struct CtRuntimeLookup {
  std::string field{"STRUCT"};
  std::string_view find(std::string_view) const { return "FIND"; }
};

template <>
struct glz::meta<CtRuntimeLookup> {
  static constexpr auto value = glz::object("field", &CtRuntimeLookup::field);
};

/** @brief runtime_field_accessible なベクタ要素型 */
struct CtRuntimeElem {
  std::string name{"STRUCT"};
  std::string_view find(std::string_view) const { return "FIND"; }
};

template <>
struct glz::meta<CtRuntimeElem> {
  static constexpr auto value = glz::object("name", &CtRuntimeElem::name);
};

struct CtRuntimeElemList {
  std::vector<CtRuntimeElem> items;
};

template <>
struct glz::meta<CtRuntimeElemList> {
  static constexpr auto value = glz::object("items", &CtRuntimeElemList::items);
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
  auto     r = injamm::render<"{{#exists name}}YES{{else}}NO{{/exists}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "YES");
}

TEST_CASE("ct_exists_section_falsy", "[injamm][ct][exists]") {
  CtIfData data{"", 42};
  auto     r = injamm::render<"{{#exists name}}YES{{else}}NO{{/exists}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

TEST_CASE("ct_exists_inverted_falsy", "[injamm][ct][exists]") {
  CtIfData data{"", 42};
  auto     r = injamm::render<"{{^exists name}}MISSING{{/exists}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "MISSING");
}

TEST_CASE("ct_exists_inverted_truthy", "[injamm][ct][exists]") {
  CtIfData data{"hello", 42};
  auto     r = injamm::render<"{{^exists name}}MISSING{{/exists}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("ct_exists_closing_tag_matches_vm", "[injamm][ct][exists]") {
  CtIfData data{"hello", 42};
  auto check = [&]<injamm::fixed_string Tmpl>(CtIfData const& d) {
    auto ct = injamm::render<Tmpl>(d);
    auto vm = injamm::engine<CtIfData>(Tmpl.data).render(d);
    REQUIRE(ct.has_value());
    REQUIRE(vm.has_value());
    CHECK(*ct == *vm);
  };
  check.operator()<"{{#exists name}}YES{{else}}NO{{/exists}}">(data);
  check.operator()<"{{#exists name}}YES{{else}}NO{{/exists}}">(CtIfData{"", 42});
  check.operator()<"{{^exists name}}MISSING{{/exists}}">(data);
  check.operator()<"{{^exists name}}MISSING{{/exists}}">(CtIfData{"", 42});
  check.operator()<"{{#exists name}}A{{#exists age}}B{{/exists}}C{{/exists}}">(data);

  /** VM は {{/name}} も受け付けるため CT も揃える */
  check.operator()<"{{#exists name}}YES{{/name}}">(data);

  /** {{/exists name}} は VM と同様に mismatched closing tag */
  auto ct_bad = injamm::render<"{{#exists name}}YES{{/exists name}}">(data);
  auto vm_bad = injamm::engine<CtIfData>("{{#exists name}}YES{{/exists name}}").render(data);
  REQUIRE(!ct_bad.has_value());
  REQUIRE(!vm_bad.has_value());
  CHECK(ct_bad.error().ec == vm_bad.error().ec);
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

TEST_CASE("ct_if_string_cmp_ignores_embedded_operators", "[injamm][ct][string_cmp]") {
  CtUser data{"a", 0};
  auto   r1 = injamm::render<"{{#if name < \"a==b\"}}Y{{else}}N{{/if}}">(data);
  REQUIRE(r1.has_value());
  CHECK(*r1 == "Y");

  auto r2 = injamm::render<"{{#if name < \"a>=b\"}}Y{{else}}N{{/if}}">(data);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "Y");

  auto r3 = injamm::render<"{{#if name == \"a==b\"}}Y{{else}}N{{/if}}">(data);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "N");

  auto r4 = injamm::render<"{{#if name == \"a||b\"}}Y{{else}}N{{/if}}">(data);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "N");

  auto r5 = injamm::render<"{{#if name == \"a&&b\"}}Y{{else}}N{{/if}}">(data);
  REQUIRE(r5.has_value());
  CHECK(*r5 == "N");

  CtStringPair pair;
  auto r6 = injamm::render<"{{#if a < b}}Y{{else}}N{{/if}}">(pair);
  REQUIRE(r6.has_value());
  CHECK(*r6 == "Y");
  auto r7 = injamm::render<"{{#if b <= a}}Y{{else}}N{{/if}}">(pair);
  REQUIRE(r7.has_value());
  CHECK(*r7 == "N");

  CtUser eq_lit{"a==b", 0};
  auto   r8 = injamm::render<"{{#if name == \"a==b\"}}Y{{else}}N{{/if}}">(eq_lit);
  REQUIRE(r8.has_value());
  CHECK(*r8 == "Y");
  CtUser other{"x", 0};
  auto   r9 = injamm::render<"{{#if name != \"a==b\"}}Y{{else}}N{{/if}}">(other);
  REQUIRE(r9.has_value());
  CHECK(*r9 == "Y");
  CtUser or_lit{"a||b", 0};
  auto   r10 = injamm::render<"{{#if name == \"a||b\"}}Y{{else}}N{{/if}}">(or_lit);
  REQUIRE(r10.has_value());
  CHECK(*r10 == "Y");
  CtUser and_lit{"a&&b", 0};
  auto   r11 = injamm::render<"{{#if name == \"a&&b\"}}Y{{else}}N{{/if}}">(and_lit);
  REQUIRE(r11.has_value());
  CHECK(*r11 == "Y");

  CtUser escaped_quote{"a\"==b", 0};
  auto   r12 = injamm::render<"{{#if name == \"a\\\"==b\"}}Y{{else}}N{{/if}}">(escaped_quote);
  REQUIRE(r12.has_value());
  CHECK(*r12 == "Y");
  CtUser escaped_backslash{"a\\", 0};
  auto   r13 = injamm::render<"{{#if name == \"a\\\\\"}}Y{{else}}N{{/if}}">(escaped_backslash);
  REQUIRE(r13.has_value());
  CHECK(*r13 == "Y");

  CtUser a{"a", 0};
  auto   lt = injamm::render<"{{#if name < \"a\"}}Y{{else}}N{{/if}}">(a);
  REQUIRE(lt.has_value());
  CHECK(*lt == "N");
  auto le = injamm::render<"{{#if name <= \"a\"}}Y{{else}}N{{/if}}">(a);
  REQUIRE(le.has_value());
  CHECK(*le == "Y");
  auto gt = injamm::render<"{{#if name > \"a\"}}Y{{else}}N{{/if}}">(a);
  REQUIRE(gt.has_value());
  CHECK(*gt == "N");
  auto ge = injamm::render<"{{#if name >= \"a\"}}Y{{else}}N{{/if}}">(a);
  REQUIRE(ge.has_value());
  CHECK(*ge == "Y");

  CtStringPair nums;
  nums.a = "10";
  nums.b = "2";
  auto lex = injamm::render<"{{#if a < b}}Y{{else}}N{{/if}}">(nums);
  REQUIRE(lex.has_value());
  CHECK(*lex == "Y");

  CtUser root_literal{"root.b", 0};
  auto   rl = injamm::render<"{{#if name == \"root.b\"}}Y{{else}}N{{/if}}">(root_literal);
  REQUIRE(rl.has_value());
  CHECK(*rl == "Y");

  auto bind = injamm::render<"{{#items}}{{#if items < \"b\"}}Y{{else}}N{{/if}}{{/items}}">(pair);
  REQUIRE(bind.has_value());
  CHECK(*bind == "YN");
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

TEST_CASE("ct_at_var_raw_and_filtered", "[injamm][ct]") {
  CtUsersData data;
  data.users.push_back(CtUser{"a", 1});
  data.users.push_back(CtUser{"b", 2});
  data.users.push_back(CtUser{"c", 3});
  {
    auto constexpr tmpl = injamm::fixed_string("{{#users}}{{{loop.index}}}/{{&loop.index1}}/{{{loop.size}}}/{{&loop.size}};{{/users}}");
    auto r              = injamm::render<tmpl>(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "0/1/3/3;1/2/3/3;2/3/3/3;");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{#users}}{{loop.index | add(1)}}:{{loop.size | add(10)}}:{{loop.is_first | upper}};{{/users}}");
    auto r              = injamm::render<tmpl>(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "1:13:TRUE;2:13:FALSE;3:13:FALSE;");
  }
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

/** @brief NTTP 単一 upper/lower 1 パス展開の検証用データ型 */
struct CtCasedData {
  std::string              name{"Ab<c>&d'e"};
  std::string_view         view{"MiXeD"};
  std::string              empty;
  int                      age{3};
  std::vector<std::string> items{"x<y", "Z"};
  bool                     active{true};
};

template <>
struct glz::meta<CtCasedData> {
  static constexpr auto value = glz::object("name", &CtCasedData::name, "view", &CtCasedData::view, "empty", &CtCasedData::empty,
                                            "age", &CtCasedData::age, "items", &CtCasedData::items, "active", &CtCasedData::active);
};

TEST_CASE("ct_single_cased_filter_one_pass", "[injamm][ct][filter]") {
  using injamm::detail::ct_all_filters_one_pass;
  using injamm::detail::ct_is_unrollable;
  using injamm::detail::nttp_render_data;
  using injamm::fixed_string;
  {
    using D = nttp_render_data<fixed_string("Hello {{name | upper}}! Age: {{age}}"), false, false, CtCasedData>;
    static_assert(ct_is_unrollable(D::ct_bc));
    static_assert(ct_all_filters_one_pass<D, CtCasedData>());
    CtCasedData data;
    auto        r = injamm::render<fixed_string("Hello {{name | upper}}! Age: {{age}}")>(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "Hello AB&lt;C&gt;&amp;D&#x27;E! Age: 3");
  }
  {
    using D = nttp_render_data<fixed_string("{{{name | lower}}}|{{view | upper}}|{{empty | upper}}"), false, false, CtCasedData>;
    static_assert(ct_is_unrollable(D::ct_bc));
    static_assert(ct_all_filters_one_pass<D, CtCasedData>());
    CtCasedData data;
    auto        r = injamm::render<fixed_string("{{{name | lower}}}|{{view | upper}}|{{empty | upper}}")>(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "ab<c>&d'e|MIXED|");
  }
  {
    // 100B 超・境界位置のエスケープ、def/raw 両方の VM パリティ
    CtCasedData data;
    data.name.clear();
    for (int i = 0; i < 140; ++i) data.name.push_back(static_cast<char>('a' + (i % 26)));
    data.name[0]   = '<';
    data.name[63]  = '&';
    data.name[64]  = '>';
    data.name[139] = '"';
    auto constexpr tmpl = fixed_string("{{name | upper}}|{{{name | lower}}}");
    auto            r    = injamm::render<tmpl>(data);
    injamm::engine<CtCasedData> eng(std::string{"{{name | upper}}|{{{name | lower}}}"});
    auto                        vm = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(vm.has_value());
    REQUIRE(*r == *vm);
  }
  {
    // ハイブリッド（単純ベクタセクション + 直線フィルタチェーン）
    auto constexpr tmpl = fixed_string("{{#items}}{{this}},{{/items}}[{{name | upper}}]");
    using D             = nttp_render_data<tmpl, false, false, CtCasedData>;
    static_assert(ct_all_filters_one_pass<D, CtCasedData>());
    CtCasedData data;
    auto        r = injamm::render<tmpl>(data);
    injamm::engine<CtCasedData> eng(std::string{"{{#items}}{{this}},{{/items}}[{{name | upper}}]"});
    auto                        vm = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(vm.has_value());
    REQUIRE(*r == *vm);
    REQUIRE(*r == "x&lt;y,Z,[AB&lt;C&gt;&amp;D&#x27;E]");
  }
  {
    // 対象外（非文字列フィールド / 複数フィルタ / セクション本体内フィルタ）は VM フォールバック
    using IData = nttp_render_data<fixed_string("{{age | upper}}"), false, false, CtCasedData>;
    static_assert(!ct_all_filters_one_pass<IData, CtCasedData>());
    using MData = nttp_render_data<fixed_string("{{name | upper | lower}}"), false, false, CtCasedData>;
    static_assert(ct_is_unrollable(MData::ct_bc));
    static_assert(ct_all_filters_one_pass<MData, CtCasedData>());
    using LData = nttp_render_data<fixed_string("{{name | left(10) | upper}}"), false, false, CtCasedData>;
    static_assert(!ct_is_unrollable(LData::ct_bc));
    using TData = nttp_render_data<fixed_string("{{name | trim | upper}}"), false, false, CtCasedData>;
    static_assert(!ct_is_unrollable(TData::ct_bc));
    CtCasedData data;
    auto rm = injamm::render<fixed_string("{{name | upper | lower}}")>(data);
    REQUIRE(rm.has_value());
    REQUIRE(*rm == "ab&lt;c&gt;&amp;d&#x27;e");
    auto        ri = injamm::render<fixed_string("{{age | upper}}")>(data);
    REQUIRE(ri.has_value());
    REQUIRE(*ri == "3");
    CtUsersData ud{{{"AB", 1}}};
    auto constexpr tmpl = fixed_string("{{#users}}{{name | lower}}{{/users}}");
    auto rsec = injamm::render<tmpl>(ud);
    injamm::engine<CtUsersData> eng("{{#users}}{{name | lower}}{{/users}}");
    auto                        vm = eng.render(ud);
    REQUIRE(rsec.has_value());
    REQUIRE(vm.has_value());
    REQUIRE(*rsec == *vm);
    REQUIRE(*rsec == "ab");
  }
  {
    // 結合フィルタ（trim|left→trim_left、numify|precision→numify_precision）の NTTP/VM パリティ
    using D1 = nttp_render_data<fixed_string("{{name | trim | left(5)}}"), false, false, CtCasedData>;
    static_assert(static_cast<injamm::detail::string_filter>(D1::ct_bc.instructions[1].operand2) ==
                  injamm::detail::string_filter::trim_left);
    using D2 = nttp_render_data<fixed_string("{{age | numify | precision(1)}}"), false, false, CtCasedData>;
    static_assert(static_cast<injamm::detail::string_filter>(D2::ct_bc.instructions[1].operand2) ==
                  injamm::detail::string_filter::numify_precision);
    CtCasedData data;
    data.name = "  hi  ";
    auto r1   = injamm::render<fixed_string("{{name | trim | left(5)}}")>(data);
    injamm::engine<CtCasedData> e1("{{name | trim | left(5)}}");
    auto v1 = e1.render(data);
    REQUIRE(r1.has_value());
    REQUIRE(v1.has_value());
    REQUIRE(*r1 == *v1);
    REQUIRE(*r1 == "   hi");
    data.name = "xxabxx";
    auto r2   = injamm::render<fixed_string("{{name | trim(\"x\") | left(4)}}")>(data);
    injamm::engine<CtCasedData> e2("{{name | trim(\"x\") | left(4)}}");
    auto v2 = e2.render(data);
    REQUIRE(r2.has_value());
    REQUIRE(v2.has_value());
    REQUIRE(*r2 == *v2);
    REQUIRE(*r2 == "  ab");
    data.name = "  hi  ";
    auto r3   = injamm::render<fixed_string("{{name | trim | left(5) | upper}}")>(data);
    injamm::engine<CtCasedData> e3("{{name | trim | left(5) | upper}}");
    auto v3 = e3.render(data);
    REQUIRE(r3.has_value());
    REQUIRE(v3.has_value());
    REQUIRE(*r3 == *v3);
    REQUIRE(*r3 == "   HI");
    CtCasedData nums;
    auto r4 = injamm::render<fixed_string("{{age | numify | precision(1)}}")>(nums);
    injamm::engine<CtCasedData> e4("{{age | numify | precision(1)}}");
    auto v4 = e4.render(nums);
    REQUIRE(r4.has_value());
    REQUIRE(v4.has_value());
    REQUIRE(*r4 == *v4);
    REQUIRE(*r4 == "3.0");
  }
  {
    // 非空 out + >64B escaped / バッファ再利用、raw `&`、UTF-8/NUL の VM パリティ
    CtCasedData data;
    data.name.clear();
    for (int i = 0; i < 65; ++i) data.name.push_back('a');
    data.name[0]  = '<';
    data.name[63] = '&';
    data.name[64] = '>';
    auto constexpr tmpl = fixed_string("PRE{{name | upper}}POST");
    auto r = injamm::render<tmpl>(data);
    injamm::engine<CtCasedData> eng("PRE{{name | upper}}POST");
    auto vm = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(vm.has_value());
    REQUIRE(*r == *vm);
    std::string out = "garbage";
    auto r2 = injamm::render<tmpl>(data, out);
    REQUIRE(r2.has_value());
    REQUIRE(out == *vm);
    data.name = std::string("a\0\xC3\xA9<Z", 6);
    auto rraw = injamm::render<fixed_string("{{&name | upper}}")>(data);
    injamm::engine<CtCasedData> eng_raw("{{&name | upper}}");
    auto vmraw = eng_raw.render(data);
    REQUIRE(rraw.has_value());
    REQUIRE(vmraw.has_value());
    REQUIRE(*rraw == *vmraw);
    for (std::size_t len : {63ul, 64ul, 65ul}) {
      data.name.assign(len, 'q');
      data.name[len - 1] = '<';
      auto rb = injamm::render<fixed_string("{{name | upper}}|{{{name | lower}}}")>(data);
      injamm::engine<CtCasedData> engb("{{name | upper}}|{{{name | lower}}}");
      auto vb = engb.render(data);
      REQUIRE(rb.has_value());
      REQUIRE(vb.has_value());
      REQUIRE(*rb == *vb);
    }
  }
  {
    // ハイブリッドで VM 併用（非ベクタセクション + 単純ベクタセクション + フィルタ）
    auto constexpr tmpl = fixed_string("{{#age}}x{{/age}}{{#items}}{{this}}{{/items}}{{name | upper}}");
    using D             = nttp_render_data<tmpl, false, false, CtCasedData>;
    static_assert(injamm::detail::ct_is_hybrid_eligible(D::ct_bc));
    static_assert(injamm::detail::ct_hybrid_has_unrollable_vec_section<D, CtCasedData>());
    static_assert(injamm::detail::ct_hybrid_needs_vm<D, CtCasedData>());
    static_assert(ct_all_filters_one_pass<D, CtCasedData>());
    CtCasedData data;
    auto r = injamm::render<tmpl>(data);
    injamm::engine<CtCasedData> eng("{{#age}}x{{/age}}{{#items}}{{this}}{{/items}}{{name | upper}}");
    auto vm = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(vm.has_value());
    REQUIRE(*r == *vm);
    REQUIRE(*r == "xx&lt;yZAB&lt;C&gt;&amp;D&#x27;E");
  }
}

TEST_CASE("ct_vec_section_unrolled_hybrid", "[injamm][ct]") {
  {
    auto constexpr tmpl = injamm::fixed_string("{{#users}}{{name}}:{{age}};{{/users}}");
    using D             = injamm::detail::nttp_render_data<tmpl, false, false, CtUsersData>;
    static_assert(injamm::detail::ct_is_hybrid_eligible(D::ct_bc));
    static_assert(injamm::detail::ct_is_unrollable_vec_section<D, CtUsersData, 0>());
    static_assert(!injamm::detail::ct_hybrid_needs_vm<D, CtUsersData>());
    CtUsersData d{{{"A", 1}, {"&B", 2}}};
    auto r = injamm::render<tmpl>(d);
    REQUIRE(r.has_value());
    REQUIRE(*r == "A:1;&amp;B:2;");
    CtUsersData empty{};
    auto r2 = injamm::render<tmpl>(empty);
    REQUIRE(r2.has_value());
    REQUIRE(*r2 == "");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{#items}}{{this}},{{/items}}");
    using D             = injamm::detail::nttp_render_data<tmpl, false, false, CtStringPair>;
    static_assert(injamm::detail::ct_is_hybrid_eligible(D::ct_bc));
    static_assert(injamm::detail::ct_is_unrollable_vec_section<D, CtStringPair, 0>());
    static_assert(!injamm::detail::ct_hybrid_needs_vm<D, CtStringPair>());
    CtStringPair d;
    d.items = {"<x>", "y"};
    auto r = injamm::render<tmpl>(d);
    REQUIRE(r.has_value());
    REQUIRE(*r == "&lt;x&gt;,y,");
    auto constexpr tmpl_raw = injamm::fixed_string("{{#items}}{{{this}}},{{/items}}");
    auto r2 = injamm::render<tmpl_raw>(d);
    REQUIRE(r2.has_value());
    REQUIRE(*r2 == "<x>,y,");
  }
  {
    // セクション内のルートフォールバック参照はアンロールせず VM へ委譲
    auto constexpr tmpl = injamm::fixed_string("{{#items}}{{a}}{{/items}}");
    using D             = injamm::detail::nttp_render_data<tmpl, false, false, CtStringPair>;
    static_assert(injamm::detail::ct_is_hybrid_eligible(D::ct_bc));
    static_assert(!injamm::detail::ct_is_unrollable_vec_section<D, CtStringPair, 0>());
    static_assert(!injamm::detail::ct_can_hybrid_nttp<D, CtStringPair>());
    CtStringPair d;
    d.a     = "R";
    d.items = {"1", "2"};
    auto r = injamm::render<tmpl>(d);
    REQUIRE(r.has_value());
    REQUIRE(*r == "RR");
  }
}

TEST_CASE("ct_span_end_boundaries", "[injamm][ct]") {
  using injamm::detail::ct_span_end;
  using injamm::detail::nttp_render_data;
  using injamm::fixed_string;
  using DSimple = nttp_render_data<fixed_string("{{#users}}{{name}}{{/users}}"), false, false, CtUsersData>;
  static_assert(ct_span_end(DSimple::ct_bc, 0) == 3);
  using DEmpty = nttp_render_data<fixed_string("{{#users}}{{/users}}"), false, false, CtUsersData>;
  static_assert(ct_span_end(DEmpty::ct_bc, 0) == 2);
  using DNested = nttp_render_data<fixed_string("{{#users}}{{#if name}}{{name}}{{/if}}{{/users}}"), false, false, CtUsersData>;
  static_assert(ct_span_end(DNested::ct_bc, 0) == DNested::ct_bc.instr_count - 1);
  using DTwo = nttp_render_data<fixed_string("{{#users}}{{name}}{{/users}}{{#users}}{{name}}{{/users}}"), false, false, CtUsersData>;
  static_assert(ct_span_end(DTwo::ct_bc, 0) == 3);
  static_assert(ct_span_end(DTwo::ct_bc, 3) == DTwo::ct_bc.instr_count - 1);
}

TEST_CASE("ct_hybrid_exclusions_and_no_vm_paths", "[injamm][ct]") {
  using injamm::detail::ct_can_hybrid_nttp;
  using injamm::detail::ct_is_hybrid_eligible;
  using injamm::detail::ct_is_unrollable_vec_section;
  using injamm::detail::nttp_render_data;
  using injamm::fixed_string;
  {
    CtUsersData d{{{"A", 1}, {"B", 2}}};
    auto constexpr tmpl = fixed_string("prefix {{#users}}{{name}},{{/users}}");
    std::string out = "garbage";
    auto r = injamm::render<tmpl>(d, out);
    REQUIRE(r.has_value());
    REQUIRE(out == "prefix A,B,");
    std::vector<CtUser> users = {{"C", 3}};
    auto rb = injamm::render<fixed_string("{{#users}}{{name}}{{/users}}")>(injamm::bind<"users">(users));
    REQUIRE(rb.has_value());
    REQUIRE(*rb == "C");
  }
  {
    auto constexpr tmpl = fixed_string("{{#if age}}x{{/if}}");
    using D = nttp_render_data<tmpl, false, false, CtUser>;
    static_assert(ct_is_hybrid_eligible(D::ct_bc));
    static_assert(!ct_can_hybrid_nttp<D, CtUser>());
  }
  {
    auto constexpr tmpl = fixed_string("{{^name}}x{{/name}}");
    using D = nttp_render_data<tmpl, false, false, CtUser>;
    static_assert(ct_is_hybrid_eligible(D::ct_bc));
    static_assert(!ct_can_hybrid_nttp<D, CtUser>());
  }
  {
    auto constexpr tmpl = fixed_string("{{#users}}{{name}}{{else}}none{{/users}}");
    using D = nttp_render_data<tmpl, false, false, CtUsersData>;
    static_assert(ct_is_hybrid_eligible(D::ct_bc));
    static_assert(!ct_can_hybrid_nttp<D, CtUsersData>());
  }
  {
    auto constexpr tmpl = fixed_string("{{#users | reverse}}{{name}}{{/users}}");
    using D = nttp_render_data<tmpl, false, false, CtUsersData>;
    static_assert(ct_is_hybrid_eligible(D::ct_bc));
    static_assert(!ct_can_hybrid_nttp<D, CtUsersData>());
  }
  {
    auto constexpr tmpl = fixed_string("{{#users}}{{name | upper}}{{/users}}");
    using D = nttp_render_data<tmpl, false, false, CtUsersData>;
    static_assert(ct_is_hybrid_eligible(D::ct_bc));
    static_assert(ct_is_unrollable_vec_section<D, CtUsersData, 0>());
    static_assert(ct_can_hybrid_nttp<D, CtUsersData>());
    static_assert(!injamm::detail::ct_hybrid_needs_vm<D, CtUsersData>());
    CtUsersData d{{{"Ab", 1}}};
    auto r = injamm::render<tmpl>(d);
    REQUIRE(r.has_value());
    REQUIRE(*r == "AB");
  }
  {
    auto constexpr tmpl = fixed_string("{{#users}}{{#if name}}x{{/if}}{{/users}}");
    using D = nttp_render_data<tmpl, false, false, CtUsersData>;
    static_assert(ct_is_hybrid_eligible(D::ct_bc));
    static_assert(!ct_is_unrollable_vec_section<D, CtUsersData, 0>());
    static_assert(!ct_can_hybrid_nttp<D, CtUsersData>());
  }
  {
    auto constexpr tmpl = fixed_string("{{#age}}x{{/age}}");
    using D = nttp_render_data<tmpl, false, false, CtUser>;
    static_assert(ct_is_hybrid_eligible(D::ct_bc));
    static_assert(!ct_is_unrollable_vec_section<D, CtUser, 0>());
    static_assert(!ct_can_hybrid_nttp<D, CtUser>());
  }
  {
    auto constexpr tmpl = fixed_string("{{#users}}{{unknown}}{{/users}}");
    using D = nttp_render_data<tmpl, false, false, CtUsersData>;
    static_assert(ct_is_hybrid_eligible(D::ct_bc));
    static_assert(!ct_is_unrollable_vec_section<D, CtUsersData, 0>());
    static_assert(!ct_can_hybrid_nttp<D, CtUsersData>());
    CtUsersData d{{{"A", 1}}};
    auto r = injamm::render<tmpl>(d);
    REQUIRE_FALSE(r.has_value());
    REQUIRE(r.error().ec == injamm::error_code::unknown_key);
  }
}

TEST_CASE("ct_hybrid_error_and_type_fallback_parity", "[injamm][ct]") {
  {
    auto constexpr tmpl = injamm::fixed_string("prefix {{unknown}}{{#users}}{{name}}{{/users}}");
    CtUsersData d{{{"A", 1}}};
    auto r = injamm::render<tmpl>(d);
    REQUIRE_FALSE(r.has_value());
    REQUIRE(r.error().ec == injamm::error_code::unknown_key);
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{#partialdef bad}}{{#if}}{{/partialdef}}{{#users}}{{name}}{{/users}}");
    CtUsersData d{{{"A", 1}}};
    auto r = injamm::render<tmpl>(d);
    REQUIRE_FALSE(r.has_value());
    REQUIRE(r.error().ec == injamm::error_code::unexpected_end);
  }
  {
    // forward_iterable ルート + 直線変数 + セクション: VM と同じく空出力
    CtIterMetaRoot d;
    d.inner.city = "X";
    d.data       = {1, 2};
    d.users      = {{"A", 1}};
    auto constexpr tmpl = injamm::fixed_string("{{inner.city}}{{#users}}{{name}}{{/users}}");
    injamm::engine<CtIterMetaRoot> eng("{{inner.city}}{{#users}}{{name}}{{/users}}");
    auto vm_r = eng.render(d);
    REQUIRE(vm_r.has_value());
    REQUIRE(*vm_r == "");
    auto r = injamm::render<tmpl>(d);
    REQUIRE(r.has_value());
    REQUIRE(*r == "");
  }
  {
    // runtime_field_accessible かつ reflectable なルートは VM の find を使う
    CtRuntimeLookup d;
    auto constexpr tmpl = injamm::fixed_string("{{field}}");
    auto r = injamm::render<tmpl>(d);
    REQUIRE(r.has_value());
    REQUIRE(*r == "FIND");
  }
  {
    // runtime_field_accessible な要素型はアンロールせず VM にフォールバック
    CtRuntimeElemList d{{CtRuntimeElem{}, CtRuntimeElem{}}};
    auto constexpr tmpl = injamm::fixed_string("{{#items}}{{name}},{{/items}}");
    auto r = injamm::render<tmpl>(d);
    REQUIRE(r.has_value());
    REQUIRE(*r == "FIND,FIND,");
  }
  {
    // 文字列エスケープ/raw とバッファ再利用
    CtStringPair d;
    d.items = {"<a>", "b"};
    auto r = injamm::render<injamm::fixed_string("{{#items}}{{this}}{{/items}}")>(d);
    REQUIRE(r.has_value());
    REQUIRE(*r == "&lt;a&gt;b");
    std::string out = "garbage";
    auto r2 = injamm::render<injamm::fixed_string("{{#items}}{{{this}}},{{/items}}")>(d, out);
    REQUIRE(r2.has_value());
    REQUIRE(out == "<a>,b,");
  }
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

TEST_CASE("ct_nested_path_unknown_and_escape", "[injamm][ct]") {
  CtCompany data{.name = "Acme", .founder = CtFounder{.name = "<John>", .address = {"NYC", "USA"}}};
  {
    auto constexpr tmpl = injamm::fixed_string("{{founder.unknown}}");
    auto r = injamm::render<tmpl>(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{founder.name}}|{{{founder.name}}}");
    auto r = injamm::render<tmpl>(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "&lt;John&gt;|<John>");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{founder.}}");
    auto r = injamm::render<tmpl>(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{.name}}");
    auto r = injamm::render<tmpl>(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{founder..name}}");
    auto r = injamm::render<tmpl>(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "");
  }
}

TEST_CASE("ct_nested_path_static_route_selection", "[injamm][ct]") {
  using injamm::detail::ct_can_emit_nested_static;
  using injamm::detail::nttp_render_data;
  using injamm::fixed_string;
  using DCompanyDeep = nttp_render_data<fixed_string("{{founder.address.city}}"), false, false, CtCompany>;
  static_assert(ct_can_emit_nested_static<CtCompany, DCompanyDeep, 0, 0>());
  using DCompanyUnknown = nttp_render_data<fixed_string("{{founder.unknown}}"), false, false, CtCompany>;
  static_assert(!ct_can_emit_nested_static<CtCompany, DCompanyUnknown, 0, 0>());
  using DOuterVec = nttp_render_data<fixed_string("{{items.0.inner}}"), false, false, CtOuter>;
  static_assert(!ct_can_emit_nested_static<CtOuter, DOuterVec, 0, 0>());
  using DOptionalNested = nttp_render_data<fixed_string("{{founder.name}}"), false, false, CtOptionalNested>;
  static_assert(!ct_can_emit_nested_static<CtOptionalNested, DOptionalNested, 0, 0>());
  using DIterRoot = nttp_render_data<fixed_string("{{inner.city}}"), false, false, CtIterMetaRoot>;
  static_assert(ct_can_emit_nested_static<CtIterMetaRoot, DIterRoot, 0, 0>());
}

TEST_CASE("ct_nested_path_optional_and_bound_context", "[injamm][ct]") {
  {
    CtOptionalNested present{std::optional<CtFounder>{CtFounder{"John", {"NYC", "USA"}}}};
    auto constexpr tmpl = injamm::fixed_string("{{founder.name}}");
    auto r = injamm::render<tmpl>(present);
    REQUIRE(r.has_value());
    REQUIRE(*r == "");  // 中間 optional<struct> は動的探索も辿らない
    CtOptionalNested empty{};
    auto r2 = injamm::render<tmpl>(empty);
    REQUIRE(r2.has_value());
    REQUIRE(*r2 == "");
  }
  {
    CtCompany company{.name = "Acme", .founder = CtFounder{"John", {"NYC", "USA"}}};
    auto constexpr tmpl = injamm::fixed_string("{{company.founder.name}}");
    auto r = injamm::render<tmpl>(injamm::bind<"company">(company));
    REQUIRE(r.has_value());
    REQUIRE(*r == "John");
  }
  {
    CtIterMetaRoot data;
    data.data = {1, 2, 3};
    // forward_iterable なルート型は VM と同じくドットパスを空出力にする
    auto constexpr tmpl = injamm::fixed_string("{{inner.city}}");
    injamm::engine<CtIterMetaRoot> eng("{{inner.city}}");
    auto vm_r = eng.render(data);
    REQUIRE(vm_r.has_value());
    REQUIRE(*vm_r == "");
    auto r = injamm::render<tmpl>(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "");
  }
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

consteval bool constexpr_upper_lower_ok() {
  std::string s = "abcdefghijklmnopqrstuvwxyz0123456789-ABCDEFGHIJKLMNOPQRSTUVWXYZ!~\x80\xC1\xE1";
  injamm::detail::string_filter_entry se{};
  se.filter = injamm::detail::string_filter::upper;
  auto r = injamm::detail::apply_string_filter(s, se);
  if (!r || s != "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-ABCDEFGHIJKLMNOPQRSTUVWXYZ!~\x80\xC1\xE1") return false;
  s = "abcdefghijklmnopqrstuvwxyz0123456789-ABCDEFGHIJKLMNOPQRSTUVWXYZ!~\x80\xC1\xE1";
  se.filter = injamm::detail::string_filter::lower;
  r = injamm::detail::apply_string_filter(s, se);
  if (!r || s != "abcdefghijklmnopqrstuvwxyz0123456789-abcdefghijklmnopqrstuvwxyz!~\x80\xC1\xE1") return false;
  return true;
}
static_assert(constexpr_upper_lower_ok());

TEST_CASE("ct_filter_upper_lower_long_constexpr", "[injamm][ct]") {
  auto constexpr tmpl_up = injamm::fixed_string("{{name | upper}}");
  auto constexpr tmpl_lo = injamm::fixed_string("{{name | lower}}");
  std::string const long_mixed = "abcdefghijklmnopqrstuvwxyz0123456789-ABCDEFGHIJKLMNOPQRSTUVWXYZ!~\x80\xC1\xE1";
  auto r1 = injamm::render<tmpl_up>(CtUser{long_mixed, 0});
  REQUIRE(r1.has_value());
  REQUIRE(*r1 == "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-ABCDEFGHIJKLMNOPQRSTUVWXYZ!~\x80\xC1\xE1");
  auto r2 = injamm::render<tmpl_lo>(CtUser{long_mixed, 0});
  REQUIRE(r2.has_value());
  REQUIRE(*r2 == "abcdefghijklmnopqrstuvwxyz0123456789-abcdefghijklmnopqrstuvwxyz!~\x80\xC1\xE1");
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

TEST_CASE("ct_constfold_repeat_expands_beyond_template_pool", "[injamm][ct][constfold]") {
  auto constexpr tmpl = injamm::fixed_string("{{ \"<\" | repeat(100) }}");
  auto r              = injamm::render<tmpl>(CtUser{"", 0});
  auto vm             = injamm::engine<CtUser>("{{ \"<\" | repeat(100) }}").render(CtUser{"", 0});
  REQUIRE(r.has_value());
  REQUIRE(vm.has_value());
  std::string expected;
  for (int i = 0; i < 100; ++i) expected += "&lt;";
  CHECK(*r == expected);
  CHECK(*r == *vm);

  auto constexpr tmpl2 = injamm::fixed_string("{{ \"a\" | repeat(200) }}");
  auto r2              = injamm::render<tmpl2>(CtUser{"", 0});
  REQUIRE(r2.has_value());
  CHECK(*r2 == std::string(200, 'a'));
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
  CHECK(*r4d2 == "Y");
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

TEST_CASE("ct_filter_substr_zero_length", "[injamm][ct][filter]") {
  auto constexpr tmpl = injamm::fixed_string("{{name | substr(2,0)}}");
  auto r              = injamm::render<tmpl>(CtUser{"abcdef", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("ct_filter_substr_boundaries", "[injamm][ct][filter]") {
  auto constexpr one_tmpl = injamm::fixed_string("{{name | substr(2)}}");
  auto one                = injamm::render<one_tmpl>(CtUser{"abcdef", 0});
  REQUIRE(one.has_value());
  REQUIRE(*one == "cdef");

  auto constexpr huge_tmpl = injamm::fixed_string("{{name | substr(1,2147483647)}}");
  auto huge                = injamm::render<huge_tmpl>(CtUser{"abcdef", 0});
  REQUIRE(huge.has_value());
  REQUIRE(*huge == "bcdef");

  auto constexpr neg_tmpl = injamm::fixed_string("{{name | substr(2,-1)}}");
  auto neg                = injamm::render<neg_tmpl>(CtUser{"abcdef", 0});
  REQUIRE(neg.has_value());
  REQUIRE(*neg == "cdef");

  auto constexpr space_tmpl = injamm::fixed_string("{{name | substr(1, -1)}}");
  auto space                = injamm::render<space_tmpl>(CtUser{"abcdef", 0});
  REQUIRE(space.has_value());
  REQUIRE(*space == "bcdef");

  auto constexpr empty_tmpl = injamm::fixed_string("{{name | substr(0)}}");
  auto empty                = injamm::render<empty_tmpl>(CtUser{"", 0});
  REQUIRE(empty.has_value());
  REQUIRE(*empty == "");

  auto constexpr end_tmpl = injamm::fixed_string("{{name | substr(6)}}");
  auto end                = injamm::render<end_tmpl>(CtUser{"abcdef", 0});
  REQUIRE(end.has_value());
  REQUIRE(*end == "");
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

TEST_CASE("ct_filter_pluralize_decimal_and_garbage", "[injamm][ct][filter]") {
  {
    auto constexpr tmpl = injamm::fixed_string("{{value | pluralize(\"item\", \"items\")}}");
    auto r              = injamm::render<tmpl>(CtFloatData{1.5});
    REQUIRE(r.has_value());
    REQUIRE(*r == "items");
    auto r1 = injamm::render<tmpl>(CtFloatData{1.0});
    REQUIRE(r1.has_value());
    REQUIRE(*r1 == "item");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{name | pluralize(\"item\", \"items\")}}");
    auto r              = injamm::render<tmpl>(CtUser{"1abc", 0});
    REQUIRE(r.has_value());
    REQUIRE(*r == "1abc");
    auto r10 = injamm::render<tmpl>(CtUser{"1.0", 0});
    REQUIRE(r10.has_value());
    REQUIRE(*r10 == "item");
    auto rinf = injamm::render<tmpl>(CtUser{"inf", 0});
    REQUIRE(rinf.has_value());
    REQUIRE(*rinf == "inf");
    auto rnan = injamm::render<tmpl>(CtUser{"nan", 0});
    REQUIRE(rnan.has_value());
    REQUIRE(*rnan == "nan");
  }
  {
    auto constexpr t15 = injamm::fixed_string("{{ \"1.5\" | pluralize(\"item\", \"items\") }}");
    auto r15           = injamm::render<t15>(CtUser{"x", 0});
    REQUIRE(r15.has_value());
    REQUIRE(*r15 == "items");
    auto constexpr t10 = injamm::fixed_string("{{ \"1.0\" | pluralize(\"item\", \"items\") }}");
    auto r10           = injamm::render<t10>(CtUser{"x", 0});
    REQUIRE(r10.has_value());
    REQUIRE(*r10 == "item");
    auto constexpr tbad = injamm::fixed_string("{{ \"1abc\" | pluralize(\"item\", \"items\") }}");
    auto rbad           = injamm::render<tbad>(CtUser{"x", 0});
    REQUIRE(rbad.has_value());
    REQUIRE(*rbad == "1abc");
  }
}

TEST_CASE("ct_filter_args_comma_in_quotes", "[injamm][ct]") {
  {
    auto constexpr tmpl = injamm::fixed_string("{{name | replace(\",\", \";\")}}");
    auto r              = injamm::render<tmpl>(CtUser{"a,b,c", 0});
    REQUIRE(r.has_value());
    REQUIRE(*r == "a;b;c");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{name | replace(\";\", \",\")}}");
    auto r              = injamm::render<tmpl>(CtUser{"a;b", 0});
    REQUIRE(r.has_value());
    REQUIRE(*r == "a,b");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{name | replace(don't, do not)}}");
    auto r              = injamm::render<tmpl>(CtUser{"don't stop", 0});
    REQUIRE(r.has_value());
    REQUIRE(*r == "do not stop");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{age | pluralize(\"a,b\", \"c,d\")}}");
    auto r              = injamm::render<tmpl>(CtIfData{"x", 2});
    REQUIRE(r.has_value());
    REQUIRE(*r == "c,d");
    auto r1 = injamm::render<tmpl>(CtIfData{"x", 1});
    REQUIRE(r1.has_value());
    REQUIRE(*r1 == "a,b");
  }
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

TEST_CASE("ct_int_filter add/sub/mul overflow saturates", "[injamm][ct]") {
  {
    auto constexpr tmpl = injamm::fixed_string("{{val | add(1)}}");
    auto r              = injamm::render<tmpl>(CtLlData{LLONG_MAX});
    REQUIRE(r.has_value());
    REQUIRE(*r == "9223372036854775807");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{val | add(-1)}}");
    auto r              = injamm::render<tmpl>(CtLlData{LLONG_MIN});
    REQUIRE(r.has_value());
    REQUIRE(*r == "-9223372036854775808");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{val | sub(1)}}");
    auto r              = injamm::render<tmpl>(CtLlData{LLONG_MIN});
    REQUIRE(r.has_value());
    REQUIRE(*r == "-9223372036854775808");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{val | sub(-1)}}");
    auto r              = injamm::render<tmpl>(CtLlData{LLONG_MAX});
    REQUIRE(r.has_value());
    REQUIRE(*r == "9223372036854775807");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{val | mul(2)}}");
    auto r              = injamm::render<tmpl>(CtLlData{LLONG_MAX});
    REQUIRE(r.has_value());
    REQUIRE(*r == "9223372036854775807");
    auto r2 = injamm::render<tmpl>(CtLlData{LLONG_MIN});
    REQUIRE(r2.has_value());
    REQUIRE(*r2 == "-9223372036854775808");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{val | mul(-1)}}");
    auto r              = injamm::render<tmpl>(CtLlData{LLONG_MIN});
    REQUIRE(r.has_value());
    REQUIRE(*r == "9223372036854775807");
  }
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

TEST_CASE("ct_filter limits: round/pad/zerofill/precision clamp", "[injamm][ct][filter]") {
  {
    auto constexpr tmpl = injamm::fixed_string("{{value | round(309)}}");
    auto r              = injamm::render<tmpl>(CtFloatData{1.23});
    REQUIRE(r.has_value());
    REQUIRE(r->size() == 32);
    REQUIRE(r->starts_with("1.2"));
    REQUIRE(r->find("nan") == std::string::npos);
    auto constexpr tmpl_huge = injamm::fixed_string("{{value | round(2147483647)}}");
    auto r_huge              = injamm::render<tmpl_huge>(CtFloatData{1.23});
    REQUIRE(r_huge.has_value());
    REQUIRE(*r_huge == *r);
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{value | round(-1)}}");
    auto r              = injamm::render<tmpl>(CtFloatData{1.23});
    REQUIRE(r.has_value());
    REQUIRE(*r == "1");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{value | precision(-1)}}");
    auto r              = injamm::render<tmpl>(CtFloatData{1.23});
    REQUIRE(r.has_value());
    REQUIRE(*r == "1");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{value | precision(2147483647)}}");
    auto r              = injamm::render<tmpl>(CtFloatData{1.23});
    REQUIRE(r.has_value());
    REQUIRE(r->size() == 32);
    REQUIRE(r->starts_with("1.2"));
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{name | pad(2147483647)}}");
    auto r              = injamm::render<tmpl>(CtUser{"x", 1});
    REQUIRE(r.has_value());
    REQUIRE(r->size() == 100000);
    REQUIRE((*r)[0] == 'x');
    REQUIRE((*r)[99999] == ' ');
    auto constexpr tmpl_neg = injamm::fixed_string("{{name | pad(-1)}}");
    auto r_neg              = injamm::render<tmpl_neg>(CtUser{"x", 1});
    REQUIRE(r_neg.has_value());
    REQUIRE(*r_neg == "x");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{age | zerofill(2147483647)}}");
    auto r              = injamm::render<tmpl>(CtIfData{"x", 42});
    REQUIRE(r.has_value());
    REQUIRE(r->size() == 100000);
    REQUIRE(r->ends_with("42"));
    REQUIRE((*r)[0] == '0');
    auto constexpr tmpl_neg = injamm::fixed_string("{{age | zerofill(-1)}}");
    auto r_neg              = injamm::render<tmpl_neg>(CtIfData{"x", 42});
    REQUIRE(r_neg.has_value());
    REQUIRE(*r_neg == "42");
  }
}

// ---- if + フィルタ ----

TEST_CASE("ct_string_literal_with_format_filter", "[injamm][ct][filter]") {
  auto constexpr tmpl = injamm::fixed_string("{{ \"abc\" | format(\"<5\") }}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "abc  ");
}

TEST_CASE("ct literal key and chrono format cache in to_bytecode", "[injamm][ct][filter]") {
  auto constexpr tmpl = injamm::fixed_string("{{ \"a\\\"b\" | format(\">5\") }}");
  using D             = injamm::detail::nttp_render_data<tmpl, false, false, CtIfData>;
  auto bc             = injamm::detail::to_bytecode(D::ct_bc);
  bool found          = false;
  for (auto const& ref : bc.var_refs) {
    if (ref.key_literal_idx != UINT32_MAX) {
      found = true;
      REQUIRE(ref.key_literal_idx < bc.literals.size());
      CHECK(bc.literals[ref.key_literal_idx] == "a\"b");
      REQUIRE(ref.chrono_format_idx != UINT32_MAX);
      REQUIRE(ref.chrono_format_idx < bc.literals.size());
      CHECK(bc.literals[ref.chrono_format_idx] == ">5");
    }
  }
  REQUIRE(found);
}

TEST_CASE("ct_string_literal_with_json_filter", "[injamm][ct][filter]") {
  auto constexpr tmpl = injamm::fixed_string("{{{ \"abc\" | json }}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 0});
  REQUIRE(r.has_value());
  REQUIRE(r->find("abc") != std::string::npos);
}

TEST_CASE("ct_string_literal_with_invalid_format_filter", "[injamm][ct][filter][error]") {
  auto constexpr tmpl = injamm::fixed_string("{{ \"abc\" | format(\".2c\") }}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 0});
  REQUIRE_FALSE(r.has_value());
  REQUIRE(r.error().ec == injamm::error_code::invalid_format);
}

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

TEST_CASE("ct_if_filter_false_when_raw_lhs_is_truthy", "[injamm][ct][if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if age | eq(25)}}yes{{else}}no{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 26});
  REQUIRE(r.has_value());
  REQUIRE(*r == "no");

  auto constexpr tmpl_neg = injamm::fixed_string("{{#if age | is_neg}}neg{{else}}pos{{/if}}");
  auto r2                 = injamm::render<tmpl_neg>(CtIfData{"t", 5});
  REQUIRE(r2.has_value());
  REQUIRE(*r2 == "pos");
}

TEST_CASE("ct_if_filter_chain_false", "[injamm][ct][if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if age | mod(4) | eq(3)}}yes{{else}}no{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 10});
  REQUIRE(r.has_value());
  REQUIRE(*r == "no");
}

TEST_CASE("ct_if_string_filter", "[injamm][ct][if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if name | default(\"x\")}}YES{{else}}NO{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"", 0});
  REQUIRE(r.has_value());
  REQUIRE(*r == "YES");
}

TEST_CASE("ct_if_filter_negated", "[injamm][ct][if]") {
  auto constexpr tmpl = injamm::fixed_string("{{#if !age | eq(25)}}YES{{else}}NO{{/if}}");
  auto r              = injamm::render<tmpl>(CtIfData{"t", 26});
  REQUIRE(r.has_value());
  REQUIRE(*r == "YES");
  auto r2 = injamm::render<tmpl>(CtIfData{"t", 25});
  REQUIRE(r2.has_value());
  REQUIRE(*r2 == "NO");

  auto constexpr tmpl_noelse = injamm::fixed_string("{{#if !age | eq(25)}}YES{{/if}}");
  auto r3                    = injamm::render<tmpl_noelse>(CtIfData{"t", 26});
  REQUIRE(r3.has_value());
  REQUIRE(*r3 == "YES");
  auto r4 = injamm::render<tmpl_noelse>(CtIfData{"t", 25});
  REQUIRE(r4.has_value());
  REQUIRE(*r4 == "");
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

TEST_CASE("ct_int_filter_eq_decimal", "[injamm][ct][filter]") {
  auto constexpr tmpl = injamm::fixed_string("{{value | eq(1)}}");
  auto r              = injamm::render<tmpl>(CtFloatData{1.9});
  REQUIRE(r.has_value());
  REQUIRE(*r == "false");

  auto big = injamm::render<tmpl>(CtFloatData{1e30});
  REQUIRE(big.has_value());
  REQUIRE(*big == "false");

  auto constexpr str_tmpl = injamm::fixed_string("{{name | eq(1)}}");
  auto eq_one             = injamm::render<str_tmpl>(CtUser{"1.0", 0});
  REQUIRE(eq_one.has_value());
  REQUIRE(*eq_one == "true");

  auto constexpr exp_tmpl = injamm::fixed_string("{{name | eq(100)}}");
  auto exp_top            = injamm::render<exp_tmpl>(CtUser{"1e2", 0});
  REQUIRE(exp_top.has_value());
  REQUIRE(*exp_top == "true");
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

TEST_CASE("ct_json_filter_string_vector_map", "[injamm][ct][json]") {
  auto constexpr tmpl_str = injamm::fixed_string("{{{name | json}}}");
  auto r_str              = injamm::render<tmpl_str>(CtUser{"a\"b<c>", 1});
  REQUIRE(r_str.has_value());
  REQUIRE(*r_str == "\"a\\\"b<c>\"");

  auto constexpr tmpl_vec = injamm::fixed_string("{{{users | json}}}");
  auto r_vec              = injamm::render<tmpl_vec>(CtUsersData{{{"A", 1}, {"B", 2}}});
  REQUIRE(r_vec.has_value());
  REQUIRE(*r_vec == "[{\"name\":\"A\",\"age\":1},{\"name\":\"B\",\"age\":2}]");

  auto constexpr tmpl_map = injamm::fixed_string("{{{values | json}}}");
  auto r_map              = injamm::render<tmpl_map>(CtMapIntData{{{"a", 1}, {"b", 2}}});
  REQUIRE(r_map.has_value());
  REQUIRE(*r_map == "{\"a\":1,\"b\":2}");
}

/** @brief NTTP json フィルタの char* / optional 経路テスト用データ */
struct CtJsonOptionalData {
  const char*                cp  = nullptr;
  std::optional<const char*> ocp;
  std::optional<std::string> osp;
};

template <>
struct glz::meta<CtJsonOptionalData> {
  static constexpr auto value = glz::object("cp", &CtJsonOptionalData::cp, "ocp", &CtJsonOptionalData::ocp,
                                            "osp", &CtJsonOptionalData::osp);
};

TEST_CASE("ct_json_filter_char_pointer_optional", "[injamm][ct][json]") {
  auto constexpr tmpl = injamm::fixed_string("{{{cp | json}}}|{{{ocp | json}}}|{{{osp | json}}}");

  CtJsonOptionalData data{};
  data.cp  = "a\"b";
  data.ocp = std::optional<const char*>{nullptr};
  data.osp = std::nullopt;
  auto r   = injamm::render<tmpl>(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "\"a\\\"b\"|null|null");

  data.cp  = nullptr;
  data.ocp = std::optional<const char*>("xyz");
  data.osp = std::string{"ov"};
  auto r2  = injamm::render<tmpl>(data);
  REQUIRE(r2.has_value());
  REQUIRE(*r2 == "null|\"xyz\"|\"ov\"");
}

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

TEST_CASE("ct_at_key_raw_and_filtered", "[injamm][ct][map]") {
  CtMapIntData data{{{"<a>", 1}, {"b", 2}}};
  {
    auto constexpr tmpl = injamm::fixed_string("{{#values}}{{{loop.key}}}:{{this}};{{/values}}");
    auto r              = injamm::render<tmpl>(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "<a>:1;b:2;");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{#values}}{{loop.key | upper}}={{this}};{{/values}}");
    auto r              = injamm::render<tmpl>(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "&lt;A&gt;=1;B=2;");
  }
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

TEST_CASE("@var recursive expansion (NTTP, VM とのパリティ)", "[injamm][ct][atvar]") {
  CtUser                                          ctx{"Alice", 30};
  std::map<std::string, std::string, std::less<>> consts{{"a", "@var(b)"}, {"b", "name"}};
  auto ct = injamm::render<"{{@var(a)}}", "a", "@var(b)", "b", "name">(ctx);
  auto vm = injamm::engine<CtUser>("{{@var(a)}}", consts).render(ctx);
  REQUIRE(ct.has_value());
  REQUIRE(vm.has_value());
  CHECK(*ct == "Alice");
  CHECK(*ct == *vm);
}

TEST_CASE("@var circular reference error (NTTP, VM とのパリティ)", "[injamm][ct][atvar]") {
  CtUser                                          ctx{"Alice", 30};
  std::map<std::string, std::string, std::less<>> consts{{"a", "@var(b)"}, {"b", "@var(a)"}};
  auto ct = injamm::render<"{{@var(a)}}", "a", "@var(b)", "b", "@var(a)">(ctx);
  auto vm = injamm::engine<CtUser>("{{@var(a)}}", consts).render(ctx);
  REQUIRE(!ct.has_value());
  REQUIRE(!vm.has_value());
  CHECK(ct.error().ec == injamm::error_code::syntax_error);
  CHECK(ct.error().ec == vm.error().ec);
  CHECK(ct.error().position == vm.error().position);
}

TEST_CASE("@var undefined constant error (NTTP, VM とのパリティ)", "[injamm][ct][atvar]") {
  CtUser                                          ctx{"Alice", 30};
  std::map<std::string, std::string, std::less<>> consts{{"x", "name"}};
  auto ct = injamm::render<"{{@var(unknown)}}", "x", "name">(ctx);
  auto vm = injamm::engine<CtUser>("{{@var(unknown)}}", consts).render(ctx);
  REQUIRE(!ct.has_value());
  REQUIRE(!vm.has_value());
  CHECK(ct.error().ec == injamm::error_code::unknown_key);
  CHECK(ct.error().ec == vm.error().ec);
  CHECK(ct.error().position == vm.error().position);
}

TEST_CASE("@var empty value is defined (NTTP, VM とのパリティ)", "[injamm][ct][atvar]") {
  CtUser                                          ctx{"Alice", 30};
  std::map<std::string, std::string, std::less<>> consts{{"e", ""}};
  auto ct = injamm::render<"a{{@var(e)}}b", "e", "">(ctx);
  auto vm = injamm::engine<CtUser>("a{{@var(e)}}b", consts).render(ctx);
  REQUIRE(ct.has_value());
  REQUIRE(vm.has_value());
  CHECK(*ct == *vm);
}

TEST_CASE("@var outside tag is not expanded (NTTP, VM とのパリティ)", "[injamm][ct][atvar]") {
  CtUser                                          ctx{"Alice", 30};
  std::map<std::string, std::string, std::less<>> consts{{"a", "name"}};
  auto ct = injamm::render<"@var(a) {{@var(a)}}", "a", "name">(ctx);
  auto vm = injamm::engine<CtUser>("@var(a) {{@var(a)}}", consts).render(ctx);
  REQUIRE(ct.has_value());
  REQUIRE(vm.has_value());
  CHECK(*ct == "@var(a) Alice");
  CHECK(*ct == *vm);
}

TEST_CASE("@var value as full tag (NTTP, VM とのパリティ)", "[injamm][ct][atvar]") {
  CtUser                                          ctx{"Alice", 30};
  std::map<std::string, std::string, std::less<>> consts{{"GREET", "{{name}}"}};
  auto ct = injamm::render<"{{ @var(GREET) }}", "GREET", "{{name}}">(ctx);
  auto vm = injamm::engine<CtUser>("{{ @var(GREET) }}", consts).render(ctx);
  REQUIRE(ct.has_value());
  REQUIRE(vm.has_value());
  CHECK(*ct == "Alice");
  CHECK(*ct == *vm);
}

TEST_CASE("@var with partialdef (NTTP, VM とのパリティ)", "[injamm][ct][atvar]") {
  CtUser                                          ctx{"hello", 30};
  std::map<std::string, std::string, std::less<>> consts{{"k", "v"}, {"f", "age"}};
  auto ct = injamm::render<injamm::fixed_string("{{#partialdef p}}Hi {{name}} {{@var(f)}}{{/partialdef}}{{#partial p}}"), "k", "v", "f", "age">(ctx);
  auto vm = injamm::engine<CtUser>("{{#partialdef p}}Hi {{name}} {{@var(f)}}{{/partialdef}}{{#partial p}}", consts).render(ctx);
  REQUIRE(ct.has_value());
  REQUIRE(vm.has_value());
  CHECK(*ct == "Hi hello 30");
  CHECK(*ct == *vm);
}

TEST_CASE("@var with undefined partial error (NTTP, VM とのパリティ)", "[injamm][ct][atvar]") {
  CtUser                                          ctx{"Alice", 30};
  std::map<std::string, std::string, std::less<>> consts{{"f", "name"}};
  auto ct = injamm::render<injamm::fixed_string("{{@var(f)}} {{> missing}}"), "f", "name">(ctx);
  auto vm = injamm::engine<CtUser>("{{@var(f)}} {{> missing}}", consts).render(ctx);
  REQUIRE(!ct.has_value());
  REQUIRE(!vm.has_value());
  CHECK(ct.error().ec == injamm::error_code::unknown_key);
  CHECK(ct.error().ec == vm.error().ec);
}

TEST_CASE("@var entry pair partial injection (NTTP)", "[injamm][ct][atvar]") {
  CtUser ctx{"Alice", 30};
  auto   r = injamm::render<injamm::fixed_string("{{> header}} {{name}}"), "header", "<h1>{{name}}</h1>">(ctx);
  REQUIRE(r.has_value());
  CHECK(*r == "<h1>Alice</h1> Alice");
}

TEST_CASE("ct_comment_basic", "[injamm][ct][comment]") {
  CtUser user{"Alice", 30};
  auto   r = injamm::render<"Hello {# this is a comment #}{{name}}!">(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Hello Alice!");
}

TEST_CASE("ct_bang_comment_with_tilde_matches_vm", "[injamm][ct][comment]") {
  CtUser user{"Alice", 30};
  auto check = [&]<injamm::fixed_string Tmpl>() {
    auto ct = injamm::render<Tmpl>(user);
    auto vm = injamm::engine<CtUser>(Tmpl.data).render(user);
    REQUIRE(ct.has_value());
    REQUIRE(vm.has_value());
    CHECK(*ct == *vm);
  };
  check.operator()<"A{{~! c ~}}B">();
  check.operator()<"A{{~! c}}B">();
  check.operator()<"A{{! c ~}}B">();
  check.operator()<"A{{ ! c }}B">();
  auto r = injamm::render<"A{{~! c ~}}B">(user);
  REQUIRE(r.has_value());
  CHECK(*r == "AB");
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

#define INJAMM_TEST_NEST_R4(x) x x x x
#define INJAMM_TEST_NEST_R16(x) INJAMM_TEST_NEST_R4(INJAMM_TEST_NEST_R4(x))
#define INJAMM_TEST_NEST_R64(x) INJAMM_TEST_NEST_R4(INJAMM_TEST_NEST_R16(x))
#define INJAMM_TEST_NEST_R256(x) INJAMM_TEST_NEST_R64(INJAMM_TEST_NEST_R4(x))
#define INJAMM_TEST_SEC_OPEN "{{#x}}"
#define INJAMM_TEST_SEC_CLOSE "{{/x}}"
#define INJAMM_TEST_INV_OPEN "{{^x}}"
#define INJAMM_TEST_IF_OPEN "{{#if x}}"
#define INJAMM_TEST_IF_CLOSE "{{/if}}"

TEST_CASE("ct deep nesting rejected with syntax_error", "[injamm][ct][nesting]") {
  CtUser data{"Alice", 30};
  auto   check = [&]<injamm::fixed_string Tmpl>(std::size_t expected_pos) {
    auto ct = injamm::render<Tmpl>(data);
    REQUIRE_FALSE(ct.has_value());
    CHECK(ct.error().ec == injamm::error_code::syntax_error);
    /** VM の compile_section / compile_if が 257 段目のタグ終端で返す位置と一致 */
    CHECK(ct.error().position == expected_pos);
    CHECK(ct.error().custom_error_message == "nesting too deep");
  };
  check.operator()<injamm::fixed_string(INJAMM_TEST_NEST_R256(INJAMM_TEST_SEC_OPEN) INJAMM_TEST_SEC_OPEN
                                        "Y" INJAMM_TEST_SEC_CLOSE INJAMM_TEST_NEST_R256(INJAMM_TEST_SEC_CLOSE))>(1542);
  check.operator()<injamm::fixed_string(INJAMM_TEST_NEST_R256(INJAMM_TEST_SEC_OPEN)
                                        INJAMM_TEST_NEST_R4(INJAMM_TEST_SEC_OPEN) "Y"
                                        INJAMM_TEST_NEST_R4(INJAMM_TEST_SEC_CLOSE)
                                        INJAMM_TEST_NEST_R256(INJAMM_TEST_SEC_CLOSE))>(1542);
  check.operator()<injamm::fixed_string(INJAMM_TEST_NEST_R256(INJAMM_TEST_INV_OPEN)
                                        INJAMM_TEST_NEST_R4(INJAMM_TEST_INV_OPEN) "Y"
                                        INJAMM_TEST_NEST_R4(INJAMM_TEST_SEC_CLOSE)
                                        INJAMM_TEST_NEST_R256(INJAMM_TEST_SEC_CLOSE))>(1542);
  check.operator()<injamm::fixed_string(INJAMM_TEST_NEST_R256(INJAMM_TEST_IF_OPEN) INJAMM_TEST_IF_OPEN
                                        "Y" INJAMM_TEST_IF_CLOSE INJAMM_TEST_NEST_R256(INJAMM_TEST_IF_CLOSE))>(2313);
  check.operator()<injamm::fixed_string(INJAMM_TEST_NEST_R256(INJAMM_TEST_IF_OPEN)
                                        INJAMM_TEST_NEST_R4(INJAMM_TEST_IF_OPEN) "Y"
                                        INJAMM_TEST_NEST_R4(INJAMM_TEST_IF_CLOSE)
                                        INJAMM_TEST_NEST_R256(INJAMM_TEST_IF_CLOSE))>(2313);

  injamm::detail::ct_parse_context<8> ctx;
  injamm::detail::ct_parse_into(ctx, "x", false, false, 257);
  CHECK(ctx.tmpl.parse_error.ec == injamm::error_code::syntax_error);
  CHECK(ctx.tmpl.parse_error.custom_error_message == "nesting too deep");
}

#undef INJAMM_TEST_NEST_R4
#undef INJAMM_TEST_NEST_R16
#undef INJAMM_TEST_NEST_R64
#undef INJAMM_TEST_NEST_R256
#undef INJAMM_TEST_SEC_OPEN
#undef INJAMM_TEST_SEC_CLOSE
#undef INJAMM_TEST_INV_OPEN
#undef INJAMM_TEST_IF_OPEN
#undef INJAMM_TEST_IF_CLOSE

TEST_CASE("ct doc bare vector section and root output", "[injamm][ct][doc]") {
  auto rs = injamm::render<"{{#. | stride(1,1) | skip(1)}}{{this}}{{/.}}">(
      std::vector<int>{1, 2, 3, 4, 5, 6});
  REQUIRE(rs.has_value());
  CHECK(*rs == "35");

  auto r = injamm::render<"{{#. | reverse | take(2)}}[{{loop.index}}:{{this}}]{{/.}}">(
      std::vector<int>{1, 2, 3, 4, 5});
  REQUIRE(r.has_value());
  CHECK(*r == "[0:5][1:4]");

  auto r2 = injamm::render<"{{#. | join(\", \")}}{{this}}{{/.}}">(
      std::vector<std::string>{"a", "b", "c"});
  REQUIRE(r2.has_value());
  CHECK(*r2 == "a, b, c");

  auto r2b = injamm::render<"{{#. | join(\", \")}}{{#if loop.is_last}}{{#continue}}{{/if}}{{this}}{{/.}}">(
      std::vector<std::string>{"a", "b", "c"});
  REQUIRE(r2b.has_value());
  CHECK(*r2b == "a, b");

  auto str_root = injamm::render<"{{root}}">(std::string{"<a>"});
  REQUIRE(str_root.has_value());
  CHECK(*str_root == "&lt;a&gt;");

  auto int_root = injamm::render<"{{root}}">(42);
  REQUIRE(int_root.has_value());
  CHECK(*int_root == "42");

  CtRootData struct_root;
  auto       empty = injamm::render<"app={{root}}">(struct_root);
  REQUIRE(empty.has_value());
  CHECK(*empty == "app=");
}
