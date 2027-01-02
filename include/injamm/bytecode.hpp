#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "bytecode_fwd.hpp"
#include "types.hpp"

namespace injamm::detail {

struct string_filter_entry {
  string_filter filter;                 /**< フィルタの種別 */
  int arg1 = 0;                         /**< 第1引数（left/right/center/truncate/substr の幅/開始位置） */
  int arg2 = 0;                         /**< 第2引数（substr の文字数） */
  std::string_view str_arg1 = {};       /**< 文字列引数1（replace の old 文字列） */
  std::string_view str_arg2 = {};       /**< 文字列引数2（replace の new 文字列） */
  std::uint32_t str_arg1_idx = UINT32_MAX; /**< str_arg1 の literals インデックス（rebind_views 用） */
  std::uint32_t str_arg2_idx = UINT32_MAX; /**< str_arg2 の literals インデックス（rebind_views 用） */
};

struct int_filter_entry {
  int_filter filter; /**< フィルタの種別 */
  int arg = 0;       /**< 引数（mod の除数） */
};

struct float_filter_entry {
  float_filter filter; /**< フィルタの種別 */
  int arg = 0;         /**< 引数（precision の小数点以下桁数） */
};

/** @brief フィルタチェーンの代数簡約・順序入替（VM/NTTP のコンパイル時共通最適化）
 *  @details 意味を変えずに以下を適用する:
 *           - upper/lower の連続は最後の 1 つに集約（upper|lower→lower 等）
 *           - ltrim|rtrim / rtrim|ltrim（同じ文字集合）→ trim、同種 trim の重複除去
 *           - upper/lower を可換なフィルタ（left/right/center/truncate/substr/repeat と
 *             引数なし trim/ltrim/rtrim）の前へ移動し、連続した大文字小文字変換を集約
 *           - trim | left(n) → trim_left(n)、numify | precision(p) → numify_precision(p)
 *             の結合種（既存 enum 末尾のコンパイラ専用 kind。v7 形式のまま）
 * @param filters 文字列フィルタ配列（要素数は filter_count 以下）
 * @param int_filters / float_filters 整数・実数フィルタ配列
 * @param order フィルタ適用順のタグ列（0=string / 1=int / 2=float）
 * @note 各出力配列は少なくとも `total` 件（呼び出し側の最大チェーン長）を格納できる容量が必要。
 *       結合は 2 件を 1 件の string フィルタへ置き換えるため、string 件数は `total` を超えない。
 */
inline constexpr std::size_t max_filter_chain_len = 12;

inline constexpr void optimize_filter_chain_arrays(
    string_filter_entry* filters, std::uint8_t& filter_count,
    int_filter_entry* int_filters, std::uint8_t& int_filter_count,
    float_filter_entry* float_filters, std::uint8_t& float_filter_count,
    std::uint8_t* order, std::uint8_t& order_count) {
  constexpr std::size_t kMaxChain = max_filter_chain_len;
  std::size_t const     total     = static_cast<std::size_t>(filter_count) + int_filter_count + float_filter_count;
  if (order_count == 0 || static_cast<std::size_t>(order_count) != total || total > kMaxChain) return;

  struct opt_entry {
    std::uint8_t         tag = 0;
    string_filter_entry s{};
    int_filter_entry     i{};
    float_filter_entry   f{};
  };
  std::array<opt_entry, kMaxChain> seq{};
  std::size_t n = 0, si = 0, ii = 0, fi = 0;
  for (std::size_t k = 0; k < order_count; ++k) {
    auto const tag = order[k];
    if (tag == 0) {
      if (si >= filter_count) return;
      seq[n].tag = 0;
      seq[n].s   = filters[si++];
    } else if (tag == 1) {
      if (ii >= int_filter_count) return;
      seq[n].tag = 1;
      seq[n].i   = int_filters[ii++];
    } else if (tag == 2) {
      if (fi >= float_filter_count) return;
      seq[n].tag = 2;
      seq[n].f   = float_filters[fi++];
    } else {
      return;
    }
    ++n;
  }

  auto is_case_filter = [](string_filter f) noexcept { return f == string_filter::upper || f == string_filter::lower; };
  auto commutes_with_case = [](string_filter_entry const& e) noexcept {
    switch (e.filter) {
    case string_filter::left:
    case string_filter::right:
    case string_filter::center:
    case string_filter::truncate:
    case string_filter::substr:
    case string_filter::repeat:
      return true;
    case string_filter::trim:
    case string_filter::ltrim:
    case string_filter::rtrim:
      return e.str_arg1.empty();
    default:
      return false;
    }
  };

  auto erase_next = [&](std::size_t i) noexcept {
    for (std::size_t k = i + 1; k + 1 < n; ++k) seq[k] = seq[k + 1];
    --n;
  };

  bool changed = true;
  while (changed && n >= 2) {
    changed = false;
    for (std::size_t i = 0; i + 1 < n; ++i) {
      if (seq[i].tag != 0 || seq[i + 1].tag != 0) continue;
      auto& a = seq[i].s;
      auto& b = seq[i + 1].s;
      if (is_case_filter(a.filter) && is_case_filter(b.filter)) {
        /** 連続する大文字小文字変換は最後の 1 つと等価（upper|lower→lower 等） */
        seq[i] = seq[i + 1];
        erase_next(i);
        changed = true;
        break;
      }
      auto const is_trim = [](string_filter f) noexcept {
        return f == string_filter::trim || f == string_filter::ltrim || f == string_filter::rtrim;
      };
      if (is_trim(a.filter) && is_trim(b.filter) && a.str_arg1 == b.str_arg1) {
        /** 同じ文字集合の trim 系は 1 回の trim に統合（ltrim|rtrim / trim|ltrim 等） */
        if (a.filter == b.filter) {
          erase_next(i);
        } else {
          a.filter = string_filter::trim;
          erase_next(i);
        }
        changed = true;
        break;
      }
      if (is_case_filter(b.filter) && commutes_with_case(a)) {
        /** left(10)|upper は upper|left(10) へ（大文字小文字変換を前方へ寄せて集約可能にする） */
        auto tmp   = seq[i];
        seq[i]     = seq[i + 1];
        seq[i + 1] = tmp;
        changed    = true;
        break;
      }
    }
  }

  /** 第2段: 隣接する trim | left(n) と numify | precision(p) を 1 命令の結合フィルタへ。
   *  簡約で新たに隣接したペアにも適用するため固定点まで繰り返す。 */
  changed = true;
  while (changed && n >= 2) {
    changed = false;
    for (std::size_t i = 0; i + 1 < n; ++i) {
      if (seq[i].tag == 0 && seq[i + 1].tag == 0 &&
          seq[i].s.filter == string_filter::trim && seq[i + 1].s.filter == string_filter::left) {
        seq[i].s.filter   = string_filter::trim_left;
        seq[i].s.arg1    = seq[i + 1].s.arg1;
        seq[i].s.arg2    = 0;
        seq[i].s.str_arg2 = {};
        seq[i].s.str_arg2_idx = UINT32_MAX;
        erase_next(i);
        changed = true;
        break;
      }
      if (seq[i].tag == 1 && seq[i + 1].tag == 2 &&
          seq[i].i.filter == int_filter::numify && seq[i + 1].f.filter == float_filter::precision) {
        opt_entry fused{};
        fused.tag      = 0;
        fused.s.filter = string_filter::numify_precision;
        fused.s.arg1   = seq[i + 1].f.arg;
        seq[i]         = fused;
        erase_next(i);
        changed = true;
        break;
      }
    }
  }

  /** 第3段: 簡約で残った大文字小文字変換を縮退系フィルタ（truncate/substr/引数なし trim 系/repeat(0以下)）
   *  の後ろへ戻す。長文入力で切り詰め前に全文変換する計算量増を防ぐ。 */
  auto shrinks_input = [](string_filter_entry const& e) noexcept {
    switch (e.filter) {
    case string_filter::truncate:
    case string_filter::substr:
      return true;
    case string_filter::trim:
    case string_filter::ltrim:
    case string_filter::rtrim:
      return e.str_arg1.empty();
    case string_filter::repeat:
      return e.arg1 < 1;
    default:
      return false;
    }
  };
  changed = true;
  while (changed && n >= 2) {
    changed = false;
    for (std::size_t i = 0; i + 1 < n; ++i) {
      if (seq[i].tag != 0 || seq[i + 1].tag != 0) continue;
      if (is_case_filter(seq[i].s.filter) && shrinks_input(seq[i + 1].s)) {
        auto tmp   = seq[i];
        seq[i]     = seq[i + 1];
        seq[i + 1] = tmp;
        changed    = true;
        break;
      }
    }
  }

  filter_count = int_filter_count = float_filter_count = order_count = 0;
  for (std::size_t k = 0; k < n; ++k) {
    order[order_count++] = seq[k].tag;
    if (seq[k].tag == 0) filters[filter_count++] = seq[k].s;
    else if (seq[k].tag == 1) int_filters[int_filter_count++] = seq[k].i;
    else float_filters[float_filter_count++] = seq[k].f;
  }
}

/** @brief std::vector 版のフィルタチェーン最適化（VM コンパイラ用） */
inline void optimize_filter_chain(std::vector<string_filter_entry>& filters, std::vector<int_filter_entry>& int_filters,
                                  std::vector<float_filter_entry>& float_filters, std::vector<std::uint8_t>& order) {
  constexpr std::size_t kMaxChain = max_filter_chain_len;
  if (order.empty()) return;
  if (filters.size() + int_filters.size() + float_filters.size() > kMaxChain || order.size() > kMaxChain) return;
  std::array<string_filter_entry, kMaxChain> fb{};
  std::array<int_filter_entry, kMaxChain>    ib{};
  std::array<float_filter_entry, kMaxChain>  fl{};
  std::array<std::uint8_t, kMaxChain>        ob{};
  for (std::size_t k = 0; k < filters.size(); ++k) fb[k] = filters[k];
  for (std::size_t k = 0; k < int_filters.size(); ++k) ib[k] = int_filters[k];
  for (std::size_t k = 0; k < float_filters.size(); ++k) fl[k] = float_filters[k];
  for (std::size_t k = 0; k < order.size(); ++k) ob[k] = order[k];
  std::uint8_t fc = static_cast<std::uint8_t>(filters.size());
  std::uint8_t ic = static_cast<std::uint8_t>(int_filters.size());
  std::uint8_t rc = static_cast<std::uint8_t>(float_filters.size());
  std::uint8_t oc = static_cast<std::uint8_t>(order.size());
  optimize_filter_chain_arrays(fb.data(), fc, ib.data(), ic, fl.data(), rc, ob.data(), oc);
  filters.assign(fb.begin(), fb.begin() + fc);
  int_filters.assign(ib.begin(), ib.begin() + ic);
  float_filters.assign(fl.begin(), fl.begin() + rc);
  order.assign(ob.begin(), ob.begin() + oc);
}

/**
 * @brief 特殊変数の種別（コンパイル時分類）
 * @details this / loop.* / loop.parent.* をコンパイル時に分類し、
 *          実行時ホットパスの文字列比較を整数比較に置き換えるための enum。
 *          *_unknown は該当プレフィックスだがプロパティ名が不明なもの
 *          （実行時は偽扱い）を表す。
 */
enum class special_var_kind : std::uint8_t {
  none,
  this_,
  loop_index,
  loop_index1,
  loop_size,
  loop_is_first,
  loop_is_last,
  loop_key,
  loop_unknown,
  lp_index,
  lp_index1,
  lp_size,
  lp_is_first,
  lp_is_last,
  lp_key,
  lp_unknown,
  loop_is_even,
  loop_is_odd,
  lp_is_even,
  lp_is_odd,
};

/** @brief 変数キーを special_var_kind に分類する */
constexpr special_var_kind classify_special_var(std::string_view key) noexcept {
  if (key == "this") {
    return special_var_kind::this_;
  }
  if (!key.starts_with("loop.")) {
    return special_var_kind::none;
  }
  auto prop = key.substr(5);
  if (prop.starts_with("parent.")) {
    auto p = prop.substr(7);
    if (p == "index") return special_var_kind::lp_index;
    if (p == "index1") return special_var_kind::lp_index1;
    if (p == "size") return special_var_kind::lp_size;
    if (p == "is_first") return special_var_kind::lp_is_first;
    if (p == "is_last") return special_var_kind::lp_is_last;
    if (p == "is_even") return special_var_kind::lp_is_even;
    if (p == "is_odd") return special_var_kind::lp_is_odd;
    if (p == "key") return special_var_kind::lp_key;
    return special_var_kind::lp_unknown;
  }
  if (prop == "index") return special_var_kind::loop_index;
  if (prop == "index1") return special_var_kind::loop_index1;
  if (prop == "size") return special_var_kind::loop_size;
  if (prop == "is_first") return special_var_kind::loop_is_first;
  if (prop == "is_last") return special_var_kind::loop_is_last;
  if (prop == "is_even") return special_var_kind::loop_is_even;
  if (prop == "is_odd") return special_var_kind::loop_is_odd;
  if (prop == "key") return special_var_kind::loop_key;
  return special_var_kind::loop_unknown;
}

/** @brief root_fallback のモード */
inline constexpr std::uint8_t root_fb_none     = 0; /**< フォールバックなし */
inline constexpr std::uint8_t root_fb_proven   = 1; /**< コンパイル時に現在コンテキストに存在しないことが実証済み（実行時は要素走査をスキップしてルート型を直接走査） */
inline constexpr std::uint8_t root_fb_unproven = 2; /**< 型未確認（実行時は要素走査が失敗した後にルート型を走査） */

/**
 * @brief 変数参照情報
 * @details テンプレート内の変数参照を表す。コンパイル時に glaze リフレクションで
 *          フィールドインデックスが解決可能な場合は field_index に値が設定される。
 */
struct bc_var_ref {
  std::string key;                         /**< 変数名 */
  std::uint32_t field_index = UINT32_MAX;  /**< コンパイル時解決済みフィールドインデックス */
  bool has_dot = false;                    /**< ドット区切りパス（ネスト）を持つか */
  bool is_loop_parent = false;             /**< コンパイル時解決: key が "loop.parent." 始まりか（ホットパスの文字列比較排除用） */
  special_var_kind special = special_var_kind::none; /**< コンパイル時解決: this / loop.* / loop.parent.* の分類 */
  bool binding_first = false;              /**< コンパイル時解決: キーが内包セクションの束縛参照であることが確定しているか（サブパスの field_index 事前解決の根拠） */
  std::uint8_t root_fallback = root_fb_none; /**< コンパイル時解決: ルート型フォールバックのモード（root_fb_*） */
  bool is_explicit_root = false;            /**< 明示 root.X 参照（partial 内でも値側へフォールバックせずルートのみを走査） */
  bool is_dead = false;                    /**< コンパイル時解決: known コンテキストで解決不能な欠損キー → 実行時走査をスキップ */
  bool is_size_ref = false;                /**< .size 専用オペランド: key は base キー（"items" 等）で、参照先のコンテナ/文字列サイズを値とする */
  std::uint8_t path_hint_len = 0;          /**< path_indices の有効長 */
  /** @brief コンパイル時解決: ドット区切りパスの階層別フィールドインデックス
   *  @details ヒープを避けるためインライン固定長（4階層まで）。実行時は名前検証付きで使用するため
   *           途中までの解決や誤解決でも安全（不一致なら線形探索にフォールバック）。 */
  std::array<std::uint32_t, 4> path_indices{};
  compare_operand_kind compare_rhs_kind = compare_operand_kind::none; /**< if 比較の右オペランド種別 */
  std::string compare_rhs_text;            /**< 右オペランド文字列（文字列リテラル or 変数名） */
  std::uint32_t compare_rhs_field_index = UINT32_MAX; /**< 右オペランドの解決済みフィールドインデックス */
  bool compare_rhs_has_dot = false;        /**< 右オペランドがドット区切りパスか */
  bool compare_rhs_root = false;           /**< 右オペランドが明示 root.X（値側を走査しない） */
  double compare_rhs_float = 0.0;          /**< 右オペランドの浮動小数リテラル値（float_literal 種別用） */
  /** @brief 64bit 整数リテラル RHS の事前パース値（シリアライズせず読み込み時に再構築） */
  union {
    std::int64_t  compare_rhs_int64 = 0;
    std::uint64_t compare_rhs_uint64;
  };
  special_var_kind compare_rhs_special = special_var_kind::none; /**< loop_special / parent_loop_special の事前分類 */
  bool compare_rhs_is_size = false;        /**< 変数 RHS が `.size` 終端（基底サイズ解決）か */
  /** @brief 比較 RHS ドット区切りパスの階層別フィールドインデックス（事前解決・型なし検証付き） */
  std::array<std::uint32_t, 4> compare_rhs_path_indices{};
  std::uint8_t compare_rhs_path_hint_len = 0;
  /** @brief コンパイル時に事前計算されたフィルタ特殊フラグ（ホットパスのループ排除用）
   *  bit 0: json フィルタ含有
   *  bit 1: chrono format フィルタ含有
   */
  std::uint8_t filter_flags = 0;
  /** @brief key が文字列リテラル時の unescape 済み literals インデックス（シリアライズせずコンパイル/ロード時に再構築） */
  std::uint32_t key_literal_idx = UINT32_MAX;
  /** @brief 最初の format フィルタの書式文字列 literals インデックス（シリアライズせずコンパイル/ロード時に再構築） */
  std::uint32_t chrono_format_idx = UINT32_MAX;
  /** @brief セクションフィルタパイプライン（順序付きオペコード列） */
  struct section_op {
    section_filter_op_kind kind = section_filter_op_kind::reverse;
    std::int32_t arg = 0;  /**< take/skip/take_last/skip_last の引数、stride の取得数 */
    std::int32_t arg2 = 0; /**< stride のスキップ数 */
    std::string_view str_arg1; /**< join の separator 文字列 */
    std::uint32_t str_arg1_idx = UINT32_MAX; /**< str_arg1 の literals インデックス（rebind_views 用） */
  };
  static constexpr std::uint8_t max_section_ops = 4;
  std::array<section_op, max_section_ops> section_ops{};
  std::uint8_t section_op_count = 0;
  std::vector<string_filter_entry> filters; /**< 文字列フィルタチェーン */
  std::vector<int_filter_entry> int_filters; /**< 整数フィルタチェーン */
  std::vector<float_filter_entry> float_filters; /**< 実数フィルタチェーン */
  /** @brief フィルタ適用順（テンプレート記述順）。0=string / 1=int / 2=float。
   *  混在チェーン（例: add(1) | repeat(2)）を記述どおり左から右に適用するために使用する。 */
  std::vector<std::uint8_t> filter_order;
};

/**
 * @brief 中間命令
 * @details オペコードと最大3つのオペランドからなる中間表現命令。
 *          operand はリテラルインデックスまたはジャンプ先オフセット、
 *          operand2 は変数参照インデックスとして使用される。
 * @note 第2メンバは `bool section_simple`。位置指定の集約初期化 `{op, 0, ...}` では
 *       定数 0/1 が暗黙に bool へ変換されてオペランドがズレても気付きにくいため、
 *       命令生成には `bytecode::add_instruction(...)` または指示付き初期化
 *       （`.op = ..., .operand = ...`）を使用する。
 */
struct bc_instruction {
  bc_opcode op;                    /**< オペコード */
  bool section_simple = false;     /**< コンパイル時解決: emit_section 本体が literal/litvar のみ（シリアライズせずロード時再計算） */
  std::uint32_t operand = 0;       /**< リテラルインデックスまたはジャンプ先オフセット */
  std::uint32_t operand2 = 0;      /**< 変数参照インデックス（セクション/inverted/if用） */
  std::uint32_t operand3 = 0;      /**< else_target（セクション/inverted の else 本体開始、0 = なし） */
};
static_assert(sizeof(bc_instruction) == 16, "bc_instruction must keep compact layout");

struct bytecode;

/**
 * @brief 名前付きpartialエントリ
 * @details プリコンパイルされたpartial本体のバイトコード。
 *          コンパイル時に各 {{#partialdef name}}...{{/partialdef}} から生成される。
 */
struct partial_entry {
  std::string name;              /**< partial 名 */
  std::shared_ptr<bytecode> bc;  /**< プリコンパイル済みバイトコード */
  bool local = false;            /**< local partial の場合 true（名前検索では参照不可） */
};

/**
 * @brief コンパイル済みバイトコード
 * @details 命令列、リテラルテーブル、変数参照テーブルを保持する。
 *          bc_compiler によって生成され、bc_template によって実行される。
 */
struct bytecode {
  std::vector<bc_instruction> instructions;  /**< 命令列 */
  std::vector<std::string> literals;         /**< リテラル文字列テーブル */
  std::vector<bc_var_ref> var_refs;          /**< 変数参照テーブル */
  std::size_t literal_total_size = 0;        /**< 全リテラルの合計サイズ（出力バッファ事前確保用） */
  error_ctx error{};                         /**< コンパイル時エラー（非ゼロ ec でエラー） */
  std::string template_storage;              /**< テンプレート文字列（string_view の生存期間保証用） */
  std::vector<partial_entry> partial_entries;/**< プリコンパイル済みpartialエントリ（call_partial 用） */
  bool is_simple = false;                   /**< コンパイル時解決: 単純テンプレ（litvar/literal/halt のみ）なら高速パスを使用 */

