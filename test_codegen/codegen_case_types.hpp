#pragma once
/** @file codegen_case_types.hpp
 *  @brief codegen ライブテスト（test_codegen_live）用の共通データ型
 *
 *  @details injamm_codegen が -t D として受け取り、生成コードが
 *           data.<field> の直接アクセスを行うため、フィールド名は固定。
 *           VM (injamm::engine) と生成コードの両方から使われる。
 */
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <forward_list>

struct CaseProfile {
  std::string name = "ITEM";
};

/** @brief リフレクタブル構造体セクション（AOT がフィールドを順に実行する）用 */
struct CaseStructSectionSub {
  std::string first  = "F";
  std::string second = "S";
};

struct CaseStructSectionData {
  CaseStructSectionSub sub{};
};

/** @brief reflectable struct の異種フィールド・制御・apply 系 parity 用 */
struct CaseReflectSub {
  std::string first{"one"};
  int         count{2};
  bool        enabled{true};
  double      ratio{1.5};
  std::string last{"end"};
};

struct CaseEmptyReflect {};

/** @brief forward_iterable かつ reflectable（要素反復優先の確認用） */
struct CaseIterReflect {
  using value_type = std::string;
  std::vector<std::string> elems{"a", "b", "c"};
  std::string              label{"L"};
  auto                     begin() const { return elems.begin(); }
  auto                     end() const { return elems.end(); }
};

/** @brief vector_like かつ reflectable（要素反復優先の確認用） */
struct CaseVecReflect {
  using value_type = std::string;
  std::vector<std::string> elems{"x", "y", "z"};
  std::string              label{"V"};
  auto                     begin() const { return elems.begin(); }
  auto                     end() const { return elems.end(); }
  auto                     size() const { return elems.size(); }
  bool                     empty() const { return elems.empty(); }
  auto const&              operator[](std::size_t i) const { return elems[i]; }
};

struct CaseReflectSectionData {
  CaseReflectSub   sub{};
  CaseEmptyReflect empty{};
  CaseIterReflect  iter{};
  CaseVecReflect   vec{};
};

/** @brief AOT 真偽評価（unique_ptr 等の未対応型は VM と同じく偽/空）用 */
struct CaseTruthyPtrData {
  std::unique_ptr<int> p;
};

/** @brief forward_list（forward_iterable だが vector/map/set_like でない）真偽評価用 */
struct CaseForwardListData {
  std::forward_list<int> fl;
};

enum CaseLevel : int { none, ready };

struct CaseItem {
  std::string name;
  bool        on = false;
  CaseProfile profile{};
  std::string profile_2E_name = "FLAT";
  int         count = 3;
};

struct CaseData {
  std::string                name  = "R";
  bool                       active = true;
  int                        age    = 30;
  std::optional<std::string> opt    = std::string{"x"};
  std::string                root_only = "root";
  CaseProfile                profile{"ROOT"};
  std::vector<CaseItem>      items  = {{"a", true}, {"b", false}};
  std::vector<CaseItem>      users  = {{"Alice", true}, {"Bob", true}, {"Charlie", true}};
  int                        qty = 3;
  int                        limit = 3;
  double                     ratio = 1.5;
  double                     ceiling = 2.5;
  std::string                alias = "R";
  std::string                numeric = "30";
  std::string                invalid_numeric = "not-a-number";
  std::string                empty;
  std::optional<int>         opt_limit = 3;
  CaseLevel                  level = ready;
  CaseLevel                  other_level = ready;
  std::vector<std::string>   tags = {"t1", "t2", "t3"};
};

struct CaseLoopInfo {
  std::string foo = "REAL";
  int         n   = 2;
};

struct CaseLoopItem {
  std::string  name;
  CaseLoopInfo loop{"REAL", 2};
};

/** @brief 要素型とルート型の両方に実在する loop フィールドを持つデータ */
struct CaseLoopData {
  std::vector<CaseLoopItem> items{{"a"}, {"b"}};
  CaseLoopInfo              loop{"ROOT", 1};
};

struct CaseMapItem {
  std::string  name = "c";
  CaseLoopInfo loop{"M", 1};
};

/** @brief 非ランダムアクセスコンテナ（map）上のセクション用データ */
struct CaseMapData {
  std::map<std::string, CaseMapItem> config{{"k1", {"c1"}}, {"k2", {"c2"}}};
};

struct CaseRootLoopItem {
  std::string name;
};

/** @brief loop フィールドがルート型にのみ実在するデータ（emit は VM により無出力、section は root 走査） */
struct CaseRootLoopData {
  std::vector<CaseRootLoopItem> items{{"a"}, {"b"}};
  CaseLoopInfo                  loop{"ROOT", 1};
};

/** @brief 非ランダムアクセスコンテナ（list）上のセクション用データ */
struct CaseListData {
  std::list<CaseMapItem> items{{"l1"}, {"l2"}};
};

/** @brief vector<pair<...>> 上のセクション用データ（要素は pair のまま渡る） */
struct CasePairData {
  std::vector<std::pair<std::string, int>> pairs{{"p1", 1}, {"p2", 2}};
};

struct CaseParentSize {
  std::string size = "REALSIZE";
};

struct CaseParentHolder {
  CaseParentSize parent;
};

