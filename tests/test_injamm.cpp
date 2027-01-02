#include "injamm.hpp"
#include "injamm/bytecode_debug.hpp"
#include "injamm/bytecode_exec.hpp"
#include "injamm/bytecode_io.hpp"
#include "injamm/types.hpp"
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <climits>
#include <cstring>
#include <thread>
#include <forward_list>
#include <glaze/glaze.hpp>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <tuple>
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

namespace {
/** @brief constexpr 評価で html_escape_into の append を検証する固定長バッファ */
struct EscapeConstexprBuffer {
  char        data[128]{};
  std::size_t size = 0;

  constexpr void append(std::string_view sv) {
    for (char c : sv) data[size++] = c;
  }

  constexpr void append(char const* p, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) data[size++] = p[i];
  }
};

constexpr bool html_escape_constexpr_ok() {
  EscapeConstexprBuffer buf;
  if (!injamm::detail::html_escape_into(buf, "a<b&c\"d'e>")) return false;
  return std::string_view{buf.data, buf.size} == "a&lt;b&amp;c&quot;d&#x27;e&gt;";
}

static_assert(html_escape_constexpr_ok());
} // namespace

TEST_CASE("html escape chunk boundary special characters", "[injamm][escape]") {
  auto const check = [](std::string_view src) {
    std::string expected;
    std::string actual;
    expected.reserve(src.size() * 6);
    actual.reserve(src.size() * 6);
    REQUIRE(injamm::detail::html_escape_scalar(expected, src));
    REQUIRE(injamm::detail::html_escape_into(actual, src));
    REQUIRE(actual == expected);
  };

  check(std::string_view{});
  check("");
  for (std::size_t len = 0; len <= 130; ++len) {
    check(std::string(len, 'b'));
  }

  constexpr std::size_t        boundary_lengths[] = {0, 1, 2, 7, 8, 15, 16, 17, 31, 32, 33, 47, 48, 49, 63, 64, 65, 70, 80};
  constexpr std::string_view   specials         = "<>&\"'";
  constexpr std::size_t        pair_positions[] = {0, 1, 15, 16, 17, 31, 32, 33, 47, 48, 49, 63, 64, 65, 70};
  for (std::size_t const len : boundary_lengths) {
    std::string all_special(len, 'b');
    for (std::size_t i = 0; i < len; ++i) all_special[i] = specials[i % specials.size()];
    check(all_special);

    for (char const c : specials) {
      for (std::size_t pos = 0; pos < len; ++pos) {
        std::string src(len, 'a');
        src[pos] = c;
        check(src);
      }
    }
    for (std::size_t const p : pair_positions) {
      if (p >= len) continue;
      for (std::size_t const q : pair_positions) {
        if (q >= len) continue;
        std::string src(len, 'a');
        src[p] = '<';
        src[q] = '\'';
        check(src);
      }
    }
  }

  std::string prefixed = "PRE";
  REQUIRE(injamm::detail::html_escape_into(prefixed, "a<b"));
  REQUIRE(prefixed == "PREa&lt;b");
}

TEST_CASE("simd case and HTML escape all 256 byte values", "[injamm][escape][simd]") {
  std::string src(256, '\0');
  for (int i = 0; i < 256; ++i) src[static_cast<std::size_t>(i)] = static_cast<char>(i);

  std::string upper(256, '\0');
  std::string lower(256, '\0');
  injamm::detail::simd_case_range<true>(src.data(), upper.data(), src.size());
  injamm::detail::simd_case_range<false>(src.data(), lower.data(), src.size());
  for (int i = 0; i < 256; ++i) {
    auto const  c = static_cast<unsigned char>(i);
    char const  eu = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 32) : static_cast<char>(c);
    char const  el = (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : static_cast<char>(c);
    REQUIRE(upper[static_cast<std::size_t>(i)] == eu);
    REQUIRE(lower[static_cast<std::size_t>(i)] == el);
  }

  std::string escaped;
  std::string escaped_scalar;
  REQUIRE(injamm::detail::html_escape_into(escaped, src));
  REQUIRE(injamm::detail::html_escape_scalar(escaped_scalar, src));
  REQUIRE(escaped == escaped_scalar);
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

TEST_CASE("bc_at_var_raw_and_filtered", "[injamm]") {
  BcUsersData data;
  data.users.push_back(BcUser{"a", 1});
  data.users.push_back(BcUser{"b", 2});
  data.users.push_back(BcUser{"c", 3});
  {
    auto bc = injamm::engine<BcUsersData>("{{#users}}{{{loop.index}}}/{{&loop.index1}}/{{{loop.size}}}/{{&loop.size}};{{/users}}");
    auto r  = bc.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "0/1/3/3;1/2/3/3;2/3/3/3;");
  }
  {
    auto bc = injamm::engine<BcUsersData>("{{#users}}{{loop.index | add(1)}}:{{loop.size | add(10)}}:{{loop.is_first | upper}};{{/users}}");
    auto r  = bc.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "1:13:TRUE;2:13:FALSE;3:13:FALSE;");
  }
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

TEST_CASE("filter: upper/lower SIMD boundary lengths", "[filter]") {
  std::string chars;
  for (int i = 0; i < 80; ++i) chars.push_back(static_cast<char>(' ' + (i % 95)));
  auto up = injamm::engine<BcUser>("{{{name | upper}}}");
  auto lo = injamm::engine<BcUser>("{{{name | lower}}}");
  for (std::size_t len = 0; len <= 70; ++len) {
    BcUser      data{chars.substr(0, len), 0};
    std::string exp_up = data.name;
    std::string exp_lo = data.name;
    for (auto& c : exp_up)
      if (c >= 'a' && c <= 'z') c -= 32;
    for (auto& c : exp_lo)
      if (c >= 'A' && c <= 'Z') c += 32;
    auto ru = up.render(data);
    REQUIRE(ru);
    REQUIRE(*ru == exp_up);
    auto rl = lo.render(data);
    REQUIRE(rl);
    REQUIRE(*rl == exp_lo);
  }
}