  /** @brief custom_error_message が storage 内を指す場合のオフセット（O(1) 範囲判定） */
  static std::size_t moved_error_offset(error_ctx const& err, std::string const& storage) noexcept {
    auto const msg = err.custom_error_message;
    if (msg.empty() || storage.empty()) return std::string::npos;
    auto const* const storage_begin = storage.data();
    auto const* const storage_end   = storage_begin + storage.size();
    auto const* const msg_begin     = msg.data();
    auto const* const msg_end       = msg_begin + msg.size();
    std::less_equal<void const*> const le;
    if (!le(static_cast<void const*>(storage_begin), static_cast<void const*>(msg_begin)) ||
        !le(static_cast<void const*>(msg_end), static_cast<void const*>(storage_end))) {
      return std::string::npos;
    }
    return static_cast<std::size_t>(msg_begin - storage_begin);
  }

  /** @brief move 後に記録したオフセットで custom_error_message を再束縛する */
  static void apply_moved_error_view(error_ctx& err, std::string const& storage, std::size_t offset, std::size_t len) noexcept {
    if (offset != std::string::npos) {
      err.custom_error_message = std::string_view(storage.data() + offset, len);
    }
  }

  bytecode() = default;
  bytecode(bytecode const& o)
      : instructions(o.instructions), literals(o.literals), var_refs(o.var_refs),
        literal_total_size(o.literal_total_size), error(o.error),
        template_storage(o.template_storage), partial_entries(o.partial_entries),
        is_simple(o.is_simple) { rebind_views(); }
  bytecode(bytecode&& o) noexcept
      : instructions(std::move(o.instructions)), literals(std::move(o.literals)),
        var_refs(std::move(o.var_refs)), literal_total_size(o.literal_total_size),
        partial_entries(std::move(o.partial_entries)), is_simple(o.is_simple) {
    /** error.custom_error_message は template_storage 内を指しうるため、
     *  SSO 文字列の move 前に位置を記録し、move 後の storage 内へ再束縛する。 */
    std::size_t const msg_offset = moved_error_offset(o.error, o.template_storage);
    std::size_t const msg_len    = o.error.custom_error_message.size();
    error            = o.error;
    template_storage = std::move(o.template_storage);
    apply_moved_error_view(error, template_storage, msg_offset, msg_len);
  }
  bytecode& operator=(bytecode const& o) {
    if (this != &o) {
      instructions = o.instructions;
      literals = o.literals;
      var_refs = o.var_refs;
      literal_total_size = o.literal_total_size;
      error = o.error;
      template_storage = o.template_storage;
      partial_entries = o.partial_entries;
      is_simple = o.is_simple;
      rebind_views();
    }
    return *this;
  }
  bytecode& operator=(bytecode&& o) noexcept {
    if (this != &o) {
      std::size_t const msg_offset = moved_error_offset(o.error, o.template_storage);
      std::size_t const msg_len    = o.error.custom_error_message.size();
      instructions = std::move(o.instructions);
      literals = std::move(o.literals);
      var_refs = std::move(o.var_refs);
      literal_total_size = o.literal_total_size;
      error = o.error;
      template_storage = std::move(o.template_storage);
      partial_entries = std::move(o.partial_entries);
      is_simple = o.is_simple;
      apply_moved_error_view(error, template_storage, msg_offset, msg_len);
    }
    return *this;
  }

