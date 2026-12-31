#pragma once

/**
 * @file nttp_data.hpp
 * @brief NTTP コンパイル時データ構築ヘルパ（detail）
 * @details escape_hatch.hpp から分割。CT パース・@var 展開・partial 依存解析・
 *          bytecode キャッシュ構築の constexpr / static キャッシュ層のみを収容。
 *          公開 API (render/engine) は含まない。
 */

#include <array>
#include <concepts>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "../types.hpp"
#include "../ct_chunk.hpp"
#include "../ct_parse.hpp"
#include "../bytecode.hpp"
#include "../bytecode_compile.hpp"
#include "../bytecode_ct_compile.hpp"

#if INJAMM_HAS_EXCEPTIONS && __has_include(<frozenchars/mod/core.hpp>)
#include <frozenchars/mod/core.hpp>
#ifndef INJAMM_HAS_FROZENCHARS
#define INJAMM_HAS_FROZENCHARS 1
#endif
#endif

namespace injamm {

namespace detail {

  template <typename T>
  inline constexpr bool always_false = false;

  template <typename T>
  struct is_fixed_string_type : std::false_type {};
  template <std::size_t N>
  struct is_fixed_string_type<fixed_string<N>> : std::true_type {};
  template <typename T>
  constexpr bool is_fixed_string_type_v = is_fixed_string_type<std::remove_cvref_t<T>>::value;

  /**
   * @brief CT 用 partial レジストリ（型パック）
   *
   * @details 名前・本文の fixed_string ペアを可変長で保持する。
   *          サイズ指定は不要。この型を render / render_partial のテンプレート
   *          引数（第2引数）として渡すことで、複数の render 呼び出し間で
   *          partial レジストリを共有できる。
   *
   * @tparam Pairs "name1","body1","name2","body2",... の順に並ぶ固定文字列パック
   */
  template <fixed_string... Pairs>
  struct ct_partials {
    static constexpr std::size_t count = sizeof...(Pairs) / 2;
    static_assert(sizeof...(Pairs) % 2 == 0, "injamm: ct_partials requires name/body pairs (even count). "
                                            "Example: ct_partials<\"name\", \"body\", \"name2\", \"body2\">");

    /** @brief レジストリに指定名の partial が含まれるか（コンパイル時） */
    static constexpr bool contains(std::string_view name) noexcept {
      bool found = false;
      std::size_t i = 0;
      auto check = [&](auto const& fs) {
        if (i % 2 == 0) {
          std::string_view sv{fs.data, fs.size()};
          if (sv == name) found = true;
        }
        ++i;
      };
      (check(Pairs), ...);
      return found;
    }
  };

  template <typename T>
  struct is_ct_partials : std::false_type {};
  template <fixed_string... Pairs>
  struct is_ct_partials<ct_partials<Pairs...>> : std::true_type {};
  template <typename T>
  constexpr bool is_ct_partials_v = is_ct_partials<std::remove_cvref_t<T>>::value;

  /**
   * @brief NTTP 文字列から string_view を取得する
   *
   * @details fixed_string (data メンバ) と FrozenString (data() メソッド) の
   *          両方に対応する。auto NTTP で統一するためのブリッジ関数。
   *
   * @tparam S NTTP 文字列型
   * @param s  NTTP 文字列インスタンス
   * @return std::string_view 内部バッファを指すビュー
   */
  template <typename S>
  constexpr std::string_view nttp_string_view(S const& s) noexcept {
    if constexpr (requires { s.data(); }) {
      return {s.data(), s.size()};
    } else if constexpr (requires { s.data; }) {
      return {s.data, s.size()};
    } else {
      static_assert(always_false<S>, "injamm: Unsupported NTTP string type. "
                                     "Expected injamm::fixed_string or frozenchars::FrozenString. "
                                     "Ensure your type has either a '.data' member or a '.data()' method.");
    }
  }

  /**
   * @brief partial の循環参照をコンパイル時に検出する
   * @return 循環がなければ error_code::none の error_ctx
   */
  template <std::size_t N>
  consteval error_ctx detect_partial_cycle(ct_parsed_template<N> const& p, std::string_view tmpl) noexcept {
    std::array<bool, N> visited{};
    std::array<bool, N> in_stack{};
    bool        cyclic = false;
    std::size_t cycle_pos = 0;
    auto dfs = [&](auto& self, std::size_t node) -> void {
      if (cyclic || visited[node]) return;
      visited[node] = true;
      in_stack[node] = true;
      auto body = tmpl.substr(p.partial_body_starts[node], p.partial_body_ends[node] - p.partial_body_starts[node]);
      for_each_partial_ref(body, [&](std::string_view ref, std::size_t at) {
        if (cyclic) return;
        for (std::size_t j = 0; j < p.partial_count; ++j) {
          if (p.partial_names[j] == ref) {
            if (in_stack[j]) {
              cyclic = true;
              cycle_pos = p.partial_body_starts[node] + at;
            } else {
              self(self, j);
            }
            break;
          }
        }
      });
      in_stack[node] = false;
    };
    for (std::size_t i = 0; i < p.partial_count && !cyclic; ++i) dfs(dfs, i);
    if (cyclic) return error_ctx{cycle_pos, error_code::syntax_error, "circular partial reference"};
    return {};
  }

