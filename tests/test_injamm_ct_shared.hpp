#pragma once

// TU 分割に伴い抽出した共有 fixture 定義（test_injamm_ct.cpp / test_injamm_ct_part2.cpp 共通）。
// 元の定義は test_injamm_ct.cpp 側に残し、本ヘッダはコピーである（同一内容の定義を複数 TU に置く）。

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

// ---- test_injamm_ct_part2.cpp 由来の fixture（TU 分割で抽出） ----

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

struct CtZipData {
  std::vector<int>    row;
  std::vector<int>    col;
  std::vector<CtUser> users;
};

template <>
struct glz::meta<CtZipData> {
  static constexpr auto value = glz::object("row", &CtZipData::row, "col", &CtZipData::col, "users", &CtZipData::users);
};

struct CtItem {
  int         id{};
  std::string name;
};

template <>
struct glz::meta<CtItem> {
  static constexpr auto value = glz::object("id", &CtItem::id, "name", &CtItem::name);
};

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

struct CtEscTest {
  std::string text;
};

template <>
struct glz::meta<CtEscTest> {
  static constexpr auto value = glz::object("text", &CtEscTest::text);
};

/** @brief 数値文字列フィールドの比較テスト用データ型 */
struct CtNumericStrData {
  std::string age; /**< 数値を含む文字列 */
};

template <>
struct glz::meta<CtNumericStrData> {
  static constexpr auto value = glz::object("age", &CtNumericStrData::age);
};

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

struct CtFwdIntData {
  std::forward_list<int> fl{1, 2, 3};
};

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

/** @brief 浮動小数リテラル RHS */
struct CtCmpFloatData {
  double price{19.99};
};

template <> struct glz::meta<CtCmpFloatData> {
  static constexpr auto value = glz::object("price", &CtCmpFloatData::price);
};

/** @brief 1e308 精度・1e-400 アンダーフロー比較の回帰用 */
struct CtCmpFloatPrecisionData {
  double      price{1.0};
  std::string text{"1.0"};
};

/** @brief 数値リテラルでない RHS（e1 等）が 0.0 リテラル扱いされないことの回帰用 */
struct CtCmpFloatVarRhsData {
  double price{};
  double e1{};
};

template <> struct glz::meta<CtCmpFloatVarRhsData> {
  static constexpr auto value = glz::object("price", &CtCmpFloatVarRhsData::price, "e1", &CtCmpFloatVarRhsData::e1);
};

template <> struct glz::meta<CtCmpFloatPrecisionData> {
  static constexpr auto value = glz::object("price", &CtCmpFloatPrecisionData::price, "text", &CtCmpFloatPrecisionData::text);
};

/** @brief 空文字リテラル RHS（RHS なしと混同しない） */
struct CtEmptyStrData {
  std::string name{"x"};
};

template <> struct glz::meta<CtEmptyStrData> {
  static constexpr auto value = glz::object("name", &CtEmptyStrData::name);
};

/** @brief .size テスト用コンテナ型 */
struct CtSizeData {
  std::vector<int> items{1, 2};
};

template <> struct glz::meta<CtSizeData> {
  static constexpr auto value = glz::object("items", &CtSizeData::items);
};

/** @brief 比較右辺の .size（AOT 生成コードの ill-formed 回帰） */
struct CtCmpSizeRhsData {
  int                      qty{3};
  std::vector<std::string> tags{"a", "b", "c"};
};

template <> struct glz::meta<CtCmpSizeRhsData> {
  static constexpr auto value = glz::object("qty", &CtCmpSizeRhsData::qty, "tags", &CtCmpSizeRhsData::tags);
};
