#pragma once

#include "ct_chunk.hpp"
#include "filters.hpp"
#include "parse.hpp"
#include <cstddef>
#include <span>
#include <string_view>

namespace injamm::detail {

/**
 * @brief コンパイル時パーサーのコンテキスト（SoA 形式）
 * @details テンプレートのパース中に、チャンクの種類・テキスト・フラグ・本体範囲などを
 *          ct_parsed_template に逐次追加するための補助構造体。
 *          SoA（Structure of Arrays）形式で各チャンク情報を保持する。
 * @tparam MaxChunks 保持可能な最大チャンク数
 */
template <std::size_t MaxChunks>
struct ct_parse_context {
  /** @brief パース結果を格納するテンプレート */
  ct_parsed_template<MaxChunks> tmpl{};

  /**
   * @brief リテラルチャンクを追加する
   * @param text リテラル文字列
   * @return 追加されたチャンクのインデックス
   */
  constexpr std::size_t push_literal(std::string_view text) {
    auto idx = tmpl.size;
    tmpl.push_literal(text);
    return idx;
  }

  /**
   * @brief プレースホルダチャンクを追加する
   * @param key 変数キー（例: "name"）
   * @param raw 生出力モード（{{{var}}} の場合に true）
   * @param filter_list 適用するフィルタのリスト
   * @return 追加されたチャンクのインデックス
   */
  constexpr std::size_t
  push_placeholder(std::string_view key, bool raw,
                   std::span<string_filter_entry const> filter_list = {},
                   std::span<int_filter_entry const> int_filter_list = {},
                   std::span<float_filter_entry const> float_filter_list = {},
                   std::span<std::uint8_t const> filter_order = {}) {
    auto idx = tmpl.size;
    tmpl.push_placeholder(key, raw, filter_list, int_filter_list, float_filter_list, filter_order);
    return idx;
  }

  /**
   * @brief セクションチャンクを追加する
   * @param key        セクションキー
   * @param body_start 本体の開始チャンクインデックス
   * @param body_end   本体の終了チャンクインデックス
   * @return 追加されたチャンクのインデックス
   */
  constexpr std::size_t push_section(std::string_view key, std::size_t body_start, std::size_t body_end,
                                      std::size_t else_start = 0, std::size_t else_end = 0,
                                      std::span<bc_var_ref::section_op const> ops = {}) {
    auto idx = tmpl.size;
    tmpl.push_section(key, body_start, body_end, else_start, else_end, ops);
    return idx;
  }

  /**
   * @brief 逆セクションチャンクを追加する
   * @param key        セクションキー
   * @param body_start 本体の開始チャンクインデックス
   * @param body_end   本体の終了チャンクインデックス
   * @return 追加されたチャンクのインデックス
   */
  constexpr std::size_t push_inverted(std::string_view key, std::size_t body_start, std::size_t body_end) {
    auto idx = tmpl.size;
    tmpl.push_inverted(key, body_start, body_end);
    return idx;
  }

  /**
   * @brief @var チャンクを追加する
   * @param var @index / @first / @last / @root の種別
   * @return 追加されたチャンクのインデックス
   */
  constexpr std::size_t push_at_var(at_var_kind var) {
    auto idx = tmpl.size;
    tmpl.push_at_var(var);
    return idx;
  }

  /**
   * @brief if/else チャンクを追加する
   * @param expr        条件式
   * @param then_start  then 節の開始チャンクインデックス
   * @param then_end    then 節の終了チャンクインデックス
   * @param else_start  else 節の開始チャンクインデックス
   * @param else_end    else 節の終了チャンクインデックス
   * @param filter_list 文字列フィルタのリスト
   * @param int_filter_list 整数フィルタのリスト
   * @param float_filter_list 実数フィルタのリスト
   * @return 追加されたチャンクのインデックス
   */
  constexpr std::size_t
  push_if(std::string_view expr, std::size_t then_start, std::size_t then_end,
          std::size_t else_start, std::size_t else_end,
          std::span<string_filter_entry const> filter_list = {},
          std::span<int_filter_entry const> int_filter_list = {},
          std::span<float_filter_entry const> float_filter_list = {},
          std::span<std::uint8_t const> filter_order = {}) {
    auto idx = tmpl.size;
    tmpl.push_if(expr, then_start, then_end, else_start, else_end,
                 filter_list, int_filter_list, float_filter_list, filter_order);
    return idx;
  }

  /**
   * @brief 既存の if チャンクの本体範囲を後から更新する
   * @param idx         更新対象のチャンクインデックス
   * @param then_start  then 節の開始チャンクインデックス
   * @param then_end    then 節の終了チャンクインデックス
   * @param else_start  else 節の開始チャンクインデックス
   * @param else_end    else 節の終了チャンクインデックス
   */
  constexpr void update_if(std::size_t idx, std::size_t then_start, std::size_t then_end,
                            std::size_t else_start = 0, std::size_t else_end = 0) {
    tmpl.body_starts[idx] = then_start;
    tmpl.body_ends[idx] = then_end;
    tmpl.else_starts[idx] = else_start;
    tmpl.else_ends[idx] = else_end;
  }

  /**
   * @brief 既存のセクションチャンクの本体範囲を後から更新する
   * @param idx         更新対象のチャンクインデックス
   * @param body_start  本体の開始チャンクインデックス
   * @param body_end    本体の終了チャンクインデックス
   * @param else_start  else 節の開始チャンクインデックス（省略時は 0）
   * @param else_end    else 節の終了チャンクインデックス（省略時は 0）
   */
  constexpr void update_section(std::size_t idx, std::size_t body_start, std::size_t body_end,
                                 std::size_t else_start = 0, std::size_t else_end = 0) {
    tmpl.body_starts[idx] = body_start;
    tmpl.body_ends[idx] = body_end;
    tmpl.else_starts[idx] = else_start;
    tmpl.else_ends[idx] = else_end;
  }

  /**
   * @brief break チャンクを追加する
   */
  constexpr void push_break() {
    tmpl.push_break();
  }

  /**
   * @brief continue チャンクを追加する
   */
  constexpr void push_continue() {
    tmpl.push_continue();
  }