  /**
   * @brief {{#partialdef name}}...{{/partialdef}} の事前スキャン
   *
   * @details ct_parse_into が partialdef 本体を読み飛ばすため、事前に
   *          定義一覧（名前・本文範囲・local 修飾子）を登録する。
   */
  template <typename Ctx>
  constexpr void prescan_partialdefs(Ctx& ctx, std::string_view sv) {
    std::size_t pos = 0;
    while (pos < sv.size()) {
      auto pdef_start = constexpr_find(sv, "{{#partialdef", pos);
      if (pdef_start == std::string_view::npos)
        break;
      auto tag_end = constexpr_find(sv, "}}", pdef_start);
      if (tag_end == std::string_view::npos)
        break;
      auto inner = trim_sv(sv.substr(pdef_start + 2, tag_end - pdef_start - 2));
      if (!inner.starts_with("#partialdef ")) {
        pos = tag_end + 2;
        continue;
      }
      auto name      = trim_sv(inner.substr(12));
      auto close_tag = constexpr_find_close_partialdef(sv, tag_end + 2);
      if (close_tag == std::string_view::npos)
        break;
      // {{#partialdef name [now] [local]}} の修飾子を検出（順不同、併用可）
      //   now   : 即時展開し、後で {{#partial name}} で再利用可能
      //   local : 即時展開のみ。名前検索では参照不可（外部から使えない）
      // （実際の即時展開は ct_parse_into 内で key から判定して合成する）
      bool is_local = false;
      {
        auto sp = constexpr_find(name, ' ');
        if (sp != std::string_view::npos) {
          auto base = trim_sv(name.substr(0, sp));
          auto rest = name.substr(sp + 1);
          while (!rest.empty()) {
            auto nsp = constexpr_find(rest, ' ');
            auto tok = trim_sv(rest.substr(0, nsp));
            if (tok == "local")
              is_local = true;
            rest = (nsp == std::string_view::npos) ? std::string_view{} : rest.substr(nsp + 1);
          }
          name = base;
        }
      }
      auto& tmpl                                   = ctx.tmpl;
      tmpl.partial_names[tmpl.partial_count]       = name;
      tmpl.partial_local[tmpl.partial_count]       = is_local;
      tmpl.partial_body_starts[tmpl.partial_count] = tag_end + 2;
      tmpl.partial_body_ends[tmpl.partial_count]   = close_tag;
      ++tmpl.partial_count;
      tmpl.partial_total = tmpl.partial_count;
      pos = close_tag + 15;
    }
  }

  /** @brief ct_parse_into を軽量カウント用コンテキストで実行し、必要配列容量を求める */
  template <typename Ctx>
  consteval std::size_t ct_parsed_capacity_from(Ctx const& ctx) noexcept {
    auto const n = ctx.tmpl.size > ctx.tmpl.partial_total ? ctx.tmpl.size : ctx.tmpl.partial_total;
    return n == 0 ? 1 : n;
  }

  /**
   * @brief コンパイル時パースの実チャンク数を事前計測する
   * @details テンプレート長ではなく実際に生成されるチャンク数と partial 名数で配列容量を決めるため、
   *          軽量カウント用コンテキストでパースを 1 回 dry-run する。
   */
  template <auto Tmpl, bool TrimBlocks = false, bool LstripBlocks = false>
  consteval std::size_t parse_fixed_capacity() {
    constexpr std::string_view sv          = nttp_string_view(Tmpl);
    constexpr std::size_t      partial_cap = ct_count_tag_openings(sv) + 1;
    ct_count_context<partial_cap> ctx;
    prescan_partialdefs(ctx, sv);
    ct_parse_into(ctx, sv, TrimBlocks, LstripBlocks);
    return ct_parsed_capacity_from(ctx);
  }