TEST_CASE("filter: upper/lower SIMD non-ASCII and boundary bytes", "[filter]") {
  std::string all;
  for (int i = 0; i < 256; ++i) all.push_back(static_cast<char>(i));
  std::string mixed = all + "\xE3\x83\x86\xE3\x82\xB9\xE3\x83\x88 \xC1\xE1 @[`{~\x7F";
  auto up = injamm::engine<BcUser>("{{{name | upper}}}");
  auto lo = injamm::engine<BcUser>("{{{name | lower}}}");
  for (std::size_t len : {0uz, 1uz, 15uz, 16uz, 17uz, 31uz, 32uz, 33uz, 47uz, 48uz, 49uz, 63uz, 64uz, 65uz, mixed.size()}) {
    BcUser      data{mixed.substr(0, len), 0};
    std::string exp_up = data.name;
    std::string exp_lo = data.name;
    for (auto& c : exp_up)
      if (static_cast<unsigned char>(c) >= 'a' && static_cast<unsigned char>(c) <= 'z') c = static_cast<char>(c - 32);
    for (auto& c : exp_lo)
      if (static_cast<unsigned char>(c) >= 'A' && static_cast<unsigned char>(c) <= 'Z') c = static_cast<char>(c + 32);
    auto ru = up.render(data);
    REQUIRE(ru);
    REQUIRE(*ru == exp_up);
    auto rl = lo.render(data);
    REQUIRE(rl);
    REQUIRE(*rl == exp_lo);
  }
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

TEST_CASE("filter: json string", "[filter][json]") {
  BcUser data{"a\"b<c>", 42};
  auto   bc     = injamm::engine<BcUser>("{{{name | json}}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "\"a\\\"b<c>\"");
}

TEST_CASE("filter: json vector", "[filter][json]") {
  BcUsersData data{{{"A", 1}, {"B", 2}}};
  auto        bc     = injamm::engine<BcUsersData>("{{{users | json}}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "[{\"name\":\"A\",\"age\":1},{\"name\":\"B\",\"age\":2}]");
}

/** @brief json フィルタの char* / optional 経路テスト用データ */
struct BcJsonOptionalData {
  const char*                cp  = nullptr;
  std::optional<const char*> ocp;
  std::optional<std::string> osp;
};

template <>
struct glz::meta<BcJsonOptionalData> {
  static constexpr auto value = glz::object("cp", &BcJsonOptionalData::cp, "ocp", &BcJsonOptionalData::ocp,
                                            "osp", &BcJsonOptionalData::osp);
};

TEST_CASE("filter: json const char pointer", "[filter][json]") {
  BcJsonOptionalData data{};
  auto               bc = injamm::engine<BcJsonOptionalData>("{{{cp | json}}}");

  data.cp    = "a\"b";
  auto quote = bc.render(data);
  REQUIRE(quote);
  REQUIRE(*quote == "\"a\\\"b\"");

  data.cp    = nullptr;
  auto nullp = bc.render(data);
  REQUIRE(nullp);
  REQUIRE(*nullp == "null");
}

TEST_CASE("filter: json optional", "[filter][json]") {
  BcJsonOptionalData data{};
  auto               bc = injamm::engine<BcJsonOptionalData>("{{{ocp | json}}}");

  data.ocp      = std::optional<const char*>{nullptr};
  auto null_opt = bc.render(data);
  REQUIRE(null_opt);
  REQUIRE(*null_opt == "null");

  data.ocp        = std::nullopt;
  auto disengaged = bc.render(data);
  REQUIRE(disengaged);
  REQUIRE(*disengaged == "null");

  data.ocp    = std::optional<const char*>("xyz");
  auto value  = bc.render(data);
  REQUIRE(value);
  REQUIRE(*value == "\"xyz\"");

  auto bc_str = injamm::engine<BcJsonOptionalData>("{{{osp | json}}}");
  data.osp    = std::nullopt;
  auto null_s = bc_str.render(data);
  REQUIRE(null_s);
  REQUIRE(*null_s == "null");

  data.osp   = std::string{"ov"};
  auto str   = bc_str.render(data);
  REQUIRE(str);
  REQUIRE(*str == "\"ov\"");
}

TEST_CASE("filter: string literal with format filter", "[filter][format]") {
  BcUser data{"hello", 42};
  auto   bc     = injamm::engine<BcUser>("{{ \"abc\" | format(\"<5\") }}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "abc  ");
}

TEST_CASE("filter: string literal with json filter", "[filter][json]") {
  BcUser data{"hello", 42};
  auto   bc     = injamm::engine<BcUser>("{{{ \"abc\" | json }}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(result->find("abc") != std::string::npos);
}

TEST_CASE("filter: string literal invalid format returns invalid_format", "[filter][format][error]") {
  BcUser data{"hello", 42};
  auto   bc     = injamm::engine<BcUser>("{{ \"abc\" | format(\".2c\") }}");
  auto   result = bc.render(data);
  REQUIRE_FALSE(result);
  REQUIRE(result.error().ec == injamm::error_code::invalid_format);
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

TEST_CASE("filter: pluralize decimal and trailing garbage", "[filter][pluralize]") {
  {
    BcFloatData data{1.5};
    auto        bc = injamm::engine<BcFloatData>("{{value | pluralize(\"item\", \"items\")}}");
    auto        r  = bc.render(data);
    REQUIRE(r);
    REQUIRE(*r == "items");
  }
  {
    BcFloatData data{1.0};
    auto        bc = injamm::engine<BcFloatData>("{{value | pluralize(\"item\", \"items\")}}");
    auto        r  = bc.render(data);
    REQUIRE(r);
    REQUIRE(*r == "item");
  }
  {
    BcUser data{"1abc", 0};
    auto   bc = injamm::engine<BcUser>("{{name | pluralize(\"item\", \"items\")}}");
    auto   r  = bc.render(data);
    REQUIRE(r);
    REQUIRE(*r == "1abc");
  }
  {
    BcUser data{"1.0", 0};
    auto   bc = injamm::engine<BcUser>("{{name | pluralize(\"item\", \"items\")}}");
    auto   r  = bc.render(data);
    REQUIRE(r);
    REQUIRE(*r == "item");
  }
  {
    BcUser inf{"inf", 0};
    auto   bc = injamm::engine<BcUser>("{{name | pluralize(\"item\", \"items\")}}");
    auto   r  = bc.render(inf);
    REQUIRE(r);
    REQUIRE(*r == "inf");
    auto nan = bc.render(BcUser{"nan", 0});
    REQUIRE(nan);
    REQUIRE(*nan == "nan");
  }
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

TEST_CASE("filter: substr zero length", "[filter]") {
  BcUser data{"abcdef", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | substr(2,0)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "");
}

TEST_CASE("filter: substr huge length saturates", "[filter]") {
  BcUser data{"abcdef", 30};
  auto   bc     = injamm::engine<BcUser>("{{name | substr(1,2147483647)}}");
  auto   result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "bcdef");
}

TEST_CASE("filter: substr negative length and boundaries", "[filter]") {
  BcUser data{"abcdef", 30};

  auto neg_bc = injamm::engine<BcUser>("{{name | substr(2,-1)}}");
  auto neg    = neg_bc.render(data);
  REQUIRE(neg);
  REQUIRE(*neg == "cdef");

  auto space_bc = injamm::engine<BcUser>("{{name | substr(1, -1)}}");
  auto space    = space_bc.render(data);
  REQUIRE(space);
  REQUIRE(*space == "bcdef");

  auto min_bc = injamm::engine<BcUser>("{{name | substr(1,-2147483648)}}");
  auto min_ln = min_bc.render(data);
  REQUIRE(min_ln);
  REQUIRE(*min_ln == "bcdef");

  auto one_bc = injamm::engine<BcUser>("{{name | substr(2)}}");
  auto one    = one_bc.render(data);
  REQUIRE(one);
  REQUIRE(*one == "cdef");

  auto empty_bc = injamm::engine<BcUser>("{{name | substr(0)}}");
  auto empty    = empty_bc.render(BcUser{"", 0});
  REQUIRE(empty);
  REQUIRE(*empty == "");

  auto end_bc = injamm::engine<BcUser>("{{name | substr(6)}}");
  auto end    = end_bc.render(data);
  REQUIRE(end);
  REQUIRE(*end == "");

  auto zero_bc = injamm::engine<BcUser>("{{name | substr(0,0)}}");
  auto zero    = zero_bc.render(data);
  REQUIRE(zero);
  REQUIRE(*zero == "");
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

TEST_CASE("int_filter: eq decimal does not truncate", "[int_filter]") {
  BcFloatData data{1.9};
  auto        bc     = injamm::engine<BcFloatData>("{{value | eq(1)}}");
  auto        result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "false");

  data = BcFloatData{1e30};
  auto result2 = bc.render(data);
  REQUIRE(result2);
  REQUIRE(*result2 == "false");

  auto str_bc  = injamm::engine<BcUser>("{{name | eq(1)}}");
  auto eq_one  = str_bc.render(BcUser{"1.0", 0});
  REQUIRE(eq_one);
  REQUIRE(*eq_one == "true");

  auto exp_bc  = injamm::engine<BcUser>("{{name | eq(100)}}");
  auto exp_top = exp_bc.render(BcUser{"1e2", 0});
  REQUIRE(exp_top);
  REQUIRE(*exp_top == "true");

  auto big_bc  = injamm::engine<BcUser>("{{name | eq(1)}}");
  auto big     = big_bc.render(BcUser{"1e30", 0});
  REQUIRE(big);
  REQUIRE(*big == "false");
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

TEST_CASE("int_filter: add/sub/mul overflow saturates", "[int_filter]") {
  BcLlData max_v{LLONG_MAX};
  BcLlData min_v{LLONG_MIN};
  {
    auto bc = injamm::engine<BcLlData>("{{val | add(1)}}");
    auto r  = bc.render(max_v);
    REQUIRE(r);
    REQUIRE(*r == "9223372036854775807");
    auto r2 = bc.render(BcLlData{LLONG_MIN});
    REQUIRE(r2);
    REQUIRE(*r2 == "-9223372036854775807");
  }
  {
    auto bc = injamm::engine<BcLlData>("{{val | add(-1)}}");
    auto r  = bc.render(min_v);
    REQUIRE(r);
    REQUIRE(*r == "-9223372036854775808");
  }
  {
    auto bc = injamm::engine<BcLlData>("{{val | sub(1)}}");
    auto r  = bc.render(min_v);
    REQUIRE(r);
    REQUIRE(*r == "-9223372036854775808");
  }
  {
    auto bc = injamm::engine<BcLlData>("{{val | sub(-1)}}");
    auto r  = bc.render(max_v);
    REQUIRE(r);
    REQUIRE(*r == "9223372036854775807");
  }
  {
    auto bc = injamm::engine<BcLlData>("{{val | mul(2)}}");
    auto r  = bc.render(max_v);
    REQUIRE(r);
    REQUIRE(*r == "9223372036854775807");
    auto r2 = bc.render(min_v);
    REQUIRE(r2);
    REQUIRE(*r2 == "-9223372036854775808");
  }
  {
    auto bc = injamm::engine<BcLlData>("{{val | mul(-1)}}");
    auto r  = bc.render(min_v);
    REQUIRE(r);
    REQUIRE(*r == "9223372036854775807");
  }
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

TEST_CASE("bc_if_filter_negated", "[if_filter]") {
  auto     bc = injamm::engine<BcIfData>("{{#if !age | eq(25)}}YES{{else}}NO{{/if}}");
  BcIfData yes_data{"test", 26};
  auto     r1 = bc.render(yes_data);
  REQUIRE(r1.has_value());
  REQUIRE(*r1 == "YES");
  BcIfData no_data{"test", 25};
  auto     r2 = bc.render(no_data);
  REQUIRE(r2.has_value());
  REQUIRE(*r2 == "NO");

  auto     bc_noelse = injamm::engine<BcIfData>("{{#if !age | eq(25)}}YES{{/if}}");
  auto     r3        = bc_noelse.render(yes_data);
  REQUIRE(r3.has_value());
  REQUIRE(*r3 == "YES");
  auto     r4        = bc_noelse.render(no_data);
  REQUIRE(r4.has_value());
  REQUIRE(*r4 == "");

  auto     bc_str = injamm::engine<BcIfData>("{{#if !name | upper}}YES{{else}}NO{{/if}}");
  BcIfData empty_name{"", 0};
  auto     r5 = bc_str.render(empty_name);
  REQUIRE(r5.has_value());
  REQUIRE(*r5 == "YES");
  BcIfData nonempty_name{"abc", 0};
  auto     r6 = bc_str.render(nonempty_name);
  REQUIRE(r6.has_value());
  REQUIRE(*r6 == "NO");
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

TEST_CASE("filter limits: round/pad/zerofill/precision clamp", "[filter][limits]") {
  {
    BcFloatData data{1.23};
    auto        bc = injamm::engine<BcFloatData>("{{value | round(309)}}");
    auto        r  = bc.render(data);
    REQUIRE(r);
    REQUIRE(r->size() == 32);
    REQUIRE(r->starts_with("1.2"));
    REQUIRE(r->find("nan") == std::string::npos);
    auto bc31 = injamm::engine<BcFloatData>("{{value | round(31)}}");
    auto r31  = bc31.render(data);
    REQUIRE(r31);
    REQUIRE(*r31 == *r);
    auto bc_huge = injamm::engine<BcFloatData>("{{value | round(2147483647)}}");
    auto r_huge  = bc_huge.render(data);
    REQUIRE(r_huge);
    REQUIRE(*r_huge == *r);
  }
  {
    BcFloatData data{1.23};
    auto        bc = injamm::engine<BcFloatData>("{{value | round(-1)}}");
    auto        r  = bc.render(data);
    REQUIRE(r);
    REQUIRE(*r == "1");
  }
  {
    BcFloatData data{1.23};
    auto        bc = injamm::engine<BcFloatData>("{{value | precision(-1)}}");
    auto        r  = bc.render(data);
    REQUIRE(r);
    REQUIRE(*r == "1");
  }
  {
    BcFloatData data{1.23};
    auto        bc = injamm::engine<BcFloatData>("{{value | precision(2147483647)}}");
    auto        r  = bc.render(data);
    REQUIRE(r);
    REQUIRE(r->size() == 32);
    REQUIRE(r->starts_with("1.2"));
  }
  {
    BcFloatData data{1e290};
    auto        bc = injamm::engine<BcFloatData>("{{value | round(30)}}");
    auto        r  = bc.render(data);
    REQUIRE(r);
    REQUIRE(r->size() > 300);
    REQUIRE(r->find("inf") == std::string::npos);
    REQUIRE(r->ends_with(std::string(30, '0')));
  }
  {
    BcUser data{"x", 1};
    auto   bc = injamm::engine<BcUser>("{{name | pad(2147483647)}}");
    auto   r  = bc.render(data);
    REQUIRE(r);
    REQUIRE(r->size() == 100000);
    REQUIRE((*r)[0] == 'x');
    REQUIRE((*r)[99999] == ' ');
    auto bc_bound = injamm::engine<BcUser>("{{name | pad(100001)}}");
    auto r_bound  = bc_bound.render(data);
    REQUIRE(r_bound);
    REQUIRE(r_bound->size() == 100000);
    auto bc_neg = injamm::engine<BcUser>("{{name | pad(-1)}}");
    auto r_neg  = bc_neg.render(data);
    REQUIRE(r_neg);
    REQUIRE(*r_neg == "x");
  }
  {
    BcIfData data{"x", 42};
    auto     bc = injamm::engine<BcIfData>("{{age | zerofill(2147483647)}}");
    auto     r  = bc.render(data);
    REQUIRE(r);
    REQUIRE(r->size() == 100000);
    REQUIRE(r->ends_with("42"));
    REQUIRE((*r)[0] == '0');
    auto bc_bound = injamm::engine<BcIfData>("{{age | zerofill(100001)}}");
    auto r_bound  = bc_bound.render(data);
    REQUIRE(r_bound);
    REQUIRE(r_bound->size() == 100000);
    auto bc_neg = injamm::engine<BcIfData>("{{age | zerofill(-1)}}");
    auto r_neg  = bc_neg.render(data);
    REQUIRE(r_neg);
    REQUIRE(*r_neg == "42");
  }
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

TEST_CASE("bc_at_key_raw_and_filtered", "[injamm]") {
  BcMapIntData data;
  data.values.emplace("<a>", 1);
  data.values.emplace("b", 2);
  {
    auto bc = injamm::engine<BcMapIntData>("{{#values}}{{{loop.key}}}:{{this}};{{/values}}");
    auto r  = bc.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "<a>:1;b:2;");
  }
  {
    auto bc = injamm::engine<BcMapIntData>("{{#values}}{{loop.key | upper}}={{this}};{{/values}}");
    auto r  = bc.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "&lt;A&gt;=1;B=2;");
  }
}

TEST_CASE("filter: json map", "[filter][json]") {
  BcMapIntData data{{{"a", 1}, {"b", 2}}};
  auto         bc     = injamm::engine<BcMapIntData>("{{{values | json}}}");
  auto         result = bc.render(data);
  REQUIRE(result);
  REQUIRE(*result == "{\"a\":1,\"b\":2}");
}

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

TEST_CASE("if_compare_rhs_string_literal_ignores_embedded_operators", "[injamm][compare]") {
  BcUser data{"a", 0};
  auto   r1 = injamm::engine<BcUser>("{{#if name < \"a==b\"}}Y{{else}}N{{/if}}").render(data);
  REQUIRE(r1.has_value());
  CHECK(*r1 == "Y");

  auto r2 = injamm::engine<BcUser>("{{#if name < \"a>=b\"}}Y{{else}}N{{/if}}").render(data);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "Y");

  auto r3 = injamm::engine<BcUser>("{{#if name == \"a==b\"}}Y{{else}}N{{/if}}").render(data);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "N");

  auto r4 = injamm::engine<BcUser>("{{#if name == \"a||b\"}}Y{{else}}N{{/if}}").render(data);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "N");

  auto r5 = injamm::engine<BcUser>("{{#if name == \"a&&b\"}}Y{{else}}N{{/if}}").render(data);
  REQUIRE(r5.has_value());
  CHECK(*r5 == "N");

  BcVarRhsData ord{0, 0, "x", "y"};
  auto r6 = injamm::engine<BcVarRhsData>("{{#if a < b}}Y{{else}}N{{/if}}").render(ord);
  REQUIRE(r6.has_value());
  CHECK(*r6 == "Y");
  auto r7 = injamm::engine<BcVarRhsData>("{{#if b <= a}}Y{{else}}N{{/if}}").render(ord);
  REQUIRE(r7.has_value());
  CHECK(*r7 == "N");
}

TEST_CASE("if_compare_rhs_string_literal_true_and_escape_cases", "[injamm][compare]") {
  BcUser eq_lit{"a==b", 0};
  auto   r1 = injamm::engine<BcUser>("{{#if name == \"a==b\"}}Y{{else}}N{{/if}}").render(eq_lit);
  REQUIRE(r1.has_value());
  CHECK(*r1 == "Y");

  BcUser other{"x", 0};
  auto   r2 = injamm::engine<BcUser>("{{#if name != \"a==b\"}}Y{{else}}N{{/if}}").render(other);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "Y");

  BcUser or_lit{"a||b", 0};
  auto   r3 = injamm::engine<BcUser>("{{#if name == \"a||b\"}}Y{{else}}N{{/if}}").render(or_lit);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "Y");

  BcUser and_lit{"a&&b", 0};
  auto   r4 = injamm::engine<BcUser>("{{#if name == \"a&&b\"}}Y{{else}}N{{/if}}").render(and_lit);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "Y");

  BcUser escaped_quote{"a\"==b", 0};
  auto   r5 = injamm::engine<BcUser>("{{#if name == \"a\\\"==b\"}}Y{{else}}N{{/if}}").render(escaped_quote);
  REQUIRE(r5.has_value());
  CHECK(*r5 == "Y");
  auto r6 = injamm::engine<BcUser>("{{#if name < \"a\\\"==z\"}}Y{{else}}N{{/if}}").render(BcUser{"a", 0});
  REQUIRE(r6.has_value());
  CHECK(*r6 == "Y");

  BcUser escaped_backslash{"a\\", 0};
  auto   r7 = injamm::engine<BcUser>("{{#if name == \"a\\\\\"}}Y{{else}}N{{/if}}").render(escaped_backslash);
  REQUIRE(r7.has_value());
  CHECK(*r7 == "Y");
}

TEST_CASE("if_string_order_boundaries_and_root_prefix_literal", "[injamm][compare]") {
  BcUser a{"a", 0};
  auto   lt = injamm::engine<BcUser>("{{#if name < \"a\"}}Y{{else}}N{{/if}}").render(a);
  REQUIRE(lt.has_value());
  CHECK(*lt == "N");
  auto le = injamm::engine<BcUser>("{{#if name <= \"a\"}}Y{{else}}N{{/if}}").render(a);
  REQUIRE(le.has_value());
  CHECK(*le == "Y");
  auto gt = injamm::engine<BcUser>("{{#if name > \"a\"}}Y{{else}}N{{/if}}").render(a);
  REQUIRE(gt.has_value());
  CHECK(*gt == "N");
  auto ge = injamm::engine<BcUser>("{{#if name >= \"a\"}}Y{{else}}N{{/if}}").render(a);
  REQUIRE(ge.has_value());
  CHECK(*ge == "Y");

  BcVarRhsData numeric_strings{0, 0, "10", "2"};
  auto         lex = injamm::engine<BcVarRhsData>("{{#if a < b}}Y{{else}}N{{/if}}").render(numeric_strings);
  REQUIRE(lex.has_value());
  CHECK(*lex == "Y");

  BcUser root_literal{"root.b", 0};
  auto   rl = injamm::engine<BcUser>("{{#if name == \"root.b\"}}Y{{else}}N{{/if}}").render(root_literal);
  REQUIRE(rl.has_value());
  CHECK(*rl == "Y");
}

TEST_CASE("if_compare_binding_string_order", "[injamm][compare]") {
  BcParty party{{"a", "b"}, {{"m"}}, "P"};
  auto    r = injamm::engine<BcParty>("{{#guests}}{{#if guests < \"b\"}}Y{{else}}N{{/if}}{{/guests}}").render(party);
  REQUIRE(r.has_value());
  CHECK(*r == "YN");
  auto ra = injamm::engine<BcParty>(
      "{{#guests}}{{#members}}{{#if guests < \"b\"}}Y{{else}}N{{/if}}{{/members}}{{/guests}}").render(party);
  REQUIRE(ra.has_value());
  CHECK(*ra == "YN");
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

TEST_CASE("filter_replace_args_comma_in_quotes", "[injamm][filter]") {
  {
    BcUser data{"a,b,c", 30};
    auto   bc = injamm::engine<BcUser>(R"({{name | replace(",", ";")}})");
    auto   r  = bc.render(data);
    REQUIRE(r.has_value());
    CHECK(*r == "a;b;c");
  }
  {
    BcUser data{"a;b", 30};
    auto   bc = injamm::engine<BcUser>(R"({{name | replace(";", ",")}})");
    auto   r  = bc.render(data);
    REQUIRE(r.has_value());
    CHECK(*r == "a,b");
  }
  {
    BcUser data{"don't stop", 30};
    auto   bc = injamm::engine<BcUser>("{{name | replace(don't, do not)}}");
    auto   r  = bc.render(data);
    REQUIRE(r.has_value());
    CHECK(*r == "do not stop");
  }
}

TEST_CASE("filter_pluralize_args_comma_in_quotes", "[injamm][filter]") {
  {
    BcLlData data{2};
    auto     bc = injamm::engine<BcLlData>(R"({{val | pluralize("a,b", "c,d")}})");
    auto     r  = bc.render(data);
    REQUIRE(r.has_value());
    CHECK(*r == "c,d");
  }
  {
    BcLlData data{1};
    auto     bc = injamm::engine<BcLlData>(R"({{val | pluralize("a,b", "c,d")}})");
    auto     r  = bc.render(data);
    REQUIRE(r.has_value());
    CHECK(*r == "a,b");
  }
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

TEST_CASE("loop_parent_raw_and_filtered", "[injamm][loop]") {
  BcNestedLoopData data{.groups = {{.items = {1, 2}}, {.items = {3}}}};
  auto             bc = injamm::engine<BcNestedLoopData>(
      "{{#groups}}{{#items}}{{{loop.parent.index}}}{{loop.parent.index1 | add(1)}}[{{loop.parent.key | upper}}];{{/items}}{{/groups}}");
  auto r = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "02[];02[];13[];");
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

struct FilterLimitData {
  std::string name{"a|b"};
  std::string empty;
  std::vector<int> items{1, 2};
};

TEST_CASE("VM and NTTP enforce the four-filter limit", "[filter][parity]") {
  FilterLimitData data;
  auto check = [&]<injamm::fixed_string Tmpl>(std::optional<std::string_view> expected) {
    auto vm = injamm::engine<FilterLimitData>(Tmpl.data).render(data);
    auto ct = injamm::render<Tmpl>(data);
    for (auto const* result : {&vm, &ct}) {
      if (expected) {
        REQUIRE(result->has_value());
        CHECK(**result == *expected);
      } else {
        REQUIRE_FALSE(result->has_value());
        CHECK(result->error().ec == injamm::error_code::syntax_error);
        CHECK(result->error().custom_error_message == "too many filters");
      }
    }
  };
  check.operator()<R"({{name | upper | lower | upper | replace("|", "-")}})">("A-B");
  check.operator()<R"({{#if name | upper | lower | upper | replace("|", "-")}}yes{{/if}})">("yes");
  check.operator()<R"({{#if name | upper | lower | upper | replace("||", "-")}}yes{{/if}})">("yes");
  check.operator()<"{{#if name || name | upper | lower | upper}}yes{{/if}}">("yes");
  check.operator()<"{{#if empty || name | upper | lower | upper}}yes{{/if}}">("yes");
  check.operator()<"{{#if empty || empty | upper | lower | upper}}yes{{/if}}">("");
  check.operator()<"{{#if name || name | upper | lower | upper | trim}}yes{{/if}}">("yes");
  check.operator()<"{{#if name && name | upper | lower | upper | trim}}yes{{/if}}">("yes");
  check.operator()<"{{#items | reverse | reverse | reverse | take(1)}}{{this}}{{/items}}">("2");
  check.operator()<"{{name | upper | lower | upper | lower | upper}}">(std::nullopt);
  check.operator()<"{{{name | upper | lower | upper | lower | upper}}}">(std::nullopt);
  check.operator()<"{{#if name | upper | lower | upper | lower | upper}}yes{{/if}}">(std::nullopt);
  check.operator()<"{{#if !name | upper | lower | upper | lower | upper}}yes{{/if}}">(std::nullopt);
  check.operator()<"{{#if name || name | upper | lower | upper | lower | upper}}yes{{/if}}">(std::nullopt);
  check.operator()<"{{#if name && name | upper | lower | upper | lower | upper}}yes{{/if}}">(std::nullopt);
  check.operator()<"{{#items | reverse | reverse | reverse | reverse | take(1)}}{{this}}{{/items}}">(std::nullopt);
  check.operator()<"{{&name | upper | lower | upper | lower | upper}}">(std::nullopt);
}

struct BcReflectSub {
  std::string first{"one"};
  int         count{2};
  bool        enabled{true};
  double      ratio{1.5};
  std::string last{"end"};
};
template <>
struct glz::meta<BcReflectSub> {
  static constexpr auto value = glz::object("first", &BcReflectSub::first, "count", &BcReflectSub::count,
                                            "enabled", &BcReflectSub::enabled, "ratio", &BcReflectSub::ratio,
                                            "last", &BcReflectSub::last);
};

struct BcEmptyReflect {};
template <>
struct glz::meta<BcEmptyReflect> {
  static constexpr auto value = glz::object();
};

struct BcIterReflect {
  using value_type = std::string;
  std::vector<std::string> elems{"a", "b", "c"};
  std::string              label{"L"};
  auto                     begin() const { return elems.begin(); }
  auto                     end() const { return elems.end(); }
};
template <>
struct glz::meta<BcIterReflect> {
  static constexpr auto value = glz::object("elems", &BcIterReflect::elems, "label", &BcIterReflect::label);
};

struct BcVecReflect {
  using value_type = std::string;
  std::vector<std::string> elems{"x", "y", "z"};
  std::string              label{"V"};
  auto                     begin() const { return elems.begin(); }
  auto                     end() const { return elems.end(); }
  auto                     size() const { return elems.size(); }
  bool                     empty() const { return elems.empty(); }
  auto const&              operator[](std::size_t i) const { return elems[i]; }
};
template <>
struct glz::meta<BcVecReflect> {
  static constexpr auto value = glz::object("elems", &BcVecReflect::elems, "label", &BcVecReflect::label);
};

struct BcReflectSectionData {
  BcReflectSub    sub;
  BcEmptyReflect  empty;
  BcIterReflect   iter;
  BcVecReflect    vec;
};
template <>
struct glz::meta<BcReflectSectionData> {
  static constexpr auto value = glz::object("sub", &BcReflectSectionData::sub, "empty", &BcReflectSectionData::empty,
                                            "iter", &BcReflectSectionData::iter, "vec", &BcReflectSectionData::vec);
};

TEST_CASE("reflectable struct and iterable-reflectable section parity", "[struct][parity]") {
  BcReflectSectionData const d;
  auto check_vm = [&](std::string_view tmpl, BcReflectSectionData const& data, std::string_view expected) {
    auto r = injamm::engine<BcReflectSectionData>(std::string(tmpl)).render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == expected);
  };
  auto check_ct = [&]<injamm::fixed_string Tmpl>(BcReflectSectionData const& data, std::string_view expected) {
    auto r = injamm::render<Tmpl>(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == expected);
  };

  check_vm("{{#sub}}{{loop.key}}={{this}};{{/sub}}", d, "first=one;count=2;enabled=true;ratio=1.5;last=end;");
  check_ct.operator()<"{{#sub}}{{loop.key}}={{this}};{{/sub}}">(
      d, "first=one;count=2;enabled=true;ratio=1.5;last=end;");

  check_vm("{{#sub}}{{loop.index}}/{{loop.size}}:{{loop.key | upper}}={{this}};{{/sub}}", d,
           "0/5:FIRST=one;1/5:COUNT=2;2/5:ENABLED=true;3/5:RATIO=1.5;4/5:LAST=end;");
  check_ct.operator()<"{{#sub}}{{loop.index}}/{{loop.size}}:{{loop.key | upper}}={{this}};{{/sub}}">(
      d, "0/5:FIRST=one;1/5:COUNT=2;2/5:ENABLED=true;3/5:RATIO=1.5;4/5:LAST=end;");

  check_vm("{{#sub}}{{#loop.key}}K{{else}}E{{/loop.key}}{{this}};{{/sub}}", d, "Kone;K2;Ktrue;K1.5;Kend;");
  check_ct.operator()<"{{#sub}}{{#loop.key}}K{{else}}E{{/loop.key}}{{this}};{{/sub}}">(
      d, "Kone;K2;Ktrue;K1.5;Kend;");

  check_vm("{{#sub}}{{#if loop.index == 1}}{{#continue}}{{/if}}{{loop.key}},{{/sub}}", d,
           "first,enabled,ratio,last,");
  check_ct.operator()<"{{#sub}}{{#if loop.index == 1}}{{#continue}}{{/if}}{{loop.key}},{{/sub}}">(d, "first,enabled,ratio,last,");

  check_vm("{{#sub | take(3) | skip(1)}}{{loop.key}}:{{this}};{{/sub}}", d, "count:2;enabled:true;");
  check_ct.operator()<"{{#sub | take(3) | skip(1)}}{{loop.key}}:{{this}};{{/sub}}">(d, "count:2;enabled:true;");

  check_vm("{{#sub | reverse | take(2)}}{{loop.key}}={{this}};{{/sub}}", d, "last=end;ratio=1.5;");
  check_ct.operator()<"{{#sub | reverse | take(2)}}{{loop.key}}={{this}};{{/sub}}">(d, "last=end;ratio=1.5;");

  check_vm("{{#sub | take_last(2)}}{{loop.key}},{{/sub}}", d, "ratio,last,");
  check_ct.operator()<"{{#sub | take_last(2)}}{{loop.key}},{{/sub}}">(d, "ratio,last,");

  check_vm("{{#sub | skip_last(2)}}{{loop.key}},{{/sub}}", d, "first,count,enabled,");
  check_ct.operator()<"{{#sub | skip_last(2)}}{{loop.key}},{{/sub}}">(d, "first,count,enabled,");

  check_vm("{{#sub | join(\",\")}}{{this}}{{/sub}}", d, "one,2,true,1.5,end");
  check_ct.operator()<"{{#sub | join(\",\")}}{{this}}{{/sub}}">(
      d, "one,2,true,1.5,end");

  check_vm("{{#sub}}{{loop.index}}{{#if loop.index == 1}}{{#break}}{{/if}},{{/sub}}", d, "0,1");
  check_ct.operator()<"{{#sub}}{{loop.index}}{{#if loop.index == 1}}{{#break}}{{/if}},{{/sub}}">(d, "0,1");

  check_vm("{{#empty}}X{{else}}E{{/empty}}|{{^empty}}I{{else}}N{{/empty}}|{{#if empty}}Y{{else}}N{{/if}}", d,
           "|N|N");
  check_ct.operator()<"{{#empty}}X{{else}}E{{/empty}}|{{^empty}}I{{else}}N{{/empty}}|{{#if empty}}Y{{else}}N{{/if}}">(
      d, "|N|N");

  BcReflectSectionData changed = d;
  changed.sub.first            = "changed";
  changed.sub.count            = 42;
  changed.sub.enabled          = false;
  changed.sub.ratio            = 2.25;
  changed.sub.last             = "fin";
  check_vm("{{#sub}}{{loop.key}}={{this}};{{/sub}}", changed,
           "first=changed;count=42;enabled=false;ratio=2.25;last=fin;");
  check_ct.operator()<"{{#sub}}{{loop.key}}={{this}};{{/sub}}">(
      changed, "first=changed;count=42;enabled=false;ratio=2.25;last=fin;");

  auto const iter_tmpl =
      "{{#iter}}{{loop.index}}:{{this}};{{/iter}}|{{#iter | take(2)}}{{this}}{{/iter}}|"
      "{{#if iter}}Y{{else}}N{{/if}}|{{^iter}}I{{else}}N{{/iter}}|{{iter.size}}";
  check_vm(iter_tmpl, d, "0:a;1:b;2:c;|ab|N|N|3");
  check_ct.operator()<"{{#iter}}{{loop.index}}:{{this}};{{/iter}}|{{#iter | take(2)}}{{this}}{{/iter}}|"
      "{{#if iter}}Y{{else}}N{{/if}}|{{^iter}}I{{else}}N{{/iter}}|{{iter.size}}">(
      d, "0:a;1:b;2:c;|ab|N|N|3");

  auto const vec_tmpl =
      "{{#vec}}{{loop.index}}:{{this}};{{/vec}}|{{#vec | take(2)}}{{this}}{{/vec}}|"
      "{{#if vec}}Y{{else}}N{{/if}}|{{^vec}}I{{else}}N{{/vec}}|{{vec.size}}";
  check_vm(vec_tmpl, d, "0:x;1:y;2:z;|xy|Y|N|3");
  check_ct.operator()<"{{#vec}}{{loop.index}}:{{this}};{{/vec}}|{{#vec | take(2)}}{{this}}{{/vec}}|"
      "{{#if vec}}Y{{else}}N{{/if}}|{{^vec}}I{{else}}N{{/vec}}|{{vec.size}}">(d, "0:x;1:y;2:z;|xy|Y|N|3");

  BcReflectSectionData empty_iters = d;
  empty_iters.iter.elems.clear();
  empty_iters.vec.elems.clear();
  check_vm(iter_tmpl, empty_iters, "||N|I|0");
  check_ct.operator()<"{{#iter}}{{loop.index}}:{{this}};{{/iter}}|{{#iter | take(2)}}{{this}}{{/iter}}|"
      "{{#if iter}}Y{{else}}N{{/if}}|{{^iter}}I{{else}}N{{/iter}}|{{iter.size}}">(empty_iters, "||N|I|0");
  check_vm(vec_tmpl, empty_iters, "||N|I|0");
  check_ct.operator()<"{{#vec}}{{loop.index}}:{{this}};{{/vec}}|{{#vec | take(2)}}{{this}}{{/vec}}|"
      "{{#if vec}}Y{{else}}N{{/if}}|{{^vec}}I{{else}}N{{/vec}}|{{vec.size}}">(empty_iters, "||N|I|0");
}

TEST_CASE("engine copy/move and cacheline alignment for size hint", "[engine][perf]") {
  static_assert(alignof(injamm::engine<BcUser>) >= 64);
  BcUser const d{"hello", 30};
  injamm::engine<BcUser> eng("{{name}}");
  REQUIRE(eng.render(d).has_value());

  injamm::engine<BcUser> copied(eng);
  auto rc = copied.render(BcUser{"longer name", 30});
  REQUIRE(rc.has_value());
  REQUIRE(*rc == "longer name");
  auto rc2 = copied.render(BcUser{"x", 30});
  REQUIRE(rc2.has_value());
  REQUIRE(*rc2 == "x");

  injamm::engine<BcUser> moved(std::move(copied));
  auto rm = moved.render(d);
  REQUIRE(rm.has_value());
  REQUIRE(*rm == "hello");

  injamm::engine<BcUser> copy_assigned("{{age}}");
  copy_assigned = eng;
  auto rca = copy_assigned.render(d);
  REQUIRE(rca.has_value());
  REQUIRE(*rca == "hello");

  injamm::engine<BcUser> move_assigned("{{age}}");
  move_assigned = std::move(moved);
  auto rma = move_assigned.render(BcUser{"abc", 30});
  REQUIRE(rma.has_value());
  REQUIRE(*rma == "abc");
}

TEST_CASE("engine shared parallel render and size hint boundaries", "[engine][thread]") {
  injamm::engine<BcUser> eng("{{name}}|{{age}}");
  auto check_size = [&](std::size_t len, int age) {
    std::string const name(len, 'a');
    auto              r = eng.render(BcUser{name, age});
    REQUIRE(r.has_value());
    REQUIRE(*r == name + "|" + std::to_string(age));
  };
  check_size(400, 1);   // 初回（前回 0）から増加
  check_size(390, 1);   // 25% 以内の減少（ヒント据え置き）
  check_size(100, 1);   // 25% 超の減少
  check_size(1000, 1);  // 増加は即時更新

#if !defined(__EMSCRIPTEN__)
  std::atomic<int>         failures{0};
  std::vector<std::thread> workers;
  for (int t = 0; t < 4; ++t) {
    workers.emplace_back([&, t] {
      for (int i = 0; i < 150; ++i) {
        std::string const name(static_cast<std::size_t>(50 + ((i + t) % 5) * 100), static_cast<char>('a' + t));
        BcUser const      d{name, i + t};
        auto              r = eng.render(d);
        if (!r || *r != name + "|" + std::to_string(i + t)) {
          failures.fetch_add(1, std::memory_order_relaxed);
        }
      }
    });
  }
  for (auto& w : workers) w.join();
  REQUIRE(failures.load(std::memory_order_relaxed) == 0);
#endif
}

TEST_CASE("filter chain optimization: case/trim simplification and reorder", "[filter][opt]") {
  BcUser const d{" aAb \t", 12};
  auto         check_vm = [&](std::string_view tmpl, std::string_view expected) {
    auto r = injamm::engine<BcUser>(std::string(tmpl)).render(d);
    REQUIRE(r.has_value());
    REQUIRE(*r == expected);
  };
  check_vm("{{name | upper | lower}}", " aab \t");
  check_vm("{{name | lower | upper}}", " AAB \t");
  check_vm("{{name | upper | upper}}", " AAB \t");
  check_vm("{{name | lower | lower}}", " aab \t");
  check_vm("{{name | ltrim | rtrim}}", "aAb");
  check_vm("{{name | rtrim | ltrim}}", "aAb");
  check_vm("{{name | trim | trim}}", "aAb");
  check_vm("{{name | trim | ltrim}}", "aAb");
  check_vm("{{name | left(10) | upper}}", "     AAB \t");
  check_vm("{{name | upper | left(10)}}", "     AAB \t");
  check_vm("{{name | trim | upper}}", "AAB");
  check_vm("{{name | upper | trim | lower}}", "aab");
  check_vm("{{name | trim(\"a\") | lower}}", " aab \t");
  check_vm("{{name | repeat(2) | upper}}", " AAB \t AAB \t");
  check_vm("{{name | substr(1, 3) | lower}}", "aab");
  check_vm("{{name | truncate(5) | upper}}", " A...");
  check_vm("{{{name | upper | lower}}}", " aab \t");
  check_vm("{{&name | ltrim | rtrim}}", "aAb");
  {
    // 非可換: trim("a") を lower の後ろへ動かすと結果が変わる（trim 先行なら "Ab"→"ab"）
    auto r = injamm::engine<BcUser>("{{name | trim(\"a\") | lower}}").render(BcUser{"aAb", 12});
    REQUIRE(r.has_value());
    REQUIRE(*r == "ab");
  }
  {
    // 引数付き trim の統合（同じ文字集合のみ trim、異なる集合は維持）
    auto r = injamm::engine<BcUser>("{{name | ltrim(\" \") | rtrim(\" \")}}").render(BcUser{"  hi  ", 12});
    REQUIRE(r.has_value());
    REQUIRE(*r == "hi");
    auto asm_str = injamm::engine<BcUser>("{{name | ltrim(\"a\") | rtrim(\"a\")}}").disassemble();
    REQUIRE(asm_str.contains("filter_string        trim"));
    REQUIRE_FALSE(asm_str.contains("filter_string        ltrim"));
    REQUIRE_FALSE(asm_str.contains("filter_string        rtrim"));
    auto r2 = injamm::engine<BcUser>("{{name | ltrim(\"a\") | rtrim(\"b\")}}").render(BcUser{"aXb", 12});
    REQUIRE(r2.has_value());
    REQUIRE(*r2 == "X");
    auto asm2 = injamm::engine<BcUser>("{{name | ltrim(\"a\") | rtrim(\"b\")}}").disassemble();
    REQUIRE(asm2.contains("filter_string        ltrim"));
    REQUIRE(asm2.contains("filter_string        rtrim"));
  }
  {
    // 3 段簡約（ltrim | upper | rtrim → trim + upper）と縮退系の後置
    auto enc = injamm::engine<BcUser>("{{name | ltrim | upper | rtrim}}");
    auto r   = enc.render(BcUser{"  hi  ", 12});
    REQUIRE(r.has_value());
    REQUIRE(*r == "HI");
    auto asm_str = enc.disassemble();
    REQUIRE(asm_str.contains("filter_string        trim"));
    REQUIRE(asm_str.contains("filter_string        upper"));
    REQUIRE_FALSE(asm_str.contains("filter_string        ltrim"));
    REQUIRE_FALSE(asm_str.contains("filter_string        rtrim"));
    auto pos_trim  = asm_str.find("filter_string        trim");
    auto pos_upper = asm_str.find("filter_string        upper");
    REQUIRE(pos_trim < pos_upper);
    auto tenc = injamm::engine<BcUser>("{{name | truncate(5) | upper}}");
    auto tasm = tenc.disassemble();
    auto p_tr = tasm.find("filter_string        truncate");
    auto p_up = tasm.find("filter_string        upper");
    REQUIRE(p_tr != std::string::npos);
    REQUIRE(p_up != std::string::npos);
    REQUIRE(p_tr < p_up);
  }
  {
    // int フィルタを挟む混在チェーンは順序を維持し filter_order 整合を保つ
    auto enc = injamm::engine<BcUser>("{{name | upper | add(5) | lower}}");
    auto r   = enc.render(BcUser{"12", 12});
    REQUIRE(r.has_value());
    REQUIRE(*r == "17");
    auto asm_str = enc.disassemble();
    auto p_up = asm_str.find("filter_string        upper");
    auto p_add = asm_str.find("filter_int           add");
    auto p_lo = asm_str.find("filter_string        lower");
    REQUIRE(p_up != std::string::npos);
    REQUIRE(p_add != std::string::npos);
    REQUIRE(p_lo != std::string::npos);
    REQUIRE(p_up < p_add);
    REQUIRE(p_add < p_lo);
  }
  {
    // if 条件内のフィルタチェーンと .bc ラウンドトリップ
    auto if_r = injamm::engine<BcUser>("{{#if name | upper | lower}}Y{{else}}N{{/if}}").render(BcUser{"abc", 12});
    REQUIRE(if_r.has_value());
    REQUIRE(*if_r == "Y");
    auto ct_r = injamm::render<injamm::fixed_string("{{#if name | upper | lower}}Y{{else}}N{{/if}}")>(BcUser{"abc", 12});
    REQUIRE(ct_r.has_value());
    REQUIRE(*ct_r == "Y");
    auto eng = injamm::engine<BcUser>("{{name | upper | lower}}");
    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(eng.get_bytecode(), bytes) == injamm::error_code::none);
    auto loaded = injamm::load_bytecode<BcUser>(std::span<std::uint8_t const>{bytes});
    REQUIRE(loaded.has_value());
    auto r = injamm::engine<BcUser>(std::move(*loaded)).render(BcUser{" AbC ", 12});
    REQUIRE(r.has_value());
    REQUIRE(*r == " abc ");
  }

  {
    auto asm_str = injamm::engine<BcUser>("{{name | upper | lower}}").disassemble();
    REQUIRE(asm_str.contains("filter_string        lower"));
    REQUIRE_FALSE(asm_str.contains("filter_string        upper"));
  }
  {
    auto asm_str = injamm::engine<BcUser>("{{name | ltrim | rtrim}}").disassemble();
    REQUIRE(asm_str.contains("filter_string        trim"));
    REQUIRE_FALSE(asm_str.contains("filter_string        ltrim"));
    REQUIRE_FALSE(asm_str.contains("filter_string        rtrim"));
  }
  {
    auto asm_str = injamm::engine<BcUser>("{{name | left(10) | upper}}").disassemble();
    auto const pos_upper = asm_str.find("filter_string        upper");
    auto const pos_left  = asm_str.find("filter_string        left");
    REQUIRE(pos_upper != std::string::npos);
    REQUIRE(pos_left != std::string::npos);
    REQUIRE(pos_upper < pos_left);
  }
  {
    auto asm_str = injamm::engine<BcUser>("{{name | trim(\"a\") | lower}}").disassemble();
    auto const pos_trim  = asm_str.find("filter_string        trim");
    auto const pos_lower = asm_str.find("filter_string        lower");
    REQUIRE(pos_trim != std::string::npos);
    REQUIRE(pos_lower != std::string::npos);
    REQUIRE(pos_trim < pos_lower);
  }
  {
    // NTTP も同じ最適化済みバイトコードで VM と一致する
    auto r1 = injamm::render<injamm::fixed_string("{{name | upper | lower}}")>(d);
    auto r2 = injamm::render<injamm::fixed_string("{{name | ltrim | rtrim}}")>(d);
    auto r3 = injamm::render<injamm::fixed_string("{{name | left(10) | upper}}")>(d);
    auto r4 = injamm::render<injamm::fixed_string("{{name | trim | upper}}")>(d);
    REQUIRE(r1.has_value());
    REQUIRE(*r1 == " aab \t");
    REQUIRE(r2.has_value());
    REQUIRE(*r2 == "aAb");
    REQUIRE(r3.has_value());
    REQUIRE(*r3 == "     AAB \t");
    REQUIRE(r4.has_value());
    REQUIRE(*r4 == "AAB");
  }
}

TEST_CASE("filter chain optimization: fused trim_left/numify_precision", "[filter][opt]") {
  auto check_vm = [](std::string_view tmpl, BcUser d, std::string_view expected) {
    auto r = injamm::engine<BcUser>(std::string(tmpl)).render(d);
    REQUIRE(r.has_value());
    REQUIRE(*r == expected);
  };
  BcUser const padded{"  hi  ", 12};
  BcUser const custom{"xxabxx", 12};
  check_vm("{{name | trim | left(5)}}", padded, "   hi");
  check_vm("{{name | trim(\"x\") | left(4)}}", custom, "  ab");
  check_vm("{{name | ltrim | rtrim | left(5)}}", padded, "   hi");
  check_vm("{{name | trim | left(5) | upper}}", padded, "   HI");
  check_vm("{{name | numify | precision(2)}}", BcUser{"12.5", 12}, "12.50");
  // 既存の numify はカンマ区切りを出力し、precision は先頭数値 "1" を読む（結合後も同じ意味）
  check_vm("{{name | numify | precision(2)}}", BcUser{"1234", 12}, "1.00");
  check_vm("{{name | upper | numify | precision(1)}}", BcUser{"12", 12}, "12.0");

  {
    auto asm_str = injamm::engine<BcUser>("{{name | trim | left(5)}}").disassemble();
    REQUIRE(asm_str.contains("filter_string        trim_left"));
    REQUIRE_FALSE(asm_str.contains("filter_string        trim "));
    REQUIRE_FALSE(asm_str.contains("filter_string        left"));
  }
  {
    auto asm_str = injamm::engine<BcUser>("{{name | trim(\"x\") | left(4)}}").disassemble();
    REQUIRE(asm_str.contains("filter_string        trim_left"));
    REQUIRE_FALSE(asm_str.contains("filter_string        trim "));
    REQUIRE_FALSE(asm_str.contains("filter_string        left"));
    auto r = injamm::engine<BcUser>("{{name | trim(\"x\") | left(4)}}").render(custom);
    REQUIRE(r.has_value());
    REQUIRE(*r == "  ab");
  }
  {
    // 空白 trim は upper と可換なので reorder 後に結合される
    auto asm_str = injamm::engine<BcUser>("{{name | trim | left(4) | upper}}").disassemble();
    REQUIRE(asm_str.contains("filter_string        trim_left"));
    REQUIRE(asm_str.contains("filter_string        upper"));
    auto const pos_upper = asm_str.find("filter_string        upper");
    auto const pos_fused = asm_str.find("filter_string        trim_left");
    REQUIRE(pos_upper != std::string::npos);
    REQUIRE(pos_fused != std::string::npos);
    REQUIRE(pos_upper < pos_fused);
    auto r = injamm::engine<BcUser>("{{name | trim | left(4) | upper}}").render(padded);
    REQUIRE(r.has_value());
    REQUIRE(*r == "  HI");
  }
  {
    auto asm_str = injamm::engine<BcUser>("{{name | numify | precision(2)}}").disassemble();
    REQUIRE(asm_str.contains("filter_string        numify_precision"));
    REQUIRE_FALSE(asm_str.contains("filter_int           numify"));
    REQUIRE_FALSE(asm_str.contains("filter_float         precision"));
  }
  {
    // NTTP パリティ
    auto r1 = injamm::render<injamm::fixed_string("{{name | trim | left(5)}}")>(padded);
    auto r2 = injamm::render<injamm::fixed_string("{{name | trim(\"x\") | left(4)}}")>(custom);
    auto r3 = injamm::render<injamm::fixed_string("{{name | numify | precision(2)}}")>(BcUser{"12.5", 12});
    auto r4 = injamm::render<injamm::fixed_string("{{name | trim | left(5) | upper}}")>(padded);
    REQUIRE(r1.has_value());
    REQUIRE(*r1 == "   hi");
    REQUIRE(r2.has_value());
    REQUIRE(*r2 == "  ab");
    REQUIRE(r3.has_value());
    REQUIRE(*r3 == "12.50");
    REQUIRE(r4.has_value());
    REQUIRE(*r4 == "   HI");
  }
  {
    // v7 .bc のラウンドトリップ（結合 kind を含むバイトコードも保存/検証/復元できる）
    for (auto [tmpl, input, expected] :
         {std::tuple{"{{name | trim | left(5)}}", "  hi  ", "   hi"},
          std::tuple{"{{name | trim(\"x\") | left(4)}}", "xxabxx", "  ab"},
          std::tuple{"{{name | numify | precision(2)}}", "12.5", "12.50"}}) {
      auto                      eng = injamm::engine<BcUser>(std::string{tmpl});
      std::vector<std::uint8_t> bytes;
      REQUIRE(injamm::save_bytecode(eng.get_bytecode(), bytes) == injamm::error_code::none);
      auto loaded = injamm::load_bytecode<BcUser>(std::span<std::uint8_t const>{bytes});
      REQUIRE(loaded.has_value());
      auto r = injamm::engine<BcUser>(std::move(*loaded)).render(BcUser{input, 12});
      REQUIRE(r.has_value());
      REQUIRE(*r == expected);
    }
  }
  {
    // 結合 kind はコンパイラ内部専用で、テンプレートのフィルタ名としては解析しない
    for (std::string_view tmpl : {"{{name | trim_left}}", "{{name | numify_precision}}"}) {
      auto r = injamm::engine<BcUser>(std::string{tmpl}).render(padded);
      REQUIRE_FALSE(r.has_value());
      REQUIRE(r.error().ec == injamm::error_code::unknown_filter);
    }
    auto ct = injamm::render<injamm::fixed_string("{{name | trim_left}}")>(padded);
    REQUIRE_FALSE(ct.has_value());
    REQUIRE(ct.error().ec == injamm::error_code::unknown_filter);
    auto ct2 = injamm::render<injamm::fixed_string("{{name | numify_precision}}")>(padded);
    REQUIRE_FALSE(ct2.has_value());
    REQUIRE(ct2.error().ec == injamm::error_code::unknown_filter);
  }
  {
    // 改竄 .bc の検証: trim_left の literal 範囲・種別上限・str_arg1 不一致を拒否する
    auto expect_bad_load = [&](auto&& mutate) {
      injamm::engine<BcUser> eng("{{name | trim(\"x\") | left(4)}}");
      auto bc = eng.get_bytecode();
      mutate(bc);
      std::vector<std::uint8_t> bytes;
      REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
      auto loaded = injamm::load_bytecode<BcUser>(std::span<std::uint8_t const>{bytes});
      REQUIRE_FALSE(loaded.has_value());
      CHECK(loaded.error().ec == injamm::error_code::syntax_error);
    };
    auto trim_left_idx = [](injamm::detail::bytecode const& b) {
      for (std::size_t i = 0; i < b.instructions.size(); ++i) {
        auto const& inst = b.instructions[i];
        if (inst.op == injamm::detail::bc_opcode::filter_string &&
            static_cast<injamm::detail::string_filter>(inst.operand2) == injamm::detail::string_filter::trim_left)
          return i;
      }
      return std::size_t{9999};
    };
    expect_bad_load([&](injamm::detail::bytecode& bc) {
      auto i = trim_left_idx(bc);
      REQUIRE(i < bc.instructions.size());
      bc.instructions[i].operand3 = 9999;
    });
    expect_bad_load([&](injamm::detail::bytecode& bc) {
      auto i = trim_left_idx(bc);
      REQUIRE(i < bc.instructions.size());
      for (auto& ref : bc.var_refs) {
        for (auto& f : ref.filters) {
          if (f.filter == injamm::detail::string_filter::trim_left) f.str_arg1 = "z";
        }
      }
    });
    expect_bad_load([&](injamm::detail::bytecode& bc) {
      auto i = trim_left_idx(bc);
      REQUIRE(i < bc.instructions.size());
      bc.instructions[i].operand3 = UINT32_MAX;
    });
    expect_bad_load([&](injamm::detail::bytecode& bc) {
      auto i = trim_left_idx(bc);
      REQUIRE(i < bc.instructions.size());
      bc.instructions[i].operand2 = 24;
    });
  }
}

TEST_CASE("filter limit preserves first parse error", "[filter][parity][error]") {
  FilterLimitData data;
  auto check = [&]<injamm::fixed_string Tmpl>(injamm::error_code expected_ec) {
    auto eng = injamm::engine<FilterLimitData>(Tmpl.data);
    auto vm  = eng.render(data);
    auto ct  = injamm::render<Tmpl>(data);
    REQUIRE_FALSE(vm.has_value());
    REQUIRE_FALSE(ct.has_value());
    CHECK(vm.error().ec == expected_ec);
    CHECK(ct.error().ec == expected_ec);
    if (expected_ec == injamm::error_code::syntax_error) {
      CHECK(vm.error().position == ct.error().position);
      CHECK(vm.error().custom_error_message == "too many filters");
      CHECK(ct.error().custom_error_message == "too many filters");
    }
  };
  check.operator()<"{{name | nonexistent}}{{name | upper | lower | upper | lower | upper}}">(injamm::error_code::unknown_filter);
  check.operator()<"{{#items | reverse | reverse | reverse | reverse | take(1)}}{{name | nonexistent}}{{/items}}">(injamm::error_code::syntax_error);
  check.operator()<"{{#if name | upper | lower | upper | lower | upper}}{{name | nonexistent}}{{/if}}">(injamm::error_code::syntax_error);
  check.operator()<"{{#if name || name | nonexistent}}yes{{/if}}">(injamm::error_code::unknown_filter);
  check.operator()<"{{#if name && name | nonexistent}}yes{{/if}}">(injamm::error_code::unknown_filter);
}

TEST_CASE("doc bare vector section examples", "[injamm][section]") {
  auto rs = injamm::engine<std::vector<int>>("{{#. | stride(1,1) | skip(1)}}{{this}}{{/.}}").render(
      std::vector<int>{1, 2, 3, 4, 5, 6});
  REQUIRE(rs.has_value());
  CHECK(*rs == "35");

  auto r = injamm::engine<std::vector<int>>("{{#. | reverse | take(2)}}[{{loop.index}}:{{this}}]{{/.}}").render(
      std::vector<int>{1, 2, 3, 4, 5});
  REQUIRE(r.has_value());
  CHECK(*r == "[0:5][1:4]");

  auto r2 = injamm::engine<std::vector<std::string>>("{{#. | join(\", \")}}{{this}}{{/.}}").render(
      std::vector<std::string>{"a", "b", "c"});
  REQUIRE(r2.has_value());
  CHECK(*r2 == "a, b, c");

  auto r2b = injamm::engine<std::vector<std::string>>(
                 "{{#. | join(\", \")}}{{#if loop.is_last}}{{#continue}}{{/if}}{{this}}{{/.}}")
                 .render(std::vector<std::string>{"a", "b", "c"});
  REQUIRE(r2b.has_value());
  CHECK(*r2b == "a, b");

  auto r2c = injamm::engine<std::vector<int>>(
                 "{{#. | join(\", \")}}<{{this}}>{{#if loop.index == 1}}{{#continue}}{{/if}}{{/.}}")
                 .render(std::vector<int>{1, 2, 3});
  REQUIRE(r2c.has_value());
  CHECK(*r2c == "<1>, <3>");

  auto r2d = injamm::engine<std::vector<int>>("{{#. | join(\"|\")}}{{this}}{{/.}}").render(std::vector<int>{1, 2, 3});
  REQUIRE(r2d.has_value());
  CHECK(*r2d == "1|2|3");

  auto r3 = injamm::engine<std::vector<int>>("{{#. | stride(2,1)}}{{this}} {{/.}}").render(std::vector<int>{1, 2, 3, 4, 5});
  REQUIRE(r3.has_value());
  CHECK(*r3 == "1 2 4 5 ");

  /** bare コンテナは this / フィールド名では反復されない */
  auto unwrapped = injamm::engine<std::vector<int>>("{{#this}}{{this}}{{/this}}").render(std::vector<int>{1, 2, 3});
  REQUIRE(unwrapped.has_value());
  CHECK(unwrapped->empty());
}

TEST_CASE("doc root output spec", "[injamm][root]") {
  auto str_root = injamm::engine<std::string>("{{root}}").render(std::string{"<a>"});
  REQUIRE(str_root.has_value());
  CHECK(*str_root == "&lt;a&gt;");

  auto int_root = injamm::engine<int>("{{root}}").render(42);
  REQUIRE(int_root.has_value());
  CHECK(*int_root == "42");

  BcRootData struct_root;
  auto       empty = injamm::engine<BcRootData>("app: {{root}}").render(struct_root);
  REQUIRE(empty.has_value());
  CHECK(*empty == "app: ");
}