  /**
   * @brief partial 参照チャンクを追加する
   * @param partial_index 事前スキャンされた partial 定義のインデックス
   * @param name          partial 名
   * @return 追加されたチャンクのインデックス
   */
  constexpr std::size_t push_partial_ref(std::size_t partial_index, std::string_view name) {
    auto idx = tmpl.size;
    tmpl.push_partial_ref(partial_index, name);
    return idx;
  }
};

/**
 * @brief 事前スキャン済み partialdef の本体終端を再利用する
 *
 * @details ct_parse_into が同じテンプレートを再走査して
 *          constexpr_find_close_partialdef を呼び直すのを避ける。事前スキャン結果に
 *          該当位置がなければ従来の探索へフォールバックする。
 */
/** @brief テンプレート内の "{{" 出現数（partial 名テーブル容量の上界） */
constexpr std::size_t ct_count_tag_openings(std::string_view sv) noexcept {
  std::size_t count = 0;
  std::size_t pos   = 0;
  while (pos < sv.size()) {
    auto p = constexpr_find(sv, "{{", pos);
    if (p == std::string_view::npos) break;
    ++count;
    pos = p + 2;
  }
  return count;
}

/**
 * @brief チャンク数を事前計測するための軽量パース結果
 * @details 実チャンク配列と同じ push 操作を受けるが、チャンク本体は保持せず size のみ数える。
 *          partial 定義の範囲管理だけは実パースと同じく必要なので固定長配列で保持する。
 * @tparam PartialCap partial 定義・参照名テーブルの容量（テンプレート内 "{{" 出現数以上）
 */
template <std::size_t PartialCap>
struct ct_count_template {
  struct text_slots {
    std::string_view dummy{};
    constexpr std::string_view& operator[](std::size_t) noexcept { return dummy; }
  };
  struct flag_slots {
    std::uint8_t dummy{};
    constexpr std::uint8_t& operator[](std::size_t) noexcept { return dummy; }
  };
  std::array<std::string_view, PartialCap> partial_names{};
  std::array<std::size_t, PartialCap>      partial_body_starts{};
  std::array<std::size_t, PartialCap>      partial_body_ends{};
  std::array<bool, PartialCap>             partial_local{};
  std::size_t                              partial_count{};
  std::size_t                              partial_total{};
  std::size_t                              size{};
  error_ctx                                parse_error{};
  text_slots                               texts{};
  flag_slots                               flags{};

  constexpr void push_literal(std::string_view) noexcept { ++size; }
  constexpr void push_placeholder(std::string_view, bool, std::span<string_filter_entry const> = {},
                                  std::span<int_filter_entry const> = {},
                                  std::span<float_filter_entry const> = {},
                                  std::span<std::uint8_t const> = {}) noexcept {
    ++size;
  }
  constexpr void push_section(std::string_view, std::size_t, std::size_t, std::size_t = 0, std::size_t = 0,
                              std::span<bc_var_ref::section_op const> = {}) noexcept {
    ++size;
  }
  constexpr void push_inverted(std::string_view, std::size_t, std::size_t, std::size_t = 0, std::size_t = 0) noexcept {
    ++size;
  }
  constexpr void push_at_var(at_var_kind) noexcept { ++size; }
  constexpr void push_if(std::string_view, std::size_t, std::size_t, std::size_t, std::size_t,
                         std::span<string_filter_entry const> = {}, std::span<int_filter_entry const> = {},
                         std::span<float_filter_entry const> = {},
                         std::span<std::uint8_t const> = {}) noexcept {
    ++size;
  }
  constexpr void push_break() noexcept { ++size; }
  constexpr void push_continue() noexcept { ++size; }
  constexpr void push_partial_ref(std::size_t, std::string_view) noexcept { ++size; }
};

/** @brief ct_count_template 用の軽量コンテキスト（チャンクを保持せず数だけ数える） */
template <std::size_t PartialCap>
struct ct_count_context {
  ct_count_template<PartialCap> tmpl{};