  /**
   * @brief コンパイル時パース実装（SoA 形式）
   *
   * @details NTTP テンプレート引数から文字列を取り出し、
   *          ct_parse_into で SoA 形式のチャンク配列にパースする。
   *          パース結果は constexpr で確定し、実行時オーバーヘッドはゼロ。
   *          fixed_string / FrozenString の両方に対応。
   *
   * @tparam Tmpl テンプレート文字列（NTTP）
   * @return ct_parsed_template<実チャンク数> パース済みチャンク配列
   */
  template <auto Tmpl, bool TrimBlocks = false, bool LstripBlocks = false>
  consteval auto parse_fixed_impl() -> ct_parsed_template<parse_fixed_capacity<Tmpl, TrimBlocks, LstripBlocks>()> {
    constexpr auto                       N   = parse_fixed_capacity<Tmpl, TrimBlocks, LstripBlocks>();
    constexpr std::string_view           sv  = nttp_string_view(Tmpl);
    ct_parse_context<N>                  ctx;
    prescan_partialdefs(ctx, sv);
    ct_parse_into(ctx, sv, TrimBlocks, LstripBlocks);
    return ctx.tmpl;
  }

  /**
   * @brief コンパイル時キー・バリュー参照テーブル
   *
   * @details NTTP 文字列のペアをキー・バリューとして格納し、文字列キーから
   *          定数値のインデックスを O(n) 検索する。偶数の entries が必要。
   *          見つからない場合は find() が false を返す。
   *          fixed_string / FrozenString の両方に対応。
   *
   * @tparam Entries NTTP 文字列のパラメータパック（キー1, 値1, キー2, 値2, ...）
   */
  template <auto... Entries>
  struct ct_var_table {
    static constexpr std::size_t num = sizeof...(Entries);
    static_assert(num % 2 == 0, "injamm: @var entries must be key-value pairs (even count). "
                                "Example: render<tmpl, \"key1\", \"value1\", \"key2\", \"value2\">(data)");

    static constexpr std::array<std::string_view, num> entries{nttp_string_view(Entries)...};

    static constexpr bool find(std::string_view key, std::size_t& key_index) noexcept {
      for (std::size_t i = 0; i < num; i += 2) {
        if (entries[i] == key) {
          key_index = i / 2;
          return true;
        }
      }
      return false;
    }

    static constexpr std::string_view value_at(std::size_t key_index) noexcept {
      return entries[key_index * 2 + 1];
    }
  };

  struct ct_atvar_count_sink {
    std::size_t size{};
    constexpr void emit(std::string_view sv) noexcept { size += sv.size(); }
    constexpr void emit_char(char) noexcept { ++size; }
  };

  struct ct_atvar_probe_sink {
    std::size_t size{};
    std::size_t leading_ws{};
    bool        seen_non_ws{};
    char        first[2]{};
    std::size_t first_len{};
    std::size_t last_non_ws_end{};

    constexpr void put(char c) noexcept {
      if (!seen_non_ws) {
        if (c == ' ' || c == '\t') {
          ++leading_ws;
          ++size;
          return;
        }
        seen_non_ws = true;
      }
      if (first_len < 2) first[first_len++] = c;
      if (c != ' ' && c != '\t') last_non_ws_end = size + 1;
      ++size;
    }
    constexpr void emit(std::string_view sv) noexcept {
      for (char c : sv)
        put(c);
    }
    constexpr void emit_char(char c) noexcept { put(c); }
  };

  struct ct_atvar_fill_sink {
    char*       out;
    std::size_t size{};
    constexpr void emit(std::string_view sv) noexcept {
      for (char c : sv)
        out[size++] = c;
    }
    constexpr void emit_char(char c) noexcept { out[size++] = c; }
  };

  template <typename Sink>
  struct ct_atvar_range_sink {
    Sink&       sink;
    std::size_t begin;
    std::size_t end;
    std::size_t pos{};
    constexpr void emit(std::string_view sv) noexcept {
      for (char c : sv) {
        if (pos >= begin && pos < end) sink.emit_char(c);
        ++pos;
      }
    }
    constexpr void emit_char(char c) noexcept {
      if (pos >= begin && pos < end) sink.emit_char(c);
      ++pos;
    }
  };

  /**
   * @brief コンパイル時 @var(name) 展開器
   *
   * @details VM の expand_vars_in_template / expand_var_refs_cycle_safe と同じ規則を
   *          constexpr で実装する（タグ内のみ展開、値の再帰展開、visited による循環検出、
   *          未定義キーのエラー、空文字値の有効扱い、深さ上限）。
   */
  template <auto... Entries>
  struct ct_atvar_expander {
    using table_t = ct_var_table<Entries...>;
    static constexpr std::size_t key_count = sizeof...(Entries) / 2;

    std::array<bool, key_count> visited{};
    error_ctx                   error{};

