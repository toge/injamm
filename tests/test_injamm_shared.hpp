#pragma once

// TU 分割に伴い抽出した共有 fixture 定義（test_injamm.cpp / test_injamm_part2.cpp 共通）。
// 元の定義は test_injamm.cpp 側に残し、本ヘッダはコピーである（同一内容の定義を複数 TU に置く）。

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

struct BcLlData {
  long long val{};
};

template <>
struct glz::meta<BcLlData> {
  static constexpr auto value = glz::object("val", &BcLlData::val);
};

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

struct BcMapIntData {
  std::map<std::string, int> values;
};

template <>
struct glz::meta<BcMapIntData> {
  static constexpr auto value = glz::object("values", &BcMapIntData::values);
};

struct AtVarUser {
  std::string name;
  int         age{};
};

template <>
struct glz::meta<AtVarUser> {
  static constexpr auto value = glz::object("name", &AtVarUser::name, "age", &AtVarUser::age);
};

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

// ---- test_injamm_part2.cpp 由来の fixture（TU 分割で抽出） ----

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

struct BcZipData {
  std::vector<int>    row;
  std::vector<int>    col;
  std::vector<BcUser> users;
};

template <>
struct glz::meta<BcZipData> {
  static constexpr auto value = glz::object("row", &BcZipData::row, "col", &BcZipData::col, "users", &BcZipData::users);
};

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

struct BcEscRoot {
  std::string name;
};

template <>
struct glz::meta<BcEscRoot> {
  static constexpr auto value = glz::object("name", &BcEscRoot::name);
};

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

/** @brief join + break テスト用データ型 */
struct JoinBreakData {
  std::vector<std::string> items{"a", "b", "c"};
};

template <>
struct glz::meta<JoinBreakData> {
  static constexpr auto value = glz::object("items", &JoinBreakData::items);
};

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

/** @brief 64bit 整数フィルタの境界テスト用データ型 */
struct BcInt64Data {
  long long n{};
};

template <>
struct glz::meta<BcInt64Data> {
  static constexpr auto value = glz::object("n", &BcInt64Data::n);
};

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

/** @brief map セクションの join + 中間 continue（continue フラグの持ち越しで区切りが消えないこと） */
struct JoinMapData {
  std::map<std::string, int> m{{"a", 1}, {"b", 2}, {"c", 3}};
};

template <> struct glz::meta<JoinMapData> {
  static constexpr auto value = glz::object("m", &JoinMapData::m);
};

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

/** @brief 1e308 精度・1e-400 アンダーフロー比較の回帰用 */
struct CmpFloatPrecisionData {
  double      price{1.0};
  std::string text{"1.0"};
};

template <> struct glz::meta<CmpFloatPrecisionData> {
  static constexpr auto value = glz::object("price", &CmpFloatPrecisionData::price, "text", &CmpFloatPrecisionData::text);
};

template <> struct glz::meta<CmpFloatStrData> {
  static constexpr auto value = glz::object("price", &CmpFloatStrData::price, "text", &CmpFloatStrData::text);
};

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

struct FlIntData {
  std::forward_list<int> fl{1, 2, 3};
};

template <> struct glz::meta<FlIntData> {
  static constexpr auto value = glz::object("fl", &FlIntData::fl);
};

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

/** @brief 比較右辺の .size（{{#if qty == tags.size}}）— AOT 生成コードの ill-formed 回帰 */
struct CmpSizeRhsData {
  int                      qty{3};
  std::vector<std::string> tags{"a", "b", "c"};
};

template <> struct glz::meta<CmpSizeRhsData> {
  static constexpr auto value = glz::object("qty", &CmpSizeRhsData::qty, "tags", &CmpSizeRhsData::tags);
};

/** @brief optional LHS の比較（VM: 有効値を展開、AOT と同一規則） */
struct CmpOptData {
  std::optional<int>         opt{3};
  std::optional<std::string> os{"x"};
  std::optional<int>         empty{};
};

template <> struct glz::meta<CmpOptData> {
  static constexpr auto value = glz::object("opt", &CmpOptData::opt, "os", &CmpOptData::os, "empty", &CmpOptData::empty);
};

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

/** @brief 極端に長い数値文字列が double の inf に飽和して真にならないこと */
struct CmpHugeStrData {
  std::string s;
};

template <> struct glz::meta<CmpHugeStrData> {
  static constexpr auto value = glz::object("s", &CmpHugeStrData::s);
};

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