  /** @brief 各 emit_section 命令の単純ボディ判定（literal/litvar のみ）を命令列から再計算する */
  void recompute_section_simple_flags() noexcept {
    for (std::size_t i = 0; i < instructions.size(); ++i) {
      auto& inst = instructions[i];
      inst.section_simple = false;
      if (inst.op != bc_opcode::emit_section) continue;
      bool simple = (inst.operand > i + 1 && inst.operand <= instructions.size());
      if (simple) {
        for (std::size_t j = i + 1; j + 1 < inst.operand; ++j) {
          auto const op = instructions[j].op;
          if (op != bc_opcode::emit_literal && op != bc_opcode::emit_litvar && op != bc_opcode::emit_litvar_raw) {
            simple = false;
            break;
          }
        }
      }
      inst.section_simple = simple;
    }
  }

  /** @brief 自身とネストされた partial の単純セクションボディフラグを再計算する */
  void recompute_section_simple_flags_recursive(int depth = 0) noexcept {
    recompute_section_simple_flags();
    if (depth >= 64) return;
    for (auto const& entry : partial_entries) {
      if (entry.bc) entry.bc->recompute_section_simple_flags_recursive(depth + 1);
    }
  }

  /**
   * @brief 命令を追加する
   * @param op オペコード
   * @param operand 第1オペランド（デフォルト0）
   * @param operand2 第2オペランド（デフォルト0）
   */
  void add_instruction(bc_opcode op, std::uint32_t operand = 0, std::uint32_t operand2 = 0) {
    instructions.push_back({op, false, operand, operand2});
  }