    template <typename Sink>
    constexpr bool expand_refs(std::string_view content, int depth, Sink& sink) {
      if (depth > max_var_depth) {
        if (error.ec == error_code::none)
          error = error_ctx{0, error_code::syntax_error, "circular @var reference"};
        return false;
      }
      std::size_t pos = 0;
      while (pos < content.size()) {
        auto var_start = constexpr_find(content, std::string_view("@var("), pos);
        if (var_start == std::string_view::npos) {
          sink.emit(content.substr(pos));
          break;
        }
        if (var_start > pos) sink.emit(content.substr(pos, var_start - pos));

        auto paren_start = var_start + 5;
        auto paren_end   = constexpr_find(content, ')', paren_start);
        if (paren_end == std::string_view::npos) {
          sink.emit(content.substr(var_start));
          break;
        }

        auto        name    = content.substr(paren_start, paren_end - paren_start);
        std::size_t key_idx = 0;
        bool        found   = table_t::find(name, key_idx);
        if (!found) {
          error = error_ctx{var_start, error_code::unknown_key, "undefined @var constant"};
          return false;
        }
        if (visited[key_idx]) {
          error = error_ctx{var_start, error_code::syntax_error, "circular @var reference (detected)"};
          return false;
        }

        visited[key_idx] = true;
        bool ok          = expand_refs(table_t::value_at(key_idx), depth + 1, sink);
        visited[key_idx] = false;
        if (!ok) {
          error.position = var_start;
          return false;
        }
        pos = paren_end + 1;
      }
      return true;
    }

    template <typename Sink>
    constexpr bool expand_tag(std::string_view inner, bool raw, std::size_t base, Sink& sink) {
      /** 1度展開して trim 結果の先頭が "{{" かどうか判定する（VM の rebuild 規則と同じ） */
      ct_atvar_probe_sink probe;
      if (!expand_refs(inner, 0, probe)) {
        error.position += base;
        return false;
      }
      bool is_full_tag = probe.first_len >= 2 && probe.first[0] == '{' && probe.first[1] == '{';
      if (is_full_tag) {
        ct_atvar_range_sink<Sink> trimmed{sink, probe.leading_ws, probe.last_non_ws_end};
        if (!expand_refs(inner, 0, trimmed)) {
          error.position += base;
          return false;
        }
      } else {
        sink.emit(raw ? "{{{" : "{{");
        if (!expand_refs(inner, 0, sink)) {
          error.position += base;
          return false;
        }
        sink.emit(raw ? "}}}" : "}}");
      }
      return true;
    }

    template <typename Sink>
    constexpr bool expand_template(std::string_view tmpl, Sink& sink) {
      std::size_t pos = 0;
      while (pos < tmpl.size()) {
        auto tag_start = constexpr_find(tmpl, std::string_view("{{"), pos);
        if (tag_start == std::string_view::npos) {
          sink.emit(tmpl.substr(pos));
          break;
        }
        if (tag_start > pos) sink.emit(tmpl.substr(pos, tag_start - pos));

        if (tag_start + 2 < tmpl.size() && tmpl[tag_start + 2] == '{') {
          auto raw_end = constexpr_find(tmpl, std::string_view("}}}"), tag_start + 3);
          if (raw_end == std::string_view::npos) {
            sink.emit(tmpl.substr(tag_start));
            break;
          }
          auto inner = tmpl.substr(tag_start + 3, raw_end - tag_start - 3);
          if (constexpr_find(inner, std::string_view("@var(")) == std::string_view::npos) {
            sink.emit(tmpl.substr(tag_start, raw_end + 3 - tag_start));
          } else if (!expand_tag(inner, true, tag_start + 3, sink)) {
            return false;
          }
          pos = raw_end + 3;
          continue;
        }

        auto tag_end = constexpr_find(tmpl, std::string_view("}}"), tag_start + 2);
        if (tag_end == std::string_view::npos) {
          sink.emit(tmpl.substr(tag_start));
          break;
        }
        auto inner = tmpl.substr(tag_start + 2, tag_end - tag_start - 2);
        if (inner.starts_with('>')) {
          auto        pname   = trim_sv(inner.substr(1));
          std::size_t key_idx = 0;
          if (table_t::find(pname, key_idx)) {
            sink.emit(table_t::value_at(key_idx));
            pos = tag_end + 2;
            continue;
          }
        }
        if (constexpr_find(inner, std::string_view("@var(")) == std::string_view::npos) {
          sink.emit(tmpl.substr(tag_start, tag_end + 2 - tag_start));
        } else if (!expand_tag(inner, false, tag_start + 2, sink)) {
          return false;
        }
        pos = tag_end + 2;
      }
      return true;
    }
  };

  struct ct_atvar_expand_info {
    std::size_t size{};
    error_ctx   error{};
  };

  template <auto Tmpl, auto... Entries>
  consteval ct_atvar_expand_info ct_compute_expanded() {
    auto                          sv = nttp_string_view(Tmpl);
    ct_atvar_expander<Entries...> expander;
    ct_atvar_count_sink           sink;
    if (!expander.expand_template(sv, sink))
      return {0, expander.error};
    return {sink.size, {}};
  }