  constexpr std::size_t push_literal(std::string_view text) {
    auto idx = tmpl.size;
    tmpl.push_literal(text);
    return idx;
  }
  constexpr std::size_t push_placeholder(std::string_view key, bool raw,
                                         std::span<string_filter_entry const> filter_list = {},
                                         std::span<int_filter_entry const> int_filter_list = {},
                                         std::span<float_filter_entry const> float_filter_list = {},
                                         std::span<std::uint8_t const> filter_order = {}) {
    auto idx = tmpl.size;
    tmpl.push_placeholder(key, raw, filter_list, int_filter_list, float_filter_list, filter_order);
    return idx;
  }
  constexpr std::size_t push_section(std::string_view key, std::size_t body_start, std::size_t body_end,
                                     std::size_t else_start = 0, std::size_t else_end = 0,
                                     std::span<bc_var_ref::section_op const> ops = {}) {
    auto idx = tmpl.size;
    tmpl.push_section(key, body_start, body_end, else_start, else_end, ops);
    return idx;
  }
  constexpr std::size_t push_inverted(std::string_view key, std::size_t body_start, std::size_t body_end) {
    auto idx = tmpl.size;
    tmpl.push_inverted(key, body_start, body_end);
    return idx;
  }
  constexpr std::size_t push_at_var(at_var_kind var) {
    auto idx = tmpl.size;
    tmpl.push_at_var(var);
    return idx;
  }
  constexpr std::size_t push_if(std::string_view expr, std::size_t then_start, std::size_t then_end,
                                std::size_t else_start, std::size_t else_end,
                                std::span<string_filter_entry const> filter_list = {},
                                std::span<int_filter_entry const> int_filter_list = {},
                                std::span<float_filter_entry const> float_filter_list = {},
                                std::span<std::uint8_t const> filter_order = {}) {
    auto idx = tmpl.size;
    tmpl.push_if(expr, then_start, then_end, else_start, else_end, filter_list, int_filter_list,
                 float_filter_list, filter_order);
    return idx;
  }
  constexpr void update_if(std::size_t, std::size_t, std::size_t, std::size_t = 0, std::size_t = 0) {}
  constexpr void update_section(std::size_t, std::size_t, std::size_t, std::size_t = 0, std::size_t = 0) {}
  constexpr void push_break() { tmpl.push_break(); }
  constexpr void push_continue() { tmpl.push_continue(); }
  constexpr std::size_t push_partial_ref(std::size_t partial_index, std::string_view name) {
    auto idx = tmpl.size;
    tmpl.push_partial_ref(partial_index, name);
    return idx;
  }
};

template <typename Ctx>
constexpr std::size_t find_prescan_partialdef_end(Ctx const& ctx,
                                                  std::string_view tmpl, std::size_t pos,
                                                  std::size_t source_offset) noexcept {
  if (pos > tmpl.size()) return constexpr_find_close_partialdef(tmpl, pos);
  std::size_t const abs = source_offset + pos;
  std::size_t       lo  = 0;
  std::size_t       hi  = ctx.tmpl.partial_count;
  while (lo < hi) {
    std::size_t const mid = lo + (hi - lo) / 2;
    if (ctx.tmpl.partial_body_starts[mid] < abs)
      lo = mid + 1;
    else
      hi = mid;
  }
  if (lo < ctx.tmpl.partial_count && ctx.tmpl.partial_body_starts[lo] == abs) {
    auto const end = ctx.tmpl.partial_body_ends[lo];
    if (end >= source_offset && end - source_offset <= tmpl.size())
      return end - source_offset;
  }
  return constexpr_find_close_partialdef(tmpl, pos);
}

/**
 * @brief セクション / if 本体の閉じタグをスタック走査で探索する
 *
 * @details VM (bytecode_compile.hpp compile_body_impl の expected_close 検証) と
 *          同じ一致規則に揃える:
 *          - 開始タグ（{{#...}} / {{^...}}、{{#if X}} は閉じキー "if" に正規化）は
 *            スタックに積む
 *          - 閉じタグ {{/k}} はスタック top と一致しなければならない
 *            （不一致は syntax_error "mismatched closing tag"。SYNTAX.md の仕様）
 *          - 領域終端までに対応する閉じタグがなければ unexpected_end
 *            （VM と同じく最も内側の未閉鎖セクションを報告する）
 *          - 期待キーが空（{{#}}）のときは任意の閉じタグを受け入れる（VM の
 *            expected_close 空チェックと同じ）
 *          {{{ }}} と {{! }} は本体パースと同じ規則でスキップする。
 *          partialdef は VM と同じく本体ごと読み飛ばす。
 *
 * @param tmpl      走査対象（現在の再帰レベルの領域）
 * @param pos       走査開始位置（開始タグの直後）
 * @param close_key 探索する閉じタグキー
 * @param tag_start unexpected_end のエラー位置（自分の開始タグの位置）
 * @param err       エラー設定先（既にエラーがあれば上書きしない）
 * @param close_end 発見時の閉じタグ終端位置（チルダ等でタグ長が可変のため）
 * @param close_is_exists 自分自身が {{#exists var}} / {{^exists var}} か
 * @return 閉じタグの開始位置。見つからなければ std::string_view::npos
 */
[[nodiscard]] constexpr std::size_t find_section_close(std::string_view tmpl, std::size_t pos,
                                                       std::string_view close_key, std::size_t tag_start,
                                                       error_ctx& err, std::size_t& close_end,
                                                       bool close_is_exists = false) noexcept {
  constexpr int max_depth = 256;  // VM max_nesting_depth と同等（自分自身の分を含む）
  std::array<std::string_view, max_depth> keys{};
  std::array<std::size_t, max_depth>      starts{};
  std::array<bool, max_depth>             is_exists{};
  int                                     depth = 1;  // 自分自身の分
  keys[0]      = close_key;
  starts[0]    = tag_start;
  is_exists[0] = close_is_exists;
  std::size_t search = pos;
  while (search < tmpl.size()) {
    auto open_pos = constexpr_find(tmpl, "{{", search);
    if (open_pos == std::string_view::npos) break;
    // {{{ raw プレースホルダは }}} までスキップ（未閉鎖は本体パースと同じく 1 バイト進める）
    if (open_pos + 2 < tmpl.size() && tmpl[open_pos + 2] == '{') {
      auto end = constexpr_find(tmpl, "}}}", open_pos + 3);
      search = (end == std::string_view::npos) ? open_pos + 1 : end + 3;
      continue;
    }
    // コメントはネストした {{ }} を考慮してスキップ（本体パースと同じ）
    if (auto bang = find_comment_bang(tmpl, open_pos); bang != std::string_view::npos) {
      auto comment_end = find_bang_comment_end(tmpl, bang);
      search = (comment_end == std::string_view::npos) ? open_pos + 1 : comment_end;
      continue;
    }
    auto tag_end = constexpr_find(tmpl, "}}", open_pos + 2);
    if (tag_end == std::string_view::npos) {  // 本体パースと同じく "{" リテラル扱いで 1 進む
      search = open_pos + 1;
      continue;
    }
    // チルダ付きタグ ({{~#if x~}} 等) を本体パース 348-356 行と同じ規則で正規化
    auto inner_raw     = tmpl.substr(open_pos + 2, tag_end - open_pos - 2);
    bool leading_tilde  = inner_raw.starts_with("~");
    bool trailing_tilde = inner_raw.ends_with("~") && inner_raw.size() > 1;
    auto inner = trim_sv(inner_raw);
    if (leading_tilde && inner.size() > 1 && inner.front() == '~')
      inner = trim_sv(inner.substr(1));
    if (trailing_tilde && inner.size() > 1 && inner.back() == '~')
      inner = trim_sv(inner.substr(0, inner.size() - 1));
    search = tag_end + 2;
    if (inner.empty()) continue;
    if (inner == "/partialdef") continue;  // VM と同じく黙ってスキップ
    if (inner.starts_with("#")) {
      auto k = trim_sv(inner.substr(1));
      if (k == "break" || k == "continue") continue;  // 構造に無関係（VM と同じ）
      if (k.starts_with("partialdef ")) {
        // VM と同じく partialdef 本体を読み飛ばす（定義位置は別途処理済み）
        auto close_tag = constexpr_find_close_partialdef(tmpl, search);
        if (close_tag == std::string_view::npos) {
          if (err.ec == error_code::none) err = error_ctx{open_pos, error_code::unexpected_end, "partialdef"};
          return std::string_view::npos;
        }
        search = close_tag + 15;
        continue;
      }
      if (k.starts_with("partial ") || k.starts_with("partiallocal ")) continue;  // 構造に無関係
      bool nested_exists = false;
      if (k.starts_with("exists ") || k.starts_with("exists\t")) {
        k             = trim_sv(k.substr(7));
        nested_exists = true;
      }
      // {{#if X}} の閉じキーは "if"（VM compile_if と同じ）。if 以外はベースキー（パイプ前）
      if (k == "if" || (k.size() > 2 && k[2] == ' ' && k.starts_with("if"))) {
        k = "if";
      } else if (auto parts = split_by_pipe(k); parts.size() > 1) {
        k = parts[0];
      }
      if (depth >= max_depth) {
        if (err.ec == error_code::none)
          err = error_ctx{tag_end + 2, error_code::syntax_error, "nesting too deep"};
        return std::string_view::npos;
      }
      keys[depth]      = k;
      starts[depth]    = open_pos;
      is_exists[depth] = nested_exists;
      ++depth;
      continue;
    }
    if (inner.starts_with("^")) {
      // {{^...}} はキーをそのまま使う（VM compile_inverted と同じ。{{^if x}} も if にならない）
      auto k = trim_sv(inner.substr(1));
      bool nested_exists = false;
      if (k.starts_with("exists ") || k.starts_with("exists\t")) {
        k             = trim_sv(k.substr(7));
        nested_exists = true;
      }
      if (depth >= max_depth) {
        if (err.ec == error_code::none)
          err = error_ctx{tag_end + 2, error_code::syntax_error, "nesting too deep"};
        return std::string_view::npos;
      }
      keys[depth]      = k;
      starts[depth]    = open_pos;
      is_exists[depth] = nested_exists;
      ++depth;
      continue;
    }
    if (inner.starts_with("/")) {
      auto k = trim_sv(inner.substr(1));
      --depth;
      // 期待キーが空（{{#}}）の場合は VM と同じく任意の閉じタグを受け入れる
      bool close_ok = keys[depth].empty() || keys[depth] == k || (is_exists[depth] && k == "exists");
      if (!close_ok) {
        if (err.ec == error_code::none)
          err = error_ctx{open_pos, error_code::syntax_error, "mismatched closing tag"};
        return std::string_view::npos;
      }
      if (depth == 0) {
        close_end = tag_end + 2;
        return open_pos;  // 対応する閉じタグ発見
      }
      continue;
    }
    // 変数 / else / partial / this 等は閉じ対応に無関係
  }
  // 終端到達: 未閉鎖。VM と同じく最も内側の未閉鎖セクションを報告する
  if (err.ec == error_code::none) {
    auto top           = depth - 1 < 0 ? 0 : depth - 1;
    auto report_top    = top >= max_depth ? max_depth - 1 : static_cast<std::size_t>(top);
    err = error_ctx{starts[report_top], error_code::unexpected_end, keys[report_top]};
  }
  return std::string_view::npos;
}

/**
 * @brief テンプレート文字列をコンパイル時にパースし、SoA 形式のチャンク列に出力する
 * @details 入力テンプレート内の `{{...}}` タグを検出しながら順次パースし、
 *          ct_parse_context を介してチャンクを追加していく。
 *          対応タグ:
 *          - `{{var}}` / `{{{var}}}`: プレースホルダ
 *          - `{{#section}}...{{/section}}`: セクション
 *          - `{{^section}}...{{/section}}`: 逆セクション
 *          - `{{#if X}}...{{else}}...{{/if}}`: 条件分岐
 *          - `{{#@var}}...{{/@var}}`: @var セクション
 *          - `{{^@var}}...{{/@var}}`: @var 逆セクション
 *          - `{{@index}}` / `{{@first}}` / `{{@last}}` / `{{@root}}`: @var
 * @tparam MaxChunks 保持可能な最大チャンク数
 * @param[out] ctx  パース結果を書き込むコンテキスト
 * @param[in]  tmpl 入力テンプレート文字列
 */
template <typename Ctx>
constexpr void ct_parse_into(Ctx& ctx, std::string_view tmpl,
                             bool trim_blocks = false, bool lstrip_blocks = false, int depth = 0,
                             std::size_t source_offset = 0) {
  if (depth > 256) {
    if (ctx.tmpl.parse_error.ec == error_code::none)
      ctx.tmpl.parse_error = error_ctx{0, error_code::syntax_error, "nesting too deep"};
    return;
  }
  auto getElseBody = [trim_blocks, lstrip_blocks](std::string_view body, std::size_t else_pos) {
    auto end = constexpr_find(body, "}}", else_pos + 2);
    if (end == std::string_view::npos) return std::string_view{};
    auto tail = body.substr(end + 2);
    if (trim_blocks) {
      if (tail.starts_with('\r')) tail.remove_prefix(1);
      if (tail.starts_with('\n')) tail.remove_prefix(1);
    }
    return lstrip_blocks ? trim_tail_whitespace_for_lstrip(tail) : tail;
  };
  auto sub_offset = [tmpl](std::string_view sub) -> std::size_t {
    if (sub.empty()) return tmpl.size();
    return static_cast<std::size_t>(sub.data() - tmpl.data());
  };

  /** @brief 現在のパース位置（バイトオフセット） */
  std::size_t pos = 0;

  // -- メインループ: テンプレート全体を走査しながらタグを解析する --
  while (pos < tmpl.size()) {
    /** ネスト超過など致命的なパースエラー後は再帰展開・走査を続けない（最初のエラーを保持） */
    if (ctx.tmpl.parse_error.ec != error_code::none) return;
    /** @brief {# ... #} コメントをスキップ（{{# はセクション/if タグなので除外） */
    auto tag_start     = constexpr_find(tmpl, "{{", pos);
    auto comment_limit = (tag_start == std::string_view::npos) ? tmpl.size() : tag_start;
    auto comment_start = std::string_view::npos;
    if (pos < comment_limit) {
      auto rel = constexpr_find(tmpl.substr(pos, comment_limit - pos), "{#");
      if (rel != std::string_view::npos) comment_start = pos + rel;
      while (comment_start != std::string_view::npos && comment_start > 0 && tmpl[comment_start - 1] == '{') {
        auto next_base = comment_start + 2;
        if (next_base >= comment_limit) {
          comment_start = std::string_view::npos;
          break;
        }
        auto next = constexpr_find(tmpl.substr(next_base, comment_limit - next_base), "{#");
        comment_start = (next == std::string_view::npos) ? std::string_view::npos : next_base + next;
      }
    }
    if (comment_start != std::string_view::npos) {
      if (comment_start > pos)
        ctx.push_literal(tmpl.substr(pos, comment_start - pos));
      auto comment_end = constexpr_find(tmpl, "#}", comment_start + 2);
      if (comment_end != std::string_view::npos) {
        pos = comment_end + 2;
      } else {
        ctx.push_literal(tmpl.substr(comment_start, 1));
        pos = comment_start + 1;
      }
      continue;
    }

    /** @brief `{{` が見つからない場合は、残り全体をリテラルとして追加して終了 */
    if (tag_start == std::string_view::npos) {
      ctx.push_literal(tmpl.substr(pos));
      break;
    }

    /** @brief `{{` より前にリテラル文字列があれば追加 */
    if (tag_start > pos) {
      auto literal = tmpl.substr(pos, tag_start - pos);
      if (lstrip_blocks && is_block_tag_start(tmpl, tag_start)) {
        literal = trim_tail_whitespace_for_lstrip(literal);
      }
      if (!literal.empty()) {
        ctx.push_literal(literal);
      }
    }

    // -- {{{ raw プレースホルダの処理 --
    /**
     * @brief 3連続の `{{{` は raw 出力（HTML エスケープなし）のプレースホルダ
     * @details `{{{var}}}` のように記述すると、値が HTML エスケープされずにそのまま出力される。
     *          ステンシルモード用。
     */
    if (tag_start + 2 < tmpl.size() && tmpl[tag_start + 2] == '{') {
      /** @brief `}}}` 終了タグを検索 */
      auto end = constexpr_find(tmpl, "}}}", tag_start + 3);
      if (end == std::string_view::npos) {
        /* 閉じタグがない場合は `{` をリテラルとして扱い 1 バイト進める */
        ctx.push_literal(tmpl.substr(tag_start, 1));
        pos = tag_start + 1;
        continue;
      }
      /** @brief {{{ と }}} の間をキーとして raw プレースホルダを追加 */
      auto raw_key = trim_sv(tmpl.substr(tag_start + 3, end - tag_start - 3));
      auto parts = split_by_pipe(raw_key);
      if (parts.overflow) {
        if (ctx.tmpl.parse_error.ec == error_code::none)
          ctx.tmpl.parse_error = error_ctx{tag_start, error_code::syntax_error, "too many filters"};
        return;
      }
      auto actual_key = parts[0];
      std::vector<string_filter_entry> filter_list;
      std::vector<int_filter_entry> int_filter_list;
      std::vector<float_filter_entry> float_filter_list;
      std::vector<std::uint8_t> filter_order;
      for (std::size_t fi = 1; fi < parts.size(); ++fi) {
        auto sf = parse_string_filter(parts[fi]);
        if (sf) {
          filter_list.push_back(*sf);
          filter_order.push_back(0);
          continue;
        }
        auto ifl = parse_int_filter(parts[fi]);
        if (ifl) {
          int_filter_list.push_back(*ifl);
          filter_order.push_back(1);
          continue;
        }
        auto ffl = parse_float_filter(parts[fi]);
        if (ffl) {
          float_filter_list.push_back(*ffl);
          filter_order.push_back(2);
          continue;
        }
        /** 未知のフィルタは VM (bc_compile) と同じ unknown_filter エラーにする（旧実装は黙って無視していた） */
        if (ctx.tmpl.parse_error.ec == error_code::none)
          ctx.tmpl.parse_error = error_ctx{tag_start, error_code::unknown_filter, parts[fi]};
      }
      ctx.push_placeholder(actual_key, true, filter_list, int_filter_list, float_filter_list, filter_order);
      pos = end + 3;
      if (trim_blocks && pos < tmpl.size()) { if (tmpl[pos] == '\n') ++pos; else if (tmpl[pos] == '\r') { if (pos + 1 < tmpl.size() && tmpl[pos + 1] == '\n') pos += 2; else ++pos; } }
      continue;
    }

    // -- {{! comment }} / {{~! comment ~}} をスキップ（ネストした {{ }} を考慮） --
    if (auto bang = find_comment_bang(tmpl, tag_start); bang != std::string_view::npos) {
      auto comment_end = find_bang_comment_end(tmpl, bang);
      if (comment_end == std::string_view::npos) {
        ctx.push_literal(tmpl.substr(tag_start, 1));
        pos = tag_start + 1;
      } else {
        pos = comment_end;
        if (trim_blocks && pos < tmpl.size()) { if (tmpl[pos] == '\n') ++pos; else if (tmpl[pos] == '\r') { if (pos + 1 < tmpl.size() && tmpl[pos + 1] == '\n') pos += 2; else ++pos; } }
      }
      continue;
    }

    // -- `}}` 終了タグの検索 --
    /** @brief 対応する `}}` の位置 */
    auto tag_end = constexpr_find(tmpl, "}}", tag_start + 2);
    if (tag_end == std::string_view::npos) {
      /* 閉じタグがない場合は `{` をリテラルとして扱い 1 バイト進める */
      ctx.push_literal(tmpl.substr(tag_start, 1));
      pos = tag_start + 1;
      continue;
    }

    /** @brief `{{` と `}}` の間の内容（前後の空白除去済み、tilde 除去） */
    auto inner_raw = tmpl.substr(tag_start + 2, tag_end - tag_start - 2);
    bool leading_tilde = inner_raw.starts_with("~");
    bool trailing_tilde = inner_raw.ends_with("~") && inner_raw.size() > 1;
    auto inner = trim_sv(inner_raw);
    if (leading_tilde && inner.size() > 1 && inner.front() == '~')
      inner = trim_sv(inner.substr(1));
    if (trailing_tilde && inner.size() > 1 && inner.back() == '~')
      inner = trim_sv(inner.substr(0, inner.size() - 1));
    pos = tag_end + 2;
    if (trim_blocks && pos < tmpl.size()) { if (tmpl[pos] == '\n') ++pos; else if (tmpl[pos] == '\r') { if (pos + 1 < tmpl.size() && tmpl[pos + 1] == '\n') pos += 2; else ++pos; } }

    /** @brief 空タグはスキップ */
    if (inner.empty()) {
      continue;
    }

    /**
     * @brief `/` で始まるタグ（閉じタグ）の処理
     * @details セクション本体は閉じタグ探索 (find_section_close) で VM と同じ
     *          規則ですでに検証済みのため、ここへ到達するのはトップレベルのみ
     *          （エラー済みセクションの残骸を除く）。
     *          VM (compile_impl) と同じくトップレベルの余分な閉じタグは
     *          stray closing tag エラーとし、残りを無視して停止する。
     */
    if (inner.starts_with("/")) {
      if (inner == "/partialdef") continue;  // VM と同じく黙ってスキップ
      if (ctx.tmpl.parse_error.ec == error_code::none)
        ctx.tmpl.parse_error = error_ctx{tag_start, error_code::syntax_error, "stray closing tag"};
      pos = tmpl.size();
      continue;
    }

    // -- トップレベルの {{else}} は VM と同じく stray 扱いでエラー --
    // セクション / if 本体は find_toplevel_else で事前分割するためここへ到達せず、
    // 到達するのはトップレベルと loop.* 本体（VM では else で本体が終端し、
    // 後続の閉じタグが stray になるためエラー種別が一致する）のみ。
    if (inner == "else") {
      if (ctx.tmpl.parse_error.ec == error_code::none)
        ctx.tmpl.parse_error = error_ctx{tag_start, error_code::syntax_error, "stray closing tag"};
      pos = tmpl.size();
      continue;
    }

    // -- `>` で始まるタグ: 外部レジストリからの partial インクルード --
    if (inner.starts_with(">")) {
      auto partial_name = trim_sv(inner.substr(1));
      std::size_t pidx = 0;
      bool found = false;
      for (; pidx < ctx.tmpl.partial_total; ++pidx) {
        if (!ctx.tmpl.partial_local[pidx] && ctx.tmpl.partial_names[pidx] == partial_name) {
          found = true;
          break;
        }
      }
      if (!found) {
        ctx.tmpl.partial_names[ctx.tmpl.partial_total] = partial_name;
        pidx = ctx.tmpl.partial_total;
        ++ctx.tmpl.partial_total;
      }
      ctx.push_partial_ref(pidx, partial_name);
      continue;
    }

    // -- `#` で始まるタグ: セクションまたは if --
    if (inner.starts_with("#")) {
      /** @brief `#` 以降のキー部分 */
      auto key = trim_sv(inner.substr(1));

      if (key == "break") {
        ctx.push_break();
        continue;
      }

      if (key == "continue") {
        ctx.push_continue();
        continue;
      }

      // -- {{#if X}} の処理 --
      /**
       * @brief if 条件分岐タグの解析
       * @details `{{#if X}}...{{else}}...{{/if}}` の形式を解析する。
       *          条件式 X が真と評価される場合は then 節、偽の場合は else 節が描画される。
       *          else 節は省略可能。
       */
      // -- {{#partialdef name}} をスキップ（事前スキャン済み） --
      if (key.starts_with("partialdef ")) {
        // "now"/"local" 第2引数付きの場合、定義と同時に即時展開するため
        // {{#partial name}} と同等の partial_ref チャンクを合成する。
        bool immediate = false;
        std::string_view imm_name;
        {
          auto def_name = trim_sv(key.substr(11));
          auto sp = constexpr_find(def_name, ' ');
          if (sp != std::string_view::npos) {
            imm_name = trim_sv(def_name.substr(0, sp));
            auto rest = def_name.substr(sp + 1);
            while (!rest.empty()) {
              auto nsp = constexpr_find(rest, ' ');
              auto tok = trim_sv(rest.substr(0, nsp));
              if (tok == "now" || tok == "local")
                immediate = true;
              rest = (nsp == std::string_view::npos) ? std::string_view{} : rest.substr(nsp + 1);
            }
          }
        }
        auto close_tag = find_prescan_partialdef_end(ctx, tmpl, tag_end + 2, source_offset);
        if (close_tag != std::string_view::npos) {
          pos = close_tag + 15;
          if (trim_blocks && pos < tmpl.size()) { if (tmpl[pos] == '\n') ++pos; else if (tmpl[pos] == '\r') { if (pos + 1 < tmpl.size() && tmpl[pos + 1] == '\n') pos += 2; else ++pos; } }
        }
        if (immediate) {
          // 定義済みエントリ（local 含む）から名前解決して直接インデックスを参照
          std::size_t pidx = 0;
          bool found = false;
          for (; pidx < ctx.tmpl.partial_count; ++pidx) {
            if (ctx.tmpl.partial_names[pidx] == imm_name) {
              found = true;
              break;
            }
          }
          ctx.push_partial_ref(found ? pidx : SIZE_MAX, imm_name);
        }
        continue;
      }

      // -- {{#partial name}} を解決（local partial は名前検索では参照不可） --
      if (key.starts_with("partial ")) {
        auto partial_name = trim_sv(key.substr(8));
        std::size_t pidx = 0;
        bool found = false;
        for (; pidx < ctx.tmpl.partial_total; ++pidx) {
          if (!ctx.tmpl.partial_local[pidx] && ctx.tmpl.partial_names[pidx] == partial_name) {
            found = true;
            break;
          }
        }
        ctx.push_partial_ref(found ? pidx : SIZE_MAX, partial_name);
        continue;
      }

      if (key.starts_with("if") && (key.size() == 2 || key[2] == ' ')) {
        /** @brief if の条件式 */
        auto expr_raw = key.size() > 2 ? trim_sv(key.substr(3)) : std::string_view{};

        /** フィルタチェーンの解析 */
        auto parts = split_by_pipe(expr_raw, /*allow_logical_or=*/true);
        if (parts.overflow) {
          if (ctx.tmpl.parse_error.ec == error_code::none)
            ctx.tmpl.parse_error = error_ctx{tag_start, error_code::syntax_error, "too many filters"};
          return;
        }
        auto expr = parts.empty() ? std::string_view{} : parts[0];
        bool negate_if = false;
        auto check_expr = expr;
        if (check_expr.starts_with("!")) {
          negate_if = true;
          check_expr = trim_sv(check_expr.substr(1));
        }
        std::vector<string_filter_entry> if_filters;
        std::vector<int_filter_entry> if_int_filters;
        std::vector<float_filter_entry> if_float_filters;
        std::vector<std::uint8_t> if_filter_order;
        for (std::size_t fi = 1; fi < parts.size(); ++fi) {
          auto sf = parse_string_filter(parts[fi]);
          if (sf) {
            if_filters.push_back(*sf);
            if_filter_order.push_back(0);
            continue;
          }
          auto ifl = parse_int_filter(parts[fi]);
          if (ifl) {
            if_int_filters.push_back(*ifl);
            if_filter_order.push_back(1);
            continue;
          }
          auto ffl = parse_float_filter(parts[fi]);
          if (ffl) {
            if_float_filters.push_back(*ffl);
            if_filter_order.push_back(2);
            continue;
          }
          /** 未知のフィルタは VM (bc_compile) と同じ unknown_filter エラーにする（旧実装は黙って無視していた） */
          if (ctx.tmpl.parse_error.ec == error_code::none)
            ctx.tmpl.parse_error = error_ctx{tag_start, error_code::unknown_filter, parts[fi]};
        }

        /** @brief 閉じタグ探索は VM (expected_close="if" 検証) と同じスタック走査に揃える */
        std::size_t close_end = 0;
        auto close_pos = find_section_close(tmpl, pos, "if", tag_start, ctx.tmpl.parse_error, close_end);

        /** @brief if 本体の生文字列 */
        std::string_view body;
        if (close_pos != std::string_view::npos) {
          body = tmpl.substr(pos, close_pos - pos);
          if (lstrip_blocks) body = trim_tail_whitespace_for_lstrip(body);
          pos = close_end;
          if (trim_blocks && pos < tmpl.size()) { if (tmpl[pos] == '\n') ++pos; else if (tmpl[pos] == '\r') { if (pos + 1 < tmpl.size() && tmpl[pos + 1] == '\n') pos += 2; else ++pos; } }
        } else {
          body = tmpl.substr(pos);
          pos = tmpl.size();
        }

        /**
         * @brief トップレベルの {{else}} を検出して then / else に分割
         * @details find_toplevel_else はネストを考慮して、最上位の else のみを検出する。
         */
        auto else_pos = find_toplevel_else(body);
        std::string_view then_body, else_body;
        if (else_pos != std::string_view::npos) {
          then_body = body.substr(0, else_pos);
          if (lstrip_blocks) then_body = trim_tail_whitespace_for_lstrip(then_body);
          else_body = getElseBody(body, else_pos);
        } else {
          then_body = body;
          else_body = {};
        }

        /** @brief if チャンクを仮追加（範囲は後で更新） */
        auto chunk_idx = ctx.push_if(expr, 0, 0, 0, 0,
                                         if_filters, if_int_filters, if_float_filters, if_filter_order);

        /** 定数条件の最適化: リテラル整数はコンパイル時に真偽判定し、到達不可能な分岐のパースを省略 */
        bool constant_folded = false;
        if (if_filters.empty() && if_int_filters.empty() && if_float_filters.empty()) {
          if (auto int_val = parse_int_literal(check_expr)) {
            constant_folded = true;
            bool cond = negate_if ? (*int_val == 0) : (*int_val != 0);
            if (cond) {
              auto then_start = ctx.tmpl.size;
              ct_parse_into(ctx, then_body, trim_blocks, lstrip_blocks, depth + 1, source_offset + sub_offset(then_body));
              auto then_end = ctx.tmpl.size;
              ctx.update_if(chunk_idx, then_start, then_end, then_end, then_end);
            } else {
              auto else_start = ctx.tmpl.size;
              ct_parse_into(ctx, else_body, trim_blocks, lstrip_blocks, depth + 1, source_offset + sub_offset(else_body));
              auto else_end = ctx.tmpl.size;
              ctx.update_if(chunk_idx, else_start, else_start, else_start, else_end);
            }
          }
        }

        if (!constant_folded) {
          /** @brief then 節を再帰パース */
          auto then_start = ctx.tmpl.size;
          ct_parse_into(ctx, then_body, trim_blocks, lstrip_blocks, depth + 1, source_offset + sub_offset(then_body));
          auto then_end = ctx.tmpl.size;

          /** @brief else 節を再帰パース */
          auto else_start = ctx.tmpl.size;
          ct_parse_into(ctx, else_body, trim_blocks, lstrip_blocks, depth + 1, source_offset + sub_offset(else_body));
          auto else_end = ctx.tmpl.size;

          /** @brief 仮追加したチャンクの範囲を更新（check_expr で ! を除去） */
          ctx.update_if(chunk_idx, then_start, then_end, else_start, else_end);
          /** @brief テキストを check_expr（!除去済み）に置換し、否定フラグを設定 */
          ctx.tmpl.texts[chunk_idx] = check_expr;
          if (negate_if) ctx.tmpl.flags[chunk_idx] |= 0x80;
        }
        continue;
      }

      // -- {{#loop.X}} セクションの処理 --
      /**
       * @brief loop.* 条件セクションの解析
       * @details `{{#loop.is_first}}...{{/loop.is_first}}` のように記述し、
       *          ループの先頭要素などの条件に応じて本体が描画される。
       *          VM (bc_compile) と同じく if_else チャンク（キー = loop.X、
       *          eval_var_truthy の special 解決に委譲）へ脱糖し、{{else}} も
       *          通常の if と同一機構で扱う。
       */
      if (auto k = parse_loop_kind(key); k) {
        (void)k;
        /** @brief 対応する閉じタグ位置（例: "{{/loop.is_first}}"） */
        std::size_t close_end = 0;
        auto close_pos = find_section_close(tmpl, pos, key, tag_start, ctx.tmpl.parse_error, close_end);
        if (close_pos != std::string_view::npos) {
          auto body = tmpl.substr(pos, close_pos - pos);
          if (lstrip_blocks) body = trim_tail_whitespace_for_lstrip(body);
          pos = close_end;
          if (trim_blocks && pos < tmpl.size()) { if (tmpl[pos] == '\n') ++pos; else if (tmpl[pos] == '\r') { if (pos + 1 < tmpl.size() && tmpl[pos + 1] == '\n') pos += 2; else ++pos; } }

          /** @brief トップレベルの {{else}} を検出して then / else に分割 */
          auto else_pos = find_toplevel_else(body);
          std::string_view main_body, else_body;
          if (else_pos != std::string_view::npos) {
            main_body = body.substr(0, else_pos);
            if (lstrip_blocks) main_body = trim_tail_whitespace_for_lstrip(main_body);
            else_body = getElseBody(body, else_pos);
          } else {
            main_body = body;
            else_body = {};
          }

          /** @brief if_else チャンク（キー = loop.X）として登録し、本体を再帰パース */
          auto chunk_idx = ctx.push_if(key, 0, 0, 0, 0, {}, {}, {});
          auto body_start_idx = ctx.tmpl.size;
          ct_parse_into(ctx, main_body, trim_blocks, lstrip_blocks, depth + 1, source_offset + sub_offset(main_body));
          auto body_end_idx = ctx.tmpl.size;
          if (else_pos != std::string_view::npos) {
            auto else_start_idx = ctx.tmpl.size;
            ct_parse_into(ctx, else_body, trim_blocks, lstrip_blocks, depth + 1, source_offset + sub_offset(else_body));
            auto else_end_idx = ctx.tmpl.size;
            ctx.update_if(chunk_idx, body_start_idx, body_end_idx, else_start_idx, else_end_idx);
          } else {
            ctx.update_if(chunk_idx, body_start_idx, body_end_idx);
          }
        }
        continue;
      }

      // -- {{#exists var}} → {{#var}} への変換 --
      auto close_key = key;
      bool exists_transformed = false;
      if (key.starts_with("exists ") || key.starts_with("exists\t")) {
        if (key.size() == 7) continue;
        key = trim_sv(key.substr(7));
        if (key.empty()) continue;
        close_key          = key;
        exists_transformed = true;
      }

      // -- セクションフィルタのパイプ分割 --
      /** @brief セクションキーからフィルタを抽出し、close_key をベースキーに設定 */
      std::vector<bc_var_ref::section_op> sec_ops;
      {
        auto parts = split_by_pipe(close_key);
        if (parts.overflow) {
          if (ctx.tmpl.parse_error.ec == error_code::none)
            ctx.tmpl.parse_error = error_ctx{tag_start, error_code::syntax_error, "too many filters"};
          return;
        }
        if (parts.size() > 1) {
          close_key = parts[0];
          for (std::size_t fi = 1; fi < parts.size(); ++fi) {
            auto sf = parse_section_filter(parts[fi]);
            if (!sf) {
              /** 未知のセクションフィルタは VM (bc_compile) と同じ unknown_filter エラーにする */
              if (ctx.tmpl.parse_error.ec == error_code::none)
                ctx.tmpl.parse_error = error_ctx{tag_start, error_code::unknown_filter, parts[fi]};
              continue;
            }
            if (sec_ops.size() < bc_var_ref::max_section_ops)
              sec_ops.push_back({sf->kind, sf->arg, sf->arg2, sf->str_arg1});
          }
          key = close_key;  // チャンクにはベースキーを格納
        }
      }

      // -- {{#key}} 通常セクションの処理 --
      /**
       * @brief 通常セクションの解析
       * @details `{{#key}}...{{/key}}` の形式を解析する。
       *          同一キーでのネストを考慮して depth カウントを行う。
       *          セクション本体は再帰的にパースされる。
       */
      {
        /** @brief 閉じタグ探索は VM (expected_close 検証) と同じスタック走査に揃える */
        auto body_start_pos = pos;
        std::size_t close_end = 0;
        auto close_pos = find_section_close(tmpl, pos, close_key, tag_start, ctx.tmpl.parse_error, close_end, exists_transformed);

        /** @brief セクション本体の生文字列 */
        std::string_view body;
        if (close_pos != std::string_view::npos) {
          body = tmpl.substr(body_start_pos, close_pos - body_start_pos);
          if (lstrip_blocks) body = trim_tail_whitespace_for_lstrip(body);
          pos = close_end;
          if (trim_blocks && pos < tmpl.size()) { if (tmpl[pos] == '\n') ++pos; else if (tmpl[pos] == '\r') { if (pos + 1 < tmpl.size() && tmpl[pos + 1] == '\n') pos += 2; else ++pos; } }
        } else {
          body = tmpl.substr(body_start_pos);
          pos = tmpl.size();
        }

        /** @brief トップレベルの {{else}} を検出して分割 */
        auto else_pos = find_toplevel_else(body);
        std::string_view main_body, else_body;
        if (else_pos != std::string_view::npos) {
          main_body = body.substr(0, else_pos);
          if (lstrip_blocks) main_body = trim_tail_whitespace_for_lstrip(main_body);
          else_body = getElseBody(body, else_pos);
        } else {
          main_body = body;
          else_body = {};
        }

        /** @brief セクションチャンクを追加し、本体を再帰パース */
        key = close_key;  // チャンクにはベースキーを格納
        auto chunk_idx = ctx.push_section(key, 0, 0, 0, 0, sec_ops);
        auto body_start_idx = ctx.tmpl.size;
        ct_parse_into(ctx, main_body, trim_blocks, lstrip_blocks, depth + 1, source_offset + sub_offset(main_body));
        auto body_end_idx = ctx.tmpl.size;

        if (else_pos != std::string_view::npos) {
          auto else_start_idx = ctx.tmpl.size;
          ct_parse_into(ctx, else_body, trim_blocks, lstrip_blocks, depth + 1, source_offset + sub_offset(else_body));
          auto else_end_idx = ctx.tmpl.size;
          ctx.update_section(chunk_idx, body_start_idx, body_end_idx, else_start_idx, else_end_idx);
        } else {
          ctx.update_section(chunk_idx, body_start_idx, body_end_idx);
        }
      }
      continue;
    }

    // -- `^` で始まるタグ: 逆セクション --
    if (inner.starts_with("^")) {
      /** @brief `^` 以降のキー部分 */
      auto key = trim_sv(inner.substr(1));

      // -- {{^loop.X}} 逆セクションの処理 --
      /** @brief VM (bc_compile) と同じく if_else チャンク（否定フラグ付き）へ脱糖 */
      if (auto k = parse_loop_kind(key); k) {
        (void)k;
        auto body_start_pos = pos;
        std::size_t close_end = 0;
        auto close_pos = find_section_close(tmpl, pos, key, tag_start, ctx.tmpl.parse_error, close_end);
        if (close_pos != std::string_view::npos) {
          auto body = tmpl.substr(body_start_pos, close_pos - body_start_pos);
          if (lstrip_blocks) body = trim_tail_whitespace_for_lstrip(body);
          pos = close_end;
          if (trim_blocks && pos < tmpl.size()) { if (tmpl[pos] == '\n') ++pos; else if (tmpl[pos] == '\r') { if (pos + 1 < tmpl.size() && tmpl[pos + 1] == '\n') pos += 2; else ++pos; } }

          auto else_pos = find_toplevel_else(body);
          std::string_view main_body, else_body;
          if (else_pos != std::string_view::npos) {
            main_body = body.substr(0, else_pos);
            if (lstrip_blocks) main_body = trim_tail_whitespace_for_lstrip(main_body);
            else_body = getElseBody(body, else_pos);
          } else {
            main_body = body;
            else_body = {};
          }

          auto chunk_idx = ctx.push_if(key, 0, 0, 0, 0, {}, {}, {});
          auto body_start_idx = ctx.tmpl.size;
          ct_parse_into(ctx, main_body, trim_blocks, lstrip_blocks, depth + 1, source_offset + sub_offset(main_body));
          auto body_end_idx = ctx.tmpl.size;
          if (else_pos != std::string_view::npos) {
            auto else_start_idx = ctx.tmpl.size;
            ct_parse_into(ctx, else_body, trim_blocks, lstrip_blocks, depth + 1, source_offset + sub_offset(else_body));
            auto else_end_idx = ctx.tmpl.size;
            ctx.update_if(chunk_idx, body_start_idx, body_end_idx, else_start_idx, else_end_idx);
          } else {
            ctx.update_if(chunk_idx, body_start_idx, body_end_idx);
          }
          /** 逆セクションは否定フラグで表現する（emit_if_not へ委譲） */
          ctx.tmpl.flags[chunk_idx] |= 0x80;
        }
        continue;
      }

      // -- {{^exists var}} → {{^var}} への変換 --
      auto close_key = key;
      bool exists_transformed = false;
      if (key.starts_with("exists ") || key.starts_with("exists\t")) {
        if (key.size() == 7) continue;
        key = trim_sv(key.substr(7));
        if (key.empty()) continue;
        close_key          = key;
        exists_transformed = true;
      }

      // -- {{^key}} 通常の逆セクションの処理 --
      {
        auto body_start_pos = pos;
        std::size_t close_end = 0;

        /** @brief 閉じタグ探索は VM (expected_close 検証) と同じスタック走査に揃える */
        auto close_pos = find_section_close(tmpl, pos, close_key, tag_start, ctx.tmpl.parse_error, close_end, exists_transformed);

        std::string_view body;
        if (close_pos != std::string_view::npos) {
          body = tmpl.substr(body_start_pos, close_pos - body_start_pos);
          if (lstrip_blocks) body = trim_tail_whitespace_for_lstrip(body);
          pos = close_end;
          if (trim_blocks && pos < tmpl.size()) { if (tmpl[pos] == '\n') ++pos; else if (tmpl[pos] == '\r') { if (pos + 1 < tmpl.size() && tmpl[pos + 1] == '\n') pos += 2; else ++pos; } }
        } else {
          body = tmpl.substr(body_start_pos);
          pos = tmpl.size();
        }

        auto else_pos = find_toplevel_else(body);
        std::string_view main_body, else_body;
        if (else_pos != std::string_view::npos) {
          main_body = body.substr(0, else_pos);
          if (lstrip_blocks) main_body = trim_tail_whitespace_for_lstrip(main_body);
          else_body = getElseBody(body, else_pos);
        } else {
          main_body = body;
          else_body = {};
        }

        auto chunk_idx = ctx.push_inverted(key, 0, 0);
        auto body_start_idx = ctx.tmpl.size;
        ct_parse_into(ctx, main_body, trim_blocks, lstrip_blocks, depth + 1, source_offset + sub_offset(main_body));
        auto body_end_idx = ctx.tmpl.size;

        if (else_pos != std::string_view::npos) {
          auto else_start_idx = ctx.tmpl.size;
          ct_parse_into(ctx, else_body, trim_blocks, lstrip_blocks, depth + 1, source_offset + sub_offset(else_body));
          auto else_end_idx = ctx.tmpl.size;
          ctx.update_section(chunk_idx, body_start_idx, body_end_idx, else_start_idx, else_end_idx);
        } else {
          ctx.update_section(chunk_idx, body_start_idx, body_end_idx);
        }
      }
      continue;
    }

    // -- {{root}} — ルートコンテキスト全体 --
    if (inner == "root") {
      ctx.push_placeholder(inner, false);
      continue;
    }

    // -- root.field は通常のプレースホルダ経路で処理する（パス・フィルタを保持） --

    // -- loop.X（単体）の処理 --
    /**
     * @brief loop.X タグの解析
     * @details `{{loop.index}}` / `{{loop.is_first}}` / `{{loop.is_last}}` の形式を解析する。
     *          セクションではなく単一の値としてレンダリングされる。
     */
    if (auto k = parse_loop_kind(inner); k) {
      ctx.push_at_var(*k);
      continue;
    }

    // -- {{root}} — ルートコンテキスト全体は NTTP 経路では非対応（バイトコード VM のみ） --
    // -- {{root.X}} — ルートコンテキストフィールド参照（後段の @root. 分岐で処理） --

    // -- 通常のプレースホルダ --
    {
      // {{&var}} → 生出力（{{{var}}} と同じ）
      bool raw_via_ampersand = false;
      auto effective_inner = inner;
      if (!effective_inner.empty() && effective_inner[0] == '&') {
        raw_via_ampersand = true;
        effective_inner = trim_sv(effective_inner.substr(1));
      }
      auto parts = split_by_pipe(effective_inner);
      if (parts.overflow) {
        if (ctx.tmpl.parse_error.ec == error_code::none)
          ctx.tmpl.parse_error = error_ctx{tag_start, error_code::syntax_error, "too many filters"};
        return;
      }
      auto key = parts[0];
      std::vector<string_filter_entry> filter_list;
      std::vector<int_filter_entry> int_filter_list;
      std::vector<float_filter_entry> float_filter_list;
      std::vector<std::uint8_t> filter_order;
      for (std::size_t fi = 1; fi < parts.size(); ++fi) {
        auto sf = parse_string_filter(parts[fi]);
        if (sf) {
          filter_list.push_back(*sf);
          filter_order.push_back(0);
          continue;
        }
        auto ifl = parse_int_filter(parts[fi]);
        if (ifl) {
          int_filter_list.push_back(*ifl);
          filter_order.push_back(1);
          continue;
        }
        auto ffl = parse_float_filter(parts[fi]);
        if (ffl) {
          float_filter_list.push_back(*ffl);
          filter_order.push_back(2);
          continue;
        }
        /** 未知のフィルタは VM (bc_compile) と同じ unknown_filter エラーにする（旧実装は黙って無視していた） */
        if (ctx.tmpl.parse_error.ec == error_code::none)
          ctx.tmpl.parse_error = error_ctx{tag_start, error_code::unknown_filter, parts[fi]};
      }
      ctx.push_placeholder(key, raw_via_ampersand, filter_list, int_filter_list, float_filter_list, filter_order);
    }
  }
}

} // namespace injamm::detail