  /**
   * @brief 命令を追加する（else_target 付き）
   * @param op オペコード
   * @param operand 第1オペランド
   * @param operand2 第2オペランド
   * @param operand3 第3オペランド（else_target）
   */
  void add_instruction(bc_opcode op, std::uint32_t operand, std::uint32_t operand2, std::uint32_t operand3) {
    instructions.push_back({op, false, operand, operand2, operand3});
  }

  /**
   * @brief リテラルを追加する
   * @param lit 追加するリテラル文字列
   * @return 追加されたリテラルのインデックス
   */
  std::uint32_t add_literal(std::string_view lit) {
    auto idx = static_cast<std::uint32_t>(literals.size());
    literals.emplace_back(lit);
    return idx;
  }

  /**
   * @brief 変数参照を追加する
   * @param key 変数名
   * @return 追加された変数参照のインデックス
   */
  std::uint32_t add_var_ref(std::string_view key) {
    auto idx = static_cast<std::uint32_t>(var_refs.size());
    bc_var_ref ref;
    ref.key = std::string{key};
    ref.field_index = UINT32_MAX;
    ref.has_dot = (key.find('.') != std::string_view::npos);
    ref.is_loop_parent = key.starts_with("loop.parent.");
    ref.special = classify_special_var(key);
    var_refs.push_back(std::move(ref));
    return idx;
  }