  /**
   * @brief コンパイル時 @var(name) 展開テンプレート
   *
   * @details テンプレート文字列中の @var(name) を ct_var_table の定数値に
   *          コンパイル時に展開する。サイズ計算と実データの2段階で動作する。
   *          fixed_string / FrozenString の両方に対応。
   *
   * @tparam Tmpl    元テンプレート文字列（NTTP）
   * @tparam Entries キー・バリューペアのパラメータパック（NTTP）
   */
  template <auto Tmpl, auto... Entries>
  consteval std::array<char, ct_compute_expanded<Tmpl, Entries...>().size + 1> ct_make_expanded() {
    constexpr auto                 info = ct_compute_expanded<Tmpl, Entries...>();
    std::array<char, info.size + 1> arr{};
    if (info.error.ec != error_code::none) return arr;

    auto                          sv = nttp_string_view(Tmpl);
    ct_atvar_expander<Entries...> expander;
    ct_atvar_fill_sink            sink{arr.data()};
    (void)expander.expand_template(sv, sink);
    return arr;
  }

  template <auto Tmpl, auto... Entries>
  consteval std::size_t ct_parse_expanded_capacity() {
    constexpr auto info = ct_compute_expanded<Tmpl, Entries...>();
    auto const     arr  = ct_make_expanded<Tmpl, Entries...>();
    std::string_view const sv{arr.data(), info.size};
    ct_count_context<info.size + 1> ctx;
    prescan_partialdefs(ctx, sv);
    ct_parse_into(ctx, sv);
    return ct_parsed_capacity_from(ctx);
  }

  template <auto Tmpl, typename T, auto... Entries>
  consteval auto ct_parse_expanded(std::string_view sv) -> ct_parsed_template<ct_parse_expanded_capacity<Tmpl, Entries...>()> {
    constexpr auto N = ct_parse_expanded_capacity<Tmpl, Entries...>();
    detail::ct_parse_context<N> ctx;
    detail::prescan_partialdefs(ctx, sv);
    detail::ct_parse_into(ctx, sv);
    return detail::resolve_field_indices<T>(ctx.tmpl);
  }

  // ---- constexpr 計算を保持する thin-wrapper 用構造体 ----

  template <auto Tmpl, bool Trim, bool Lstrip, typename T, typename PartialSet = ct_partials<>>
  struct nttp_render_data {
    static constexpr std::string_view tmpl_sv  = nttp_string_view(Tmpl);
    static constexpr auto             parsed   = detail::parse_fixed_impl<Tmpl, Trim, Lstrip>();
    static constexpr auto             resolved = detail::resolve_field_indices<T>(parsed);
    static constexpr auto             ct_bc    = [] {
      auto bc = detail::ct_chunks_to_bytecode<T, detail::ct_measure_bytecode(resolved)>(resolved);
      if (bc.error.ec == error_code::none)
        bc.error = detail::detect_partial_cycle(parsed, tmpl_sv);
      // 外部レジストリ参照（{{> name}}）が未定義ならコンパイル時エラー
      if (bc.error.ec == error_code::none) {
        for (std::size_t i = parsed.partial_count; i < parsed.partial_total; ++i) {
          if (!PartialSet::contains(parsed.partial_names[i])) {
            bc.error = error_ctx{0, error_code::unknown_key, parsed.partial_names[i]};
            break;
          }
        }
      }
      return bc;
    }();
    using partial_set = PartialSet;  ///< 外部レジストリ（ct_partials<...>） */
  };

  /**
   * @brief 指定 partialdef 本文のコンパイル時パース（直線 only 限定版）
   *
   * @details メインテンプレート中で {{#partialdef name}}...{{/partialdef}} により定義された
   *          partial 本文をコンパイル時（constexpr）にパースし、直線アンロール実行
   *          （ct_executor）に必要な ct_bc を構築する。htmx の行更新など「直線のみの
   *          partial」を毎回実行時コンパイルせずに高速レンダリングするのが目的。
   *          section 等を含む場合 ct_bc にブロック命令が現れるため ct_is_unrollable が
   *          false になり、呼び出し側で既存の実行時 VM にフォールバックされる。
   *
   * @tparam Tmpl      メインテンプレート文字列（NTTP）
   * @tparam BodyStart 本文開始オフセット（partialdef 開始タグの直後）
   * @tparam BodyEnd   本文終了オフセット（{{/partialdef}} の開始位置）
   * @tparam Trim      引数テンプレート側の trim_blocks
   * @tparam Lstrip    引数テンプレート側の lstrip_blocks
   * @tparam T         コンテキスト型（glz::meta<T> 要特殊化）
   */
  template <auto Tmpl, std::size_t BodyStart, std::size_t BodyEnd, bool Trim, bool Lstrip>
  consteval std::size_t ct_partial_body_capacity() {
    constexpr std::string_view sv   = nttp_string_view(Tmpl);
    constexpr std::string_view body = sv.substr(BodyStart, BodyEnd - BodyStart);
    ct_count_context<ct_count_tag_openings(body) + 1> ctx;
    ct_parse_into(ctx, body, Trim, Lstrip);
    return ct_parsed_capacity_from(ctx);
  }

