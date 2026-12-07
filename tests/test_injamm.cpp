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

// ---- テスト用データ型 ----
// （既存の型: BcUser, BcUsersData, BcBoolData, BcNested, BcOuter, BcAddress, BcFounder, BcCompany, BcIfData）

struct BcRootData {
  std::string app_name{"injamm"};
  struct Inner {
    std::string version{"1.0"};
  } info{.version = "1.0"};
};

template <>
struct glz::meta<BcRootData> {
  static constexpr auto value = glz::object("app_name", &BcRootData::app_name, "info", &BcRootData::info);
};

template <>
struct glz::meta<BcRootData::Inner> {
  static constexpr auto value = glz::object("version", &BcRootData::Inner::version);
};

struct BcMapData {
  std::string host{"localhost"};
  int         port{8080};
};

template <>
struct glz::meta<BcMapData> {
  static constexpr auto value = glz::object("host", &BcMapData::host, "port", &BcMapData::port);
};

struct BcMapWrapper {
  BcMapData config;
};

template <>
struct glz::meta<BcMapWrapper> {
  static constexpr auto value = glz::object("config", &BcMapWrapper::config);
};

// ---- 配列インデックステスト用データ型 ----

struct BcGuest {
  std::string name;
};

struct BcParty {
  std::vector<std::string> guests;
  std::vector<BcGuest>     members;
  std::string              title;
};

template <>
struct glz::meta<BcGuest> {
  static constexpr auto value = glz::object("name", &BcGuest::name);
};

template <>
struct glz::meta<BcParty> {
  static constexpr auto value = glz::object("guests", &BcParty::guests, "members", &BcParty::members, "title", &BcParty::title);
};

struct BcLlData {
  long long val{};
};

template <>
struct glz::meta<BcLlData> {
  static constexpr auto value = glz::object("val", &BcLlData::val);
};

struct BcDblData {
  double val{};
};

template <>
struct glz::meta<BcDblData> {
  static constexpr auto value = glz::object("val", &BcDblData::val);
};

// （以降の構造体定義が続く）

/**
 * @brief セクションテスト用のユーザーデータ型
 * @details 名前と年齢を持つ単純なユーザー構造体。BcUsersData の配列要素として使用する。
 */
struct BcUser {
  std::string name;  /**< ユーザー名 */
  int         age{}; /**< 年齢 */
};

/**
 * @brief ユーザーリストを保持するセクションテスト用データ型
 * @details BcUser の配列を保持し、セクション描画のテストに使用する。
 */
struct BcUsersData {
  std::vector<BcUser> users; /**< ユーザーの配列 */
};

/** @brief Glaze メタ情報: BcUser の JSON シリアライズ定義 */
template <>
struct glz::meta<BcUser> {
  static constexpr auto value = glz::object("name", &BcUser::name, "age", &BcUser::age);
};

/** @brief Glaze メタ情報: BcUsersData の JSON シリアライズ定義 */
template <>
struct glz::meta<BcUsersData> {
  static constexpr auto value = glz::object("users", &BcUsersData::users);
};

/**
 * @brief 真偽値セクションテスト用データ型
 * @details 単一の bool フラグを持ち、セクションの真偽判定をテストする。
 */
struct BcBoolData {
  bool flag{}; /**< 真偽値フラグ */
};

/** @brief Glaze メタ情報: BcBoolData の JSON シリアライズ定義 */
template <>
struct glz::meta<BcBoolData> {
  static constexpr auto value = glz::object("flag", &BcBoolData::flag);
};

/**
 * @brief セクション＋後続コンテンツの結合テスト用データ型
 * @details セクション変数（users）と後続で参照する独立変数（title）の両方を持ち、
 *          セクション終了後のスコープ復帰とレンダリング継続を検証する。
 */
struct BcSectionWithPostData {
  std::vector<BcUser> users;   /**< セクション用ベクタ */
  std::string         title{}; /**< セクション後に参照する独立変数 */
};

/**
 * @brief ネストセクションテスト用の内部データ型
 * @details BcOuter の配列要素として使用される。
 */
struct BcNested {
  std::string inner; /**< 内部文字列 */
};

/**
 * @brief ネストセクションテスト用の外部データ型
 * @details BcNested の配列を保持し、入れ子になったセクション描画をテストする。
 */
struct BcOuter {
  std::vector<BcNested> items; /**< ネストされた要素の配列 */
};

/** @brief Glaze メタ情報: BcNested の JSON シリアライズ定義 */
template <>
struct glz::meta<BcNested> {
  static constexpr auto value = glz::object("inner", &BcNested::inner);
};

/** @brief Glaze メタ情報: BcOuter の JSON シリアライズ定義 */
template <>
struct glz::meta<BcOuter> {
  static constexpr auto value = glz::object("items", &BcOuter::items);
};

/**
 * @brief 実数フィルタテスト用データ型
 * @details double 型のフィールドを持ち、実数フィルタのテストに使用する。
 */
struct BcFloatData {
  double value{}; /**< 実数値 */
};

/** @brief Glaze メタ情報: BcFloatData の JSON シリアライズ定義 */
template <>
struct glz::meta<BcFloatData> {
  static constexpr auto value = glz::object("value", &BcFloatData::value);
};

/** @brief chrono フィルタテスト用データ型 */
struct ChronoData {
  std::chrono::system_clock::time_point ts; /**< タイムスタンプ */
};

/** @brief Glaze メタ情報: ChronoData の JSON シリアライズ定義 */
template <>
struct glz::meta<ChronoData> {
  static constexpr auto value = glz::object("ts", &ChronoData::ts);
};

// ---- テストケース ----

/**
 * @brief リテラル文字列のみのテンプレート描画テスト
 * @details 変数やセクションを含まないベタ文字列がそのまま出力されることを確認する。
 */
TEST_CASE("bc_literal", "[injamm]") {
  auto bc = injamm::engine<BcBoolData>("hello world");
  auto r  = bc.render(BcBoolData{true});
  REQUIRE(r.has_value());
  REQUIRE(*r == "hello world");
}

/**
 * @brief 文字列変数の描画テスト
 * @details {{name}} がデータの name フィールドで置換されることを確認する。
 */
TEST_CASE("bc_var_string", "[injamm]") {
  BcUser data{"alice", 30};
  auto   bc = injamm::engine<BcUser>("{{name}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "alice");
}

/**
 * @brief 整数変数の描画テスト
 * @details {{age}} がデータの age フィールドの文字列表現で置換されることを確認する。
 */
TEST_CASE("bc_var_int", "[injamm]") {
  BcUser data{"alice", 30};
  auto   bc = injamm::engine<BcUser>("{{age}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "30");
}

/**
 * @brief セクション描画の基本テスト
 * @details {{#users}}...{{/users}} で各要素に対して内容が繰り返し描画されることを確認する。
 */
TEST_CASE("bc_section", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"alice", 30});
  data.users.push_back(BcUser{"bob", 25});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{name}}-{{age}}/{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "alice-30/bob-25/");
}

/**
 * @brief 空セクションの描画テスト
 * @details 配列が空の場合、セクション内の内容は描画されず、
 *          セクション直後の "none" のみが出力されることを確認する。
 */
TEST_CASE("bc_section_empty", "[injamm]") {
  BcUsersData data;
  auto        bc = injamm::engine<BcUsersData>("{{#users}}{{name}}{{/users}}none");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "none");
}

/**
 * @brief 真偽値セクション（true）の描画テスト
 * @details フラグが true の場合、セクション内容が描画されることを確認する。
 */
TEST_CASE("bc_section_bool_true", "[injamm]") {
  BcBoolData data{true};
  auto       bc = injamm::engine<BcBoolData>("{{#flag}}yes{{/flag}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "yes");
}

/**
 * @brief 真偽値セクション（false）の描画テスト
 * @details フラグが false の場合、セクション内容が出力されないことを確認する。
 */
TEST_CASE("bc_section_bool_false", "[injamm]") {
  BcBoolData data{false};
  auto       bc = injamm::engine<BcBoolData>("{{#flag}}yes{{/flag}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

/**
 * @brief 数値セクションの真理値判定
 * @details 旧実装は do_section に算術型/enum 分岐がなく {{#count}} が常に偽扱いで、
 *          {{^count}}（非ゼロを真）や {{#if count}} と三方不一致だった。
 *          非ゼロなら本体を 1 回だけ実行する挙動に統一した。
 */
TEST_CASE("bc_section_numeric_truthy", "[injamm]") {
  BcUser nonzero{"Alice", 30};
  auto r1 = injamm::engine<BcUser>("{{#age}}adult{{/age}}").render(nonzero);
  REQUIRE(r1.has_value());
  CHECK(*r1 == "adult");

  BcUser zero{"Alice", 0};
  auto r2 = injamm::engine<BcUser>("{{#age}}adult{{/age}}").render(zero);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "");

  /** {{^count}}・{{#if count}} との一致 */
  auto r3 = injamm::engine<BcUser>("{{^age}}zero{{/age}}").render(zero);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "zero");
  auto r4 = injamm::engine<BcUser>("{{#if age}}T{{/if}}").render(nonzero);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "T");
}

TEST_CASE("bc_section_else_truthy", "[injamm][else]") {
  BcBoolData data{true};
  auto       bc = injamm::engine<BcBoolData>("{{#flag}}yes{{else}}no{{/flag}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "yes");
}

TEST_CASE("bc_section_else_falsy", "[injamm][else]") {
  BcBoolData data{false};
  auto       bc = injamm::engine<BcBoolData>("{{#flag}}yes{{else}}no{{/flag}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "no");
}

TEST_CASE("bc_inverted_else_falsy", "[injamm][else]") {
  BcBoolData data{false};
  auto       bc = injamm::engine<BcBoolData>("{{^flag}}inverted{{else}}truthy{{/flag}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "inverted");
}

TEST_CASE("bc_inverted_else_truthy", "[injamm][else]") {
  BcBoolData data{true};
  auto       bc = injamm::engine<BcBoolData>("{{^flag}}inverted{{else}}truthy{{/flag}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "truthy");
}

TEST_CASE("bc_section_else_empty_vector", "[injamm][else]") {
  BcUsersData data;
  auto        bc = injamm::engine<BcUsersData>("{{#users}}body{{else}}empty{{/users}}");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "empty");
}

TEST_CASE("bc_section_else_non_empty_vector", "[injamm][else]") {
  BcUsersData data;
  data.users.push_back(BcUser{"alice", 30});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{name}}{{else}}empty{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "alice");
}

// ── セクション＋else ＋ 前後コンテンツ（回帰テスト） ──

TEST_CASE("bc_section_else_empty_with_post_content", "[injamm][else][regression]") {
  BcSectionWithPostData data;
  data.title = "Users";
  auto bc    = injamm::engine<BcSectionWithPostData>("before{{#users}}name={{name}}{{else}}empty{{/users}}after");
  auto r     = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "beforeemptyafter");
}

TEST_CASE("bc_section_else_non_empty_with_post_content", "[injamm][else][regression]") {
  BcSectionWithPostData data;
  data.users.push_back(BcUser{"alice", 30});
  data.title = "Users";
  auto bc    = injamm::engine<BcSectionWithPostData>("before{{#users}}name={{name}}{{else}}empty{{/users}}after");
  auto r     = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "beforename=aliceafter");
}

TEST_CASE("bc_section_else_empty_post_scope", "[injamm][else][regression]") {
  BcSectionWithPostData data;
  data.title = "Users";
  auto bc    = injamm::engine<BcSectionWithPostData>("{{#users}}{{name}}{{else}}empty{{/users}} title={{title}}");
  auto r     = bc.render(data);
  REQUIRE(r.has_value());
  // セクション終了後の {{title}} はルートスコープで解決されること
  REQUIRE(*r == "empty title=Users");
}

TEST_CASE("bc_section_else_non_empty_post_scope", "[injamm][else][regression]") {
  BcSectionWithPostData data;
  data.users.push_back(BcUser{"alice", 30});
  data.users.push_back(BcUser{"bob", 20});
  data.title = "Users";
  auto bc    = injamm::engine<BcSectionWithPostData>("{{#users}}{{name}}{{else}}empty{{/users}} title={{title}}");
  auto r     = bc.render(data);
  REQUIRE(r.has_value());
  // ループ後もルートスコープの変数 {{title}} が正しく解決されること
  REQUIRE(*r == "alicebob title=Users");
}

/**
 * @brief 逆セクション（true）の描画テスト
 * @details {{^flag}} はフラグが true の場合に内容を出力しないことを確認する。
 */
TEST_CASE("bc_inverted_true", "[injamm]") {
  BcBoolData data{true};
  auto       bc = injamm::engine<BcBoolData>("{{^flag}}no{{/flag}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

/**
 * @brief 逆セクション（false）の描画テスト
 * @details {{^flag}} はフラグが false の場合に内容を出力することを確認する。
 */
TEST_CASE("bc_inverted_false", "[injamm]") {
  BcBoolData data{false};
  auto       bc = injamm::engine<BcBoolData>("{{^flag}}no{{/flag}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "no");
}

/**
 * @brief 逆セクション（非空文字列）の描画テスト
 * @details {{^name}} は文字列が非空の場合に内容を出力しないことを確認する。
 */
TEST_CASE("bc_inverted_string_nonempty", "[injamm]") {
  BcUser data{"Alice", 30};
  auto   bc = injamm::engine<BcUser>("{{^name}}empty{{/name}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

/**
 * @brief 逆セクション（空文字列）の描画テスト
 * @details {{^name}} は文字列が空の場合に内容を出力することを確認する。
 */
TEST_CASE("bc_inverted_string_empty", "[injamm]") {
  BcUser data{"", 30};
  auto   bc = injamm::engine<BcUser>("{{^name}}empty{{/name}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "empty");
}

/**
 * @brief 逆セクションのルートフォールバック
 * @details セクション本体内の {{^root_only_field}} はルートのみに存在するキーを
 *          ルート型から解決する。旧実装は do_inverted のみルート再試験がなく、
 *          {{#if}} と {{^x}} で挙動が食い違っていた（verbose=true なのに
 *          [quiet] が描画される）。
 */
/** @brief 逆セクションのルートフォールバックテスト用データ型（セクション本体内から
 *  ルートのみに存在するキーを {{^x}} で参照する） */
struct InvertFbData {
  std::vector<std::string> guests{"a", "b"};
  bool verbose{true};
};

template <>
struct glz::meta<InvertFbData> {
  static constexpr auto value = glz::object("guests", &InvertFbData::guests, "verbose", &InvertFbData::verbose);
};

TEST_CASE("bc_inverted_root_fallback", "[injamm]") {
  /** テンプレート: セクション {{#guests}} の本体内で、ルートのみに存在する
   *  {{^verbose}} を参照する。要素型 std::string には verbose がないため
   *  ルート型フォールバックが必要（旧実装は偽判定で [quiet] が常時描画されていた）。 */
  InvertFbData data;
  auto bc = injamm::engine<InvertFbData>("{{#guests}}{{^verbose}}[quiet]{{/verbose}}{{.}};{{/guests}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "a;b;");

  data.verbose = false;
  auto r2 = bc.render(data);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "[quiet]a;[quiet]b;");
}

/**
 * @brief 逆セクション（非ゼロ数値）の描画テスト
 * @details {{^age}} は数値が非ゼロの場合に内容を出力しないことを確認する。
 */
TEST_CASE("bc_inverted_int_nonzero", "[injamm]") {
  BcUser data{"Alice", 30};
  auto   bc = injamm::engine<BcUser>("{{^age}}zero{{/age}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

/**
 * @brief 逆セクション（ゼロ数値）の描画テスト
 * @details {{^age}} は数値がゼロの場合に内容を出力することを確認する。
 */
TEST_CASE("bc_inverted_int_zero", "[injamm]") {
  BcUser data{"Alice", 0};
  auto   bc = injamm::engine<BcUser>("{{^age}}zero{{/age}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "zero");
}

/**
 * @brief @index 特殊変数のテスト
 * @details セクション内で {{loop.index}} が 0 から始まる連番を出力することを確認する。
 */
TEST_CASE("bc_at_index", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  data.users.push_back(BcUser{"c", 3});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{loop.index}}{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "012");
}

/**
 * @brief @index1 特殊変数のテスト
 * @details セクション内で {{loop.index1}} が 1 から始まる連番を出力することを確認する。
 */
TEST_CASE("bc_at_index1", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  data.users.push_back(BcUser{"c", 3});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{loop.index1}}:{{name}} {{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "1:a 2:b 3:c ");
}

/**
 * @brief @index1 のセクション外（@root コンテキスト外）テスト
 * @details ループ外で @index1 が出力されないことを確認する。
 */
TEST_CASE("bc_at_index1_outside_loop", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  auto bc = injamm::engine<BcUsersData>("X{{loop.index1}}Y");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "XY");
}

/**
 * @brief @size 特殊変数のテスト
 * @details セクション内で {{loop.size}} がループ総要素数を出力することを確認する。
 */
TEST_CASE("bc_at_size", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  data.users.push_back(BcUser{"c", 3});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{loop.index}}/{{loop.size}} {{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "0/3 1/3 2/3 ");
}

/**
 * @brief @size のセクション外テスト
 * @details ループ外で @size が出力されないことを確認する。
 */
TEST_CASE("bc_at_size_outside_loop", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  auto bc = injamm::engine<BcUsersData>("X{{loop.size}}Y");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "XY");
}

/**
 * @brief @size の空ループテスト
 * @details 空のループで @size が "0" を出力することを確認する。
 */
TEST_CASE("bc_at_size_empty_loop", "[injamm]") {
  BcUsersData data;
  auto        bc = injamm::engine<BcUsersData>("{{#users}}{{loop.size}}|{{/users}}");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

/**
 * @brief @first 特殊変数のテスト
 * @details セクション内で {{loop.is_first}} が先頭要素のみ "true"、
 *          それ以外は "false" を出力することを確認する。
 */
TEST_CASE("bc_at_first", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{loop.is_first}}{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "truefalse");
}

/**
 * @brief @last 特殊変数のテスト
 * @details セクション内で {{loop.is_last}} が末尾要素のみ "true"、
 *          それ以外は "false" を出力することを確認する。
 */
TEST_CASE("bc_at_last", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{loop.is_last}}{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "falsetrue");
}

/**
 * @brief {{#loop.is_first}} セクション構文のテスト
 * @details {{#loop.is_first}}...{{/loop.is_first}} で先頭要素のみ描画されることを確認する。
 */
TEST_CASE("bc_at_first_section", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  data.users.push_back(BcUser{"c", 3});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{#loop.is_first}}<{{name}}>{{/loop.is_first}}{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<a>");
}

/**
 * @brief {{#loop.is_last}} セクション構文のテスト
 * @details {{#loop.is_last}}...{{/loop.is_last}} で末尾要素のみ描画されることを確認する。
 */
TEST_CASE("bc_at_last_section", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{#loop.is_last}}<{{name}}>{{/loop.is_last}}{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<b>");
}

/**
 * @brief {{^loop.is_first}} 逆セクション構文のテスト
 * @details {{^loop.is_first}}...{{/loop.is_first}} で先頭要素以外を描画することを確認する。
 */
TEST_CASE("bc_at_first_inverted_section", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  data.users.push_back(BcUser{"c", 3});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{^loop.is_first}}<{{name}}>{{/loop.is_first}}{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<b><c>");
}

/**
 * @brief {{^loop.is_last}} 逆セクション構文のテスト
 * @details {{^loop.is_last}}...{{/loop.is_last}} で末尾要素以外を描画することを確認する。
 */
TEST_CASE("bc_at_last_inverted_section", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{^loop.is_last}}<{{name}}>{{/loop.is_last}}{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<a>");
}

/**
 * @brief {{loop.is_even}} / {{loop.is_odd}} 変数出力のテスト
 * @details 偶数インデックスで is_even が "true"、奇数インデックスで is_odd が "true" になることを確認する。
 */
TEST_CASE("bc_at_even_odd_var", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  auto bc1 = injamm::engine<BcUsersData>("{{#users}}{{loop.is_even}}{{/users}}");
  auto r1  = bc1.render(data);
  REQUIRE(r1.has_value());
  REQUIRE(*r1 == "truefalse");
  auto bc2 = injamm::engine<BcUsersData>("{{#users}}{{loop.is_odd}}{{/users}}");
  auto r2  = bc2.render(data);
  REQUIRE(r2.has_value());
  REQUIRE(*r2 == "falsetrue");
}

/**
 * @brief {{#loop.is_even}} セクション構文のテスト
 * @details {{#loop.is_even}}...{{/loop.is_even}} で偶数インデックス要素のみ描画されることを確認する。
 */
TEST_CASE("bc_at_even_section", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  data.users.push_back(BcUser{"c", 3});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{#loop.is_even}}<{{name}}>{{/loop.is_even}}{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<a><c>");
}

/**
 * @brief {{#loop.is_odd}} セクション構文のテスト
 * @details {{#loop.is_odd}}...{{/loop.is_odd}} で奇数インデックス要素のみ描画されることを確認する。
 */
TEST_CASE("bc_at_odd_section", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  data.users.push_back(BcUser{"c", 3});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{#loop.is_odd}}<{{name}}>{{/loop.is_odd}}{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<b>");
}

/**
 * @brief {{^loop.is_even}} 逆セクション構文のテスト
 * @details {{^loop.is_even}}...{{/loop.is_even}} で奇数インデックス要素のみ描画されることを確認する。
 */
TEST_CASE("bc_at_even_inverted_section", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  data.users.push_back(BcUser{"c", 3});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{^loop.is_even}}<{{name}}>{{/loop.is_even}}{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<b>");
}

/**
 * @brief {{#if loop.is_even}} 条件分岐のテスト
 * @details if 条件式内で loop.is_even を真偽判定できることを確認する。
 */
TEST_CASE("bc_if_is_even", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  data.users.push_back(BcUser{"c", 3});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{#if loop.is_even}}<{{name}}>{{/if}}{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<a><c>");
}

/**
 * @brief {{^loop.index}} 逆セクション構文のテスト
 * @details {{^loop.index}} は index==0（先頭要素）のときに描画し、index>0 ではスキップすることを確認する。
 */
TEST_CASE("bc_at_index_inverted_section", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  data.users.push_back(BcUser{"c", 3});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{^loop.index}}<{{name}}>{{/loop.index}}{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<a>");
}

/**
 * @brief ネストセクションの描画テスト
 * @details オブジェクトの配列内のフィールドにアクセスするネスト構造が正しく描画されることを確認する。
 */
TEST_CASE("bc_nested_section", "[injamm]") {
  BcOuter data;
  data.items.push_back(BcNested{"x"});
  data.items.push_back(BcNested{"y"});
  auto bc = injamm::engine<BcOuter>("{{#items}}{{inner}}{{/items}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "xy");
}

/**
 * @brief 生出力（{{{...}}}）のテスト
 * @details トリプルマスタッシュ {{{name}}} は HTML エスケープを行わず、
 *          生の文字列をそのまま出力することを確認する。
 */
TEST_CASE("bc_raw_output", "[injamm]") {
  BcUser data{"<b>alice</b>", 30};
  auto   bc = injamm::engine<BcUser>("{{{name}}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<b>alice</b>");
}

/**
 * @brief HTML エスケープ出力のテスト
 * @details ダブルマスタッシュ {{name}} は HTML 特殊文字をエスケープして出力することを確認する。
 */
TEST_CASE("bc_escaped_output", "[injamm]") {
  BcUser data{"<b>alice</b>", 30};
  auto   bc = injamm::engine<BcUser>("{{name}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "&lt;b&gt;alice&lt;/b&gt;");
}

TEST_CASE("bc_escaped_output_regression_long_string", "[injamm][escape][regression]") {
  BcUser data{"0123456789abcdef<>&\"'", 30};
  auto   bc = injamm::engine<BcUser>("{{name}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "0123456789abcdef&lt;&gt;&amp;&quot;&#x27;");
}

/**
 * @brief 複数変数の描画テスト
 * @details テンプレート内に複数の変数がある場合、それぞれ正しく置換されることを確認する。
 */
TEST_CASE("bc_multiple_vars", "[injamm]") {
  BcUser data{"alice", 30};
  auto   bc = injamm::engine<BcUser>("{{name}}:{{age}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "alice:30");
}

/**
 * @brief 複合テンプレートの描画テスト
 * @details セクション内で if/else と @last を組み合わせた複雑なテンプレートが
 *          正しく描画されることを確認する。
 *          @note 期待される出力: "users: alice (30), bob (25)."
 */
TEST_CASE("bc_complex_template", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"alice", 30});
  data.users.push_back(BcUser{"bob", 25});
  auto bc = injamm::engine<BcUsersData>("users: {{#users}}{{name}} ({{age}}){{#if loop.is_last}}.{{else}}, {{/if}}{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "users: alice (30), bob (25).");
}

// ---- ネストパステスト ----

/**
 * @brief 住所データ型（ネストパス用）
 * @details ネストされたドット区切りパスアクセスのテストに使用する。
 */
struct BcAddress {
  std::string city;    /**< 市区町村 */
  std::string country; /**< 国 */
};

/**
 * @brief 創業者データ型（ネストパス用）
 * @details 名前と住所（BcAddress）を持つ。BcCompany のネストフィールドとして使用する。
 */
struct BcFounder {
  std::string name;    /**< 創業者名 */
  BcAddress   address; /**< 住所 */
};

/**
 * @brief 会社データ型（ネストパス用）
 * @details 会社名と創業者情報を持ち、ドット区切りパスアクセスのトップレベルデータとして使用する。
 */
struct BcCompany {
  std::string name;    /**< 会社名 */
  BcFounder   founder; /**< 創業者情報 */
};

/** @brief Glaze メタ情報: BcAddress の JSON シリアライズ定義 */
template <>
struct glz::meta<BcAddress> {
  static constexpr auto value = glz::object("city", &BcAddress::city, "country", &BcAddress::country);
};

/** @brief Glaze メタ情報: BcFounder の JSON シリアライズ定義 */
template <>
struct glz::meta<BcFounder> {
  static constexpr auto value = glz::object("name", &BcFounder::name, "address", &BcFounder::address);
};

/** @brief Glaze メタ情報: BcCompany の JSON シリアライズ定義 */
template <>
struct glz::meta<BcCompany> {
  static constexpr auto value = glz::object("name", &BcCompany::name, "founder", &BcCompany::founder);
};

/**
 * @brief 単純なネストパスアクセスのテスト
 * @details {{founder.name}} がドット区切りパスを正しく解決し、創業者名を出力することを確認する。
 */
TEST_CASE("bc_nested_path_simple", "[injamm]") {
  auto      bc = injamm::engine<BcCompany>("{{founder.name}}");
  BcCompany data{.name = "Acme", .founder = BcFounder{.name = "John", .address = {"NYC", "USA"}}};
  auto      r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "John");
}

/**
 * @brief 深いネストパスアクセスのテスト
 * @details {{founder.address.city}} が 2 階層のドット区切りパスを正しく解決し、
 *          市区町村名を出力することを確認する。
 */
TEST_CASE("bc_nested_path_deep", "[injamm]") {
  auto      bc = injamm::engine<BcCompany>("{{founder.address.city}}");
  BcCompany data{.name = "Acme", .founder = BcFounder{.name = "John", .address = {"NYC", "USA"}}};
  auto      r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "NYC");
}

// ---- 構造体フィールドの {{xxx}} レンダリング（非組み込み型） ----

namespace test_custom {
struct CustomPoint {
  int x;
  int y;
};

template <class Buffer>
inline void serialize_value(Buffer& out, CustomPoint const& p) {
  out.append(std::to_string(p.x));
  out.push_back(',');
  out.append(std::to_string(p.y));
}
}  // namespace test_custom

namespace injamm::detail {
template <>
inline constexpr bool serializable_v<test_custom::CustomPoint> = true;
}

TEST_CASE("bc_struct_field_json_via_var", "[injamm][struct_var]") {
  BcCompany data{.name = "Acme", .founder = BcFounder{.name = "John", .address = {"NYC", "USA"}}};
  auto      bc = injamm::engine<BcCompany>("{{founder}}");
  auto      r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "{&quot;name&quot;:&quot;John&quot;,&quot;address&quot;:{&quot;city&quot;:&quot;NYC&quot;,&quot;country&quot;:&quot;USA&quot;}}");
}

TEST_CASE("bc_struct_field_raw_var", "[injamm][struct_var][raw]") {
  BcCompany data{.name = "Acme", .founder = BcFounder{.name = "John", .address = {"NYC", "USA"}}};
  auto      bc = injamm::engine<BcCompany>("{{& founder}}");
  auto      r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == R"({"name":"John","address":{"city":"NYC","country":"USA"}})");
}

namespace test_custom {
struct Wrapper {
  CustomPoint pt{3, 7};
};
}  // namespace test_custom

template <>
struct glz::meta<test_custom::Wrapper> {
  static constexpr auto value = glz::object("pt", &test_custom::Wrapper::pt);
};

TEST_CASE("bc_struct_field_custom_serialize", "[injamm][struct_var][custom]") {
  auto bc = injamm::engine<test_custom::Wrapper>("{{pt}}");
  auto r  = bc.render(test_custom::Wrapper{});
  REQUIRE(r.has_value());
  REQUIRE(*r == "3,7");
}

// ---- if/else テスト ----

/**
 * @brief if/else テスト用データ型
 * @details 名前と年齢を持ち、age フィールドの Truthy/Falsy 判定で if ブロックの制御を行う。
 */
struct BcIfData {
  std::string name;  /**< 名前 */
  int         age{}; /**< 年齢（0 は Falsy として扱う） */
};

/** @brief Glaze メタ情報: BcIfData の JSON シリアライズ定義 */
template <>
struct glz::meta<BcIfData> {
  static constexpr auto value = glz::object("name", &BcIfData::name, "age", &BcIfData::age);
};

/** @brief std::optional の Boolean 扱いをテストするためのデータ型 */
struct BcOptionalData {
  std::optional<std::string> opt_str;
};

/** @brief Glaze メタ情報: BcOptionalData */
template <>
struct glz::meta<BcOptionalData> {
  static constexpr auto value = glz::object("opt_str", &BcOptionalData::opt_str);
};

/**
 * @brief if 文（真）の描画テスト
 * @details {{#if age}} が非ゼロ値に対して内容を出力することを確認する。
 */
TEST_CASE("bc_if_bool_true", "[injamm]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age}}adult{{/if}}");
  BcIfData data{"alice", 20};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "adult");
}

/**
 * @brief if 文（偽）の描画テスト
 * @details {{#if age}} がゼロ値に対して内容を出力しないことを確認する。
 */
TEST_CASE("bc_if_bool_false", "[injamm]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age}}adult{{/if}}");
  BcIfData data{"alice", 0};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

/**
 * @brief if/else 文（真）の描画テスト
 * @details {{#if age}}...{{else}}...{{/if}} で真の場合に if 節が出力されることを確認する。
 */
TEST_CASE("bc_if_else_true", "[injamm]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age}}A{{else}}B{{/if}}");
  BcIfData data{"alice", 20};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "A");
}

/**
 * @brief if/else 文（偽）の描画テスト
 * @details {{#if age}}...{{else}}...{{/if}} で偽の場合に else 節が出力されることを確認する。
 */
TEST_CASE("bc_if_else_false", "[injamm]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age}}A{{else}}B{{/if}}");
  BcIfData data{"alice", 0};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "B");
}

/**
 * @brief if 文と @last の組み合わせテスト
 * @details セクション内で {{loop.is_last}} を if 条件に使用し、末尾要素のみドットを追記する動作を確認する。
 */
TEST_CASE("bc_if_with_at_last", "[injamm]") {
  auto        bc = injamm::engine<BcUsersData>("{{#users}}{{name}}{{#if loop.is_last}}.{{/if}}{{/users}}");
  BcUsersData data{.users = {{"a", 1}, {"b", 2}}};
  auto        r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "ab.");
}

/**
 * @brief if/else とセクションの組み合わせテスト
 * @details セクション内で @last による if/else 分岐を行い、
 *          カンマ区切りと末尾のピリオドが正しく出力されることを確認する。
 */
TEST_CASE("bc_if_else_with_section", "[injamm]") {
  auto        bc = injamm::engine<BcUsersData>("{{#users}}{{name}}{{#if loop.is_last}}.{{else}},{{/if}}{{/users}}");
  BcUsersData data{.users = {{"a", 1}, {"b", 2}, {"c", 3}}};
  auto        r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "a,b,c.");
}

TEST_CASE("bc_at_root", "[injamm]") {
  BcRootData data;
  auto       bc = injamm::engine<BcRootData>("app: {{root}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "app: ");
}

TEST_CASE("bc_at_root_field_simple", "[injamm]") {
  BcRootData data;
  auto       bc = injamm::engine<BcRootData>("{{root.app_name}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "injamm");
}

TEST_CASE("bc_at_root_field_nested", "[injamm]") {
  BcRootData data;
  auto       bc = injamm::engine<BcRootData>("{{root.info.version}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "1.0");
}

TEST_CASE("bc_at_key_array", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{loop.key}}:{{name}},{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "0:a,1:b,");
}

TEST_CASE("bc_at_key_struct", "[injamm]") {
  BcMapWrapper data;
  auto         bc = injamm::engine<BcMapWrapper>("{{#config}}{{loop.key}}={{this}};{{/config}}");
  auto         r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "host=localhost;port=8080;");
}

TEST_CASE("bc_struct_iteration_nested", "[injamm]") {
  BcMapWrapper data;
  auto         bc = injamm::engine<BcMapWrapper>("{{#config}}{{#if loop.key}}k{{/if}}{{/config}}");
  auto         r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "kk");
}

// ---- フィルタテスト ----

TEST_CASE("filter: upper", "[filter]") {
  BcUser data{"hello world", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | upper}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "HELLO WORLD");
}