  /**
   * @brief 変数参照にフィールドインデックスを設定する
   * @param var_ref_idx 設定対象の変数参照インデックス
   * @param field_index glaze リフレクションで解決したフィールドインデックス
   */
  void set_field_index(std::uint32_t var_ref_idx, std::uint32_t field_index) {
    var_refs[var_ref_idx].field_index = field_index;
  }

  static constexpr int max_partial_scope_depth = 64;
  using root_key_probe_fn = bool (*)(std::string_view) noexcept;

  static constexpr bool always_may_exist_in_root(std::string_view) noexcept { return true; }

  /**
   * @brief このバイトコード自身に partial スコープ正規化による変更が必要かを非破壊で判定する
   * @param may_exist_in_root キーがルート型に存在し得るなら true を返す関数ポインタ
   */
  [[nodiscard]] bool needs_partial_scope_update_self(root_key_probe_fn may_exist_in_root) const noexcept {
    bool needs_fallback = false;
    for (auto const& ref : var_refs) {
      if (ref.is_explicit_root) {
        if (ref.root_fallback != root_fb_proven) {
          needs_fallback = true;
        }
        continue;
      }
      bool const unknown_member = (ref.special == special_var_kind::loop_unknown ||
                                   ref.special == special_var_kind::lp_unknown);
      if ((ref.special == special_var_kind::none || unknown_member) &&
          (!ref.is_loop_parent || unknown_member)) {
        if (ref.has_dot || may_exist_in_root(std::string_view{ref.key}) ||
            ref.root_fallback != root_fb_none) {
          if (ref.root_fallback != root_fb_unproven) {
            return true;
          }
          needs_fallback = true;
        }
      }
    }
    return needs_fallback && is_simple;
  }