  template <auto Tmpl, std::size_t BodyStart, std::size_t BodyEnd, bool Trim, bool Lstrip, typename T>
  struct nttp_partial_body_data {
    static constexpr auto parsed = [] {
      constexpr std::string_view sv   = nttp_string_view(Tmpl);
      constexpr std::string_view body = sv.substr(BodyStart, BodyEnd - BodyStart);
      constexpr auto             N    = ct_partial_body_capacity<Tmpl, BodyStart, BodyEnd, Trim, Lstrip>();
      ct_parse_context<N>        ctx;
      ct_parse_into(ctx, body, Trim, Lstrip);
      return ctx.tmpl;
    }();
    static constexpr auto resolved = detail::resolve_field_indices<T>(parsed);
    static constexpr auto ct_bc    = detail::ct_chunks_to_bytecode<T, detail::ct_measure_bytecode(resolved)>(resolved);
  };

  // ct_partials<Pairs...> から partial_entries を取り出すトレイト
  template <typename T, fixed_string... Pairs>
  std::vector<partial_entry> const& ct_partial_entries();

  template <typename T, typename Set>
  struct ct_partial_entries_trait;
  template <typename T, fixed_string... Pairs>
  struct ct_partial_entries_trait<T, ct_partials<Pairs...>> {
    static std::vector<partial_entry> const& get() { return detail::ct_partial_entries<T, Pairs...>(); }
  };



  template <auto Tmpl, typename T, auto... Entries>
  struct nttp_atvar_data {
    static constexpr auto             expand_info   = detail::ct_compute_expanded<Tmpl, Entries...>();
    static constexpr std::size_t      expanded_size = expand_info.size;
    static constexpr auto             data          = detail::ct_make_expanded<Tmpl, Entries...>();
    static constexpr std::string_view tmpl_sv{data.data(), expanded_size};
    static constexpr auto             parsed = detail::ct_parse_expanded<Tmpl, T, Entries...>(std::string_view{data.data(), expanded_size});
    static constexpr auto             ct_bc  = [] {
      auto bc = detail::ct_chunks_to_bytecode<T, detail::ct_measure_bytecode(parsed)>(parsed);
      if (expand_info.error.ec != error_code::none) bc.error = expand_info.error;
      if (bc.error.ec == error_code::none) bc.error = detail::detect_partial_cycle(parsed, tmpl_sv);
      if (bc.error.ec == error_code::none && parsed.partial_count < parsed.partial_total)
        bc.error = error_ctx{0, error_code::unknown_key, parsed.partial_names[parsed.partial_count]};
      return bc;
    }();
    using partial_set = ct_partials<>;
  };

  /**
   * @brief ct_partials から bytecode::partial_entries を構築する
   *
   * @details vector / shared_ptr は constexpr 構築不可のため、static ローカル初期化
   *          （実行時）の中で bc_compile<T> を呼び出す。既存の
   *          nttp_partial_bytecode_holder と同じ戦略。前方参照不可のため登録順にコンパイル。
   *
   * @tparam T コンテキスト型
   * @tparam Pairs ct_partials の名前・本文パック（"n1","b1","n2","b2",...）
   * @return std::vector<partial_entry> 名前解決用の partial エントリ群
   */
  template <typename T, fixed_string... Pairs>
  std::vector<partial_entry> const& ct_partial_entries() {
    static auto const entries = [] {
      std::vector<partial_entry> v;
      std::string pending_name;
      auto handle = [&](auto fs) {
        std::string_view s = nttp_string_view(fs);
        if (pending_name.empty()) {
          pending_name.assign(s);
        } else {
          bc_compiler<T> compiler;
          compiler.set_partial_entries(v);
          auto pbc = compiler.compile_partial(s);
          v.push_back({pending_name, std::make_shared<bytecode>(std::move(pbc))});
          pending_name.clear();
        }
      };
      (handle(Pairs), ...);
      return v;
    }();
    return entries;
  }

  template <typename Data>
  detail::bytecode const& nttp_bytecode_holder() {
    static detail::bytecode const bc = detail::to_bytecode(Data::ct_bc);
    return bc;
  }