/**
 * @brief urlencode フィルタのテスト
 * @details RFC 3986 の unreserved 文字（ALPHA / DIGIT / "-" / "_" / "." / "~"）を残し、
 *          それ以外を %XX 大文字16進でエンコードすることを確認する。
 */
TEST_CASE("filter: urlencode", "[filter]") {
  BcUser data{"a b&c~d-e_f.g", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | urlencode}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "a%20b%26c~d-e_f.g");
}

TEST_CASE("filter: urlencode utf8", "[filter]") {
  BcUser data{"日", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | urlencode}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "%E6%97%A5");
}

TEST_CASE("filter: urlencode chained", "[filter]") {
  BcUser data{"a b", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | trim | urlencode}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "a%20b");
}

TEST_CASE("filter: lower", "[filter]") {
  BcUser data{"HELLO WORLD", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | lower}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello world");
}

TEST_CASE("filter: capitalize", "[filter]") {
  BcUser data{"hello world", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | capitalize}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "Hello world");
}

TEST_CASE("filter: title", "[filter]") {
  BcUser data{"hello world", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | title}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "Hello World");
}

TEST_CASE("filter: trim", "[filter]") {
  BcUser data{"  hello  ", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | trim}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello");
}

TEST_CASE("filter: ltrim", "[filter]") {
  BcUser data{"  hello  ", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | ltrim}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello  ");
}

TEST_CASE("filter: rtrim", "[filter]") {
  BcUser data{"  hello  ", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | rtrim}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "  hello");
}

TEST_CASE("filter: trim python whitespace", "[filter]") {
  BcUser data{" \n\t hello \r ", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | trim}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello");
}

TEST_CASE("filter: strip", "[filter]") {
  BcUser data{" \n\t hello \r ", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | strip}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello");
}

TEST_CASE("filter: lstrip", "[filter]") {
  BcUser data{" \n\t hello \r ", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | lstrip}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello \r ");
}

TEST_CASE("filter: rstrip", "[filter]") {
  BcUser data{" \n\t hello \r ", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | rstrip}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == " \n\t hello");
}