  /**
   * @brief このバイトコードおよびネストされた partial 群に正規化変更が必要かを再帰判定する
   */
  [[nodiscard]] bool needs_partial_scope_update(root_key_probe_fn may_exist_in_root, int depth = 0) const noexcept {
    if (depth > max_partial_scope_depth) {
      return false;
    }
    if (needs_partial_scope_update_self(may_exist_in_root)) {
      return true;
    }
    for (auto const& entry : partial_entries) {
      if (entry.bc && entry.bc->needs_partial_scope_update(may_exist_in_root, depth + 1)) {
        return true;
      }
    }
    return false;
  }

  /**
   * @brief このバイトコード自身の参照を partial 実行時スコープ（現在値 → ルート）へ正規化する
   * @details ルート型に存在しない単一キー参照（ドットなし・root_fb_none）はルートフォールバックが
   *          絶対に成功しないため root_fb_none のまま維持し、全参照が不要なら is_simple を保つ。
   *          ドットパス参照・ルート型に存在し得るキー・既存の非 none 参照は保守的に
   *          root_fb_unproven とし、is_simple を無効化する。
   */
  void mark_partial_scope_self(root_key_probe_fn may_exist_in_root) noexcept {
    bool needs_fallback = false;
    for (auto& ref : var_refs) {
      /** 明示 root.X は partial 内でも値側を走査しない（root の proven を維持する） */
      if (ref.is_explicit_root) {
        if (ref.root_fallback != root_fb_proven) {
          needs_fallback = true;
        }
        continue;
      }
      /** partial は実行時にループ要素など別の型を現在値として受け取り得るため、
       *  通常参照（special == none）に加えて未知 loop.* メンバー（実在フィールド
       *  として値 → root の順で解決される参照）を判定対象とする。
       *  既知メタ（this / loop.index 等）は実行時ループ状態で解決されるため対象外。 */
      bool const unknown_member = (ref.special == special_var_kind::loop_unknown ||
                                   ref.special == special_var_kind::lp_unknown);
      if ((ref.special == special_var_kind::none || unknown_member) &&
          (!ref.is_loop_parent || unknown_member)) {
        if (ref.has_dot || may_exist_in_root(std::string_view{ref.key}) ||
            ref.root_fallback != root_fb_none) {
          ref.root_fallback = root_fb_unproven;
          needs_fallback = true;
        }
      }
    }
    if (needs_fallback) {
      is_simple = false;
    }
  }