/** @brief ルート型に実在する loop.parent.size フィールドを持つデータ */
struct CaseParentSizeData {
  CaseParentHolder          loop;
  std::vector<CaseMapItem>  items{{"a"}, {"b"}};
  std::vector<CaseMapItem>  tags{{"t1"}, {"t2"}, {"t3"}};
};

struct CaseScalarParentItem {
  std::string        name;
  bool               on = false;
  std::optional<int> opt_limit = 1;
};

/** @brief scalar/optional/string セクション内の loop 文脈検証用データ */
struct CaseScalarParentData {
  CaseParentHolder                  loop;
  std::vector<CaseScalarParentItem> items{{"a"}, {"b"}};
};

struct CaseMoveItem {
  std::string          name;
  std::unique_ptr<int> p;
};

/** @brief move-only 要素（list）のフィルタ付きセクション検証用データ */
struct CaseMoveListData {
  std::list<CaseMoveItem> items;
};

/** @brief 要素の score と root の target の比較（非ルート変数 RHS）検証用データ */
struct CaseScoreItem {
  int score = 0;
};

struct CaseScoreData {
  std::vector<CaseScoreItem> items{{10}, {20}, {30}};
  int                        target = 20;
};

/** @brief stride | skip 等のフィルタ合成（左から右の畳み込み）検証用データ */
struct CaseStrideData {
  std::vector<int> items{1, 2, 3, 4, 5, 6};
};

/** @brief ネストループの loop.parent.index 比較検証用データ */
struct CaseNestedTagsItem {
  std::vector<int> tags{1, 2};
};

struct CaseNestedTagsData {
  std::vector<CaseNestedTagsItem> items{{}, {}};
};

/** @brief 符号混在比較（signed 0 vs unsigned 64bit 最大値）検証用データ */
struct CaseUnsignedData {
  long long          zero = 0;
  unsigned long long umax = ~0ull;
  unsigned long long big  = (1ull << 63);
  unsigned int       small = 3;
  std::optional<unsigned long long> opt_umax = ~0ull;
  unsigned long long umax2 = ~0ull - 1;
  long long          lmin  = -9223372036854775807LL - 1;
  double             dmax = 18446744073709551616.0;  // 2^64
  std::string        smax = "18446744073709551615";
  std::string        smax2 = "18446744073709551614";
  double             rounded_u64 = 12724082419301259838.0;
  std::string        near_u64 = "12724082419301259838";
  CaseLevel          level_n = none;
};

/** @brief size() を持たないコンテナ（forward_list）のセクション検証用データ */
struct CaseForwardData {
  std::forward_list<CaseMapItem> items{{"f1"}, {"f2"}, {"f3"}};
};

struct CaseStringViewData {
  std::string_view short_text = "SV";
};

struct CaseStringPointerData {
  const char* text_ptr = "PTR";
};

/** @brief json フィルタの char* / optional 経路テスト用データ */
struct CaseJsonData {
  const char*                ptr      = "abc";
  const char*                null_ptr = nullptr;
  std::optional<const char*> opt_ptr  = std::optional<const char*>{nullptr};
  std::optional<std::string> opt_str  = std::nullopt;
  std::vector<int>           nums     = {1, 2};
};

struct CaseNestItem {
  std::string name;
};

struct CaseNestGroup {
  std::vector<CaseNestItem> elems{{"x"}, {"y"}};
};

/** @brief 二重ネストループ（loop.parent.* メタデータセクション検証用データ） */
struct CaseNestData {
  std::vector<CaseNestGroup> tags{
      CaseNestGroup{{CaseNestItem{"x"}, CaseNestItem{"y"}}},
      CaseNestGroup{{CaseNestItem{"z"}}},
  };
};

struct CaseBindConflictSub {
  std::string              name;
  std::vector<std::string> children;
};

struct CaseBindConflictItem {
  std::string              name;
  std::string              label;
  std::vector<std::string> children;
  CaseBindConflictSub      items;
};

/** @brief ローカルパス（item.items.*）とループ束縛（item.*）の競合検証用データ */
struct CaseBindConflictData {
  std::vector<CaseBindConflictItem> items{
      CaseBindConflictItem{"bound1", "lbl1", {"b1"}, CaseBindConflictSub{"local1", {"l1", "l2"}}},
      CaseBindConflictItem{"bound2", "lbl2", {"b2"}, CaseBindConflictSub{"local2", {}}},
  };
};

struct CaseBindLoopItem {
  std::string              name;
  std::vector<std::string> children;
  bool                     active = false;
};

struct CaseBindLoopGroup {
  std::string                   title;
  std::vector<std::string>      tags;
  std::vector<CaseBindLoopItem> items;
};

/** @brief filter・section・inverse section のループ束縛検証用データ */
struct CaseBindLoopData {
  std::vector<CaseBindLoopItem> items{
      CaseBindLoopItem{"alpha", {"c1", "c2"}, true},
      CaseBindLoopItem{"beta", {}, false},
  };
  std::vector<CaseBindLoopGroup> groups{
      CaseBindLoopGroup{"grp1", {"t1", "t2"}, {CaseBindLoopItem{"a", {"x"}, true}}},
      CaseBindLoopGroup{"grp2", {}, {CaseBindLoopItem{"b", {}, false}}},
  };
};