TEST_CASE("filter: strip chars", "[filter]") {
  BcUser data{"xxhello worldyy", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | strip(\"xy\")}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello world");
}

TEST_CASE("filter: lstrip chars", "[filter]") {
  BcUser data{"xxhello worldyy", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | lstrip(\"xy\")}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello worldyy");
}

TEST_CASE("filter: rstrip chars", "[filter]") {
  BcUser data{"xxhello worldyy", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | rstrip(\"xy\")}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "xxhello world");
}

TEST_CASE("filter: trim chars", "[filter]") {
  BcUser data{"xyhello yx", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | trim(\"xy\")}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello ");
}

// ---- strip / lstrip / rstrip エッジケース ----

TEST_CASE("filter: strip empty string", "[filter]") {
  BcUser data{"", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | strip}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "");
}

TEST_CASE("filter: strip all whitespace", "[filter]") {
  BcUser data{" \t\n\r\v\f ", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | strip}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "");
}

TEST_CASE("filter: strip no match", "[filter]") {
  BcUser data{"hello", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | strip}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello");
}

TEST_CASE("filter: lstrip empty string", "[filter]") {
  BcUser data{"", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | lstrip}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "");
}

TEST_CASE("filter: rstrip empty string", "[filter]") {
  BcUser data{"", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | rstrip}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "");
}

TEST_CASE("filter: strip form feed and vertical tab", "[filter]") {
  BcUser data{"\v\fhello\v\f", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | strip}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello");
}

TEST_CASE("filter: strip chars multi char", "[filter]") {
  BcUser data{"abcabc HELLO abcabc", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | strip(\"abc \")}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "HELLO");
}

TEST_CASE("filter: lstrip chars empty result", "[filter]") {
  BcUser data{"xxxx", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | lstrip(\"x\")}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "");
}

TEST_CASE("filter: rstrip chars empty result", "[filter]") {
  BcUser data{"xxxx", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | rstrip(\"x\")}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "");
}

TEST_CASE("filter: strip chaining raw", "[filter]") {
  BcUser data{" \n<script>\n ", 30};
  auto   bc     = injamm::engine<BcUser>("{{{name | strip}}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "<script>");
}

TEST_CASE("filter: strip then upper", "[filter]") {
  BcUser data{"  hello  ", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | strip | upper}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "HELLO");
}

TEST_CASE("filter: lstrip then upper", "[filter]") {
  BcUser data{"  hello  ", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | lstrip | upper}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "HELLO  ");
}

TEST_CASE("filter: rstrip then upper", "[filter]") {
  BcUser data{"  hello  ", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | rstrip | upper}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "  HELLO");
}

TEST_CASE("filter: strip with format-like chars", "[filter]") {
  BcUser data{"##hello##", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | strip(\"#\")}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello");
}

TEST_CASE("filter: chaining", "[filter]") {
  BcUser data{"  hello  ", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | trim | upper}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "HELLO");
}

TEST_CASE("filter: raw output", "[filter]") {
  BcUser data{"  <script>  ", 30};
  auto   bc     = injamm::engine<BcUser>("{{{name | trim}}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "<script>");
}

// ---- 新機能フィルタテスト ----

TEST_CASE("filter: default present", "[filter][default]") {
  BcUser data{"hello", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | default(\"fallback\")}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello");
}

TEST_CASE("filter: default absent empty int", "[filter][default]") {
  BcIfData data{"test", 0};
  auto     bc     = injamm::engine<BcIfData>("{{age | default(\"zero\")}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "0");
}

TEST_CASE("filter: default absent empty string", "[filter][default]") {
  BcUser data{"", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | default(\"fallback\")}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "fallback");
}

TEST_CASE("filter: json primitive", "[filter][json]") {
  BcUser data{"hello", 42};
  auto   bc     = injamm::engine<BcUser>("{{age | json}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "42");
}

TEST_CASE("filter: safe basic", "[filter][safe]") {
  BcUser data{"<b>bold</b>", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | safe}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "<b>bold</b>");
}

TEST_CASE("filter: safe chained", "[filter][safe]") {
  BcUser data{"  <b>bold</b>  ", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | trim | safe}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "<b>bold</b>");
}

TEST_CASE("filter: indent basic", "[filter][indent]") {
  BcUser data{"hello\nworld", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | indent(4)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello\n    world");
}

TEST_CASE("filter: indent no newline", "[filter][indent]") {
  BcUser data{"hello", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | indent(4)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello");
}

TEST_CASE("filter: pad basic", "[filter][pad]") {
  BcUser data{"hello", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | pad(8)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello   ");
}

TEST_CASE("filter: pad longer", "[filter][pad]") {
  BcUser data{"hello", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | pad(10, \"_\")}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello_____");
}

TEST_CASE("filter: pad shorter", "[filter][pad]") {
  BcUser data{"hello world", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | pad(5)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello world");
}

TEST_CASE("filter: pluralize singular", "[filter][pluralize]") {
  BcLlData data{1};
  auto     bc     = injamm::engine<BcLlData>("{{val | pluralize(\"item\", \"items\")}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "item");
}

TEST_CASE("filter: pluralize plural", "[filter][pluralize]") {
  BcLlData data{5};
  auto     bc     = injamm::engine<BcLlData>("{{val | pluralize(\"item\", \"items\")}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "items");
}

TEST_CASE("filter: pluralize zero", "[filter][pluralize]") {
  BcLlData data{0};
  auto     bc     = injamm::engine<BcLlData>("{{val | pluralize(\"item\", \"items\")}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "items");
}

TEST_CASE("filter: pluralize zero ct", "[ct][filter][pluralize]") {
  auto r = injamm::render<"{{val | pluralize(\"item\", \"items\")}}">(BcLlData{0});
  REQUIRE(r.has_value());
  CHECK(*r == "items");
}

TEST_CASE("filter: default ct", "[ct][filter][default]") {
  BcUser data{"", 30};
  auto   r = injamm::render<"{{name | default(\"fallback\")}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "fallback");
}

TEST_CASE("filter: safe ct", "[ct][filter][safe]") {
  BcUser data{"<b>bold</b>", 30};
  auto   r = injamm::render<"{{name | safe}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "<b>bold</b>");
}

TEST_CASE("filter: pad ct", "[ct][filter][pad]") {
  BcUser data{"hi", 30};
  auto   r = injamm::render<"{{name | pad(5, \".\")}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "hi...");
}

TEST_CASE("filter: indent ct", "[ct][filter][indent]") {
  BcUser data{"a\nb", 30};
  auto   r = injamm::render<"{{name | indent(2)}}">(data);
  REQUIRE(r.has_value());
  CHECK(*r == "a\n  b");
}

TEST_CASE("filter: pad zero", "[filter][pad]") {
  BcUser data{"hello", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | pad(0)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello");
}

TEST_CASE("filter: default int present", "[filter][default]") {
  BcIfData data{"test", 42};
  auto     bc     = injamm::engine<BcIfData>("{{age | default(\"zero\")}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "42");
}

TEST_CASE("filter: indent multi line", "[filter][indent]") {
  BcUser data{"line1\nline2\nline3", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | indent(2)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "line1\n  line2\n  line3");
}

TEST_CASE("filter: pad multi char", "[filter][pad]") {
  BcUser data{"hi", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | pad(5, \"-=\")}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hi-=-");
}

// ---- 整数フィルタテスト ----

TEST_CASE("int_filter: abs positive", "[int_filter]") {
  BcIfData data{"test", 42};
  auto     bc     = injamm::engine<BcIfData>("{{age | abs}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "42");
}

TEST_CASE("int_filter: abs negative", "[int_filter]") {
  BcIfData data{"test", -42};
  auto     bc     = injamm::engine<BcIfData>("{{age | abs}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "42");
}

TEST_CASE("int_filter: hex", "[int_filter]") {
  BcIfData data{"test", 255};
  auto     bc     = injamm::engine<BcIfData>("{{age | hex}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "ff");
}

TEST_CASE("int_filter: oct", "[int_filter]") {
  BcIfData data{"test", 64};
  auto     bc     = injamm::engine<BcIfData>("{{age | oct}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "100");
}

TEST_CASE("int_filter: bin", "[int_filter]") {
  BcIfData data{"test", 10};
  auto     bc     = injamm::engine<BcIfData>("{{age | bin}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "1010");
}

TEST_CASE("int_filter: bin zero", "[int_filter]") {
  BcIfData data{"test", 0};
  auto     bc     = injamm::engine<BcIfData>("{{age | bin}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "0");
}

TEST_CASE("int_filter: add", "[int_filter]") {
  BcIfData data{"test", 10};
  auto     bc     = injamm::engine<BcIfData>("{{age | add(5)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "15");
}

TEST_CASE("int_filter: add negative", "[int_filter]") {
  BcIfData data{"test", 10};
  auto     bc     = injamm::engine<BcIfData>("{{age | add(-3)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "7");
}

TEST_CASE("int_filter: add zero", "[int_filter]") {
  BcIfData data{"test", 5};
  auto     bc     = injamm::engine<BcIfData>("{{age | add(0)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "5");
}

TEST_CASE("int_filter: sub", "[int_filter]") {
  BcIfData data{"test", 10};
  auto     bc     = injamm::engine<BcIfData>("{{age | sub(5)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "5");
}

TEST_CASE("int_filter: sub negative", "[int_filter]") {
  BcIfData data{"test", 10};
  auto     bc     = injamm::engine<BcIfData>("{{age | sub(-3)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "13");
}

TEST_CASE("int_filter: mul", "[int_filter]") {
  BcIfData data{"test", 10};
  auto     bc     = injamm::engine<BcIfData>("{{age | mul(5)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "50");
}

TEST_CASE("int_filter: mul zero", "[int_filter]") {
  BcIfData data{"test", 10};
  auto     bc     = injamm::engine<BcIfData>("{{age | mul(0)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "0");
}

TEST_CASE("int_filter: mul negative", "[int_filter]") {
  BcIfData data{"test", 3};
  auto     bc     = injamm::engine<BcIfData>("{{age | mul(-2)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "-6");
}

TEST_CASE("int_filter: div", "[int_filter]") {
  BcIfData data{"test", 10};
  auto     bc     = injamm::engine<BcIfData>("{{age | div(3)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "3");
}

TEST_CASE("int_filter: div negative", "[int_filter]") {
  BcIfData data{"test", -7};
  auto     bc     = injamm::engine<BcIfData>("{{age | div(2)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "-3");
}

TEST_CASE("int_filter: div by zero", "[int_filter]") {
  BcIfData data{"test", 10};
  auto     bc     = injamm::engine<BcIfData>("{{age | div(0)}}");
  auto     result = bc.render(data);
  REQUIRE(!result);
  REQUIRE(result.error().ec == injamm::error_code::division_by_zero);
}

// ---- 引数付き文字列フィルタテスト ----

TEST_CASE("filter: left", "[filter]") {
  BcUser data{"hi", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | left(5)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "   hi");
}

TEST_CASE("filter: right", "[filter]") {
  BcUser data{"hi", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | right(5)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hi   ");
}

TEST_CASE("filter: center", "[filter]") {
  BcUser data{"hi", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | center(6)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "  hi  ");
}

TEST_CASE("filter: repeat", "[filter]") {
  BcUser data{"abc", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | repeat(3)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "abcabcabc");
}

TEST_CASE("filter: repeat zero", "[filter]") {
  BcUser data{"abc", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | repeat(0)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "");
}

TEST_CASE("filter: repeat empty", "[filter]") {
  BcUser data{"", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | repeat(5)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "");
}

TEST_CASE("string literal constant folding: {{ \"-\" | repeat(3) }}", "[filter][constfold]") {
  BcUser data{"", 0};
  auto   bc     = injamm::engine<BcUser>("{{ \"-\" | repeat(3) }}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "---");
}

TEST_CASE("string literal constant folding: {{ \"hello\" | upper }}", "[filter][constfold]") {
  BcUser data{"", 0};
  auto   bc     = injamm::engine<BcUser>("{{ \"hello\" | upper }}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "HELLO");
}

TEST_CASE("string literal constant folding: {{ \"abc\" | repeat(0) }}", "[filter][constfold]") {
  BcUser data{"", 0};
  auto   bc     = injamm::engine<BcUser>("{{ \"abc\" | repeat(0) }}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "");
}

TEST_CASE("string literal constant folding: {{{ \"x\" | repeat(3) }}}", "[filter][constfold]") {
  BcUser data{"", 0};
  auto   bc     = injamm::engine<BcUser>("{{{ \"x\" | repeat(3) }}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "xxx");
}

TEST_CASE("string literal constant folding: {{ \"hello\" }}", "[filter][constfold]") {
  BcUser data{"", 0};
  auto   bc     = injamm::engine<BcUser>("{{ \"hello\" }}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello");
}

TEST_CASE("filter: truncate short", "[filter]") {
  BcUser data{"hello", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | truncate(10)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello");
}

TEST_CASE("filter: truncate long", "[filter]") {
  BcUser data{"hello world", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | truncate(8)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "hello...");
}

TEST_CASE("filter: substr one arg", "[filter]") {
  BcUser data{"hello", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | substr(2)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "llo");
}

TEST_CASE("filter: substr two args", "[filter]") {
  BcUser data{"hello", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | substr(1,3)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "ell");
}

// ---- 新しい整数フィルタテスト ----

TEST_CASE("int_filter: neg positive", "[int_filter]") {
  BcIfData data{"test", 42};
  auto     bc     = injamm::engine<BcIfData>("{{age | neg}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "-42");
}

TEST_CASE("int_filter: neg negative", "[int_filter]") {
  BcIfData data{"test", -10};
  auto     bc     = injamm::engine<BcIfData>("{{age | neg}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "10");
}

TEST_CASE("int_filter: mod", "[int_filter]") {
  BcIfData data{"test", 17};
  auto     bc     = injamm::engine<BcIfData>("{{age | mod(5)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "2");
}

TEST_CASE("int_filter: mod by zero", "[int_filter]") {
  BcIfData data{"test", 17};
  auto     bc     = injamm::engine<BcIfData>("{{age | mod(0)}}");
  auto     result = bc.render(data);
  REQUIRE(!result);
  REQUIRE(result.error().ec == injamm::error_code::division_by_zero);
}

TEST_CASE("int_filter: numify", "[int_filter]") {
  BcIfData data{"test", 1234567};
  auto     bc     = injamm::engine<BcIfData>("{{age | numify}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "1,234,567");
}

TEST_CASE("int_filter: numify small", "[int_filter]") {
  BcIfData data{"test", 123};
  auto     bc     = injamm::engine<BcIfData>("{{age | numify}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "123");
}

TEST_CASE("int_filter: numify negative", "[int_filter]") {
  BcIfData data{"test", -9876};
  auto     bc     = injamm::engine<BcIfData>("{{age | numify}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "-9,876");
}

TEST_CASE("int_filter: numify double 繰り上がりと範囲外 double", "[int_filter]") {
  /** 旧実装の回帰: 端数部を独立フォーマットしていたため 0.9999995 → "0.000000" のような
   *  繰り上がり桁の喪失、および |val| >= 2^63 の long long キャスト UB（ゴミ出力）があった */
  BcDblData carry{0.9999995};
  auto r1 = injamm::engine<BcDblData>("{{val | numify}}").render(carry);
  REQUIRE(r1);
  CHECK(*r1 == "1.000000");

  BcDblData big{1e19};
  auto r2 = injamm::engine<BcDblData>("{{val | numify}}").render(big);
  REQUIRE(r2);
  CHECK(*r2 == "10,000,000,000,000,000,000");
}

TEST_CASE("int_filter: round 範囲外 double", "[int_filter]") {
  BcDblData big{-1e19};
  auto r = injamm::engine<BcDblData>("{{val | round}}").render(big);
  REQUIRE(r);
  CHECK(*r == "-10000000000000000000");
}

TEST_CASE("int_filter: zerofill", "[int_filter]") {
  BcIfData data{"test", 42};
  auto     bc     = injamm::engine<BcIfData>("{{age | zerofill(5)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "00042");
}

TEST_CASE("int_filter: zerofill exact width", "[int_filter]") {
  BcIfData data{"test", 123};
  auto     bc     = injamm::engine<BcIfData>("{{age | zerofill(3)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "123");
}

TEST_CASE("int_filter: zerofill already wider", "[int_filter]") {
  BcIfData data{"test", 12345};
  auto     bc     = injamm::engine<BcIfData>("{{age | zerofill(3)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "12345");
}

TEST_CASE("int_filter: zerofill negative", "[int_filter]") {
  BcIfData data{"test", -42};
  auto     bc     = injamm::engine<BcIfData>("{{age | zerofill(5)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "-0042");
}

TEST_CASE("int_filter: zerofill zero", "[int_filter]") {
  BcIfData data{"test", 0};
  auto     bc     = injamm::engine<BcIfData>("{{age | zerofill(4)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "0000");
}

TEST_CASE("int_filter: eq negative arg", "[int_filter]") {
  BcIfData data{"test", -5};
  auto     bc     = injamm::engine<BcIfData>("{{age | eq(-5)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "true");
}

TEST_CASE("int_filter: gt negative arg", "[int_filter]") {
  BcIfData data{"test", -3};
  auto     bc     = injamm::engine<BcIfData>("{{age | gt(-5)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "true");
}

TEST_CASE("int_filter: mod negative arg", "[int_filter]") {
  BcLlData data{-7};
  auto     bc     = injamm::engine<BcLlData>("{{val | mod(-3)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "-1");
}

// ---- LLONG_MIN UB 回避テスト ----

TEST_CASE("int_filter: abs LLONG_MIN", "[int_filter]") {
  BcLlData data{LLONG_MIN};
  auto     bc     = injamm::engine<BcLlData>("{{val | abs}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "9223372036854775808");
}

TEST_CASE("int_filter: neg LLONG_MIN", "[int_filter]") {
  BcLlData data{LLONG_MIN};
  auto     bc     = injamm::engine<BcLlData>("{{val | neg}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "9223372036854775808");
}

TEST_CASE("int_filter: numify LLONG_MIN", "[int_filter]") {
  BcLlData data{LLONG_MIN};
  auto     bc     = injamm::engine<BcLlData>("{{val | numify}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "-9,223,372,036,854,775,808");
}

TEST_CASE("int_filter: zerofill LLONG_MIN", "[int_filter]") {
  BcLlData data{LLONG_MIN};
  auto     bc     = injamm::engine<BcLlData>("{{val | zerofill(25)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "-000009223372036854775808");
}

// ---- 比較フィルタ プレースホルダテスト ----

TEST_CASE("int_filter: ne true", "[int_filter]") {
  BcIfData data{"test", 42};
  auto     bc     = injamm::engine<BcIfData>("{{age | ne(10)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "true");
}

TEST_CASE("int_filter: ne false", "[int_filter]") {
  BcIfData data{"test", 10};
  auto     bc     = injamm::engine<BcIfData>("{{age | ne(10)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "false");
}

TEST_CASE("int_filter: gt true", "[int_filter]") {
  BcIfData data{"test", 20};
  auto     bc     = injamm::engine<BcIfData>("{{age | gt(18)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "true");
}

TEST_CASE("int_filter: gt false", "[int_filter]") {
  BcIfData data{"test", 10};
  auto     bc     = injamm::engine<BcIfData>("{{age | gt(18)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "false");
}

TEST_CASE("int_filter: gt equal_is_false", "[int_filter]") {
  BcIfData data{"test", 18};
  auto     bc     = injamm::engine<BcIfData>("{{age | gt(18)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "false");
}

TEST_CASE("int_filter: gte true", "[int_filter]") {
  BcIfData data{"test", 18};
  auto     bc     = injamm::engine<BcIfData>("{{age | gte(18)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "true");
}

TEST_CASE("int_filter: gte false", "[int_filter]") {
  BcIfData data{"test", 10};
  auto     bc     = injamm::engine<BcIfData>("{{age | gte(18)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "false");
}

TEST_CASE("int_filter: lt true", "[int_filter]") {
  BcIfData data{"test", 5};
  auto     bc     = injamm::engine<BcIfData>("{{age | lt(10)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "true");
}

TEST_CASE("int_filter: lt false", "[int_filter]") {
  BcIfData data{"test", 20};
  auto     bc     = injamm::engine<BcIfData>("{{age | lt(10)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "false");
}

TEST_CASE("int_filter: lt equal_is_false", "[int_filter]") {
  BcIfData data{"test", 10};
  auto     bc     = injamm::engine<BcIfData>("{{age | lt(10)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "false");
}

TEST_CASE("int_filter: lte true", "[int_filter]") {
  BcIfData data{"test", 10};
  auto     bc     = injamm::engine<BcIfData>("{{age | lte(10)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "true");
}

TEST_CASE("int_filter: lte false", "[int_filter]") {
  BcIfData data{"test", 20};
  auto     bc     = injamm::engine<BcIfData>("{{age | lte(10)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "false");
}

TEST_CASE("int_filter: ne true (float)", "[int_filter]") {
  BcFloatData data{2.5};
  auto        bc     = injamm::engine<BcFloatData>("{{value | ne(3)}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "true");
}

TEST_CASE("int_filter: gt float", "[int_filter]") {
  BcFloatData data{3.14};
  auto        bc     = injamm::engine<BcFloatData>("{{value | gt(3)}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "true");
}

TEST_CASE("int_filter: lt float false", "[int_filter]") {
  BcFloatData data{2.5};
  auto        bc     = injamm::engine<BcFloatData>("{{value | lt(2)}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "false");
}

TEST_CASE("int_filter: parse_failure_is_false", "[int_filter]") {
  BcIfData data{"test", 42};
  auto     bc     = injamm::engine<BcIfData>("{{name | gt(0)}}");
  auto     result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "false");
}

// ---- if フィルタテスト ----

TEST_CASE("bc_if_filter_is_neg_true", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | is_neg}}neg{{/if}}");
  BcIfData data{"test", -5};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "neg");
}

TEST_CASE("bc_if_filter_is_neg_false", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | is_neg}}neg{{/if}}");
  BcIfData data{"test", 5};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("bc_if_filter_is_neg_zero", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | is_neg}}neg{{/if}}");
  BcIfData data{"test", 0};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("bc_if_filter_eq_true", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | eq(20)}}yes{{/if}}");
  BcIfData data{"test", 20};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "yes");
}

TEST_CASE("bc_if_filter_eq_false", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | eq(20)}}yes{{/if}}");
  BcIfData data{"test", 10};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("bc_if_filter_mod_eq", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | mod(4) | eq(2)}}match{{/if}}");
  BcIfData data{"test", 6};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "match");
}

TEST_CASE("bc_if_filter_mod_eq_no", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | mod(4) | eq(2)}}match{{/if}}");
  BcIfData data{"test", 5};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("bc_if_filter_ne_true", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | ne(20)}}diff{{/if}}");
  BcIfData data{"test", 10};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "diff");
}

TEST_CASE("bc_if_filter_gt_true", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | gt(18)}}adult{{else}}minor{{/if}}");
  BcIfData data{"test", 25};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "adult");
}

TEST_CASE("bc_if_filter_gt_false", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | gt(18)}}adult{{else}}minor{{/if}}");
  BcIfData data{"test", 15};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "minor");
}

TEST_CASE("bc_if_filter_gte_true", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | gte(18)}}ok{{/if}}");
  BcIfData data{"test", 18};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "ok");
}

TEST_CASE("bc_if_filter_lt_false", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | lt(0)}}neg{{/if}}");
  BcIfData data{"test", 5};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("bc_if_filter_lte_true", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | lte(10)}}small{{/if}}");
  BcIfData data{"test", 10};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "small");
}

TEST_CASE("bc_if_filter_chain_ne", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | mod(4) | ne(0)}}not_divisible{{/if}}");
  BcIfData data{"test", 5};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "not_divisible");
}

TEST_CASE("bc_if_filter_with_else", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | is_neg}}neg{{else}}pos{{/if}}");
  BcIfData data{"test", -3};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "neg");
}

TEST_CASE("bc_if_filter_else_false", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | is_neg}}neg{{else}}pos{{/if}}");
  BcIfData data{"test", 3};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "pos");
}

TEST_CASE("bc_if_plain_still_works", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age}}adult{{/if}}");
  BcIfData data{"test", 20};
  auto     r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "adult");
}

// ---- ネストしたセクション内 else のテスト ----

TEST_CASE("if with nested section: else belongs to if", "[if][section]") {
  BcUsersData data{{{"Alice", 30}, {"Bob", 25}}};
  // {{#if users}} の else は、users が空のとき描画される
  // {{#users}} 内の {{else}} は無視される
  auto bc     = injamm::engine<BcUsersData>("{{#if users}}"
                                            "{{#users}}{{name}} {{/users}}"
                                            "{{else}}"
                                            "no users"
                                            "{{/if}}");
  auto result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "Alice Bob ");
}

TEST_CASE("if with nested section: else triggers on empty", "[if][section]") {
  BcUsersData data{{}};
  auto        bc     = injamm::engine<BcUsersData>("{{#if users}}"
                                                   "{{#users}}{{name}} {{/users}}"
                                                   "{{else}}"
                                                   "no users"
                                                   "{{/if}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "no users");
}

TEST_CASE("deeply nested: if inside section", "[if][section]") {
  BcUsersData data{{{"Alice", 30}, {"Bob", 25}}};
  auto        bc     = injamm::engine<BcUsersData>("{{#users}}"
                                                   "{{#if loop.is_first}}"
                                                   "First: {{name}}"
                                                   "{{else}}"
                                                   "Other: {{name}}"
                                                   "{{/if}}"
                                                   "{{/users}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "First: AliceOther: Bob");
}

// ---- 実数フィルタテスト ----

TEST_CASE("float_filter: abs positive", "[float_filter]") {
  BcFloatData data{3.14};
  auto        bc     = injamm::engine<BcFloatData>("{{value | abs}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "3.14");
}

TEST_CASE("float_filter: abs negative", "[float_filter]") {
  BcFloatData data{-3.14};
  auto        bc     = injamm::engine<BcFloatData>("{{value | abs}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "3.14");
}

TEST_CASE("float_filter: neg positive", "[float_filter]") {
  BcFloatData data{3.14};
  auto        bc     = injamm::engine<BcFloatData>("{{value | neg}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "-3.14");
}

TEST_CASE("float_filter: neg negative", "[float_filter]") {
  BcFloatData data{-3.14};
  auto        bc     = injamm::engine<BcFloatData>("{{value | neg}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "3.14");
}

TEST_CASE("float_filter: precision", "[float_filter]") {
  BcFloatData data{3.14159265};
  auto        bc     = injamm::engine<BcFloatData>("{{value | precision(2)}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "3.14");
}

TEST_CASE("float_filter: precision zero", "[float_filter]") {
  BcFloatData data{3.14159265};
  auto        bc     = injamm::engine<BcFloatData>("{{value | precision(0)}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "3");
}

TEST_CASE("float_filter: precision four", "[float_filter]") {
  BcFloatData data{3.14159265};
  auto        bc     = injamm::engine<BcFloatData>("{{value | precision(4)}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "3.1416");
}

TEST_CASE("float_filter: round no arg", "[float_filter]") {
  BcFloatData data{10.6};
  auto        bc     = injamm::engine<BcFloatData>("{{value | round}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "11");
}

TEST_CASE("float_filter: round half up positive", "[float_filter]") {
  BcFloatData data{10.5};
  auto        bc     = injamm::engine<BcFloatData>("{{value | round}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "11");
}

TEST_CASE("float_filter: round half up negative", "[float_filter]") {
  BcFloatData data{-10.5};
  auto        bc     = injamm::engine<BcFloatData>("{{value | round}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "-11");
}

TEST_CASE("float_filter: round down", "[float_filter]") {
  BcFloatData data{10.4};
  auto        bc     = injamm::engine<BcFloatData>("{{value | round}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "10");
}

TEST_CASE("float_filter: round precision 1", "[float_filter]") {
  BcFloatData data{10.44};
  auto        bc     = injamm::engine<BcFloatData>("{{value | round(1)}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "10.4");
}

TEST_CASE("float_filter: round precision 1 carry", "[float_filter]") {
  BcFloatData data{10.46};
  auto        bc     = injamm::engine<BcFloatData>("{{value | round(1)}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "10.5");
}

TEST_CASE("float_filter: round integer passthrough", "[float_filter]") {
  BcFloatData data{10.0};
  auto        bc     = injamm::engine<BcFloatData>("{{value | round}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "10");
}

TEST_CASE("float_filter: round negative precision 1", "[float_filter]") {
  BcFloatData data{-10.46};
  auto        bc     = injamm::engine<BcFloatData>("{{value | round(1)}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "-10.5");
}

TEST_CASE("float_filter: numify integer", "[float_filter]") {
  BcFloatData data{1234567.0};
  auto        bc     = injamm::engine<BcFloatData>("{{value | numify}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "1,234,567");
}

TEST_CASE("float_filter: numify fractional", "[float_filter]") {
  BcFloatData data{1234567.89};
  auto        bc     = injamm::engine<BcFloatData>("{{value | numify}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "1,234,567.89");
}

TEST_CASE("float_filter: numify negative", "[float_filter]") {
  BcFloatData data{-9876.54};
  auto        bc     = injamm::engine<BcFloatData>("{{value | numify}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "-9,876.54");
}

TEST_CASE("float_filter: numify small", "[float_filter]") {
  BcFloatData data{123.45};
  auto        bc     = injamm::engine<BcFloatData>("{{value | numify}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "123.45");
}

TEST_CASE("float_filter: chaining", "[float_filter]") {
  BcFloatData data{-1234.5678};
  auto        bc     = injamm::engine<BcFloatData>("{{value | abs | precision(2)}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "1234.57");
}

TEST_CASE("float_filter: abs zero", "[float_filter]") {
  BcFloatData data{0.0};
  auto        bc     = injamm::engine<BcFloatData>("{{value | abs}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "0");
}

// ---- std::optional の Boolean 扱い ----

TEST_CASE("bc_optional_section_present", "[optional]") {
  BcOptionalData data{std::optional<std::string>{"hello"}};
  auto           bc = injamm::engine<BcOptionalData>("{{#opt_str}}yes{{/opt_str}}");
  auto           r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "yes");
}

TEST_CASE("bc_optional_section_empty", "[optional]") {
  BcOptionalData data{std::nullopt};
  auto           bc = injamm::engine<BcOptionalData>("{{#opt_str}}yes{{/opt_str}}");
  auto           r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("bc_section_else_optional_present", "[injamm][else][optional]") {
  BcOptionalData data{std::optional<std::string>{"hello"}};
  auto           bc = injamm::engine<BcOptionalData>("{{#opt_str}}present{{else}}absent{{/opt_str}}");
  auto           r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "present");
}

TEST_CASE("bc_section_else_optional_empty", "[injamm][else][optional]") {
  BcOptionalData data{std::nullopt};
  auto           bc = injamm::engine<BcOptionalData>("{{#opt_str}}present{{else}}absent{{/opt_str}}");
  auto           r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "absent");
}

TEST_CASE("bc_optional_if_present", "[optional]") {
  BcOptionalData data{std::optional<std::string>{"hello"}};
  auto           bc = injamm::engine<BcOptionalData>("{{#if opt_str}}yes{{/if}}");
  auto           r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "yes");
}

TEST_CASE("bc_optional_if_empty", "[optional]") {
  BcOptionalData data{std::nullopt};
  auto           bc = injamm::engine<BcOptionalData>("{{#if opt_str}}yes{{/if}}");
  auto           r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("bc_optional_if_else_present", "[optional]") {
  BcOptionalData data{std::optional<std::string>{"hello"}};
  auto           bc = injamm::engine<BcOptionalData>("{{#if opt_str}}yes{{else}}no{{/if}}");
  auto           r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "yes");
}

TEST_CASE("bc_optional_if_else_empty", "[optional]") {
  BcOptionalData data{std::nullopt};
  auto           bc = injamm::engine<BcOptionalData>("{{#if opt_str}}yes{{else}}no{{/if}}");
  auto           r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "no");
}

TEST_CASE("bc_optional_inverted_present", "[optional]") {
  BcOptionalData data{std::optional<std::string>{"hello"}};
  auto           bc = injamm::engine<BcOptionalData>("{{^opt_str}}no{{/opt_str}}");
  auto           r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("bc_optional_inverted_empty", "[optional]") {
  BcOptionalData data{std::nullopt};
  auto           bc = injamm::engine<BcOptionalData>("{{^opt_str}}no{{/opt_str}}");
  auto           r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "no");
}

TEST_CASE("bc_optional_var_present", "[optional]") {
  BcOptionalData data{std::optional<std::string>{"hello"}};
  auto           bc = injamm::engine<BcOptionalData>("{{opt_str}}");
  auto           r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "hello");
}

TEST_CASE("bc_optional_var_empty", "[optional]") {
  BcOptionalData data{std::nullopt};
  auto           bc = injamm::engine<BcOptionalData>("{{opt_str}}");
  auto           r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

// ---- break/continue テスト ----

TEST_CASE("bc_break_basic", "[break]") {
  BcUsersData data{.users = {{"Alice", 30}, {"Bob", 25}, {"Charlie", 35}, {"Dave", 40}}};
  auto        bc = injamm::engine<BcUsersData>("{{#users}}{{name}}:{{#break}}|{{/users}}");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "Alice:");
}

TEST_CASE("bc_continue_basic", "[continue]") {
  BcUsersData data{.users = {{"Alice", 30}, {"Bob", 25}, {"Charlie", 35}, {"Dave", 40}}};
  auto        bc = injamm::engine<BcUsersData>("{{#users}}{{#continue}}{{name}}|{{/users}}");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("bc_continue_skip_second", "[continue]") {
  BcUsersData data{.users = {{"Alice", 30}, {"Bob", 25}, {"Charlie", 35}}};
  auto        bc = injamm::engine<BcUsersData>("{{#users}}{{#if loop.is_first}}skip{{/if}}{{#if loop.is_last}}last{{/if}}{{name}}|{{/users}}");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "skipAlice|Bob|lastCharlie|");
}

TEST_CASE("bc_break_with_if", "[break]") {
  BcUsersData data{.users = {{"Alice", 30}, {"Bob", 25}, {"Charlie", 35}, {"Dave", 40}}};
  auto        bc = injamm::engine<BcUsersData>("{{#users}}{{#if loop.is_last}}{{#break}}{{/if}}{{name}}|{{/users}}");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "Alice|Bob|Charlie|");
}

TEST_CASE("bc_continue_with_if", "[continue]") {
  BcUsersData data{.users = {{"Alice", 30}, {"Bob", 25}, {"Charlie", 35}, {"Dave", 40}}};
  auto        bc = injamm::engine<BcUsersData>("{{#users}}{{#if loop.is_first}}{{#continue}}{{/if}}{{name}}|{{/users}}");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "Bob|Charlie|Dave|");
}

TEST_CASE("bc_break_nested_section", "[break]") {
  BcUsersData data{.users = {{"Alice", 30}, {"Bob", 25}, {"Charlie", 35}}};
  auto        bc = injamm::engine<BcUsersData>("{{#users}}[{{#users}}{{#break}}{{name}}|{{/users}}]{{/users}}");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "[][][]");
}

TEST_CASE("bc_continue_nested_section", "[continue]") {
  BcUsersData data{.users = {{"Alice", 30}, {"Bob", 25}, {"Charlie", 35}}};
  auto        bc = injamm::engine<BcUsersData>("{{#users}}[{{#users}}{{#continue}}x{{name}}|{{/users}}]{{/users}}");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "[][][]");
}

TEST_CASE("disassemble_simple_var", "[disassemble]") {
  auto bc      = injamm::engine<BcUser>("Hello {{name}}!");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("--- instructions ---"));
  REQUIRE(asm_str.contains("emit_litvar"));
  REQUIRE(asm_str.contains("name"));
  REQUIRE(asm_str.contains("--- literals ---"));
  REQUIRE(asm_str.contains("--- var_refs ---"));
}

TEST_CASE("disassemble_raw_var", "[disassemble]") {
  auto bc      = injamm::engine<BcUser>("{{{name}}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("emit_var_raw"));
  REQUIRE(asm_str.contains("name"));
}

TEST_CASE("disassemble_section", "[disassemble]") {
  auto bc      = injamm::engine<BcUsersData>("{{#users}}{{name}}{{/users}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("emit_section"));
  REQUIRE(asm_str.contains("users"));
  REQUIRE(asm_str.contains("emit_end"));
}

TEST_CASE("disassemble_if", "[disassemble]") {
  auto bc      = injamm::engine<BcUser>("{{#if name}}yes{{else}}no{{/if}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("emit_if"));
  REQUIRE(asm_str.contains("emit_else"));
  REQUIRE(asm_str.contains("emit_endif"));
}

TEST_CASE("disassemble_litvar_fusion", "[disassemble]") {
  auto bc      = injamm::engine<BcUser>("Hello {{name}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("emit_litvar"));
  REQUIRE(asm_str.contains("Hello "));
  REQUIRE(asm_str.contains("name"));
}

TEST_CASE("disassemble_filter", "[disassemble]") {
  auto bc      = injamm::engine<BcUser>("{{name | upper}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("resolve_filtered"));
  REQUIRE(asm_str.contains("emit_filtered"));
  REQUIRE(asm_str.contains("filters=[upper]"));
}

TEST_CASE("disassemble_inverted", "[disassemble]") {
  auto bc      = injamm::engine<BcUsersData>("{{^users}}empty{{/users}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("emit_inverted"));
  REQUIRE(asm_str.contains("users"));
}

TEST_CASE("disassemble_field_index", "[disassemble]") {
  auto bc      = injamm::engine<BcUser>("{{name}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("field="));
}

TEST_CASE("disassemble_empty_template", "[disassemble]") {
  auto bc      = injamm::engine<BcUser>("plain text only");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("--- instructions ---"));
  REQUIRE(asm_str.contains("halt"));
  REQUIRE(asm_str.contains("\"plain text only\""));
}

// ---- std::map テスト用データ型 ----

struct BcMapIntData {
  std::map<std::string, int> values;
};

template <>
struct glz::meta<BcMapIntData> {
  static constexpr auto value = glz::object("values", &BcMapIntData::values);
};

struct BcMapStrData {
  std::map<std::string, std::string> labels;
};

template <>
struct glz::meta<BcMapStrData> {
  static constexpr auto value = glz::object("labels", &BcMapStrData::labels);
};

struct BcMapItem {
  std::string name;
  int         score{};
};

template <>
struct glz::meta<BcMapItem> {
  static constexpr auto value = glz::object("name", &BcMapItem::name, "score", &BcMapItem::score);
};

struct BcMapStructData {
  std::map<std::string, BcMapItem> items;
};

template <>
struct glz::meta<BcMapStructData> {
  static constexpr auto value = glz::object("items", &BcMapStructData::items);
};

struct BcMapUmapData {
  std::unordered_map<std::string, int> counts;
};

template <>
struct glz::meta<BcMapUmapData> {
  static constexpr auto value = glz::object("counts", &BcMapUmapData::counts);
};

struct BcMapMixedData {
  std::string                prefix;
  std::map<std::string, int> values;
};

template <>
struct glz::meta<BcMapMixedData> {
  static constexpr auto value = glz::object("prefix", &BcMapMixedData::prefix, "values", &BcMapMixedData::values);
};

// ---- std::map セクション反復テスト ----

TEST_CASE("bc_map_section_basic", "[injamm][bc][map]") {
  auto         bc = injamm::engine<BcMapIntData>("{{#values}}{{loop.key}}={{this}} {{/values}}");
  BcMapIntData data{{{"a", 1}, {"b", 2}, {"c", 3}}};
  auto         r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "a=1 b=2 c=3 ");
}

TEST_CASE("bc_map_section_string_values", "[injamm][bc][map]") {
  auto         bc = injamm::engine<BcMapStrData>("{{#labels}}{{loop.key}}:{{this}} {{/labels}}");
  BcMapStrData data{{{"color", "red"}, {"size", "large"}}};
  auto         r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "color:red size:large ");
}

TEST_CASE("bc_map_section_struct_values", "[injamm][bc][map]") {
  auto            bc = injamm::engine<BcMapStructData>("{{#items}}{{loop.key}}:{{name}}={{score}} {{/items}}");
  BcMapStructData data{{{"alice", {.name = "Alice", .score = 100}}, {"bob", {.name = "Bob", .score = 85}}}};
  auto            r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "alice:Alice=100 bob:Bob=85 ");
}

TEST_CASE("bc_map_section_empty", "[injamm][bc][map]") {
  auto         bc = injamm::engine<BcMapIntData>("before{{#values}}NEVER{{/values}}after");
  BcMapIntData data;
  auto         r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "beforeafter");
}

TEST_CASE("bc_map_inverted_empty", "[injamm][bc][map]") {
  auto         bc = injamm::engine<BcMapIntData>("{{^values}}empty{{/values}}");
  BcMapIntData data;
  auto         r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "empty");
}

TEST_CASE("bc_map_inverted_nonempty", "[injamm][bc][map]") {
  auto         bc = injamm::engine<BcMapIntData>("{{^values}}empty{{/values}}");
  BcMapIntData data{{{"x", 1}}};
  auto         r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("bc_map_if_true", "[injamm][bc][map]") {
  auto         bc = injamm::engine<BcMapIntData>("{{#values}}has values{{/values}}");
  BcMapIntData data{{{"x", 1}}};
  auto         r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "has values");
}

TEST_CASE("bc_map_if_false", "[injamm][bc][map]") {
  auto         bc = injamm::engine<BcMapIntData>("{{#values}}NEVER{{/values}}");
  BcMapIntData data;
  auto         r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("bc_map_unordered", "[injamm][bc][map]") {
  auto          bc = injamm::engine<BcMapUmapData>("{{#counts}}{{loop.key}}={{this}} {{/counts}}");
  BcMapUmapData data{{{"x", 10}, {"y", 20}}};
  auto          r = bc.render(data);
  REQUIRE(r.has_value());
  // unordered_map の順序は保証されないが、キーと値のペアは含まれる
  REQUIRE(r->contains("x=10"));
  REQUIRE(r->contains("y=20"));
}

TEST_CASE("bc_map_with_prefix", "[injamm][bc][map]") {
  auto           bc = injamm::engine<BcMapMixedData>("{{prefix}}: {{#values}}{{loop.key}}={{this}} {{/values}}");
  BcMapMixedData data{.prefix = "data", .values = {{"k", 42}}};
  auto           r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "data: k=42 ");
}

TEST_CASE("bc_map_disassemble", "[injamm][bc][map]") {
  auto bc      = injamm::engine<BcMapIntData>("{{#values}}{{loop.key}}={{this}}{{/values}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("emit_section"));
  REQUIRE(asm_str.contains("emit_at_key"));
  REQUIRE(asm_str.contains("emit_this"));
  REQUIRE(asm_str.contains("emit_end"));
}

TEST_CASE("bc_map_single_entry", "[injamm][bc][map]") {
  auto         bc = injamm::engine<BcMapIntData>("{{#values}}{{loop.key}}={{this}}{{/values}}");
  BcMapIntData data{{{"only", 99}}};
  auto         r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "only=99");
}

TEST_CASE("bc_map_many_entries", "[injamm][bc][map]") {
  auto         bc = injamm::engine<BcMapIntData>("{{#values}}{{loop.key}}={{this}} {{/values}}");
  BcMapIntData data;
  for (int i = 0; i < 10; ++i) {
    data.values[std::string(1, 'a' + i)] = i;
  }
  auto r = bc.render(data);
  REQUIRE(r.has_value());
  for (int i = 0; i < 10; ++i) {
    std::string key(1, 'a' + i);
    REQUIRE(r->contains(key + "=" + std::to_string(i)));
  }
}

// ---- std::set テスト (bytecode VM) ----

struct BcSetIntData {
  std::set<int> values;
};

template <>
struct glz::meta<BcSetIntData> {
  static constexpr auto value = glz::object("values", &BcSetIntData::values);
};

struct AtVarUser {
  std::string name;
  int         age{};
};

template <>
struct glz::meta<AtVarUser> {
  static constexpr auto value = glz::object("name", &AtVarUser::name, "age", &AtVarUser::age);
};

struct AtVarItem {
  std::string val;
};

template <>
struct glz::meta<AtVarItem> {
  static constexpr auto value = glz::object("val", &AtVarItem::val);
};

struct AtVarItemsCtx {
  std::vector<AtVarItem> items;
};

template <>
struct glz::meta<AtVarItemsCtx> {
  static constexpr auto value = glz::object("items", &AtVarItemsCtx::items);
};

TEST_CASE("bc_set_section", "[injamm][bc][set]") {
  auto         bc = injamm::engine<BcSetIntData>("{{#values}}[{{this}}]{{/values}}");
  BcSetIntData data{{{3, 1, 2}}};
  auto         r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "[1][2][3]");
}

TEST_CASE("bc_set_empty", "[injamm][bc][set]") {
  auto         bc = injamm::engine<BcSetIntData>("{{#values}}[{{this}}]{{/values}}");
  BcSetIntData data{};
  auto         r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("bc_set_inverted_empty", "[injamm][bc][set]") {
  auto         bc = injamm::engine<BcSetIntData>("{{^values}}empty{{/values}}");
  BcSetIntData data{};
  auto         r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "empty");
}

TEST_CASE("bc_set_inverted_nonempty", "[injamm][bc][set]") {
  auto         bc = injamm::engine<BcSetIntData>("{{^values}}empty{{/values}}");
  BcSetIntData data{{1}};
  auto         r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("bc_set_if", "[injamm][bc][set]") {
  auto         bc = injamm::engine<BcSetIntData>("{{#values}}[{{this}}]{{/values}}");
  BcSetIntData data{{{1, 2}}};
  auto         r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "[1][2]");
}

TEST_CASE("bc_set_if_empty", "[injamm][bc][set]") {
  auto         bc = injamm::engine<BcSetIntData>("{{#values}}[{{this}}]{{/values}}");
  BcSetIntData data{};
  auto         r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "");
}

TEST_CASE("@var basic expansion in engine", "[injamm][atvar]") {
  AtVarUser                                       ctx{"Alice", 30};
  std::map<std::string, std::string, std::less<>> consts{{"f", "name"}};
  injamm::engine<AtVarUser>                       eng{"Hello {{@var(f)}}!", consts};
  auto                                            result = eng.render(ctx);
  REQUIRE(result.has_value());
  CHECK(*result == "Hello Alice!");
}

TEST_CASE("@var in section key engine", "[injamm][atvar]") {
  AtVarItemsCtx                                   ctx{{{"A"}, {"B"}}};
  std::map<std::string, std::string, std::less<>> consts{{"s", "items"}};
  injamm::engine<AtVarItemsCtx>                   eng{"{{#@var(s)}}{{val}}{{/@var(s)}}", consts};
  auto                                            result = eng.render(ctx);
  REQUIRE(result.has_value());
  CHECK(*result == "AB");
}

TEST_CASE("@var with filter in engine", "[injamm][atvar]") {
  AtVarUser                                       ctx{"alice", 30};
  std::map<std::string, std::string, std::less<>> consts{{"f", "name"}};
  injamm::engine<AtVarUser>                       eng{"{{@var(f) | upper}}", consts};
  auto                                            result = eng.render(ctx);
  REQUIRE(result.has_value());
  CHECK(*result == "ALICE");
}

TEST_CASE("@var undefined constant error in engine", "[injamm][atvar]") {
  AtVarUser                                       ctx{"Alice", 30};
  std::map<std::string, std::string, std::less<>> consts{};
  injamm::engine<AtVarUser>                       eng{"{{@var(unknown)}}", consts};
  auto                                            result = eng.render(ctx);
  REQUIRE(!result.has_value());
  CHECK(result.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("@var inside {{{}}} raw tag in engine", "[injamm][atvar]") {
  AtVarUser                                       ctx{"Alice", 30};
  std::map<std::string, std::string, std::less<>> consts{{"f", "name"}};
  injamm::engine<AtVarUser>                       eng{"{{{@var(f)}}}", consts};
  auto                                            result = eng.render(ctx);
  REQUIRE(result.has_value());
  CHECK(*result == "Alice");
}

TEST_CASE("error: unknown_filter on variable", "[error]") {
  auto   bc = injamm::engine<BcUser>("{{name | bogus_filter_xyz}}");
  BcUser data{"test", 25};
  auto   result = bc.render(data);
  REQUIRE(!result.has_value());
  CHECK(result.error().ec == injamm::error_code::unknown_filter);
}

TEST_CASE("error: unknown_filter on if", "[error]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age | bogus_xyz}}yes{{/if}}");
  BcIfData data{"test", 25};
  auto     result = bc.render(data);
  REQUIRE(!result.has_value());
  CHECK(result.error().ec == injamm::error_code::unknown_filter);
}

TEST_CASE("error: unknown_filter on NTTP render (VM とのパリティ)", "[error]") {
  /** 旧実装の回帰: CT パーサは未知フィルタを黙って無視し、VM (bc_compile) の
   *  unknown_filter エラーと挙動が食い違っていた（NTTP はフィルタなしで描画した）。 */
  BcUser data{"test", 25};
  auto result = injamm::render<"{{name | bogus_filter_xyz}}">(data);
  REQUIRE(!result.has_value());
  CHECK(result.error().ec == injamm::error_code::unknown_filter);

  /** if 節のフィルタも同様にエラー化する */
  auto result2 = injamm::render<"{{#if age | bogus_xyz}}yes{{/if}}">(data);
  REQUIRE(!result2.has_value());
  CHECK(result2.error().ec == injamm::error_code::unknown_filter);
}

TEST_CASE("CT/VM パリティ: 同一キー・フィルタ付きネストセクション", "[parity]") {
  /** 旧実装の回帰: CT パーサの閉じタグ探索が {{#key | filter}} 形の同一キー開始タグを
   *  深さカウントに含めなかったため、VM とパース結果が食い違っていた。
   *  NTTP: [b][a][b][a]- / VM: [b][a]-[b][a]- だった。 */
  BcParty data;
  data.guests = {"a", "b"};
  auto ct = injamm::render<"{{#guests}}{{#guests | reverse}}[{{this}}]{{/guests}}-{{/guests}}">(data);
  auto vm = injamm::engine<BcParty>("{{#guests}}{{#guests | reverse}}[{{this}}]{{/guests}}-{{/guests}}").render(data);
  REQUIRE(ct.has_value());
  REQUIRE(vm.has_value());
  CHECK(*ct == *vm);
}

TEST_CASE("error: @var circular reference detected", "[error][atvar]") {
  AtVarUser                                       ctx{"Alice", 30};
  std::map<std::string, std::string, std::less<>> consts{{"a", "@var(b)"}, {"b", "@var(a)"}};
  injamm::engine<AtVarUser>                       eng{"{{@var(a)}}", consts};
  auto                                            result = eng.render(ctx);
  REQUIRE(!result.has_value());
  CHECK(result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("@var value as full tag (no double-wrap)", "[injamm][atvar]") {
  AtVarUser                                       ctx{"Alice", 30};
  std::map<std::string, std::string, std::less<>> consts{{"GREET", "{{name}}"}};
  injamm::engine<AtVarUser>                       eng{"{{ @var(GREET) }}", consts};
  auto                                            result = eng.render(ctx);
  REQUIRE(result.has_value());
  CHECK(*result == "Alice");
}

TEST_CASE("error: unclosed section", "[error]") {
  auto        bc = injamm::engine<BcUsersData>("{{#users}}hello");
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  auto result = bc.render(data);
  REQUIRE(!result.has_value());
  CHECK(result.error().ec == injamm::error_code::unexpected_end);
}

TEST_CASE("error: unclosed inverted section", "[error]") {
  auto bc     = injamm::engine<BcBoolData>("{{^flag}}hello");
  auto result = bc.render(BcBoolData{false});
  REQUIRE(!result.has_value());
  CHECK(result.error().ec == injamm::error_code::unexpected_end);
}

TEST_CASE("error: unclosed if", "[error]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age}}hello");
  BcIfData data{"test", 25};
  auto     result = bc.render(data);
  REQUIRE(!result.has_value());
  CHECK(result.error().ec == injamm::error_code::unexpected_end);
}

TEST_CASE("error: unclosed if with else", "[error]") {
  auto     bc = injamm::engine<BcIfData>("{{#if age}}yes{{else}}no");
  BcIfData data{"test", 25};
  auto     result = bc.render(data);
  REQUIRE(!result.has_value());
  CHECK(result.error().ec == injamm::error_code::unexpected_end);
}

TEST_CASE("error: stray closing tag", "[error]") {
  auto        bc = injamm::engine<BcUsersData>("hello{{/users}}");
  BcUsersData data;
  auto        result = bc.render(data);
  REQUIRE(!result.has_value());
  CHECK(result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("error_code ostream output", "[error]") {
  std::ostringstream oss;
  oss << injamm::error_code::unknown_key;
  CHECK(oss.str() == "Unknown key or field name");
  oss.str("");
  oss << injamm::error_code::division_by_zero;
  CHECK(oss.str() == "Division by zero");
}

TEST_CASE("error_code_to_message function", "[error]") {
  using namespace injamm;
  CHECK(error_code_to_message(error_code::none) == "No error");
  CHECK(error_code_to_message(error_code::unknown_key) == "Unknown key or field name");
  CHECK(error_code_to_message(error_code::division_by_zero) == "Division by zero");
}

TEST_CASE("error_ctx message method", "[error]") {
  using namespace injamm;
  error_ctx ctx1{.ec = error_code::unknown_key};
  CHECK(ctx1.message() == "Unknown key or field name");
  CHECK(ctx1.has_error() == true);

  error_ctx ctx2{.ec = error_code::none};
  CHECK(ctx2.message() == "No error");
  CHECK(ctx2.has_error() == false);

  error_ctx ctx3{.ec = error_code::syntax_error, .custom_error_message = "Custom error"};
  CHECK(ctx3.message() == "Custom error");
  CHECK(ctx3.has_error() == true);
}

// ---- loop.X 旧 @var 構文の互換性破棄確認 ----

TEST_CASE("legacy @index is rejected", "[injamm][loop][legacy]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  auto eng = injamm::engine<BcUsersData>("{{#users}}{{@index}}{{/users}}");
  auto r   = eng.render(data);
  // loop.index に置換されず、空文字として描画されるか、エラーになる。
  // 現状: ループ外フィールド扱いとして空出力（r.has_value() == true, 値 == ""）
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("legacy @first is rejected", "[injamm][loop][legacy]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  auto eng = injamm::engine<BcUsersData>("{{#users}}{{@first}}{{/users}}");
  auto r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("legacy @last is rejected", "[injamm][loop][legacy]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  auto eng = injamm::engine<BcUsersData>("{{#users}}{{@last}}{{/users}}");
  auto r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("legacy @root.X is rejected (engine path)", "[injamm][loop][legacy]") {
  BcRootData data;
  auto       eng = injamm::engine<BcRootData>("{{@root.app_name}}");
  auto       r   = eng.render(data);
  // @root.app_name は root プレフィックスが消えたただの "app_name" として扱われる
  // BcRootData のフィールドではないため空出力
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

// ---- trim_blocks / lstrip_blocks テスト ----

TEST_CASE("trim_blocks removes newline after }}", "[injamm][whitespace]") {
  BcUser data{"Alice", 30};
  auto   eng = injamm::engine<BcUser>("a{{name}}\nb", true);
  auto   r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "aAliceb");
}

TEST_CASE("trim_blocks does nothing when no newline follows", "[injamm][whitespace]") {
  BcUser data{"Alice", 30};
  auto   eng = injamm::engine<BcUser>("{{name}}{{age}}", true);
  auto   r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice30");
}

TEST_CASE("trim_blocks with section open/close", "[injamm][whitespace]") {
  BcBoolData data{true};
  auto       eng = injamm::engine<BcBoolData>("x{{#flag}}\ny\n{{/flag}}z", true);
  auto       r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "xy\nz");
  // {{#flag}} の直後の \n は除去され、本体は "y\n" のまま。{{/flag}} 直後は \n がなく、z が直後の文字。
}

TEST_CASE("trim_blocks with if/else", "[injamm][whitespace]") {
  SECTION("truthy age renders then body") {
    BcIfData data{"test", 25};
    auto     eng = injamm::engine<BcIfData>("{{#if age}}\ny\n{{else}}\nn\n{{/if}}", true);
    auto     r   = eng.render(data);
    REQUIRE(r.has_value());
    CHECK(*r == "y\n");
  }
  SECTION("falsy age renders else body") {
    BcIfData data{"test", 0};
    auto     eng = injamm::engine<BcIfData>("{{#if age}}\ny\n{{else}}\nn\n{{/if}}", true);
    auto     r   = eng.render(data);
    REQUIRE(r.has_value());
    CHECK(*r == "n\n");
  }
}

TEST_CASE("lstrip_blocks strips whitespace before section open", "[injamm][whitespace]") {
  BcBoolData data{true};
  auto       eng = injamm::engine<BcBoolData>("a\n  {{#flag}}y{{/flag}}", false, true);
  auto       r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "a\ny");
}

TEST_CASE("lstrip_blocks strips whitespace before section close", "[injamm][whitespace]") {
  BcBoolData data{true};
  auto       eng = injamm::engine<BcBoolData>("{{#flag}}y\n  {{/flag}}", false, true);
  auto       r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "y\n");
}

TEST_CASE("lstrip_blocks does not strip whitespace before expression tags", "[injamm][whitespace]") {
  BcUser data{"Alice", 30};
  auto   eng = injamm::engine<BcUser>("  {{name}}  {{age}}", false, true);
  auto   r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "  Alice  30");
}

TEST_CASE("lstrip_blocks with if/else", "[injamm][whitespace]") {
  SECTION("truthy age renders then body") {
    BcIfData data{"test", 25};
    auto     eng = injamm::engine<BcIfData>("a\n  {{#if age}}\nyes\n  {{else}}\nno\n  {{/if}}", false, true);
    auto     r   = eng.render(data);
    REQUIRE(r.has_value());
    CHECK(*r == "a\n\nyes\n");
  }
  SECTION("falsy age renders else body") {
    BcIfData data{"test", 0};
    auto     eng = injamm::engine<BcIfData>("a\n  {{#if age}}\nyes\n  {{else}}\nno\n  {{/if}}", false, true);
    auto     r   = eng.render(data);
    REQUIRE(r.has_value());
    CHECK(*r == "a\n\nno\n");
  }
}

TEST_CASE("trim_blocks + lstrip_blocks combined", "[injamm][whitespace]") {
  BcBoolData data{true};
  auto       eng = injamm::engine<BcBoolData>("{{#flag}}\n  y\n{{/flag}}", true, true);
  auto       r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "  y\n");
}

TEST_CASE("trim_blocks with nested sections", "[injamm][whitespace]") {
  BcOuter data{{{"a"}, {"b"}}};
  auto    eng = injamm::engine<BcOuter>("{{#items}}\n{{inner}}\n{{/items}}", true);
  auto    r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "ab");
}

TEST_CASE("comment_basic", "[injamm][comment]") {
  BcUser data{"Alice", 30};
  auto   bc     = injamm::engine<BcUser>("Hello {# this is a comment #}{{name}}!");
  auto   result = bc.render(data);
  REQUIRE(result.has_value());
  CHECK(*result == "Hello Alice!");
}

TEST_CASE("bang_comment_basic", "[injamm][comment]") {
  BcUser data{"Alice", 30};
  auto   bc     = injamm::engine<BcUser>("Hello {{! this is a comment }}{{name}}!");
  auto   result = bc.render(data);
  REQUIRE(result.has_value());
  CHECK(*result == "Hello Alice!");
}

TEST_CASE("bang_comment_with_hash_inside", "[injamm][comment]") {
  BcUser data{"Alice", 30};
  auto   bc     = injamm::engine<BcUser>("Hello {{! has {# and #} inside }}{{name}}!");
  auto   result = bc.render(data);
  REQUIRE(result.has_value());
  CHECK(*result == "Hello Alice!");
}

TEST_CASE("bang_comment_in_section", "[injamm][comment]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  auto bc = injamm::engine<BcUsersData>("{{#users}}{{! skip }}{{name}} {{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "a b ");
}

TEST_CASE("exists_section_present", "[injamm][exists]") {
  BcUsersData data;
  data.users.push_back(BcUser{"Alice", 30});
  auto bc = injamm::engine<BcUsersData>("{{#exists users}}yes{{/exists}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("exists_section_missing", "[injamm][exists]") {
  BcUsersData data;
  auto        bc = injamm::engine<BcUsersData>("{{#exists users}}yes{{/exists}}");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("exists_inverted_present", "[injamm][exists]") {
  BcUsersData data;
  data.users.push_back(BcUser{"Alice", 30});
  auto bc = injamm::engine<BcUsersData>("{{^exists users}}no{{/exists}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("exists_inverted_missing", "[injamm][exists]") {
  BcUsersData data;
  auto        bc = injamm::engine<BcUsersData>("{{^exists users}}no{{/exists}}");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "no");
}

TEST_CASE("if_eq_true", "[injamm][compare]") {
  BcUser data{"Alice", 30};
  auto   bc = injamm::engine<BcUser>("{{#if age == 30}}match{{/if}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "match");
}

/** @brief 変数右辺の比較テスト用データ型 */
struct BcVarRhsData {
  int count{};
  int total{};
  std::string a;
  std::string b;
};

template <>
struct glz::meta<BcVarRhsData> {
  static constexpr auto value = glz::object("count", &BcVarRhsData::count, "total", &BcVarRhsData::total, "a", &BcVarRhsData::a, "b", &BcVarRhsData::b);
};

TEST_CASE("if_eq_variable_rhs", "[injamm][compare]") {
  /** 旧実装の回帰: 変数右辺 ({{#if count == total}}) を常に 0 と比較していたため
   *  値が等しくても false になっていた。compare_rhs_field_index / compare_rhs_text を
   *  実行時に解決するよう修正した。 */
  BcVarRhsData eq{3, 3, "x", "x"};
  auto r1 = injamm::engine<BcVarRhsData>("{{#if count == total}}EQ{{else}}NE{{/if}}").render(eq);
  REQUIRE(r1.has_value());
  CHECK(*r1 == "EQ");

  BcVarRhsData ne{5, 1, "x", "x"};
  auto r2 = injamm::engine<BcVarRhsData>("{{#if count == total}}EQ{{else}}NE{{/if}}").render(ne);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "NE");

  /** 文字列どうしの変数右辺比較 */
  auto r3 = injamm::engine<BcVarRhsData>("{{#if a == b}}EQ{{else}}NE{{/if}}").render(eq);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "EQ");

  BcVarRhsData str_ne{1, 1, "x", "y"};
  auto r4 = injamm::engine<BcVarRhsData>("{{#if a == b}}EQ{{else}}NE{{/if}}").render(str_ne);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "NE");

  /** 不等号（数値の大小）も変数右辺で機能する */
  auto r5 = injamm::engine<BcVarRhsData>("{{#if count >= total}}GE{{else}}LT{{/if}}").render(ne);
  REQUIRE(r5.has_value());
  CHECK(*r5 == "GE");
}

/** @brief 文字列フィールドの数値比較テスト用データ型（値が数字の文字列） */
struct BcNumericStrData {
  std::string age; /**< 数値を含む文字列 */
};

template <>
struct glz::meta<BcNumericStrData> {
  static constexpr auto value = glz::object("age", &BcNumericStrData::age);
};

TEST_CASE("if_numeric_compare_on_string_field", "[injamm][compare]") {
  /** 文字列値が整数として解釈できる場合は数値比較する（runtime フィールドと同一挙動） */
  BcNumericStrData data{"20"};
  auto bc = injamm::engine<BcNumericStrData>("{{#if age > 18}}GT{{else}}LE{{/if}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "GT");

  auto bc2 = injamm::engine<BcNumericStrData>("{{#if age < 18}}LT{{else}}GE{{/if}}");
  auto r2  = bc2.render(data);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "GE");

  auto bc3 = injamm::engine<BcNumericStrData>("{{#if age == 20}}EQ{{/if}}");
  auto r3  = bc3.render(data);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "EQ");

  /** 数字でない文字列は数値比較で常に偽（文字列リテラル比較とは異なる） */
  BcNumericStrData non_num{"abc"};
  auto bc4 = injamm::engine<BcNumericStrData>("{{#if age > 1}}GT{{else}}NO{{/if}}");
  auto r4  = bc4.render(non_num);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "NO");
}

TEST_CASE("if_eq_false", "[injamm][compare]") {
  BcUser data{"Alice", 30};
  auto   bc = injamm::engine<BcUser>("{{#if age == 31}}match{{/if}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("if_ne_true", "[injamm][compare]") {
  BcUser data{"Alice", 30};
  auto   bc = injamm::engine<BcUser>("{{#if age != 31}}diff{{/if}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "diff");
}

TEST_CASE("if_ne_false", "[injamm][compare]") {
  BcUser data{"Alice", 30};
  auto   bc = injamm::engine<BcUser>("{{#if age != 30}}diff{{/if}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("if_eq_with_else", "[injamm][compare]") {
  BcUser data{"Alice", 30};
  auto   bc = injamm::engine<BcUser>("{{#if age == 30}}A{{else}}B{{/if}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "A");
}

TEST_CASE("if_eq_float_no_truncation", "[injamm][compare]") {
  /** double 5.9 は long long へ切り捨てると 5 になり誤一致していた（回帰テスト） */
  BcFloatData data{5.9};
  auto        bc = injamm::engine<BcFloatData>("{{#if value == 5}}match{{else}}no{{/if}}");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "no");
}

TEST_CASE("if_eq_float_exact", "[injamm][compare]") {
  BcFloatData data{5.0};
  auto        bc = injamm::engine<BcFloatData>("{{#if value == 5}}match{{else}}no{{/if}}");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "match");
}

TEST_CASE("if_gt_float", "[injamm][compare]") {
  BcFloatData data{5.9};
  auto        bc = injamm::engine<BcFloatData>("{{#if value > 5}}big{{else}}small{{/if}}");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "big");
}

TEST_CASE("tilde_whitespace_trim_var", "[injamm][tilde]") {
  BcUser data{"Alice", 30};
  auto   bc = injamm::engine<BcUser>("Hello {{~ name ~}}!");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Hello Alice!");
}

TEST_CASE("tilde_whitespace_trim_section", "[injamm][tilde]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  auto bc = injamm::engine<BcUsersData>("{{~#users~}}{{name}} {{~/users~}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "a b ");
}

TEST_CASE("filter_replace_newlines", "[injamm][filter]") {
  BcUser data{"line1\nline2\nline3", 30};
  auto   bc = injamm::engine<BcUser>("{{name|replace}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "line1 line2 line3");
}

TEST_CASE("filter_replace_args", "[injamm][filter]") {
  BcUser data{"hello world foo bar", 30};
  auto   bc = injamm::engine<BcUser>("{{name | replace(hello, hi)}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "hi world foo bar");
}

TEST_CASE("filter_replace_args_twice", "[injamm][filter]") {
  BcUser data{"xoxo", 30};
  auto   bc = injamm::engine<BcUser>("{{name | replace(x, y)}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yoyo");
}

TEST_CASE("filter_replace_args_quoted", "[injamm][filter]") {
  BcUser data{"banana", 30};
  auto   bc = injamm::engine<BcUser>(R"({{name | replace("a", "b")}})");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "bbnbnb");
}

TEST_CASE("comment_multiline", "[injamm][comment]") {
  BcUser data{"Alice", 30};
  auto   bc     = injamm::engine<BcUser>("Hello {# multi\nline\ncomment #}{{name}}!");
  auto   result = bc.render(data);
  REQUIRE(result.has_value());
  CHECK(*result == "Hello Alice!");
}

TEST_CASE("comment_between_literals", "[injamm][comment]") {
  BcUser data{"Alice", 30};
  auto   bc     = injamm::engine<BcUser>("Hello {# comment #}{{name}}!");
  auto   result = bc.render(data);
  REQUIRE(result.has_value());
  CHECK(*result == "Hello Alice!");
}

TEST_CASE("comment_in_section", "[injamm][comment]") {
  BcUsersData data{{{"Alice", 30}, {"Bob", 25}}};
  auto        bc     = injamm::engine<BcUsersData>("{{#users}}{# comment #}{{name}}{{/users}}");
  auto        result = bc.render(data);
  REQUIRE(result.has_value());
  CHECK(*result == "AliceBob");
}

TEST_CASE("comment_in_if_body", "[injamm][comment]") {
  BcIfData data{"test", 25};
  auto     bc     = injamm::engine<BcIfData>("{{#if age}}{# age is nonzero #}yes{{/if}}");
  auto     result = bc.render(data);
  REQUIRE(result.has_value());
  CHECK(*result == "yes");
}

TEST_CASE("comment_ignore_inner_tags", "[injamm][comment]") {
  BcUser data{"Alice", 30};
  auto   bc     = injamm::engine<BcUser>("{{name}}{# {{age}} should be ignored #}!");
  auto   result = bc.render(data);
  REQUIRE(result.has_value());
  CHECK(*result == "Alice!");
}

TEST_CASE("comment_multiple", "[injamm][comment]") {
  BcUser data{"Alice", 30};
  auto   bc     = injamm::engine<BcUser>("{#c1#}before{{name}}{#c2#}after");
  auto   result = bc.render(data);
  REQUIRE(result.has_value());
  CHECK(*result == "beforeAliceafter");
}

// ---- 配列インデックステスト ----

TEST_CASE("bc_array_index_first", "[injamm][array_index]") {
  BcParty data{{"Jeff", "Tom", "Patrick"}, {}, "Party"};
  auto    bc = injamm::engine<BcParty>("{{guests.0}}");
  auto    r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Jeff");
}

TEST_CASE("bc_array_index_mid", "[injamm][array_index]") {
  BcParty data{{"Jeff", "Tom", "Patrick"}, {}, "Party"};
  auto    bc = injamm::engine<BcParty>("{{guests.1}}");
  auto    r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Tom");
}

TEST_CASE("bc_array_index_last", "[injamm][array_index]") {
  BcParty data{{"Jeff", "Tom", "Patrick"}, {}, "Party"};
  auto    bc = injamm::engine<BcParty>("{{guests.2}}");
  auto    r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Patrick");
}

TEST_CASE("bc_array_index_out_of_bounds", "[injamm][array_index]") {
  BcParty data{{"Jeff", "Tom", "Patrick"}, {}, "Party"};
  auto    bc = injamm::engine<BcParty>("{{guests.99}}");
  auto    r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("bc_array_index_nested_field", "[injamm][array_index]") {
  BcParty data{{}, {{"Alice"}, {"Bob"}, {"Charlie"}}, ""};
  auto    bc = injamm::engine<BcParty>("{{members.1.name}}");
  auto    r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Bob");
}

TEST_CASE("bc_array_index_raw", "[injamm][array_index]") {
  BcParty data{{"<Jeff>", "<Tom>"}, {}, ""};
  auto    bc = injamm::engine<BcParty>("{{{guests.0}}}");
  auto    r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "<Jeff>");
}

TEST_CASE("bc_array_index_with_literal", "[injamm][array_index]") {
  BcParty data{{"Jeff", "Tom", "Patrick"}, {}, "Party"};
  auto    bc = injamm::engine<BcParty>("Hello {{guests.1}}!");
  auto    r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Hello Tom!");
}

TEST_CASE("bc_array_index_nested_deep", "[injamm][array_index]") {
  BcParty data{{}, {{"Alice"}, {"Bob"}}, ""};
  auto    bc = injamm::engine<BcParty>("{{members.0.name}}-{{members.1.name}}");
  auto    r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice-Bob");
}

TEST_CASE("bc_array_index_in_if", "[injamm][array_index]") {
  BcParty data{{"Jeff", "Tom", "Patrick"}, {}, "Party"};
  auto    bc = injamm::engine<BcParty>("{{#if guests.1}}has_second{{/if}}");
  auto    r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "has_second");
}

TEST_CASE("bc_array_index_in_if_empty", "[injamm][array_index]") {
  BcParty data{{}, {}, ""};
  auto    bc = injamm::engine<BcParty>("{{#if guests.0}}has_first{{/if}}");
  auto    r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("bc_array_index_empty_vec", "[injamm][array_index]") {
  BcParty data{{}, {}, ""};
  auto    bc = injamm::engine<BcParty>("{{guests.0}}");
  auto    r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("bc_string_size", "[injamm][string_size]") {
  BcParty data{{"Alice", "Bob"}, {}, "Members"};
  auto    bc = injamm::engine<BcParty>("Title length: {{title.size}}");
  auto    r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Title length: 7");
}

TEST_CASE("bc_string_size_raw", "[injamm][string_size]") {
  BcParty data{{"Alice", "Bob"}, {}, "Hello"};
  auto    bc = injamm::engine<BcParty>("{{{title.size}}}");
  auto    r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "5");
}

TEST_CASE("bc_string_size_mixed", "[injamm][string_size]") {
  BcParty data{{"Alice", "Bob"}, {{BcGuest{"Charlie"}}}, "Members"};
  auto    bc = injamm::engine<BcParty>("{{title.size}} vs {{guests.size}}");
  auto    r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "7 vs 2");
}

struct BcNestedGroup {
  std::vector<int> items;
};

template <>
struct glz::meta<BcNestedGroup> {
  using T                     = BcNestedGroup;
  static constexpr auto value = glz::object("items", &T::items);
};

struct BcNestedLoopData {
  std::vector<BcNestedGroup> groups;
};

template <>
struct glz::meta<BcNestedLoopData> {
  using T                     = BcNestedLoopData;
  static constexpr auto value = glz::object("groups", &T::groups);
};

TEST_CASE("loop_parent_index_in_nested_loop", "[injamm][loop]") {
  BcNestedLoopData data{.groups = {{.items = {1, 2}}, {.items = {3}}}};
  auto             bc = injamm::engine<BcNestedLoopData>("{{#groups}}{{#items}}({{loop.parent.index}}/{{loop.index}}={{this}}){{/items}}{{/groups}}");
  auto             r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "(0/0=1)(0/1=2)(1/0=3)");
}

/** @brief 未知 loop.* メンバー（loop.foo）の実在フィールド解決テスト用データ */
struct CmpLoopInfo {
  std::string foo = "REAL";
};

template <>
struct glz::meta<CmpLoopInfo> {
  using T                     = CmpLoopInfo;
  static constexpr auto value = glz::object("foo", &T::foo);
};

struct CmpLoopItem {
  std::string name;
  CmpLoopInfo loop{"REAL"};
};

template <>
struct glz::meta<CmpLoopItem> {
  using T                     = CmpLoopItem;
  static constexpr auto value = glz::object("name", &T::name, "loop", &T::loop);
};

struct CmpLoopData {
  std::vector<CmpLoopItem> items{{"a"}, {"b"}};
};

template <>
struct glz::meta<CmpLoopData> {
  using T                     = CmpLoopData;
  static constexpr auto value = glz::object("items", &T::items);
};

TEST_CASE("compare_loop_parent_index_with_literal", "[injamm][loop][compare]") {
  /** loop.parent.index == 0 は親ループの index メタ値と比較される */
  BcNestedLoopData data{.groups = {{.items = {1, 2}}, {.items = {3}}}};
  auto bc = injamm::engine<BcNestedLoopData>("{{#groups}}{{#items}}{{#if loop.parent.index == 0}}P{{else}}N{{/if}}{{/items}}{{/groups}}");
  auto r = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "PPN");
}

TEST_CASE("compare_loop_index_self_is_always_true", "[injamm][loop][compare]") {
  /** loop.index == loop.index は恒真（両辺とも現在ループの index） */
  auto bc = injamm::engine<CmpLoopData>("{{#items}}{{#if loop.index == loop.index}}Y{{else}}N{{/if}}{{/items}}");
  CmpLoopData d;
  auto r = bc.render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "YY");
}

/** @brief 変数 RHS（要素 score と root target）の比較テスト用データ */
struct CmpScoreItem {
  int score = 0;
};

template <>
struct glz::meta<CmpScoreItem> {
  using T                     = CmpScoreItem;
  static constexpr auto value = glz::object("score", &T::score);
};

struct CmpScoreData {
  std::vector<CmpScoreItem> items{{10}, {20}, {30}};
  int                       target = 20;
};

template <>
struct glz::meta<CmpScoreData> {
  using T                     = CmpScoreData;
  static constexpr auto value = glz::object("items", &T::items, "target", &T::target);
};

TEST_CASE("compare_non_root_variable_rhs", "[injamm][compare]") {
  /** 変数 RHS は value → root の順で実行時解決される（要素 score と root target の比較） */
  auto bc = injamm::engine<CmpScoreData>("{{#items}}{{#if score == target}}Y{{else}}N{{/if}}{{/items}}");
  CmpScoreData d;
  auto r = bc.render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "NYN");
}

TEST_CASE("loop_parent_is_last_in_nested_if", "[injamm][loop]") {
  BcNestedLoopData data{.groups = {{.items = {1}}, {.items = {2}}}};
  auto             bc = injamm::engine<BcNestedLoopData>("{{#groups}}{{#items}}{{#if loop.parent.is_last}}L{{else}}N{{/if}}{{/items}}{{/groups}}");
  auto             r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NL");
}

TEST_CASE("loop_parent_is_even_var", "[injamm][loop]") {
  BcNestedLoopData data{.groups = {{.items = {1, 2}}, {.items = {3}}}};
  auto             bc = injamm::engine<BcNestedLoopData>("{{#groups}}{{#items}}({{loop.parent.is_even}}/{{loop.is_odd}}){{/items}}{{/groups}}");
  auto             r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "(true/false)(true/true)(false/false)");
}

// ---- enum テスト ----

/** @brief enum テスト用のステータス列挙型 */
enum class BcStatus : int {
  Unknown  = 0,
  Active   = 1,
  Pending  = 2,
  Inactive = 3,
};

/** @brief enum 値の出力と HTML エスケープをテストするための enum */
enum class BcSpecialEnum : int {
  Normal = 0,
  Alert  = 1,
};

/** @brief enum フィールドを持つテスト用データ型 */
struct BcEnumData {
  BcStatus                status{BcStatus::Active};
  std::optional<BcStatus> opt_status{};
};

template <>
struct glz::meta<BcEnumData> {
  static constexpr auto value = glz::object("status", &BcEnumData::status, "opt_status", &BcEnumData::opt_status);
};

/** @brief ネストされた enum フィールドを持つテスト用データ型 */
struct BcEnumNested {
  struct Inner {
    BcStatus status{BcStatus::Pending};
  } user{};
};

template <>
struct glz::meta<BcEnumNested::Inner> {
  static constexpr auto value = glz::object("status", &BcEnumNested::Inner::status);
};

template <>
struct glz::meta<BcEnumNested> {
  static constexpr auto value = glz::object("user", &BcEnumNested::user);
};

/** @brief BcSpecialEnum フィールドを持つテスト用データ型 */
struct BcSpecialEnumData {
  BcSpecialEnum special_enum{BcSpecialEnum::Alert};
  std::string   html_chars{"<>&"};
};

template <>
struct glz::meta<BcSpecialEnumData> {
  static constexpr auto value = glz::object("special_enum", &BcSpecialEnumData::special_enum, "html_chars", &BcSpecialEnumData::html_chars);
};

#ifndef INJAMM_NO_ENUM_REGISTRY
TEST_CASE("enum_basic_output", "[injamm][enum]") {
  /** {{status}} → "Active" (HTMLエスケープあり) */
  BcEnumData data{.status = BcStatus::Active};
  auto       bc = injamm::engine<BcEnumData>("{{status}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Active");
}

TEST_CASE("enum_raw_output", "[injamm][enum]") {
  /** {{{status}}} → "Active" (生出力、名前に特殊文字なし) */
  BcEnumData data{.status = BcStatus::Active};
  auto       bc = injamm::engine<BcEnumData>("{{{status}}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Active");
}

TEST_CASE("enum_pending_output", "[injamm][enum]") {
  /** {{status}} → "Pending" を返す */
  BcEnumData data{.status = BcStatus::Pending};
  auto       bc = injamm::engine<BcEnumData>("Status: {{status}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Status: Pending");
}
#endif

TEST_CASE("enum_unknown_value_fallback", "[injamm][enum]") {
  /** 未知の enum 値 → underlying 整数を10進で出力 */
  BcEnumData data{.status = static_cast<BcStatus>(42)};
  auto       bc = injamm::engine<BcEnumData>("{{status}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "42");
}

TEST_CASE("enum_truthiness_truthy", "[injamm][enum]") {
  /** {{#if status}} → 非0 なら真 (Active=1) */
  BcEnumData data{.status = BcStatus::Active};
  auto       bc = injamm::engine<BcEnumData>("{{#if status}}YES{{else}}NO{{/if}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "YES");
}

TEST_CASE("enum_truthiness_falsy", "[injamm][enum]") {
  /** {{#if status}} → 0 (Unknown) は偽 */
  BcEnumData data{.status = BcStatus::Unknown};
  auto       bc = injamm::engine<BcEnumData>("{{#if status}}YES{{else}}NO{{/if}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

TEST_CASE("enum_inverted_section_truthy", "[injamm][enum]") {
  /** {{^status}} → 非0 なら逆セクションは描画されない */
  BcEnumData data{.status = BcStatus::Active};
  auto       bc = injamm::engine<BcEnumData>("{{^status}}EMPTY{{/status}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("enum_inverted_section_falsy", "[injamm][enum]") {
  /** {{^status}} → 0 (Unknown) なら逆セクションが描画される */
  BcEnumData data{.status = BcStatus::Unknown};
  auto       bc = injamm::engine<BcEnumData>("{{^status}}EMPTY{{/status}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "EMPTY");
}

#ifndef INJAMM_NO_ENUM_REGISTRY
TEST_CASE("enum_compare_eq_string_literal_true", "[injamm][enum]") {
  /** {{#if status == "Pending"}} → Pending のとき真 */
  BcEnumData data{.status = BcStatus::Pending};
  auto       bc = injamm::engine<BcEnumData>("{{#if status == \"Pending\"}}YES{{else}}NO{{/if}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "YES");
}

TEST_CASE("enum_compare_eq_string_literal_false", "[injamm][enum]") {
  /** {{#if status == "Active"}} → Pending のとき偽 */
  BcEnumData data{.status = BcStatus::Pending};
  auto       bc = injamm::engine<BcEnumData>("{{#if status == \"Active\"}}YES{{else}}NO{{/if}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

TEST_CASE("enum_compare_ne_string_literal_true", "[injamm][enum]") {
  /** {{#if status != "Active"}} → Pending のとき真 */
  BcEnumData data{.status = BcStatus::Pending};
  auto       bc = injamm::engine<BcEnumData>("{{#if status != \"Active\"}}YES{{else}}NO{{/if}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "YES");
}

TEST_CASE("enum_compare_ne_string_literal_false", "[injamm][enum]") {
  /** {{#if status != "Pending"}} → Pending のとき偽 */
  BcEnumData data{.status = BcStatus::Pending};
  auto       bc = injamm::engine<BcEnumData>("{{#if status != \"Pending\"}}YES{{else}}NO{{/if}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

TEST_CASE("enum_optional_empty", "[injamm][enum]") {
  /** std::optional<BcStatus> が空の場合は何も出力しない */
  BcEnumData data{.opt_status = std::nullopt};
  auto       bc = injamm::engine<BcEnumData>("{{opt_status}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("enum_optional_value", "[injamm][enum]") {
  /** std::optional<BcStatus> に値がある場合は列挙子名を出力する */
  BcEnumData data{.opt_status = BcStatus::Inactive};
  auto       bc = injamm::engine<BcEnumData>("{{opt_status}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Inactive");
}

TEST_CASE("enum_nested_path", "[injamm][enum]") {
  /** {{user.status}} → ネストパス経由で enum を出力 */
  BcEnumNested data{.user = {.status = BcStatus::Pending}};
  auto         bc = injamm::engine<BcEnumNested>("{{user.status}}");
  auto         r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Pending");
}

TEST_CASE("enum_special_escaped", "[injamm][enum]") {
  /** {{special_enum}} → HTMLエスケープあり (Alert に特殊文字はないが両方のコードパスを検証) */
  BcSpecialEnumData data{.special_enum = BcSpecialEnum::Alert};
  auto              bc = injamm::engine<BcSpecialEnumData>("{{special_enum}}");
  auto              r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Alert");
}

TEST_CASE("enum_special_raw", "[injamm][enum]") {
  /** {{{special_enum}}} → 生出力 */
  BcSpecialEnumData data{.special_enum = BcSpecialEnum::Alert};
  auto              bc = injamm::engine<BcSpecialEnumData>("{{{special_enum}}}");
  auto              r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Alert");
}

TEST_CASE("enum_special_html_chars_escaped", "[injamm][enum]") {
  /** {{html_chars}} → HTMLエスケープされる */
  BcSpecialEnumData data{.special_enum = BcSpecialEnum::Alert, .html_chars = "<>&"};
  auto              bc = injamm::engine<BcSpecialEnumData>("{{html_chars}}");
  auto              r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "&lt;&gt;&amp;");
}

TEST_CASE("enum_special_html_chars_raw", "[injamm][enum]") {
  /** {{{html_chars}}} → 生出力 */
  BcSpecialEnumData data{.special_enum = BcSpecialEnum::Alert, .html_chars = "<>&"};
  auto              bc = injamm::engine<BcSpecialEnumData>("{{{html_chars}}}");
  auto              r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "<>&");
}

TEST_CASE("enum_special_escaped_vs_raw_differ", "[injamm][enum]") {
  /** {{x}} と {{{x}}} で出力が異なることを検証 */
  BcSpecialEnumData data{.special_enum = BcSpecialEnum::Alert, .html_chars = "<>&"};
  auto              bc_esc = injamm::engine<BcSpecialEnumData>("{{html_chars}}");
  auto              r_esc  = bc_esc.render(data);
  REQUIRE(r_esc.has_value());
  auto bc_raw = injamm::engine<BcSpecialEnumData>("{{{html_chars}}}");
  auto r_raw  = bc_raw.render(data);
  REQUIRE(r_raw.has_value());
  CHECK(*r_esc != *r_raw);
  CHECK(*r_esc == "&lt;&gt;&amp;");
  CHECK(*r_raw == "<>&");
}
#endif

TEST_CASE("enum_compare_unknown_string_no_match", "[injamm][enum]") {
  /** 存在しない列挙子名での比較は常に偽 */
  BcEnumData data{.status = BcStatus::Active};
  auto       bc = injamm::engine<BcEnumData>("{{#if status == \"Nonexistent\"}}YES{{else}}NO{{/if}}");
  auto       r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "NO");
}

TEST_CASE("bc_const_if_0_no_else", "[injamm][const_if]") {
  /** if 0 は常に偽なので then 節が出力されない */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if 0}}yes{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "");
}

TEST_CASE("bc_const_if_1_no_else", "[injamm][const_if]") {
  /** if 1 は常に真なので then 節が出力される */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if 1}}yes{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("bc_const_if_0_with_else", "[injamm][const_if]") {
  /** if 0 は常に偽なので else 節が出力される */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if 0}}yes{{else}}no{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "no");
}

TEST_CASE("bc_const_if_1_with_else", "[injamm][const_if]") {
  /** if 1 は常に真なので then 節が出力され else 節はスキップ */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if 1}}yes{{else}}no{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("bc_const_if_neg0", "[injamm][const_if]") {
  /** !0 は常に真 */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if !0}}yes{{else}}no{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("bc_const_if_neg1", "[injamm][const_if]") {
  /** !1 は常に偽 */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if !1}}yes{{else}}no{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "no");
}

TEST_CASE("bc_const_if_nested", "[injamm][const_if]") {
  /** if 0 の中身がスキップされても外側の else 節が正しく動作する */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if 0}}never{{else}}outer{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "outer");
}

TEST_CASE("bc_const_if_42", "[injamm][const_if]") {
  /** 非ゼロリテラルは常に真 */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("{{#if 42}}yes{{else}}no{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("bc_const_if_negative", "[injamm][const_if]") {
  /** 負のリテラルは常に真 */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("{{#if -1}}yes{{else}}no{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("bc_const_if_surrounded_by_literal", "[injamm][const_if]") {
  /** 定数 if の前後にリテラルテキストがある場合 */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("pre{{#if 0}}mid{{/if}}post");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "prepost");
}

TEST_CASE("bc_const_if_else_with_literal", "[injamm][const_if]") {
  /** 定数 if の else 節にリテラルと変数の混在 */
  BcIfData data{"alice", 42};
  auto     bc = injamm::engine<BcIfData>("{{#if 0}}{{name}}{{else}}found{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "found");
}

TEST_CASE("bc_const_if_via_atvar_0", "[injamm][const_if][atvar]") {
  /** @var 展開で if 0 に解決され、then 節がスキップされる */
  BcIfData                                        data{"alice", 42};
  std::map<std::string, std::string, std::less<>> consts{{"flag", "0"}};
  auto                                            bc = injamm::engine<BcIfData>("{{#if @var(flag)}}yes{{else}}no{{/if}}", consts);
  auto                                            r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "no");
}

TEST_CASE("bc_const_if_via_atvar_1", "[injamm][const_if][atvar]") {
  /** @var 展開で if 1 に解決され、else 節がスキップされる */
  BcIfData                                        data{"alice", 42};
  std::map<std::string, std::string, std::less<>> consts{{"flag", "1"}};
  auto                                            bc = injamm::engine<BcIfData>("{{#if @var(flag)}}yes{{else}}no{{/if}}", consts);
  auto                                            r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "yes");
}

TEST_CASE("bc_const_if_0_inverted_in_skipped_body", "[injamm][const_if]") {
  /** 回帰: if 0 本体スキップ中に反転セクション {{^age}} があっても正しくスキップされる */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("{{#if 0}}{{^age}}inv{{/age}}never{{/if}}ok");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "ok");
}

TEST_CASE("bc_const_if_1_else_inverted_in_skipped_body", "[injamm][const_if]") {
  /** 回帰: if 1 の else 本体スキップ中に反転セクションがあっても正しくスキップされる */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("{{#if 1}}A{{else}}{{^age}}inv{{/age}}B{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "A");
}

TEST_CASE("bc_const_if_0_else_inverted_renders", "[injamm][const_if]") {
  /** if 0 の else 本体に反転セクションがある場合は通常どおり描画される */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("{{#if 0}}never{{else}}{{^age}}inv{{/age}}{{/if}}");
  auto     r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "inv");
}

TEST_CASE("bc_mismatched_close_section_error", "[injamm][syntax]") {
  /** {{#a}}...{{/b}} のような閉じタグ取り違えは構文エラー */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("{{#name}}x{{/age}}");
  auto     r  = bc.render(data);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bc_mismatched_close_if_error", "[injamm][syntax]") {
  /** {{#if ...}} を別名で閉じるのは構文エラー */
  BcIfData data{"alice", 1};
  auto     bc = injamm::engine<BcIfData>("{{#if age}}x{{/name}}");
  auto     r  = bc.render(data);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bc_mismatched_close_inverted_error", "[injamm][syntax]") {
  /** {{^a}} を別名で閉じるのは構文エラー */
  BcIfData data{"alice", 0};
  auto     bc = injamm::engine<BcIfData>("{{^age}}x{{/name}}");
  auto     r  = bc.render(data);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bc_section_with_filter_close_matches_base", "[injamm][syntax]") {
  /** {{#users | take(1)}}...{{/users}} はベース名で閉じられれば従来どおり有効 */
  BcUsersData data;
  data.users.push_back(BcUser{"Alice", 30});
  data.users.push_back(BcUser{"Bob", 25});
  auto bc = injamm::engine<BcUsersData>("{{#users | take(1)}}{{name}}{{/users}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice");
}

// ---- partials テスト用データ型 ----

struct BcPartialUser {
  std::string name;
  int         age = 0;
};

struct BcPartialUsers {
  std::vector<BcPartialUser> users;
};

struct BcPartialProfile {
  std::string name;
};

struct BcPartialScopeItem {
  BcPartialProfile profile;
};

struct BcPartialScopeData {
  std::string                  root_only;
  bool                         active;
  int                          age;
  BcPartialProfile             profile;
  std::vector<BcPartialScopeItem> items;
};

template <>
struct glz::meta<BcPartialUser> {
  using T                     = BcPartialUser;
  static constexpr auto value = object(&T::name, &T::age);
};

template <>
struct glz::meta<BcPartialUsers> {
  using T                     = BcPartialUsers;
  static constexpr auto value = object(&T::users);
};

TEST_CASE("partial_self_cycle_compile_error", "[injamm][partial][syntax]") {
  /** 自己参照 partial はコンパイル時に構文エラー（実行時エラーにしない） */
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef a}}{{#partial a}}{{/partialdef}}{{> a}}"};
  auto          r   = eng.render(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("partial_mutual_cycle_compile_error", "[injamm][partial][syntax]") {
  /** a→b→a の相互参照 partial もコンパイル時に構文エラー */
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef a}}{{#partial b}}{{/partialdef}}"
                                                    "{{#partialdef b}}{{#partial a}}{{/partialdef}}{{> a}}"};
  auto          r   = eng.render(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("partial_mustache_cycle_compile_error", "[injamm][partial][syntax]") {
  /** {{> a}} 形式の自己参照もコンパイル時に検出する */
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef a}}{{> a}}{{/partialdef}}{{> a}}"};
  auto          r   = eng.render(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("partial_nested_no_cycle_still_works", "[injamm][partial]") {
  /** 非循環の入れ子 partial はトポロジカル順で従来どおり動作する */
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef outer}}[{{#partial inner}}]{{/partialdef}}"
                                                    "{{#partialdef inner}}I{{/partialdef}}{{> outer}}"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "[I]");
}

TEST_CASE("simple_partial_literal_only", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"|{{#partialdef greeting}}HELLO{{/partialdef}}{{#partial greeting}}|"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "|HELLO|");
}

TEST_CASE("simple_partial_with_vars", "[injamm][partial]") {
  // BcPartialUser をそのままコンテキストに使う（{{#user}} は構造体のフィールドを反復し、要素としては扱わない）
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef greeting}}{{name}}-{{age}}{{/partialdef}}{{#partial greeting}}|"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice-30|");
}

TEST_CASE("partial_multiple_uses", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef nameplate}}{{name}}({{age}}){{/partialdef}}"
                                                    "{{#partial nameplate}} {{#partial nameplate}} {{#partial nameplate}}"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice(30) Alice(30) Alice(30)");
}

TEST_CASE("partial_forward_reference", "[injamm][partial]") {
  BcPartialUser user{"Bob", 25};
  auto          eng = injamm::engine<BcPartialUser>{"before {{#partial info}} after{{#partialdef info}}{{name}}({{age}}){{/partialdef}}"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "before Bob(25) after");
}

TEST_CASE("partial_with_loop", "[injamm][partial]") {
  BcPartialUsers data{{{"Bob", 25}, {"Charlie", 35}}};
  auto           eng = injamm::engine<BcPartialUsers>{"{{#partialdef card}}{{name}}({{age}})/{{/partialdef}}"
                                                      "{{#users}}{{#partial card}}{{/users}}"};
  auto           r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Bob(25)/Charlie(35)/");
}

TEST_CASE("partial_with_loop_resolves_all_reference_forms", "[injamm][partial]") {
  BcPartialScopeData data{"root", true, 30, {"ROOT"}, {{{"ITEM-A"}}, {{"ITEM-B"}}}};
  auto eng = injamm::engine<BcPartialScopeData>{
    "{{#partialdef scope}}{{root_only}}|{{profile.name}}|{{root_only | upper}}|"
    "{{#if active}}T{{else}}F{{/if}}|{{#if age > 18}}G{{else}}S{{/if}}|"
    "{{#if active && age}}A{{else}}B{{/if}}{{/partialdef}}"
    "{{#items}}[{{>scope}}]{{/items}}"};
  auto r = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "[root|ITEM-A|ROOT|T|G|A][root|ITEM-B|ROOT|T|G|A]");

  data.active = false;
  r = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "[root|ITEM-A|ROOT|F|G|B][root|ITEM-B|ROOT|F|G|B]");
}

TEST_CASE("simple_partial_with_loop_uses_value_then_root", "[injamm][partial]") {
  BcPartialScopeData data{"root", true, 30, {"ROOT"}, {{{"ITEM-A"}}, {{"ITEM-B"}}}};
  auto inline_partial = injamm::engine<BcPartialScopeData>{
    "{{#partialdef scope}}{{root_only}}|{{profile.name}}{{/partialdef}}"
    "{{#items}}[{{>scope}}]{{/items}}"};
  auto inline_result = inline_partial.render(data);
  REQUIRE(inline_result.has_value());
  CHECK(*inline_result == "[root|ITEM-A][root|ITEM-B]");

  auto external_partial = injamm::engine<BcPartialScopeData>{
    "{{#items}}{{>scope}}{{/items}}",
    {injamm::make_partial<BcPartialScopeData>("scope", "{{root_only}}|{{profile.name}};")}};
  auto external_result = external_partial.render(data);
  REQUIRE(external_result.has_value());
  CHECK(*external_result == "root|ITEM-A;root|ITEM-B;");

  auto legacy_bc = inline_partial.get_bytecode();
  for (auto const& entry : legacy_bc.partial_entries) {
    if (!entry.bc) continue;
    entry.bc->is_simple = true;
    for (auto& ref : entry.bc->var_refs) {
      ref.root_fallback = injamm::detail::root_fb_none;
    }
  }
  auto legacy_partial = injamm::engine<BcPartialScopeData>{std::move(legacy_bc)};
  auto legacy_result  = legacy_partial.render(data);
  REQUIRE(legacy_result.has_value());
  CHECK(*legacy_result == "[root|ITEM-A][root|ITEM-B]");
}

TEST_CASE("partial_render_by_name", "[injamm][partial]") {
  BcPartialUser user{"Dave", 40};
  auto          eng  = injamm::engine<BcPartialUser>{"{{#partialdef sidebar}}{{name}}'s page{{/partialdef}}full: {{#partial sidebar}}|end"};
  auto          full = eng.render(user);
  REQUIRE(full.has_value());
  CHECK(*full == "full: Dave's page|end");

  auto side = eng.render(user, "sidebar");
  REQUIRE(side.has_value());
  CHECK(*side == "Dave's page");
}

TEST_CASE("partial_unknown_name_error", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{name}}"};
  auto          r   = eng.render(user, "nonexistent");
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("partial_compile_undefined", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef info}}{{name}}{{/partialdef}}"
                                                    "{{#partial missing}}"};
  auto          r   = eng.render(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("partial_include_from_registry", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{> header}} {{name}}", {injamm::make_partial<BcPartialUser>("header", "<h1>{{name}}({{age}})</h1>")}};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "<h1>Alice(30)</h1> Alice");
}

TEST_CASE("partial_include_registry_with_partialdef", "[injamm][partial]") {
  BcPartialUser user{"Bob", 25};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef inline}}{{name}}{{/partialdef}}"
                                                    "{{> header}}{{#partial inline}}",
                                                    {injamm::make_partial<BcPartialUser>("header", "[{{name}}]")}};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "[Bob]Bob");
}

TEST_CASE("partial_include_unknown_name_error", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{> missing}}", {injamm::make_partial<BcPartialUser>("header", "x")}};
  auto          r   = eng.render(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("partial_in_partial", "[injamm][partial]") {
  BcPartialUsers data{{{"Bob", 25}, {"Charlie", 35}}};
  auto           eng = injamm::engine<BcPartialUsers>{"{{#partialdef name}}{{name}}{{/partialdef}}"
                                                      "{{#partialdef card}}{{#partial name}}({{age}})/{{/partialdef}}"
                                                      "{{#users}}{{#partial card}}{{/users}}"};
  auto           r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "Bob(25)/Charlie(35)/");
}

TEST_CASE("partialdef_now_basic", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"|{{#partialdef greeting now}}Hi {{name}}{{/partialdef}}|"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "|Hi Alice|");
}

TEST_CASE("partialdef_now_with_vars", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef greeting now}}{{name}}-{{age}}{{/partialdef}}|"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice-30|");
}

TEST_CASE("partialdef_now_then_reuse", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef greeting now}}{{name}}{{/partialdef}} and {{#partial greeting}}"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice and Alice");
}

TEST_CASE("partialdef_now_in_loop", "[injamm][partial]") {
  BcPartialUsers data{{{"Bob", 25}, {"Charlie", 35}}};
  auto           eng = injamm::engine<BcPartialUsers>{"{{#users}}{{#partialdef name now}}{{name}}{{/partialdef}}{{/users}}"};
  auto           r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "BobCharlie");
}

TEST_CASE("partialdef_now_disassemble", "[injamm][partial]") {
  auto bc      = injamm::engine<BcPartialUser>{"{{#partialdef greeting now}}hi{{/partialdef}}"};
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("call_partial"));
  REQUIRE(asm_str.contains("partial=\"greeting\""));
}

TEST_CASE("partialdef_local_basic", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"|{{#partialdef greeting local}}Hi {{name}}{{/partialdef}}|"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "|Hi Alice|");
}

TEST_CASE("partialdef_local_in_loop", "[injamm][partial]") {
  BcPartialUsers data{{{"Bob", 25}, {"Charlie", 35}}};
  auto           eng = injamm::engine<BcPartialUsers>{"{{#users}}{{#partialdef name local}}{{name}}{{/partialdef}}{{/users}}"};
  auto           r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "BobCharlie");
}

TEST_CASE("partialdef_local_not_reusable", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef greeting local}}{{name}}{{/partialdef}}{{#partial greeting}}"};
  // local partial は名前検索では参照不可 → unknown_key エラー
  auto r = eng.render(user);
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("partialdef_local_not_named_render", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef greeting local}}{{name}}{{/partialdef}}"};
  // engine::render(value, name) でも local は参照不可
  auto r = eng.render(user, "greeting");
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("partialdef_now_local_combined", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{// now(local 順不同) + local: 即時描画し、外部からは参照不可
                                                    "|{{#partialdef greeting now local}}Hi {{name}}{{/partialdef}}|{{#partial greeting}}"};
  auto          r   = eng.render(user);
  // 即時描画分のみ（|Hi Alice|）、後の {{#partial greeting}} は unknown_key になる
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().ec == injamm::error_code::unknown_key);
}

TEST_CASE("partialdef_now_local_combined_order", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{// local now の順序でも同様
                                                    "{{#partialdef greeting local now}}Hi {{name}}{{/partialdef}}"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Hi Alice");
}

TEST_CASE("partialdef_nested_basic", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef outer}}"
                                                    "{{#partialdef inner}}{{name}}{{/partialdef}}"
                                                    "x{{#partial inner}}y"
                                                    "{{/partialdef}}"
                                                    "|{{#partial outer}}|"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "|xAlicey|");
}

TEST_CASE("partialdef_nested_three_levels", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef l1}}"
                                                    "{{#partialdef l2}}"
                                                    "{{#partialdef l3}}{{name}}{{/partialdef}}"
                                                    "{{#partial l3}}"
                                                    "{{/partialdef}}"
                                                    "{{#partial l2}}"
                                                    "{{/partialdef}}"
                                                    "{{#partial l1}}"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice");
}

TEST_CASE("partialdef_nested_with_now", "[injamm][partial]") {
  BcPartialUser user{"Alice", 30};
  auto          eng = injamm::engine<BcPartialUser>{"{{#partialdef outer}}"
                                                    "{{#partialdef inner now}}{{name}}{{/partialdef}}"
                                                    "{{/partialdef}}"
                                                    "{{#partial outer}}"};
  auto          r   = eng.render(user);
  REQUIRE(r.has_value());
  CHECK(*r == "Alice");
}

TEST_CASE("partialdef_nested_in_section", "[injamm][partial]") {
  BcPartialUsers data{};
  data.users.push_back(BcPartialUser{"Alice", 30});
  data.users.push_back(BcPartialUser{"Bob", 25});
  auto eng = injamm::engine<BcPartialUsers>{"{{#partialdef row}}"
                                            "<tr><td>{{name}}</td></tr>"
                                            "{{/partialdef}}"
                                            "{{#users}}{{#partial row}}{{/users}}"};
  auto r   = eng.render(data);
  REQUIRE(r.has_value());
  CHECK(*r == "<tr><td>Alice</td></tr><tr><td>Bob</td></tr>");
}

// ---- disassemble: 未カバーのオペコード形式ブランチ ----
// 既存の disassemble テストは emit_var / emit_section / emit_if / 一部の
// フィルタしか網羅していない。以下は残りのオペコード形式分岐を担保する。

TEST_CASE("disassemble_at_index1", "[disassemble]") {
  auto bc      = injamm::engine<BcUsersData>("{{#users}}{{loop.index1}}{{/users}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("emit_at_index1"));
  REQUIRE(asm_str.contains("@index1"));
}

TEST_CASE("disassemble_at_root", "[disassemble]") {
  /** root.X は root_fb_proven 付きの通常参照へ正規化される（v7 の root 全経路統一） */
  auto bc      = injamm::engine<BcRootData>("{{root}}|{{root.app_name}}|{{{root.app_name}}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("emit_at_root "));
  REQUIRE(asm_str.contains("app_name"));
  REQUIRE(injamm::engine<BcRootData>("{{root.app_name}}").disassemble().contains("emit_var "));
  REQUIRE(injamm::engine<BcRootData>("{{{root.app_name}}}").disassemble().contains("emit_var_raw"));
}

TEST_CASE("disassemble_string_filters_with_operand", "[disassemble]") {
  auto bc      = injamm::engine<BcUser>("{{name | substr(1, 2)}}|{{name | left(5)}}|{{name | right(5)}}|{{name | center(5)}}|{{name | truncate(3)}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("filter_string"));
  REQUIRE(asm_str.contains("substr"));
  REQUIRE(asm_str.contains("left"));
  REQUIRE(asm_str.contains("right"));
  REQUIRE(asm_str.contains("center"));
  REQUIRE(asm_str.contains("truncate"));
}

TEST_CASE("disassemble_int_arith_filters", "[disassemble]") {
  auto bc      = injamm::engine<BcUser>("{{age | add(1)}}|{{age | sub(1)}}|{{age | mul(2)}}|{{age | div(2)}}|{{age | mod(2)}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("filter_int"));
  REQUIRE(asm_str.contains("add"));
  REQUIRE(asm_str.contains("sub"));
  REQUIRE(asm_str.contains("mul"));
  REQUIRE(asm_str.contains("div"));
  REQUIRE(asm_str.contains("mod"));
}

TEST_CASE("disassemble_int_comparison_filters", "[disassemble]") {
  auto bc      = injamm::engine<BcUser>("{{age | eq(1)}}|{{age | ne(2)}}|{{age | gt(0)}}|{{age | gte(0)}}|{{age | lt(5)}}|{{age | lte(5)}}|{{age | zerofill(3)}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("filter_int"));
  REQUIRE(asm_str.contains("eq"));
  REQUIRE(asm_str.contains("ne"));
  REQUIRE(asm_str.contains("gt"));
  REQUIRE(asm_str.contains("gte"));
  REQUIRE(asm_str.contains("lt"));
  REQUIRE(asm_str.contains("lte"));
  REQUIRE(asm_str.contains("zerofill"));
  // var_refs テーブルでの int_filter_name 出力を担保（各 var_ref は単一フィルタ）
  REQUIRE(asm_str.contains("filters=[eq]"));
  REQUIRE(asm_str.contains("filters=[ne]"));
  REQUIRE(asm_str.contains("filters=[gt]"));
  REQUIRE(asm_str.contains("filters=[gte]"));
  REQUIRE(asm_str.contains("filters=[lt]"));
  REQUIRE(asm_str.contains("filters=[lte]"));
  REQUIRE(asm_str.contains("filters=[zerofill]"));
}

TEST_CASE("disassemble_float_precision_filter", "[disassemble]") {
  auto bc      = injamm::engine<BcFloatData>("{{value | precision(2)}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("filter_float"));
  // var_refs テーブルでの float_filter_name 出力を担保
  REQUIRE(asm_str.contains("filters=[precision]"));
}

TEST_CASE("disassemble_pad_pluralize_default", "[disassemble]") {
  auto bc      = injamm::engine<BcLlData>("{{val | pad(10)}}|{{val | pluralize(\"item\", \"items\")}}|{{val | default(\"x\")}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("filter_string"));
  REQUIRE(asm_str.contains("pad"));
  REQUIRE(asm_str.contains("pluralize"));
  REQUIRE(asm_str.contains("default"));
}

TEST_CASE("disassemble_partial_call", "[disassemble]") {
  auto bc      = injamm::engine<BcPartialUser>{"{{#partialdef greeting}}hi{{/partialdef}}{{#partial greeting}}"};
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("call_partial"));
  REQUIRE(asm_str.contains("partial=\"greeting\""));
}

TEST_CASE("disassemble_if_filtered", "[disassemble]") {
  auto bc      = injamm::engine<BcUser>("{{#if age | gt(1)}}yes{{/if}}");
  auto asm_str = bc.disassemble();
  REQUIRE(asm_str.contains("emit_if_filtered"));
  REQUIRE(asm_str.contains("filter_int"));
  REQUIRE(asm_str.contains("gt"));
}

// ---- parse.hpp: 未使用(デッド)だが純粋関数として独立テスト可能なコメント除去 ----
// {#...#} 形式のコメントを除去する constexpr ユーティリティ。
// 先頭が {{# のように '{' が前にある場合はエスケープされコメントとみなさない。

// ---- chrono format フィルタ ----

TEST_CASE("chrono: format filter basic", "[filter][chrono]") {
  // 2024-01-15 10:30:00 UTC は Unix 時刻 1705312200 に対応する
  auto       tp = std::chrono::system_clock::from_time_t(1705312200);
  ChronoData d{tp};
  auto       bc     = injamm::engine<ChronoData>("{{ ts | format(\"%Y-%m-%d\") }}");
  auto       result = bc.render(d);
  REQUIRE(result);
  // ローカルタイムゾーン依存のため日付プレフィックス検証
  CHECK(result->find("2024-01-") != std::string::npos);
}

TEST_CASE("chrono: default ISO 8601", "[filter][chrono]") {
  auto       tp = std::chrono::system_clock::from_time_t(1705312200);
  ChronoData d{tp};
  auto       bc     = injamm::engine<ChronoData>("{{ ts }}");
  auto       result = bc.render(d);
  REQUIRE(result);
  CHECK(result->find("2024-01-") != std::string::npos);
  CHECK(result->find("T") != std::string::npos);
}

TEST_CASE("chrono: format with time", "[filter][chrono]") {
  auto       tp = std::chrono::system_clock::from_time_t(1705312200);
  ChronoData d{tp};
  auto       bc     = injamm::engine<ChronoData>("{{ ts | format(\"%H:%M\") }}");
  auto       result = bc.render(d);
  REQUIRE(result);
  CHECK_FALSE(result->empty());
}

TEST_CASE("chrono: format on non-formattable is noop", "[filter][chrono]") {
  BcBoolData data{true};
  auto       bc     = injamm::engine<BcBoolData>("{{ flag | format(\"05\") }}");
  auto       result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "true");
}

TEST_CASE("int: format zerofill", "[filter][format]") {
  BcUser data{"hello", 42};
  auto   bc     = injamm::engine<BcUser>("{{ age | format(\"05\") }}");
  auto   result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "00042");
}

TEST_CASE("int: format hex", "[filter][format]") {
  BcUser data{"hello", 255};
  auto   bc     = injamm::engine<BcUser>("{{ age | format(\"#06x\") }}");
  auto   result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "0x00ff");
}

TEST_CASE("float: format precision", "[filter][format]") {
  struct FData {
    double val;
  };
  // glz::meta は既存の BcFloatData を利用
  BcFloatData data{3.14159};
  auto        bc     = injamm::engine<BcFloatData>("{{ value | format(\".2f\") }}");
  auto        result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "3.14");
}

TEST_CASE("format followed by literal (string_view stabilize)", "[filter][format][bug]") {
  /** 後続リテラルで literals が再確保され string_view がダングリングしていた回帰テスト */
  BcFloatData data{3.14159};
  auto        bc     = injamm::engine<BcFloatData>("{{ value | format(\".2f\") }}x");
  auto        result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "3.14x");
}

TEST_CASE("format between vars (string_view stabilize)", "[filter][format][bug]") {
  BcFloatData data{3.14159};
  auto        bc     = injamm::engine<BcFloatData>("{{ value | format(\".2f\") }}|{{ value }}");
  auto        result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "3.14|3.14159");
}

TEST_CASE("float: format scientific", "[filter][format]") {
  BcFloatData data{1234.5};
  auto        bc     = injamm::engine<BcFloatData>("{{ value | format(\".2e\") }}");
  auto        result = bc.render(data);
  REQUIRE(result);
  CHECK(result->find("1.23") != std::string::npos);
}

TEST_CASE("string: format left align", "[filter][format]") {
  BcUser data{"hi", 0};
  auto   bc     = injamm::engine<BcUser>("{{ name | format(\"<6\") }}");
  auto   result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "hi    ");
}

TEST_CASE("string: format right align", "[filter][format]") {
  BcUser data{"hi", 0};
  auto   bc     = injamm::engine<BcUser>("{{ name | format(\">6\") }}");
  auto   result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "    hi");
}

TEST_CASE("string: format center fill", "[filter][format]") {
  BcUser data{"hi", 0};
  auto   bc     = injamm::engine<BcUser>("{{ name | format(\"*^8\") }}");
  auto   result = bc.render(data);
  REQUIRE(result);
  CHECK(*result == "***hi***");
}

// ---- ループ内配列名束縛（複数配列の並行アクセス） ----

struct BcZipData {
  std::vector<int>    row;
  std::vector<int>    col;
  std::vector<BcUser> users;
};

template <>
struct glz::meta<BcZipData> {
  static constexpr auto value = glz::object("row", &BcZipData::row, "col", &BcZipData::col, "users", &BcZipData::users);
};

TEST_CASE("zip: nested scalar arrays bind to current element", "[injamm][zip]") {
  BcZipData d{{1, 2}, {3, 4}, {}};
  auto      bc = injamm::engine<BcZipData>("{{#row}}{{#col}}{{row}}×{{col}} {{/col}}{{/row}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "1×3 1×4 2×3 2×4 ");
}

TEST_CASE("zip: outer binding visible from inner loop", "[injamm][zip]") {
  BcZipData d{{1, 2}, {9}, {}};
  auto      bc = injamm::engine<BcZipData>("{{#row}}{{#col}}{{row}}{{col}}{{/col}}{{/row}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "1929");
}

TEST_CASE("zip: binding in if truthiness", "[injamm][zip][if]") {
  BcZipData d{{0, 5}, {}, {}};
  auto      bc = injamm::engine<BcZipData>("{{#row}}{{#if row}}X{{/if}}{{/row}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "X");
}

TEST_CASE("zip: reflectable element field access via binding", "[injamm][zip]") {
  BcZipData d{{}, {}, {{"Alice", 30}, {"Bob", 25}}};
  auto      bc = injamm::engine<BcZipData>("{{#users}}{{users.name}}{{/users}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "AliceBob");
}

// ---- C1/C2: ルート型と要素型で field_index 不整合によるバグ再現 ----

struct BcC1Item {
  std::string name;
  int         price{};
};

struct BcC1Root {
  std::vector<BcC1Item> items;
  std::string           name;
};

template <>
struct glz::meta<BcC1Item> {
  static constexpr auto value = glz::object("name", &BcC1Item::name, "price", &BcC1Item::price);
};

template <>
struct glz::meta<BcC1Root> {
  static constexpr auto value = glz::object("items", &BcC1Root::items, "name", &BcC1Root::name);
};

struct BcC2Col {
  std::string label;
};

struct BcC2Data {
  std::vector<std::string> row;
  std::vector<BcC2Col>     col;
};

template <>
struct glz::meta<BcC2Col> {
  static constexpr auto value = glz::object("label", &BcC2Col::label);
};

template <>
struct glz::meta<BcC2Data> {
  static constexpr auto value = glz::object("row", &BcC2Data::row, "col", &BcC2Data::col);
};

struct BcC2bCol {
  std::string label;
};

struct BcC2bData {
  std::vector<BcC2bCol>    dummy;
  std::vector<std::string> row;
};

template <>
struct glz::meta<BcC2bCol> {
  static constexpr auto value = glz::object("label", &BcC2bCol::label);
};

template <>
struct glz::meta<BcC2bData> {
  static constexpr auto value = glz::object("dummy", &BcC2bData::dummy, "row", &BcC2bData::row);
};

TEST_CASE("section: key with misaligned index between root and element type (C1-a)", "[injamm][bug]") {
  BcC1Root d{{{"apple", 100}}, "site"};
  auto     bc = injamm::engine<BcC1Root>("{{#items}}{{name}}{{/items}}");
  auto     r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "apple");
}

TEST_CASE("binding: non-dot key hijacked by indexed path in struct element (C2-a)", "[injamm][bug]") {
  BcC2Data d{{"a", "b"}, {{"X"}}};
  auto     bc = injamm::engine<BcC2Data>("{{#row}}{{#col}}{{row}}|{{/col}}{{/row}}");
  auto     r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "a|b|");
}

TEST_CASE("binding: unknown_key error preempts binding resolution (C2-b)", "[injamm][bug]") {
  BcC2bData d{{{"X"}}, {"a", "b"}};
  auto      bc = injamm::engine<BcC2bData>("{{#row}}{{#dummy}}{{row}}{{/dummy}}{{/row}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "ab");
}

// ---- E2/E3: {{& var}} 生出力 / {{this}} の別名としての {{.}} ----

struct BcEscRoot {
  std::string name;
};

template <>
struct glz::meta<BcEscRoot> {
  static constexpr auto value = glz::object("name", &BcEscRoot::name);
};

TEST_CASE("ampersand raw output ({{&var}})", "[injamm][feature][e2]") {
  BcEscRoot d{"hello & <world>"};
  auto      bc = injamm::engine<BcEscRoot>("{{name}} vs {{{name}}} vs {{& name}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "hello &amp; &lt;world&gt; vs hello & <world> vs hello & <world>");
}

TEST_CASE("ampersand raw with filtered var", "[injamm][feature][e2]") {
  BcEscRoot d{"hello"};
  auto      bc = injamm::engine<BcEscRoot>("{{& name | upper}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "HELLO");
}

TEST_CASE("bc_struct_field_json_escaped_via_var", "[injamm][struct_var]") {
  BcEscRoot d{"hello & <world>"};
  auto      bc = injamm::engine<BcEscRoot>("{{name}}|{{this}}");
  auto      r  = bc.render(d);
  REQUIRE(r.has_value());
  // {{name}} は HTML エスケープ、{{this}} は JSON へシリアライズした上で文字列全体をエスケープする
  REQUIRE(*r == "hello &amp; &lt;world&gt;|{&quot;name&quot;:&quot;hello &amp; &lt;world&gt;&quot;}");
}

TEST_CASE("dot alias for this ({{.}})", "[injamm][feature][e3]") {
  BcEscRoot d{"<test>"};
  auto      bc = injamm::engine<BcEscRoot>("{{.}} == {{this}}");
  auto      r  = bc.render(d);
  REQUIRE(r);
  CHECK(*r == "{&quot;name&quot;:&quot;&lt;test&gt;&quot;} == {&quot;name&quot;:&quot;&lt;test&gt;&quot;}");
}

// ---- バイトコード保存・読み込みテスト ----

/** @brief 単純変数を含むテンプレートを保存・読込し、レンダリング結果が一致することを確認 */
TEST_CASE("bytecode save/load round-trip: simple variable", "[bytecode_io]") {
  auto eng      = injamm::engine<BcRootData>("Hello {{app_name}} v{{info.version}}");
  auto expected = eng.render(BcRootData{});
  REQUIRE(expected.has_value());

  std::stringstream ss;
  auto              save_result = injamm::save_bytecode(eng.get_bytecode(), ss);
  REQUIRE(save_result == injamm::error_code::none);

  auto loaded = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE(loaded.has_value());

  injamm::engine<BcRootData> loaded_eng(std::move(*loaded));
  auto                       result = loaded_eng.render(BcRootData{});
  REQUIRE(result.has_value());
  REQUIRE(*result == *expected);
}

/** @brief セクション + if/else を含むテンプレートの保存・読込 */
TEST_CASE("bytecode save/load round-trip: section + if/else", "[bytecode_io]") {
  auto        eng = injamm::engine<BcUsersData>("{{#users}}{{name}}{{#if age > 20}}(old){{/if}} {{/users}}");
  BcUsersData data{{{"Alice", 20}, {"Bob", 25}}};
  auto        expected = eng.render(data);
  REQUIRE(expected.has_value());

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);

  auto loaded = injamm::load_bytecode<BcUsersData>(ss);
  REQUIRE(loaded.has_value());

  injamm::engine<BcUsersData> loaded_eng(std::move(*loaded));
  auto                        result = loaded_eng.render(data);
  REQUIRE(result.has_value());
  REQUIRE(*result == *expected);
}

/** @brief partial を含むテンプレートの保存・読込 */
TEST_CASE("bytecode save/load round-trip: partials", "[bytecode_io]") {
  auto      eng = injamm::engine<BcCompany>("{{#partialdef card}}{{name}}{{/partialdef}}{{>card}}");
  BcCompany data{.name = "Acme", .founder = {"John", {"NYC", "USA"}}};
  auto      expected = eng.render(data);
  REQUIRE(expected.has_value());

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);

  auto loaded = injamm::load_bytecode<BcCompany>(ss);
  REQUIRE(loaded.has_value());

  injamm::engine<BcCompany> loaded_eng(std::move(*loaded));
  auto                      result = loaded_eng.render(data);
  REQUIRE(result.has_value());
  REQUIRE(*result == *expected);
}

/** @brief フィルターを含むテンプレートの保存・読込 */
TEST_CASE("bytecode save/load round-trip: filters", "[bytecode_io]") {
  auto eng      = injamm::engine<BcRootData>("{{app_name|upper}}");
  auto expected = eng.render(BcRootData{});
  REQUIRE(expected.has_value());

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);

  auto loaded = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE(loaded.has_value());

  injamm::engine<BcRootData> loaded_eng(std::move(*loaded));
  auto                       result = loaded_eng.render(BcRootData{});
  REQUIRE(result.has_value());
  REQUIRE(*result == *expected);
}

/** @brief ループ変数を含むテンプレートの保存・読込 */
TEST_CASE("bytecode save/load round-trip: loop variables", "[bytecode_io]") {
  auto        eng = injamm::engine<BcUsersData>("{{#users}}{{@index}}: {{name}} {{/users}}");
  BcUsersData data{{{"Alice", 20}, {"Bob", 25}}};
  auto        expected = eng.render(data);
  REQUIRE(expected.has_value());

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);

  auto loaded = injamm::load_bytecode<BcUsersData>(ss);
  REQUIRE(loaded.has_value());

  injamm::engine<BcUsersData> loaded_eng(std::move(*loaded));
  auto                        result = loaded_eng.render(data);
  REQUIRE(result.has_value());
  REQUIRE(*result == *expected);
}

/** @brief 不正なマジックで読み込んだ場合のエラーテスト */
TEST_CASE("bytecode load: invalid magic", "[bytecode_io][error]") {
  std::stringstream ss;
  ss.write("XXXX", 4);
  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bytecode load: invalid partial reference", "[bytecode_io][error]") {
  injamm::detail::bytecode       bc;
  injamm::detail::bc_instruction instr{};
  instr.op      = injamm::detail::bc_opcode::call_partial;
  instr.operand = 0;
  bc.instructions.push_back(instr);

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);

  std::vector<std::uint8_t> bytes;
  REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
  auto span_result = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>{bytes});
  REQUIRE_FALSE(span_result.has_value());
  REQUIRE(span_result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bytecode load: reachable null partial reference rejected", "[bytecode_io][error][v7]") {
  injamm::detail::bytecode bc;
  bc.instructions.push_back(injamm::detail::bc_instruction{
      injamm::detail::bc_opcode::call_partial, 0, 0, 0});
  bc.instructions.push_back(injamm::detail::bc_instruction{
      injamm::detail::bc_opcode::halt, 0, 0, 0});
  bc.partial_entries.push_back(injamm::detail::partial_entry{"p", nullptr, false});

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);

  std::vector<std::uint8_t> bytes;
  REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
  auto span_result = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>{bytes});
  REQUIRE_FALSE(span_result.has_value());
  REQUIRE(span_result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bytecode load: is_simple opcode mismatch", "[bytecode_io][error]") {
  injamm::detail::bytecode bc;
  bc.is_simple = true;
  injamm::detail::bc_instruction instr{};
  instr.op = injamm::detail::bc_opcode::emit_end;
  bc.instructions.push_back(instr);

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bytecode load: invalid compare operand kind", "[bytecode_io][error]") {
  injamm::detail::bytecode bc;
  bc.is_simple = false;
  injamm::detail::bc_var_ref ref;
  ref.key = "app_name";
  ref.compare_rhs_kind = static_cast<injamm::detail::compare_operand_kind>(255);
  bc.var_refs.push_back(ref);

  injamm::detail::bc_instruction instr{};
  instr.op = injamm::detail::bc_opcode::emit_var;
  instr.operand = 0;
  bc.instructions.push_back(instr);

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

/** @brief jump target == instruction_count（reach 配列外）を拒否する */
TEST_CASE("bytecode load: jump target at instruction count rejected", "[bytecode_io][error]") {
  injamm::detail::bytecode bc;
  injamm::detail::bc_var_ref ref;
  ref.key = "app_name";
  bc.var_refs.push_back(ref);

  injamm::detail::bc_instruction sec{};
  sec.op       = injamm::detail::bc_opcode::emit_section;
  sec.operand  = 2;  // emit_end の次（halt）
  sec.operand2 = 0;
  sec.operand3 = 3;  // n_ins と同値: 旧実装は reach[3] に書き込んで OOB
  bc.instructions.push_back(sec);

  injamm::detail::bc_instruction end{};
  end.op      = injamm::detail::bc_opcode::emit_end;
  end.operand = 2;
  bc.instructions.push_back(end);
  bc.instructions.push_back(injamm::detail::bc_instruction{injamm::detail::bc_opcode::halt, 0, 0, 0});

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

/** @brief else を持たない section の残存 else ジャンプ先を拒否する */
TEST_CASE("bytecode load: else-less section rejects else target", "[bytecode_io][error]") {
  injamm::detail::bytecode bc;
  injamm::detail::bc_var_ref ref;
  ref.key = "items";
  bc.var_refs.push_back(ref);

  injamm::detail::bc_instruction sec{};
  sec.op       = injamm::detail::bc_opcode::emit_section;
  sec.operand  = 2;  // emit_end の次（halt）
  sec.operand2 = 0;
  sec.operand3 = 1;  // emit_else が存在しないのに else ジャンプ先が残っている
  bc.instructions.push_back(sec);

  injamm::detail::bc_instruction end{};
  end.op      = injamm::detail::bc_opcode::emit_end;
  end.operand = 0;
  bc.instructions.push_back(end);
  bc.instructions.push_back(injamm::detail::bc_instruction{injamm::detail::bc_opcode::halt, 0, 0, 0});

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

/** @brief 実体のある空 partial（halt すら無い）を拒否する */
TEST_CASE("bytecode load: empty partial body rejected", "[bytecode_io][error]") {
  injamm::detail::bytecode bc;
  bc.instructions.push_back(injamm::detail::bc_instruction{injamm::detail::bc_opcode::halt, 0, 0, 0});
  bc.partial_entries.push_back(injamm::detail::partial_entry{
      "p", std::make_shared<injamm::detail::bytecode>(), false});

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

/** @brief 未コンパイル partial プレースホルダ（has_bc=0）は null のまま round-trip する */
TEST_CASE("bytecode load: uncompiled partial placeholder round-trip", "[bytecode_io][v7]") {
  injamm::detail::bytecode bc;
  bc.instructions.push_back(injamm::detail::bc_instruction{injamm::detail::bc_opcode::halt, 0, 0, 0});
  bc.partial_entries.push_back(injamm::detail::partial_entry{"p", nullptr, false});

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE(result.has_value());
  REQUIRE(result->partial_entries.size() == 1);
  REQUIRE(result->partial_entries[0].bc == nullptr);
}

/** @brief filter 命令列と var_ref メタデータの不一致を拒否する */
TEST_CASE("bytecode load: filter metadata mismatch rejected", "[bytecode_io][error]") {
  auto eng = injamm::engine<BcRootData>("{{app_name | upper}}");
  auto bc  = eng.get_bytecode();

  bool changed = false;
  for (auto& inst : bc.instructions) {
    if (inst.op == injamm::detail::bc_opcode::filter_string) {
      inst.operand2 = static_cast<std::uint32_t>(injamm::detail::string_filter::lower);  // メタデータは upper
      changed       = true;
    }
  }
  REQUIRE(changed);

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bytecode load: filter literal mismatch rejected", "[bytecode_io][error]") {
  auto eng = injamm::engine<BcRootData>("{{app_name | default(\"x\")}}");
  auto bc  = eng.get_bytecode();

  bool changed = false;
  for (auto& inst : bc.instructions) {
    if (inst.op == injamm::detail::bc_opcode::filter_string) {
      inst.operand3 = UINT32_MAX;  // メタデータは "x" を要求
      changed       = true;
    }
  }
  REQUIRE(changed);

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bytecode load: invalid string filter", "[bytecode_io][error]") {
  injamm::detail::bytecode bc;
  bc.is_simple = false;
  injamm::detail::bc_var_ref ref;
  ref.key = "app_name";
  injamm::detail::string_filter_entry fe;
  fe.filter = static_cast<injamm::detail::string_filter>(255);
  ref.filters.push_back(fe);
  bc.var_refs.push_back(ref);

  injamm::detail::bc_instruction instr{};
  instr.op = injamm::detail::bc_opcode::emit_var;
  instr.operand = 0;
  bc.instructions.push_back(instr);

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bytecode executor: invalid partial reference", "[bytecode_exec][error]") {
  injamm::detail::bytecode       bc;
  injamm::detail::bc_instruction instr{};
  instr.op      = injamm::detail::bc_opcode::call_partial;
  instr.operand = 0;
  bc.instructions.push_back(instr);

  BcUser                                      data{"hello", 30};
  std::string                                 out;
  injamm::detail::bc_executor<BcUser, BcUser> exec(bc, data, data, nullptr, out);

  auto result = exec.execute();
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

/** @brief 未対応バージョンで読み込んだ場合のエラーテスト */
TEST_CASE("bytecode load: unsupported version", "[bytecode_io][error]") {
  auto              eng = injamm::engine<BcRootData>("hello");
  std::stringstream ss;
  constexpr char    magic[] = {'I', 'J', 'B', 'C'};
  ss.write(magic, 4);
  injamm::detail::write_u32_le(ss, 999);
  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::type_mismatch);
}

/** @brief データが途中で切れている場合のエラーテスト */
TEST_CASE("bytecode load: truncated data", "[bytecode_io][error]") {
  std::stringstream ss;
  constexpr char    magic[] = {'I', 'J', 'B', 'C'};
  ss.write(magic, 4);
  injamm::detail::write_u32_le(ss, injamm::detail::bytecode_version);
  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::no_read_input);
}

/** @brief literal_total_size を改竄したバイトコードを拒否する（巨大 reserve 対策） */
TEST_CASE("bytecode load: literal_total_size mismatch", "[bytecode_io][error]") {
  auto              eng = injamm::engine<BcRootData>("hello {{app_name}}");
  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);
  std::string data = ss.str();
  REQUIRE(data.size() > 17);
  std::uint64_t const huge = 1ull << 60;
  std::memcpy(data.data() + 9, &huge, sizeof(huge));  // magic(4)+version(4)+is_simple(1)

  SECTION("stream") {
    std::stringstream in(data);
    auto result = injamm::load_bytecode<BcRootData>(in);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(result.error().ec == injamm::error_code::syntax_error);
  }
  SECTION("span") {
    auto bytes = std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(data.data()), data.size());
    auto result = injamm::load_bytecode<BcRootData>(bytes);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(result.error().ec == injamm::error_code::syntax_error);
  }
}

/** @brief 文字列フィルタ1件（リテラルインデックス指定）を含む手組み v7 バイトコード */
static std::string make_filter_litidx_fixture(std::uint64_t idx1, std::uint64_t idx2) {
  std::stringstream ss;
  constexpr char magic[] = {'I', 'J', 'B', 'C'};
  ss.write(magic, 4);
  injamm::detail::write_u32_le(ss, injamm::detail::bytecode_version);
  ss.put(0);                                        // is_simple
  injamm::detail::write_u64_le(ss, 0);              // literal_total_size
  injamm::detail::write_u64_le(ss, 2);              // instruction count
  ss.put(static_cast<char>(injamm::detail::bc_opcode::emit_var));
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u32_le(ss, 0);
  ss.put(static_cast<char>(injamm::detail::bc_opcode::halt));
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u64_le(ss, 0);              // literal count
  injamm::detail::write_u64_le(ss, 1);              // var_ref count
  injamm::detail::write_string(ss, "app_name");
  ss.put(0);                                        // has_dot
  ss.put(0);                                        // is_loop_parent
  ss.put(0);                                        // compare_rhs_kind
  injamm::detail::write_string(ss, "");             // compare_rhs_text
  ss.put(0);                                        // compare_rhs_has_dot
  ss.put(0);                                        // compare_rhs_root
  injamm::detail::write_u64_le(ss, 0);              // compare_rhs_float
  ss.put(0);                                        // filter_flags
  ss.put(0);                                        // is_size_ref
  ss.put(0);                                        // binding_first
  ss.put(0);                                        // is_explicit_root
  ss.put(0);                                        // section_op_count
  injamm::detail::write_u64_le(ss, 1);              // string filter count
  ss.put(0);                                        // string_filter::upper
  injamm::detail::write_i32_le(ss, 0);
  injamm::detail::write_i32_le(ss, 0);
  injamm::detail::write_u64_le(ss, idx1);
  injamm::detail::write_u64_le(ss, idx2);
  injamm::detail::write_u64_le(ss, 0);              // int filter count
  injamm::detail::write_u64_le(ss, 0);              // float filter count
  injamm::detail::write_u64_le(ss, 1);              // filter order count
  ss.put(0);                                        // filter_order[0] = string
  ss.put(0);                                        // root_fallback
  injamm::detail::write_u64_le(ss, 0);              // partial count
  return ss.str();
}

/** @brief 範囲外のリテラルインデックス（UINT64_MAX センチネル以外）を拒否する。
 *  旧実装は黙って空文字列にしていたため、改竄された .bc が誤動作できた。 */
TEST_CASE("bytecode load: out-of-range filter literal index", "[bytecode_io][error]") {
  auto bad = make_filter_litidx_fixture(3, UINT64_MAX);
  auto bad2 = make_filter_litidx_fixture(UINT64_MAX, 3);

  SECTION("stream") {
    for (auto const* data : {&bad, &bad2}) {
      std::stringstream in(*data);
      auto result = injamm::load_bytecode<BcRootData>(in);
      REQUIRE_FALSE(result.has_value());
      REQUIRE(result.error().ec == injamm::error_code::syntax_error);
    }
  }
  SECTION("span") {
    for (auto const* data : {&bad, &bad2}) {
      auto bytes = std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(data->data()), data->size());
      auto result = injamm::load_bytecode<BcRootData>(bytes);
      REQUIRE_FALSE(result.has_value());
      REQUIRE(result.error().ec == injamm::error_code::syntax_error);
    }
  }
}

/** @brief UINT64_MAX は「文字列なし」の正規値として受理される（join("") 等が壊れないこと） */
TEST_CASE("bytecode load: UINT64_MAX literal sentinel accepted", "[bytecode_io]") {
  auto data = make_filter_litidx_fixture(UINT64_MAX, UINT64_MAX);
  std::stringstream in(data);
  auto result = injamm::load_bytecode<BcRootData>(in);
  REQUIRE(result.has_value());
}

// ---- v7 バージョン統一テスト ----

/** @brief v7 ラウンドトリップ: writer は 7 を出力し、stream/span の両経路で保存→読込→描画が一致する */
TEST_CASE("bytecode v7 round-trip stream and span", "[bytecode_io][v7]") {
  auto        eng = injamm::engine<BcUsersData>("{{#users}}{{name}}{{#if age > 20}}(old){{/if}} {{/users}}END");
  BcUsersData data{{{"Alice", 20}, {"Bob", 25}}};
  auto        expected = eng.render(data);
  REQUIRE(expected.has_value());

  std::vector<std::uint8_t> buf;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), buf) == injamm::error_code::none);
  REQUIRE(buf.size() > 8);
  std::uint32_t version = 0;
  std::memcpy(&version, buf.data() + 4, 4);
  REQUIRE(version == 7);  // writer は常に 7 を出力する

  auto render_of = [&](injamm::expected<injamm::detail::bytecode> loaded) {
    REQUIRE(loaded.has_value());
    injamm::engine<BcUsersData> e2(std::move(*loaded));
    auto                        r = e2.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == *expected);
  };

  SECTION("span") {
    render_of(injamm::load_bytecode<BcUsersData>(std::span<const std::uint8_t>(buf)));
  }
  SECTION("stream") {
    std::stringstream in(std::string(reinterpret_cast<char const*>(buf.data()), buf.size()));
    render_of(injamm::load_bytecode<BcUsersData>(in));
  }
}

/** @brief v6 以下のバイトコードは即拒否される（v7-only。旧 .bc はテンプレートから再生成する） */
TEST_CASE("bytecode v6 and older rejected", "[bytecode_io][v7][error]") {
  auto              eng = injamm::engine<BcRootData>("hello");
  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);
  std::string data = ss.str();

  auto expect_reject = [&](std::uint32_t version) {
    std::string tam = data;
    std::memcpy(tam.data() + 4, &version, 4);
    SECTION("stream") {
      std::stringstream in(tam);
      auto              result = injamm::load_bytecode<BcRootData>(in);
      REQUIRE_FALSE(result.has_value());
      REQUIRE(result.error().ec == injamm::error_code::type_mismatch);
    }
    SECTION("span") {
      auto bytes = std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(tam.data()), tam.size());
      auto result = injamm::load_bytecode<BcRootData>(bytes);
      REQUIRE_FALSE(result.has_value());
      REQUIRE(result.error().ec == injamm::error_code::type_mismatch);
    }
  };
  expect_reject(1);
  expect_reject(6);
  expect_reject(8);
}

/** @brief emit_if が自分自身（後方）へジャンプする命令グラフは無限ループになるため拒否する */
TEST_CASE("bytecode v7 backward jump rejected", "[bytecode_io][v7][error]") {
  std::stringstream ss;
  constexpr char    magic[] = {'I', 'J', 'B', 'C'};
  ss.write(magic, 4);
  injamm::detail::write_u32_le(ss, 7);
  ss.put(0);                            // is_simple
  injamm::detail::write_u64_le(ss, 0);  // literal_total_size
  injamm::detail::write_u64_le(ss, 3);  // instruction count
  ss.put(static_cast<char>(injamm::detail::bc_opcode::emit_var));
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u32_le(ss, 0);
  ss.put(static_cast<char>(injamm::detail::bc_opcode::emit_if));
  injamm::detail::write_u32_le(ss, 1);  // operand: 自分自身（pc=1）へジャンプ → 無限ループ
  injamm::detail::write_u32_le(ss, 0);  // operand2: var index 0
  injamm::detail::write_u32_le(ss, 0);
  ss.put(static_cast<char>(injamm::detail::bc_opcode::halt));
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u64_le(ss, 0);  // literal count
  injamm::detail::write_u64_le(ss, 1);  // var_ref count
  injamm::detail::write_string(ss, "app_name");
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

  SECTION("span") {
    auto bytes = std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(data.data()), data.size());
    auto result = injamm::load_bytecode<BcRootData>(bytes);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(result.error().ec == injamm::error_code::syntax_error);
  }
  SECTION("stream") {
    std::stringstream in(data);
    auto        result = injamm::load_bytecode<BcRootData>(in);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(result.error().ec == injamm::error_code::syntax_error);
  }
}

/** @brief 対応しない block 構造（endif 単独 / else 単独）は拒否する */
TEST_CASE("bytecode v7 unmatched block structure rejected", "[bytecode_io][v7][error]") {
  auto build = [](injamm::detail::bc_opcode op) {
    std::stringstream ss;
    constexpr char    magic[] = {'I', 'J', 'B', 'C'};
    ss.write(magic, 4);
    injamm::detail::write_u32_le(ss, 7);
    ss.put(0);                            // is_simple
    injamm::detail::write_u64_le(ss, 0);  // literal_total_size
    injamm::detail::write_u64_le(ss, 1);  // instruction count
    ss.put(static_cast<char>(op));
    injamm::detail::write_u32_le(ss, 0);
    injamm::detail::write_u32_le(ss, 0);
    injamm::detail::write_u32_le(ss, 0);
    injamm::detail::write_u64_le(ss, 0);  // literal count
    injamm::detail::write_u64_le(ss, 0);  // var_ref count
    injamm::detail::write_u64_le(ss, 0);  // partial count
    return ss.str();
  };

  auto expect_reject = [](std::string const& data) {
    auto bytes = std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(data.data()), data.size());
    auto result = injamm::load_bytecode<BcRootData>(bytes);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(result.error().ec == injamm::error_code::syntax_error);
  };
  expect_reject(build(injamm::detail::bc_opcode::emit_endif));  // if 無しの endif
  expect_reject(build(injamm::detail::bc_opcode::emit_else));   // if 無しの else
}

/** @brief root_fallback が値域外（0..2 以外）の var_ref は拒否する */
TEST_CASE("bytecode v7 invalid root_fallback rejected", "[bytecode_io][v7][error]") {
  injamm::detail::bytecode bc;
  injamm::detail::bc_var_ref ref;
  ref.key          = "app_name";
  ref.root_fallback = 3;  // 値域外（0..2）
  bc.var_refs.push_back(ref);
  injamm::detail::bc_instruction instr{};
  instr.op      = injamm::detail::bc_opcode::emit_var;
  instr.operand = 0;
  bc.instructions.push_back(instr);

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

/** @brief v7 ファイル末尾に未消費バイトがある場合は拒否する */
TEST_CASE("bytecode v7 trailing bytes rejected", "[bytecode_io][v7][error]") {
  auto              eng = injamm::engine<BcRootData>("hello");
  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);
  std::string data = ss.str();
  data.push_back('\0');

  auto bytes = std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(data.data()), data.size());
  auto result = injamm::load_bytecode<BcRootData>(bytes);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("partial_nested_engine_render_named", "[injamm][partial][engine]") {
  BcPartialUser user{"Bob", 25};
  // {{#partialdef row}} が {{#partialdef table}} の内側で定義されている。
  auto eng  = injamm::engine<BcPartialUser>{"{{#partialdef table}}{{#partialdef row}}<tr><td>{{name}}</td></tr>{{/partialdef}}{{#partial row}}{{/partialdef}}"
                                            "BODY:{{#partial table}}"};
  auto full = eng.render(user);
  REQUIRE(full.has_value());
  CHECK(*full == "BODY:<tr><td>Bob</td></tr>");

  auto table = eng.render(user, "table");
  REQUIRE(table.has_value());
  CHECK(*table == "<tr><td>Bob</td></tr>");

  // engine でもネスト partial が render_partial でアクセス可能
  auto row = eng.render(user, "row");
  REQUIRE(row.has_value());
  CHECK(*row == "<tr><td>Bob</td></tr>");
}

TEST_CASE("partial_nested_engine_deep", "[injamm][partial][engine]") {
  BcPartialUser user{"Alice", 30};
  auto          eng  = injamm::engine<BcPartialUser>{"{{#partialdef wrap}}<wrap>{{#partial table}}</wrap>{{/partialdef}}"
                                                     "{{#partialdef table}}<table>{{#partial row}}</table>{{/partialdef}}"
                                                     "{{#partialdef row}}<tr><td>{{name}}</td></tr>{{/partialdef}}"
                                                     "{{#partialdef unused}}NEVER{{/partialdef}}"
                                                     "{{#partial wrap}}"};
  auto          wrap = eng.render(user, "wrap");
  REQUIRE(wrap.has_value());
  CHECK(*wrap == "<wrap><table><tr><td>Alice</td></tr></table></wrap>");
  auto table = eng.render(user, "table");
  REQUIRE(table.has_value());
  CHECK(*table == "<table><tr><td>Alice</td></tr></table>");
  auto row = eng.render(user, "row");
  REQUIRE(row.has_value());
  CHECK(*row == "<tr><td>Alice</td></tr>");
}

// ============================================================
// セクションフィルタ (reverse/take) テスト用データ型
// ============================================================

struct SectionFilterData {
  std::vector<int> items{1, 2, 3, 4}; /**< 整数リスト */
};

template <>
struct glz::meta<SectionFilterData> {
  static constexpr auto value = glz::object("items", &SectionFilterData::items);
};

struct SectionFilterData5 {
  std::vector<int> items{1, 2, 3, 4, 5}; /**< 5要素整数リスト */
};

template <>
struct glz::meta<SectionFilterData5> {
  static constexpr auto value = glz::object("items", &SectionFilterData5::items);
};

// ---- section join テスト用構造体 ----
struct JoinStrData { std::vector<std::string> items{"apple", "banana", "cherry"}; };
template <> struct glz::meta<JoinStrData> {
  static constexpr auto value = glz::object("items", &JoinStrData::items);
};
struct JoinSingleData { std::vector<std::string> items{"only"}; };
template <> struct glz::meta<JoinSingleData> {
  static constexpr auto value = glz::object("items", &JoinSingleData::items);
};
struct JoinEmptyData { std::vector<std::string> items{}; };
template <> struct glz::meta<JoinEmptyData> {
  static constexpr auto value = glz::object("items", &JoinEmptyData::items);
};

TEST_CASE("section reverse", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData>("{{#items | reverse}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out);
  CHECK(*out == "4 3 2 1 ");
}

TEST_CASE("section take", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData>("{{#items | take(3)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out);
  CHECK(*out == "1 2 3 ");

  auto out2 = injamm::engine<SectionFilterData>("{{#items | take(0)}}X{{/items}}").render(SectionFilterData{});
  REQUIRE(out2);
  CHECK(*out2 == "");

  auto out3 = injamm::engine<SectionFilterData>("{{#items | take(99)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out3);
  CHECK(*out3 == "1 2 3 4 ");
}

TEST_CASE("section reverse take chain", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | reverse | take(2)}}[{{loop.index}}:{{loop.is_first}}:{{loop.is_last}}={{this}}]{{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "[0:true:false=5][1:false:true=4]");
}

// ---- section join テスト ----
TEST_CASE("section join basic", "[section][filter]") {
  JoinStrData d;
  auto out = injamm::engine<JoinStrData>(R"({{#items | join(", ")}}{{this}}{{/items}})").render(d);
  REQUIRE(out);
  CHECK(*out == "apple, banana, cherry");
}

TEST_CASE("section join no separator", "[section][filter]") {
  JoinStrData d;
  auto out = injamm::engine<JoinStrData>(R"({{#items | join("")}}{{this}}{{/items}})").render(d);
  REQUIRE(out);
  CHECK(*out == "applebananacherry");
}

TEST_CASE("section join single element", "[section][filter]") {
  JoinSingleData d;
  auto out = injamm::engine<JoinSingleData>(R"({{#items | join(", ")}}{{this}}{{/items}})").render(d);
  REQUIRE(out);
  CHECK(*out == "only");
}

TEST_CASE("section join empty list", "[section][filter]") {
  JoinEmptyData d;
  auto out = injamm::engine<JoinEmptyData>(R"({{#items | join(", ")}}{{this}}{{/items}})").render(d);
  REQUIRE(out);
  CHECK(*out == "");
}

/** @brief join + break テスト用データ型 */
struct JoinBreakData {
  std::vector<std::string> items{"a", "b", "c"};
};

template <>
struct glz::meta<JoinBreakData> {
  static constexpr auto value = glz::object("items", &JoinBreakData::items);
};

TEST_CASE("section join with break", "[section][filter]") {
  /** 旧実装の回帰: {{#break}} でループを抜けた際に区切り文字が余分に出力されていた
   *  （join 判定が break_flag を見る前に走るため）。a,b,c で b で break → "a, b" が正しい。 */
  JoinBreakData d;
  auto out = injamm::engine<JoinBreakData>(
                 R"({{#items | join(", ")}}{{this}}{{#if this == "b"}}{{#break}}{{/if}}{{/items}})")
                 .render(d);
  REQUIRE(out);
  CHECK(*out == "a, b");
}

TEST_CASE("section take loop.size", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData>("{{#items | take(2)}}size={{loop.size}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out);
  CHECK(*out == "size=2 size=2 ");
}

TEST_CASE("section skip", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData>("{{#items | skip(2)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out);
  CHECK(*out == "3 4 ");

  auto out2 = injamm::engine<SectionFilterData>("{{#items | skip(0)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out2);
  CHECK(*out2 == "1 2 3 4 ");

  auto out3 = injamm::engine<SectionFilterData>("{{#items | skip(99)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out3);
  CHECK(*out3 == "");
}

TEST_CASE("section take_last", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData>("{{#items | take_last(2)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out);
  CHECK(*out == "3 4 ");

  auto out2 = injamm::engine<SectionFilterData>("{{#items | take_last(0)}}X{{/items}}").render(SectionFilterData{});
  REQUIRE(out2);
  CHECK(*out2 == "");

  auto out3 = injamm::engine<SectionFilterData>("{{#items | take_last(99)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out3);
  CHECK(*out3 == "1 2 3 4 ");
}

TEST_CASE("section skip_last", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData>("{{#items | skip_last(2)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out);
  CHECK(*out == "1 2 ");

  auto out2 = injamm::engine<SectionFilterData>("{{#items | skip_last(0)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out2);
  CHECK(*out2 == "1 2 3 4 ");

  auto out3 = injamm::engine<SectionFilterData>("{{#items | skip_last(99)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out3);
  CHECK(*out3 == "");
}

TEST_CASE("section skip take pipeline", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | skip(1) | take(2)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "2 3 ");
}

TEST_CASE("section take skip pipeline order matters", "[section][filter]") {
  auto out1 = injamm::engine<SectionFilterData5>("{{#items | take(3) | skip(1)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out1);
  CHECK(*out1 == "2 3 ");

  auto out2 = injamm::engine<SectionFilterData5>("{{#items | skip(1) | take(3)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out2);
  CHECK(*out2 == "2 3 4 ");
}

TEST_CASE("section reverse take_last", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | reverse | take_last(2)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "2 1 ");
}

TEST_CASE("section reverse skip", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | reverse | skip(2)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "3 2 1 ");
}

TEST_CASE("section reverse skip take pipeline", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | reverse | skip(1) | take(2)}}[{{loop.index}}:{{this}}]{{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "[0:4][1:3]");
}

TEST_CASE("section skip take loop.size", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | skip(1) | take(2)}}size={{loop.size}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "size=2 size=2 ");
}

TEST_CASE("section unknown filter error", "[section][filter]") {
  auto              eng = injamm::engine<SectionFilterData>("{{#items | bogus}}x{{/items}}");
  SectionFilterData data{};
  auto              result = eng.render(data);
  REQUIRE(!result.has_value());
  CHECK(result.error().ec == injamm::error_code::unknown_filter);
}

TEST_CASE("section stride", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | stride(3,1)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "1 2 3 5 ");

  auto out2 = injamm::engine<SectionFilterData5>("{{#items | stride(2,0)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out2);
  CHECK(*out2 == "1 2 3 4 5 ");

  auto out3 = injamm::engine<SectionFilterData5>("{{#items | stride(0,1)}}X{{/items}}").render(SectionFilterData5{});
  REQUIRE(out3);
  CHECK(*out3 == "");
}

TEST_CASE("section stride partial block", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | stride(2,3)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "1 2 ");
}

TEST_CASE("section stride pipeline", "[section][filter]") {
  auto out1 = injamm::engine<SectionFilterData5>("{{#items | take(4) | stride(3,1)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out1);
  CHECK(*out1 == "1 2 3 ");

  auto out2 = injamm::engine<SectionFilterData5>("{{#items | stride(3,1) | take(2)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out2);
  CHECK(*out2 == "1 2 ");
}

TEST_CASE("section reverse stride", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | reverse | stride(3,1)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "5 4 3 1 ");

  auto out2 = injamm::engine<SectionFilterData5>("{{#items | reverse | take(4) | stride(3,1)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out2);
  CHECK(*out2 == "5 4 3 ");
}

TEST_CASE("section stride loop", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | stride(3,1)}}[{{loop.index}}:{{loop.is_first}}:{{loop.is_last}}:{{this}}]{{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "[0:true:false:1][1:false:false:2][2:false:false:3][3:false:true:5]");
}

TEST_CASE("section stride map", "[section][filter]") {
  auto out = injamm::engine<BcMapIntData>("{{#values | stride(1,1)}}{{loop.key}}={{this}} {{/values}}").render(BcMapIntData{{{"a", 1}, {"b", 2}, {"c", 3}}});
  REQUIRE(out);
  CHECK(*out == "a=1 c=3 ");
}

// ---- コールバック sink（ストリーミング出力）テスト ----

TEST_CASE("callback_sink engine streaming matches string render", "[sink]") {
  injamm::engine<BcUsersData> eng("{{#users}}{{name}}={{age}};{{/users}}");
  BcUsersData                 data{};
  data.users = {{"alice", 30}, {"bob", 25}, {"carol", 40}};

  auto expected = eng.render(data);
  REQUIRE(expected);

  std::string           collected;
  int                   chunks = 0;
  injamm::callback_sink sink(
      [&](std::string_view sv) {
        collected.append(sv.data(), sv.size());
        ++chunks;
      },
      8);
  auto r = eng.render(data, sink);
  REQUIRE(r);
  sink.flush();

  CHECK(collected == *expected);
  CHECK(chunks > 1);
}

TEST_CASE("callback_sink flush delivers remainder", "[sink]") {
  injamm::engine<BcBoolData> eng("hello world");
  std::string                collected;
  injamm::callback_sink      sink([&](std::string_view sv) { collected.append(sv.data(), sv.size()); }, 1024);
  auto                       r = eng.render(BcBoolData{true}, sink);
  REQUIRE(r);
  sink.flush();
  CHECK(collected == "hello world");
}

TEST_CASE("nttp render with callback_sink", "[sink]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{name}};{{/users}}");
  BcUsersData data{};
  data.users = {{"alice", 30}, {"bob", 25}};

  auto expected = injamm::render<tmpl>(data);
  REQUIRE(expected);

  std::string           collected;
  injamm::callback_sink sink([&](std::string_view sv) { collected.append(sv.data(), sv.size()); }, 4);
  auto                  r = injamm::render<tmpl>(data, sink);
  REQUIRE(r);
  sink.flush();
  CHECK(collected == *expected);
}

TEST_CASE("engine partial render with callback_sink", "[sink][partial]") {
  BcPartialUser         user{"Alice", 30};
  auto                  eng = injamm::engine<BcPartialUser>{"{{> header}}", {injamm::make_partial<BcPartialUser>("header", "[{{name}}]")}};
  std::string           collected;
  injamm::callback_sink sink([&](std::string_view sv) { collected.append(sv.data(), sv.size()); }, 2);
  auto                  r = eng.render(user, "header", sink);
  REQUIRE(r);
  sink.flush();
  CHECK(collected == "[Alice]");
}

TEST_CASE("custom sink satisfying output_sink concept", "[sink]") {
  struct vec_sink {
    std::vector<std::string>& parts;
    void                      append(std::string_view sv) { parts.emplace_back(sv); }
    void                      append(char const* p, std::size_t n) { parts.emplace_back(p, n); }
  };
  injamm::engine<BcBoolData> eng("abc");
  std::vector<std::string>   parts;
  vec_sink                   sink{parts};
  auto                       r = eng.render(BcBoolData{true}, sink);
  REQUIRE(r);
  CHECK(parts.size() == 1);
  CHECK(parts[0] == "abc");
}

TEST_CASE("nttp @var render with callback_sink", "[sink][atvar]") {
  auto constexpr tmpl = injamm::fixed_string("{{@var(field)}}:{{age}}");
  AtVarUser user{"Alice", 30};

  auto expected = injamm::render<tmpl, "field", "name">(user);
  REQUIRE(expected);

  std::string           collected;
  injamm::callback_sink sink([&](std::string_view sv) { collected.append(sv.data(), sv.size()); }, 4);
  auto                  r = injamm::render<tmpl, "field", "name">(user, sink);
  REQUIRE(r);
  sink.flush();
  CHECK(collected == *expected);
  CHECK(collected == "Alice:30");
}

TEST_CASE("nttp selected partial render with callback_sink", "[sink][partial]") {
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef name}}{{name}}{{/partialdef}}"
                                             "{{#partialdef card}}{{#partial name}}:{{age}}/{{/partialdef}}");
  BcPartialUser user{"Bob", 25};

  auto expected = injamm::render_partial<tmpl, "card">(user);
  REQUIRE(expected);

  std::string           collected;
  injamm::callback_sink sink([&](std::string_view sv) { collected.append(sv.data(), sv.size()); }, 3);
  auto                  r = injamm::render_partial<tmpl, "card">(user, sink);
  REQUIRE(r);
  sink.flush();
  CHECK(collected == *expected);
  CHECK(*expected == "Bob:25/");
}

TEST_CASE("getSourceLocation basic and multiline", "[error_diag]") {
  auto constexpr src = std::string_view{"line 1\nline 2 abc\r\nline 3 xyz"};

  // 1行目の先頭 (offset 0)
  auto const loc1 = injamm::getSourceLocation(src, 0);
  CHECK(loc1.line == 1);
  CHECK(loc1.column == 1);
  CHECK(loc1.line_content == "line 1");

  // 2行目の途中 (offset 8: 'line 1\n' is 7 chars, offset 8 is 'i' in 'line 2')
  auto const loc2 = injamm::getSourceLocation(src, 8);
  CHECK(loc2.line == 2);
  CHECK(loc2.column == 2);
  CHECK(loc2.line_content == "line 2 abc");

  // 3行目の先頭 (offset 19: 'line 1\nline 2 abc\r\n' is 7 + 12 = 19 chars)
  auto const loc3 = injamm::getSourceLocation(src, 19);
  CHECK(loc3.line == 3);
  CHECK(loc3.column == 1);
  CHECK(loc3.line_content == "line 3 xyz");

  // 範囲外の大きなオフセット
  auto const loc_out = injamm::getSourceLocation(src, 999);
  CHECK(loc_out.line == 3);
  CHECK(loc_out.line_content == "line 3 xyz");
}

TEST_CASE("formatError and error_ctx::format", "[error_diag]") {
  auto constexpr src = std::string_view{"Hello {{name}}\nWelcome {{missing_var}} to our site\nGoodbye!"};

  injamm::error_ctx err{.position             = 23,  // 'm' of 'missing_var' (line 2, col 9)
                        .ec                   = injamm::error_code::unknown_key,
                        .custom_error_message = "Unknown key: missing_var"};

  auto const formatted = err.format(src, "template.injamm");
  auto const expected  = "template.injamm:2:9: error: Unknown key: missing_var\n"
                         "  Welcome {{missing_var}} to our site\n"
                         "          ^\n";

  CHECK(formatted == expected);

  // ファイル名なし
  auto const formatted_no_file = injamm::formatError(src, err);
  auto const expected_no_file  = "2:9: error: Unknown key: missing_var\n"
                                 "  Welcome {{missing_var}} to our site\n"
                                 "          ^\n";
  CHECK(formatted_no_file == expected_no_file);

  // エラーなし
  injamm::error_ctx no_err{};
  CHECK(no_err.format(src) == "No error");
}

TEST_CASE("formatError integration with actual engine error", "[error_diag][engine]") {
  auto constexpr tmpl = "Title: {{name}}\nUser: {{name | unknown_filter_func}}";
  auto   eng          = injamm::engine<BcUser>(tmpl);
  BcUser data{.name = "Test", .age = 20};
  auto   res = eng.render(data);
  REQUIRE_FALSE(res.has_value());

  auto const formatted = res.error().format(tmpl, "page.html");
  CHECK(formatted.find("page.html:2:") != std::string::npos);
  CHECK(formatted.find("User: {{name | unknown_filter_func}}") != std::string::npos);
  CHECK(formatted.find('^') != std::string::npos);
}

// ============================================================================
// 親スタック解決（Mustache 互換フォールバック）のテスト
// ============================================================================

struct PsMember {
  std::string name;
  int         age{};
};

struct PsTeam {
  std::string           team_name{"Devs"};
  std::vector<PsMember> members;
};

struct PsInner {
  std::string version{"1.2"};
};

struct PsRootData {
  std::string           title{"Members"};
  int                   active{1};
  PsInner               info{};
  std::vector<PsMember> users;
  PsTeam                team{};
};

template <>
struct glz::meta<PsMember> {
  static constexpr auto value = glz::object("name", &PsMember::name, "age", &PsMember::age);
};

template <>
struct glz::meta<PsTeam> {
  static constexpr auto value = glz::object("team_name", &PsTeam::team_name, "members", &PsTeam::members);
};

template <>
struct glz::meta<PsInner> {
  static constexpr auto value = glz::object("version", &PsInner::version);
};

template <>
struct glz::meta<PsRootData> {
  static constexpr auto value = glz::object("title", &PsRootData::title, "active", &PsRootData::active, "info",
                                            &PsRootData::info, "users", &PsRootData::users, "team", &PsRootData::team);
};

struct PsShadowMember {
  std::string title{"elem"};
  int         age{1};
};

struct PsShadowData {
  std::string                 title{"root"};
  std::vector<PsShadowMember> items;
};

template <>
struct glz::meta<PsShadowMember> {
  static constexpr auto value = glz::object("title", &PsShadowMember::title, "age", &PsShadowMember::age);
};

template <>
struct glz::meta<PsShadowData> {
  static constexpr auto value = glz::object("title", &PsShadowData::title, "items", &PsShadowData::items);
};

struct PsDeepInner {
  int padding{0};
};

struct PsDeepMid {
  std::string              mid_tag{"mid"};
  std::vector<PsDeepInner> inners;
};

struct PsDeepRoot {
  std::string            root_tag{"root"};
  std::vector<PsDeepMid> mids;
};

template <>
struct glz::meta<PsDeepInner> {
  static constexpr auto value = glz::object("padding", &PsDeepInner::padding);
};

template <>
struct glz::meta<PsDeepMid> {
  static constexpr auto value = glz::object("mid_tag", &PsDeepMid::mid_tag, "inners", &PsDeepMid::inners);
};

template <>
struct glz::meta<PsDeepRoot> {
  static constexpr auto value = glz::object("root_tag", &PsDeepRoot::root_tag, "mids", &PsDeepRoot::mids);
};

struct PsGroupData {
  std::string           group_name{"G1"};
  std::vector<PsTeam>   teams;
};

template <>
struct glz::meta<PsGroupData> {
  static constexpr auto value = glz::object("group_name", &PsGroupData::group_name, "teams", &PsGroupData::teams);
};

TEST_CASE("implicit parent stack resolution", "[injamm][loop][root]") {
  PsRootData data;
  data.users.push_back({"Alice", 30});
  data.users.push_back({"Bob", 25});
  data.team.members.push_back({"Carol", 20});

  SECTION("root variable in loop (VM)") {
    auto eng = injamm::engine<PsRootData>("{{#users}}{{name}} ({{title}}){{/users}}");
    auto r   = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "Alice (Members)Bob (Members)");
  }

  SECTION("root variable in loop (NTTP)") {
    auto r = injamm::render<"{{#users}}{{name}} ({{title}}){{/users}}">(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "Alice (Members)Bob (Members)");
  }

  SECTION("nested root path in loop") {
    auto eng = injamm::engine<PsRootData>("{{#users}}{{name}} {{info.version}};{{/users}}");
    auto r   = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "Alice 1.2;Bob 1.2;");
  }

  SECTION("root variable with filter in loop") {
    auto eng = injamm::engine<PsRootData>("{{#users}}{{title | upper}}{{/users}}");
    auto r   = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "MEMBERSMEMBERS");
  }

  SECTION("root variable size in loop") {
    auto eng = injamm::engine<PsRootData>("{{#users}}{{title.size}}{{/users}}");
    auto r   = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "77");
  }

  SECTION("ancestor loop variable") {
    PsGroupData gdata;
    gdata.teams.push_back({.team_name = "Devs", .members = {{"Carol", 20}}});
    auto eng = injamm::engine<PsGroupData>("{{#teams}}{{#members}}{{name}} ({{team_name}}){{/members}}{{/teams}}");
    auto r   = eng.render(gdata);
    REQUIRE(r.has_value());
    REQUIRE(*r == "Carol (Devs)");
  }

  SECTION("element field shadows root") {
    PsShadowData sdata;
    sdata.items.push_back({});
    sdata.items.push_back({});
    auto eng = injamm::engine<PsShadowData>("{{#items}}{{title}}{{/items}}");
    auto r   = eng.render(sdata);
    REQUIRE(r.has_value());
    REQUIRE(*r == "elemelem");
  }

  SECTION("explicit root takes precedence in shadowing") {
    PsShadowData sdata;
    sdata.items.push_back({});
    auto eng = injamm::engine<PsShadowData>("{{#items}}{{root.title}}{{/items}}");
    auto r   = eng.render(sdata);
    REQUIRE(r.has_value());
    REQUIRE(*r == "root");
  }

  SECTION("unknown key still errors") {
    auto eng = injamm::engine<PsRootData>("{{#users}}{{nope}}{{/users}}");
    auto r   = eng.render(data);
    REQUIRE_FALSE(r.has_value());
    REQUIRE(r.error().ec == injamm::error_code::unknown_key);
  }

  SECTION("condition on root variable") {
    auto eng = injamm::engine<PsRootData>("{{#users}}{{#if active}}{{name}}{{/if}}{{/users}}");
    auto r   = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "AliceBob");
    data.active = 0;
    auto r2 = eng.render(data);
    REQUIRE(r2.has_value());
    REQUIRE(*r2 == "");
  }

  SECTION("comparison on root variable") {
    auto eng = injamm::engine<PsRootData>("{{#users}}{{#if active == 1}}{{name}}{{/if}}{{/users}}");
    auto r   = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "AliceBob");
  }

  SECTION("precedence chain: element > ancestor section > root") {
    PsDeepRoot ddata;
    ddata.mids.push_back({.mid_tag = "m1", .inners = {{}, {}}});
    auto eng = injamm::engine<PsDeepRoot>("{{#mids}}{{#inners}}{{padding}}|{{mid_tag}}|{{root_tag}};{{/inners}}{{/mids}}");
    auto r   = eng.render(ddata);
    REQUIRE(r.has_value());
    REQUIRE(*r == "0|m1|root;0|m1|root;");
  }
}

// ---- Mustache / glaze 互換の不足項目 (kainjow/Mustache, glaze stencil 対照) ----

struct BcDepthE {
  std::string name;
};

struct BcDepthD {
  BcDepthE e;
};

struct BcDepthC {
  BcDepthD d;
};

struct BcDepthB {
  BcDepthC c;
};

struct BcDepthA {
  BcDepthB b;
};

struct BcDepthRoot {
  BcDepthA a;
};

template <>
struct glz::meta<BcDepthE> {
  static constexpr auto value = glz::object("name", &BcDepthE::name);
};

template <>
struct glz::meta<BcDepthD> {
  static constexpr auto value = glz::object("e", &BcDepthD::e);
};

template <>
struct glz::meta<BcDepthC> {
  static constexpr auto value = glz::object("d", &BcDepthC::d);
};

template <>
struct glz::meta<BcDepthB> {
  static constexpr auto value = glz::object("c", &BcDepthB::c);
};

template <>
struct glz::meta<BcDepthA> {
  static constexpr auto value = glz::object("b", &BcDepthA::b);
};

template <>
struct glz::meta<BcDepthRoot> {
  static constexpr auto value = glz::object("a", &BcDepthRoot::a);
};

/**
 * @brief 変数値に含まれるタグ記法は再解釈しない (Mustache variables/braces 対応)
 * @details `{{te}}st` という値を描画しても `te` が変数として再評価されず、
 *          文字列がそのまま出力されることを確認する。
 */
TEST_CASE("mustache_variables_braces_no_reread", "[injamm][mustache]") {
  BcUser data{"{{te}}st", 30};
  auto   bc = injamm::engine<BcUser>("my {{name}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "my {{te}}st");
}

/**
 * @brief タグ内の前後空白を許容する (Mustache unescaped2_spaces 対応)
 * @details `{{  name  }}` や `{{   &      name  }}` のようにタグ名の前後に
 *          余分な空白があっても正しく描画されることを確認する。
 */
TEST_CASE("mustache_whitespace_inside_tags", "[injamm][mustache]") {
  BcUser data{"<b>", 30};
  auto   esc = injamm::engine<BcUser>("Hello {{  name  }}!");
  auto   r1  = esc.render(data);
  REQUIRE(r1.has_value());
  REQUIRE(*r1 == "Hello &lt;b&gt;!");

  auto raw = injamm::engine<BcUser>("Hello {{   &      name  }}");
  auto r2  = raw.render(data);
  REQUIRE(r2.has_value());
  REQUIRE(*r2 == "Hello <b>");
}

/**
 * @brief 5階層のドットチェーンを解決する (Mustache dotted_names/depth 対応)
 */
TEST_CASE("mustache_dotted_depth5", "[injamm][mustache]") {
  BcDepthRoot data{.a = {.b = {.c = {.d = {.e = {.name = "Phil"}}}}}};
  auto        bc = injamm::engine<BcDepthRoot>("\"{{a.b.c.d.e.name}}\" == \"Phil\"");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "\"Phil\" == \"Phil\"");
}

/**
 * @brief 存在しない末端キーを含むパスは空出力する (Mustache broken_chains1 対応)
 * @details トップレベルの未知キー (`{{nope}}`) は `unknown_key` エラーだが、
 *          ネストパスの末端欠落 (`{{a.b.x}}`) は Mustache と同様に空出力となる。
 */
TEST_CASE("mustache_broken_chain_empty", "[injamm][mustache]") {
  BcDepthRoot data{.a = {.b = {.c = {.d = {.e = {.name = "Phil"}}}}}};
  auto        bc = injamm::engine<BcDepthRoot>("\"{{a.b.x}}\" == \"\"");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "\"\" == \"\"");
}

/**
 * @brief ループ内の変数も HTML エスケープする (glaze container_iteration_with_html_escaping 対応)
 */
TEST_CASE("glaze_container_iteration_with_html_escaping", "[injamm][glaze]") {
  BcOuter data;
  data.items.push_back({"<script>alert('test')</script>"});
  auto bc = injamm::engine<BcOuter>("{{#items}}<p>{{inner}}</p>{{/items}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<p>&lt;script&gt;alert(&#x27;test&#x27;)&lt;/script&gt;</p>");
}

/** @brief 64bit 整数フィルタの境界テスト用データ型 */
struct BcInt64Data {
  long long n{};
};

template <>
struct glz::meta<BcInt64Data> {
  static constexpr auto value = glz::object("n", &BcInt64Data::n);
};

TEST_CASE("partial cycle forms detected", "[injamm][partial][regression]") {
  {
    injamm::engine<BcUser> e("{{#partialdef a}}{{#partial a}}{{/partialdef}}{{> a}}");
    REQUIRE(e.get_bytecode().error.ec == injamm::error_code::syntax_error);
    REQUIRE(e.get_bytecode().error.custom_error_message == "circular partial reference");
  }
  {
    injamm::engine<BcUser> e("{{#partialdef a}}{{>a}}{{/partialdef}}{{>a}}");
    REQUIRE(e.get_bytecode().error.ec == injamm::error_code::syntax_error);
  }
  {
    injamm::engine<BcUser> e("{{#partialdef a local}}{{#partiallocal a}}{{/partialdef}}");
    REQUIRE(e.get_bytecode().error.ec == injamm::error_code::syntax_error);
  }
}

TEST_CASE("error position points at opening tag", "[injamm][error][regression]") {
  SECTION("unclosed section") {
    injamm::engine<BcUser> e("abcd{{#foo}}");
    REQUIRE(e.get_bytecode().error.ec == injamm::error_code::unexpected_end);
    REQUIRE(e.get_bytecode().error.position == 4);
  }
  SECTION("unclosed if") {
    injamm::engine<BcUser> e("abcd{{#if name}}");
    REQUIRE(e.get_bytecode().error.ec == injamm::error_code::unexpected_end);
    REQUIRE(e.get_bytecode().error.position == 4);
  }
  SECTION("after partialdef extraction") {
    std::string t = "0123456789{{#partialdef a}}ABCDEFGHIJ{{/partialdef}}0123456789{{#unknown}}";
    auto const expected_pos = t.find("{{#unknown}}");
    injamm::engine<BcUser> e(t);
    REQUIRE(e.get_bytecode().error.ec == injamm::error_code::unexpected_end);
    REQUIRE(e.get_bytecode().error.position == expected_pos);
  }
}

TEST_CASE("error position maps through preprocessing", "[injamm][error][regression]") {
  auto expected = [](std::string const& t) { return t.find("{{#foo}}"); };
  SECTION("bang comment") {
    std::string t = "{{! comment }}abcd{{#foo}}";
    injamm::engine<BcUser> e(t);
    REQUIRE(e.get_bytecode().error.ec == injamm::error_code::unexpected_end);
    REQUIRE(e.get_bytecode().error.position == expected(t));
  }
  SECTION("brace comment") {
    std::string t = "{# comment #}abcd{{#foo}}";
    injamm::engine<BcUser> e(t);
    REQUIRE(e.get_bytecode().error.position == expected(t));
  }
  SECTION("tag trim") {
    std::string t = "{{ name }}abcd{{#foo}}";
    injamm::engine<BcUser> e(t);
    REQUIRE(e.get_bytecode().error.position == expected(t));
  }
  SECTION("exists rewrite") {
    std::string t = "{{#exists name}}x{{/exists}}abcd{{#foo}}";
    injamm::engine<BcUser> e(t);
    REQUIRE(e.get_bytecode().error.position == expected(t));
  }
  SECTION("@var expansion") {
    std::string t = "{{@var(v)}}abcd{{#foo}}";
    std::unordered_map<std::string, std::string> consts{{"v", "XYZ"}};
    injamm::engine<BcUser> e(t, consts);
    REQUIRE(e.get_bytecode().error.position == expected(t));
  }
  SECTION("partial body comment") {
    std::string t = "{{#partialdef p}}{{! c }}X{{#foo}}{{/partialdef}}{{#partial p}}";
    injamm::engine<BcUser> e(t);
    REQUIRE(e.get_bytecode().error.position == t.find("{{#foo}}"));
  }
}

TEST_CASE("@var error position is absolute", "[injamm][error][regression]") {
  std::unordered_map<std::string, std::string> consts{};
  injamm::engine<BcUser> e("1234{{@var(missing)}}", consts);
  REQUIRE(e.get_bytecode().error.ec == injamm::error_code::unknown_key);
  REQUIRE(e.get_bytecode().error.position == 6);
}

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

/** glaze リフレクションは外部リンケージの型を要求するため無名名前空間には置かない */
struct MoveOnlyValue {
  std::string          name;
  std::unique_ptr<int> p;
};
inline bool operator==(MoveOnlyValue const& a, MoveOnlyValue const& b) { return a.name == b.name; }

template <>
struct std::hash<MoveOnlyValue> {
  std::size_t operator()(MoveOnlyValue const& v) const noexcept { return std::hash<std::string>{}(v.name); }
};

struct MoveOnlyMapData {
  std::unordered_map<std::string, MoveOnlyValue> m;
};
struct MoveOnlySetData {
  std::unordered_set<MoveOnlyValue> s;
};

// ---- loop.* セクション: else 対応 / loop.key / loop.parent.* メタデータ（VM 経路） ----

struct AtSectionElseData {
  std::vector<std::string> items{"a", "b", "c"};
};
template <> struct glz::meta<AtSectionElseData> {
  static constexpr auto value = glz::object("items", &AtSectionElseData::items);
};

struct AtSectionElseMapData {
  std::map<std::string, std::string> config{{"host", "localhost"}, {"port", "8080"}};
};
template <> struct glz::meta<AtSectionElseMapData> {
  static constexpr auto value = glz::object("config", &AtSectionElseMapData::config);
};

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

struct AtParentMetaItem {
  std::string name;
};
template <> struct glz::meta<AtParentMetaItem> {
  static constexpr auto value = glz::object("name", &AtParentMetaItem::name);
};
struct AtParentMetaGroup {
  std::vector<AtParentMetaItem> elems{{"x"}, {"y"}};
};
template <> struct glz::meta<AtParentMetaGroup> {
  static constexpr auto value = glz::object("elems", &AtParentMetaGroup::elems);
};
struct AtParentMetaData {
  std::vector<AtParentMetaGroup> tags{
      AtParentMetaGroup{},
      AtParentMetaGroup{std::vector<AtParentMetaItem>{AtParentMetaItem{"z"}}},
  };
};
template <> struct glz::meta<AtParentMetaData> {
  static constexpr auto value = glz::object("tags", &AtParentMetaData::tags);
};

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

/** @brief map セクションの join + 中間 continue（continue フラグの持ち越しで区切りが消えないこと） */
struct JoinMapData {
  std::map<std::string, int> m{{"a", 1}, {"b", 2}, {"c", 3}};
};
template <> struct glz::meta<JoinMapData> {
  static constexpr auto value = glz::object("m", &JoinMapData::m);
};

TEST_CASE("section join on map with continue", "[section][filter]") {
  JoinMapData d;
  auto out = injamm::engine<JoinMapData>(
                 R"({{#m | join(", ")}}{{#if loop.index == 1}}{{#continue}}{{/if}}{{this}}{{/m}})")
                 .render(d);
  REQUIRE(out);
  CHECK(*out == "1, 3");
}

/** @brief 束縛キー比較（{{#if n == items.n}}）が二重除去でクラッシュしない */
struct BindCmpItem {
  int n{0};
};
template <> struct glz::meta<BindCmpItem> {
  static constexpr auto value = glz::object("n", &BindCmpItem::n);
};
struct BindCmpData {
  std::vector<BindCmpItem> items{{1}, {2}};
  int                      n{2};
};
template <> struct glz::meta<BindCmpData> {
  static constexpr auto value = glz::object("items", &BindCmpData::items, "n", &BindCmpData::n);
};

TEST_CASE("compare binding key rhs does not double strip", "[injamm][compare]") {
  /** items.n はループ束縛（現在要素）の n に解決される。旧実装は key を二重に
   *  除去して範囲外参照（SIGSEGV）していた */
  BindCmpData d;
  auto r = injamm::engine<BindCmpData>("{{#items}}{{#if n == items.n}}Y{{else}}N{{/if}}{{/items}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "YY");
}

/** @brief 数値 LHS と数値文字列変数 RHS の比較 */
struct CmpIntStrVarData {
  int         target{20};
  std::string numstr{"20"};
  std::string word{"abc"};
};
template <> struct glz::meta<CmpIntStrVarData> {
  static constexpr auto value =
    glz::object("target", &CmpIntStrVarData::target, "numstr", &CmpIntStrVarData::numstr, "word", &CmpIntStrVarData::word);
};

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

/** @brief 要素型 enum と列挙子名文字列リテラルの比較 */
enum class BindColor { red = 0, green = 1, blue = 2 };
struct BindEnumItem {
  BindColor color{BindColor::red};
};
template <> struct glz::meta<BindEnumItem> {
  static constexpr auto value = glz::object("color", &BindEnumItem::color);
};
struct BindEnumData {
  std::vector<BindEnumItem> items{{BindColor::red}, {BindColor::green}, {BindColor::blue}};
};
template <> struct glz::meta<BindEnumData> {
  static constexpr auto value = glz::object("items", &BindEnumData::items);
};

TEST_CASE("compare element enum with enumerator name literal", "[injamm][compare]") {
  BindEnumData d;
  auto r = injamm::engine<BindEnumData>("{{#items}}{{#if color == \"green\"}}G{{else}}-{{/if}}{{/items}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "-G-");

  auto r2 = injamm::engine<BindEnumData>("{{#items}}{{#if color == \"blue\"}}B{{else}}-{{/if}}{{/items}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "--B");
}

// ---- 型付き比較オペランド（v7）: float / 空文字 / inactive メタ / this / loop メタ ----

/** @brief 浮動小数リテラル RHS（{{#if price == 19.99}}） */
struct CmpFloatData {
  double price{19.99};
};
template <> struct glz::meta<CmpFloatData> {
  static constexpr auto value = glz::object("price", &CmpFloatData::price);
};

/** @brief 浮動小数フィールドと小数文字列変数の比較 */
struct CmpFloatStrData {
  double      price{1.5};
  std::string text{"1.5"};
};
template <> struct glz::meta<CmpFloatStrData> {
  static constexpr auto value = glz::object("price", &CmpFloatStrData::price, "text", &CmpFloatStrData::text);
};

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


/** @brief ドット付き base / フィルタ付きの .size 参照 */
struct DotSizeInfo {
  std::vector<std::string> tags{"a", "b"};
};
template <> struct glz::meta<DotSizeInfo> {
  static constexpr auto value = glz::object("tags", &DotSizeInfo::tags);
};
struct DotSizeItem {
  DotSizeInfo info{};
};
template <> struct glz::meta<DotSizeItem> {
  static constexpr auto value = glz::object("info", &DotSizeItem::info);
};
struct DotSizeData {
  std::vector<DotSizeItem> items{{}, {}};
  DotSizeInfo              info{};
};
template <> struct glz::meta<DotSizeData> {
  static constexpr auto value = glz::object("items", &DotSizeData::items, "info", &DotSizeData::info);
};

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

/** @brief ルート型にのみ実在する loop.foo の emit / if フォールバック */
struct RootOnlyLoopHolder {
  std::string foo{"ROOT"};
};
template <> struct glz::meta<RootOnlyLoopHolder> {
  static constexpr auto value = glz::object("foo", &RootOnlyLoopHolder::foo);
};
struct RootOnlyLoopData {
  std::vector<std::string> items{"a", "b"};
  RootOnlyLoopHolder       loop{};
};
template <> struct glz::meta<RootOnlyLoopData> {
  static constexpr auto value = glz::object("items", &RootOnlyLoopData::items, "loop", &RootOnlyLoopData::loop);
};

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

struct FlIntData {
  std::forward_list<int> fl{1, 2, 3};
};
template <> struct glz::meta<FlIntData> {
  static constexpr auto value = glz::object("fl", &FlIntData::fl);
};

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

/** @brief loop.* メタとユーザー定義フィールドの衝突ではメタが優先される */
struct MetaShadowItem {
  std::string index{"USER"};
};
template <> struct glz::meta<MetaShadowItem> {
  static constexpr auto value = glz::object("index", &MetaShadowItem::index);
};
struct MetaShadowGroup {
  std::vector<MetaShadowItem> elems{{}, {}};
};
template <> struct glz::meta<MetaShadowGroup> {
  static constexpr auto value = glz::object("elems", &MetaShadowGroup::elems);
};
struct MetaShadowData {
  std::vector<MetaShadowGroup> tags{
      MetaShadowGroup{},
      MetaShadowGroup{std::vector<MetaShadowItem>{MetaShadowItem{"A"}}},
  };
};
template <> struct glz::meta<MetaShadowData> {
  static constexpr auto value = glz::object("tags", &MetaShadowData::tags);
};

TEST_CASE("loop metadata wins over user field collision", "[injamm][loop][v7]") {
  MetaShadowData d;
  /** loop.parent.index は親メタ（0/1）、loop.index は現メタ、index はユーザーフィールド */
  auto r = injamm::engine<MetaShadowData>(
               "{{#tags}}{{#elems}}[{{loop.parent.index}}:{{loop.index}}:{{index}}]{{/elems}}{{/tags}}")
               .render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "[0:0:USER][0:1:USER][1:0:A]");
}

/** @brief 比較右辺の .size（{{#if qty == tags.size}}）— AOT 生成コードの ill-formed 回帰 */
struct CmpSizeRhsData {
  int                      qty{3};
  std::vector<std::string> tags{"a", "b", "c"};
};
template <> struct glz::meta<CmpSizeRhsData> {
  static constexpr auto value = glz::object("qty", &CmpSizeRhsData::qty, "tags", &CmpSizeRhsData::tags);
};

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


/** @brief optional LHS の比較（VM: 有効値を展開、AOT と同一規則） */
struct CmpOptData {
  std::optional<int>         opt{3};
  std::optional<std::string> os{"x"};
  std::optional<int>         empty{};
};
template <> struct glz::meta<CmpOptData> {
  static constexpr auto value = glz::object("opt", &CmpOptData::opt, "os", &CmpOptData::os, "empty", &CmpOptData::empty);
};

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

/** @brief unsigned フィールドの比較（符号混在で桁落ちしない） */
struct CmpUnsignedData {
  unsigned long long big{1ull << 63};  // long long では負になる値
  unsigned int       small{3};
  long long          zero{0};
  unsigned long long umax{~0ull};     // UINT64_MAX
};
template <> struct glz::meta<CmpUnsignedData> {
  static constexpr auto value = glz::object("big", &CmpUnsignedData::big, "small", &CmpUnsignedData::small,
                                            "zero", &CmpUnsignedData::zero, "umax", &CmpUnsignedData::umax);
};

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

/** @brief 極端に長い数値文字列が double の inf に飽和して真にならないこと */
struct CmpHugeStrData {
  std::string s;
};
template <> struct glz::meta<CmpHugeStrData> {
  static constexpr auto value = glz::object("s", &CmpHugeStrData::s);
};

TEST_CASE("compare huge numeric string is not infinity", "[injamm][compare][v7]") {
  CmpHugeStrData d{std::string(400, '9')};
  auto r = injamm::engine<CmpHugeStrData>("{{#if s > 0}}Y{{else}}N{{/if}}").render(d);
  REQUIRE(r.has_value());
  CHECK(*r == "N");  // 数値として解釈不能（inf 飽和）→ 比較は偽
}

/** @brief 指数表記・optional<u64>・符号混在の比較精度（VM/AOT/NTTP で同一規則） */
struct CmpWideData {
  unsigned long long                umax     = ~0ull;
  unsigned long long                umax2    = ~0ull - 1;
  std::optional<unsigned long long> opt_umax = ~0ull;
  double                            dmax     = 18446744073709551616.0;  // 2^64
  std::string                       smax     = "18446744073709551615";
  std::string                       smax2    = "18446744073709551614";
  long long                         lmin     = -9223372036854775807LL - 1;
  double                            ratio    = 15.0;
  double                            rounded_u64 = 12724082419301259838.0;
  std::string                       near_u64    = "12724082419301259838";
  BindColor                         color       = BindColor::red;
  bool                              flag     = false;
  int                               qty      = 3;
  std::vector<int>                  items{1, 2};
};
template <> struct glz::meta<CmpWideData> {
  static constexpr auto value = glz::object("umax", &CmpWideData::umax, "umax2", &CmpWideData::umax2,
                                            "opt_umax", &CmpWideData::opt_umax, "dmax", &CmpWideData::dmax,
                                            "smax", &CmpWideData::smax, "smax2", &CmpWideData::smax2,
                                            "lmin", &CmpWideData::lmin, "ratio", &CmpWideData::ratio,
                                            "rounded_u64", &CmpWideData::rounded_u64, "near_u64", &CmpWideData::near_u64,
                                            "color", &CmpWideData::color,
                                            "flag", &CmpWideData::flag, "qty", &CmpWideData::qty,
                                            "items", &CmpWideData::items);
};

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
  check("{{#if near_u64 == 12724082419301259838.0}}Y{{else}}N{{/if}}", "N");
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

/** @brief 要素とルートが同名フィールドを持つ場合に root.X が要素で影にならないこと */
struct RootShadowItem {
  std::string              name{"item"};
  std::vector<std::string> tags{"it"};
};
struct RootShadowData {
  std::vector<RootShadowItem> items{{}, {}};
  std::string                 name{"root"};
  std::vector<std::string>    tags{"rt"};
};
template <> struct glz::meta<RootShadowItem> {
  static constexpr auto value = glz::object("name", &RootShadowItem::name, "tags", &RootShadowItem::tags);
};
template <> struct glz::meta<RootShadowData> {
  static constexpr auto value = glz::object("items", &RootShadowData::items, "name", &RootShadowData::name,
                                            "tags", &RootShadowData::tags);
};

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