  /**
   * @brief 判定関数に基づき自身とネストされた partial を実行時スコープへ再帰正規化する
   */
  void mark_partial_scope(root_key_probe_fn may_exist_in_root, int depth = 0) noexcept {
    if (depth > max_partial_scope_depth) {
      return;
    }
    mark_partial_scope_self(may_exist_in_root);
    for (auto const& entry : partial_entries) {
      if (entry.bc) {
        entry.bc->mark_partial_scope(may_exist_in_root, depth + 1);
      }
    }
  }

  /**
   * @brief partial の参照を呼び出し時の現在値 → ルートの二段解決に切り替える（型消去・保守的版）
   * @details ルート型が不明な場合は全通常参照を未実証としてマークする。
   */
  void mark_partial_scope() noexcept {
    mark_partial_scope(&always_may_exist_in_root);
  }

  /** @brief デシリアライズ済みバイトコードの全 partial を実行時スコープへ正規化する（型消去・保守的版） */
  void mark_partial_scopes() noexcept {
    for (auto const& entry : partial_entries) {
      if (entry.bc) {
        entry.bc->mark_partial_scope();
      }
    }
  }

  /**
   * @brief 現在の命令数を取得する
   * @return 命令列のサイズ
   */
  std::size_t current_offset() const noexcept { return instructions.size(); }