  template <typename Data, typename T>
  detail::bytecode const& nttp_partial_bytecode_holder() {
    static auto const bc = [] {
      auto bc = detail::to_bytecode(Data::ct_bc);
      // partial_entries を partial_names[0..partial_total) の順に構築し、
      // call_partial のオペランド（名前インデックス）と一致させる。
      // [0, partial_count) は #partialdef 本体、[partial_count, partial_total) は外部 {{> }} 参照。
      bc.partial_entries.reserve(Data::parsed.partial_total);
      auto tmpl_sv = Data::tmpl_sv;
      // 前方参照に対応するため、先に全エントリを名前のみ登録（bc は後で埋める）
      for (std::size_t i = 0; i < Data::parsed.partial_count; ++i) {
        bc.partial_entries.push_back({std::string(Data::parsed.partial_names[i]), {}, Data::parsed.partial_local[i]});
      }
      // トポロジカル順（依存先が先）でボディをコンパイル
      {
        std::array<std::size_t, Data::parsed.partial_count> order{};
        std::size_t order_count = 0;
        {
          std::array<bool, Data::parsed.partial_count> visited{};
          std::array<bool, Data::parsed.partial_count> in_stack{};
          bool cyclic = false;
          auto dfs = [&](auto& self, std::size_t node) -> void {
            if (cyclic || visited[node]) return;
            visited[node] = true;
            in_stack[node] = true;
            std::string_view body = tmpl_sv.substr(Data::parsed.partial_body_starts[node], Data::parsed.partial_body_ends[node] - Data::parsed.partial_body_starts[node]);
            for_each_partial_ref(body, [&](std::string_view ref, std::size_t) {
              if (cyclic) return;
              for (std::size_t j = 0; j < Data::parsed.partial_count; ++j) {
                if (Data::parsed.partial_names[j] == ref) {
                  if (in_stack[j]) cyclic = true;
                  else self(self, j);
                  break;
                }
              }
            });
            in_stack[node] = false;
            order[order_count++] = node;
          };
          for (std::size_t i = 0; i < Data::parsed.partial_count; ++i)
            dfs(dfs, i);
          if (cyclic) {
            bc.error = error_ctx{0, error_code::syntax_error, "circular partial reference"};
            return bc;
          }
        }
        for (std::size_t k = 0; k < order_count; ++k) {
          std::size_t i = order[k];
          auto body = tmpl_sv.substr(Data::parsed.partial_body_starts[i], Data::parsed.partial_body_ends[i] - Data::parsed.partial_body_starts[i]);
          detail::bc_compiler<T> compiler;
          compiler.set_partial_entries(bc.partial_entries);
          auto partial_bc = compiler.compile_partial(std::string(body));
          if (partial_bc.error.ec != error_code::none) {
            bc.error = partial_bc.error;
            break;
          }
          bc.partial_entries[i].bc = std::make_shared<detail::bytecode>(std::move(partial_bc));
        }
      }
      // ネストした partial 定義（コンパイラ内で抽出される）を bc.partial_entries に昇格させる。
      // これにより render_partial(t, "inner") で nttp_partial_bytecode_holder のキャッシュから
      // アクセス可能になる。
      promote_nested_partials(bc.partial_entries);
      // 外部レジストリ（ct_partials<...>）から、未定義の {{> }} 参照を名前解決して差し込む
      if constexpr (Data::partial_set::count > 0) {
        auto const& ext = detail::ct_partial_entries_trait<T, typename Data::partial_set>::get();
        for (std::size_t i = Data::parsed.partial_count; i < Data::parsed.partial_total; ++i) {
          auto const& name = Data::parsed.partial_names[i];
          auto it = std::find_if(ext.begin(), ext.end(), [&](auto const& e) { return e.name == name; });
          if (it == ext.end()) {
            bc.error = error_ctx{0, error_code::unknown_key, name};
            break;
          }
          bc.partial_entries.push_back(*it);
        }
      }
      return bc;
    }();
    return bc;
  }

  // 指定 partial から推移的に到達可能な partial を後行順 DFS で列挙。
  // order は依存先が先頭に来るトポロジカル順（実行時コンパイラは前方参照不可のため必須）。
  template <std::size_t N>
  struct partial_closure {
    std::array<std::size_t, N> order{};
    std::size_t count = 0;
    bool found = false;
    bool cyclic = false;  ///< 循環参照を検出した
    // ネストした partial のボディ範囲（count == 0 かつ found の場合に有効）
    std::size_t nested_body_start = 0;
    std::size_t nested_body_end   = 0;
  };

  template <std::size_t N>
  consteval partial_closure<N> compute_partial_closure(ct_parsed_template<N> const& p, std::string_view sv, std::string_view target) noexcept {
    partial_closure<N> result;
    std::size_t target_idx = static_cast<std::size_t>(-1);
    for (std::size_t i = 0; i < p.partial_count; ++i) {
      if (p.partial_names[i] == target) {
        target_idx = i;
        break;
      }
    }
    if (target_idx == static_cast<std::size_t>(-1)) {
      // partial_names に見つからない → テンプレート全体からネスト {{#partialdef}} を探索
      std::size_t pos = 0;
      while (pos < sv.size()) {
        auto pdef = constexpr_find(sv, "{{#partialdef ", pos);
        if (pdef == std::string_view::npos) break;
        auto tag_end = constexpr_find(sv, "}}", pdef);
        if (tag_end == std::string_view::npos) break;
        auto inner = trim_sv(sv.substr(pdef + 2, tag_end - pdef - 2));
        if (inner.starts_with("#partialdef ")) {
          auto name = trim_sv(inner.substr(12));
          auto sp = constexpr_find(name, ' ');
          if (sp != std::string_view::npos)
            name = trim_sv(name.substr(0, sp));
          if (name == target) {
            auto close_tag = constexpr_find_close_partialdef(sv, tag_end + 2);
            if (close_tag != std::string_view::npos) {
              result.found = true;
              result.nested_body_start = tag_end + 2;
              result.nested_body_end   = close_tag;
              return result;  // count == 0, 依存なしの leaf として扱う
            }
          }
        }
        pos = tag_end + 2;
      }
      return result;  // found == false
    }
    result.found = true;

    std::array<bool, N> visited{};
    std::array<bool, N> in_stack{};
    auto dfs = [&](auto& self, std::size_t node) -> void {
      if (result.cyclic || visited[node])
        return;
      visited[node] = true;
      in_stack[node] = true;
      std::string_view body = sv.substr(p.partial_body_starts[node], p.partial_body_ends[node] - p.partial_body_starts[node]);
      for_each_partial_ref(body, [&](std::string_view ref, std::size_t) {
        if (result.cyclic) return;
        for (std::size_t j = 0; j < p.partial_count; ++j) {
          if (p.partial_names[j] == ref) {
            if (in_stack[j]) result.cyclic = true;
            else self(self, j);
            break;
          }
        }
      });
      in_stack[node] = false;
      result.order[result.count++] = node;  // 後行順：依存先の後
    };
    dfs(dfs, target_idx);
    return result;
  }

  /** @brief 指定 partial の推移的 closure を 1 回だけ計算して保持するキャッシュ */
  template <typename Data, auto PartialName>
  struct nttp_partial_closure_data {
    static constexpr auto closure = compute_partial_closure(Data::parsed, Data::tmpl_sv, nttp_string_view(PartialName));
  };

  // 指定 partial とその推移的依存だけをコンパイルし、それ以外を byte コードから捨てる。
  // fixed_string / FrozenString 両対応: nttp_string_view が橋渡しするため単一 auto テンプレートで足りる。
  template <typename Data, auto PartialName, typename T>
  detail::bytecode const& nttp_selected_partial_holder() {
    static auto const bc = [] {
      constexpr auto        target_sv = detail::nttp_string_view(PartialName);
      constexpr auto const& closure   = nttp_partial_closure_data<Data, PartialName>::closure;
      detail::bytecode bc;
      if constexpr (!closure.found) {
        bc.error = error_ctx{0, error_code::unknown_key, target_sv};
        return bc;
      }
      if constexpr (closure.cyclic) {
        bc.error = error_ctx{0, error_code::syntax_error, "circular partial reference"};
        return bc;
      }
      auto tmpl_sv = Data::tmpl_sv;
      if constexpr (closure.count == 0) {
        // ネストした partial（トップレベル partial_names に含まれない）
        auto body = tmpl_sv.substr(closure.nested_body_start, closure.nested_body_end - closure.nested_body_start);
        detail::bc_compiler<T> compiler;
        auto partial_bc = compiler.compile_partial(std::string(body));
        if (partial_bc.error.ec != error_code::none) {
          bc.error = partial_bc.error;
          return bc;
        }
        bc.partial_entries.push_back({std::string(target_sv), std::make_shared<detail::bytecode>(std::move(partial_bc))});
        return bc;
      }
      for (std::size_t k = 0; k < closure.count; ++k) {
        std::size_t i = closure.order[k];  // 依存先が先
        auto body = tmpl_sv.substr(Data::parsed.partial_body_starts[i], Data::parsed.partial_body_ends[i] - Data::parsed.partial_body_starts[i]);
        detail::bc_compiler<T> compiler;
        compiler.set_partial_entries(bc.partial_entries);  // 既コンパイル済み依存先を渡す
        auto partial_bc = compiler.compile_partial(std::string(body));
        if (partial_bc.error.ec != error_code::none) {
          bc.error = partial_bc.error;
          break;
        }
        bc.partial_entries.push_back({std::string(Data::parsed.partial_names[i]), std::make_shared<detail::bytecode>(std::move(partial_bc))});
      }
      return bc;
    }();
    return bc;
  }

}  // namespace detail

}  // namespace injamm