  /**
   * @brief 指定した命令のジャンプ先オペランドを書き換える
   * @param instr_idx 書き換え対象の命令インデックス
   * @param target ジャンプ先オフセット
   */
  void patch_jump(std::size_t instr_idx, std::uint32_t target) noexcept {
    instructions[instr_idx].operand = target;
  }

  /** @brief error.custom_error_message が template_storage 内を指す場合に再束縛する */
  void rebind_error_view() {
    if (error.custom_error_message.empty() || template_storage.empty()) return;
    std::string_view const msg = error.custom_error_message;
    // 見つからなければ静的リテラル（"nesting too deep" 等）とみなしてそのままにする
    auto const pos = template_storage.find(msg);
    if (pos != std::string::npos) {
      error.custom_error_message = std::string_view(template_storage.data() + pos, msg.size());
    }
  }

  /**
   * @brief フィルタ文字列ビューを literals の実体に再紐付けする
   * @details コピー後に string_view が旧ストレージを指したままになる SSO 対策。
   *          事前計算した literals インデックスで O(1) 再束縛し、インデックス未設定の
   *          手組みエントリのみ従来どおり内容一致で探索する。
   */
  void rebind_views() {
    rebind_error_view();
    auto rebind_one = [this](std::string_view& view, std::uint32_t& idx) {
      if (idx != UINT32_MAX && idx < literals.size()) {
        view = literals[idx];
        return;
      }
      if (view.empty()) return;
      for (std::size_t i = 0; i < literals.size(); ++i) {
        if (std::string_view{literals[i]} == view) {
          view = literals[i];
          idx  = static_cast<std::uint32_t>(i);
          break;
        }
      }
    };
    for (auto& ref : var_refs) {
      for (auto& f : ref.filters) {
        rebind_one(f.str_arg1, f.str_arg1_idx);
        rebind_one(f.str_arg2, f.str_arg2_idx);
      }
      for (std::uint8_t i = 0; i < ref.section_op_count; ++i) {
        rebind_one(ref.section_ops[i].str_arg1, ref.section_ops[i].str_arg1_idx);
      }
    }
  }

  /**
   * @brief バイトコードを可読な形式に逆アセンブルする
   * @details デバッグと最適化のために、命令列・リテラルテーブル・変数参照テーブルを
   *          人間に読みやすい形式で出力する。
   * @return std::string 逆アセンブル結果の文字列
   */
  [[nodiscard]] std::string disassemble() const;
};

} // namespace injamm::detail
