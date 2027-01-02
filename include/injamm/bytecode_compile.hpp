#pragma once
#include "detail/append_guard.hpp"

#include <algorithm>
#include <array>
#include <string_view>
#include <type_traits>
#include <unordered_set>

#include "bytecode.hpp"
#include "compare_ops.hpp"
#include "enum_io.hpp"
#include "filters.hpp"
#include "glz_dispatch.hpp"
#include "parse.hpp"
// enum_io.hpp が enum_name_to_int と serialize_enum を提供する

namespace injamm::detail {

/**
 * @brief ネストした partial 定義を親の partial_entries へ昇格させる
 *
 * @details local partial は除外し、同名 partial は先に登録されたものを優先する。
 *          登録件数が閾値以上なら重複判定をローカル unordered_set で O(1) 化する。
 */
inline void promote_nested_partials(std::vector<partial_entry>& entries) {
  constexpr std::size_t           linear_threshold = 16;
  std::unordered_set<std::string> seen;
  bool                            use_seen = false;
  for (std::size_t ei = 0; ei < entries.size(); ++ei) {
    auto const bc = entries[ei].bc;  // push_back による再確保後も安全なよう共有する
    if (!bc) continue;
    for (auto const& nested : bc->partial_entries) {
      if (nested.local) continue;
      if (!use_seen && entries.size() >= linear_threshold) {
        seen.reserve(entries.size() * 2);
        for (auto const& e : entries) seen.insert(e.name);
        use_seen = true;
      }
      bool const duplicate = use_seen
        ? !seen.insert(nested.name).second
        : std::find_if(entries.begin(), entries.end(), [&](auto const& e) { return e.name == nested.name; }) != entries.end();
      if (!duplicate) entries.push_back(nested);
    }
  }
}

/**
 * @brief コンパイル時コンテキスト型追跡用の型消去オペレーション
 * @details セクション本体をコンパイルする際、実行時コンテキストとなる要素型で
 *          フィールドインデックスを事前解決するために使用する。
 *          型を関数ポインタに消去することで bc_compiler 本体のテンプレート化を避ける。
 */
struct compile_ctx_ops {
  /** @brief 現在のコンテキスト型でフィールド名→インデックスを解決する */
  std::uint32_t (*resolve)(std::string_view);
  /** @brief セクションキーに対する本体コンテキストの ops を返す */
  compile_ctx_ops (*section_child)(std::string_view);
  /** @brief ドット区切りパスの階層別フィールドインデックスを固定長配列へ解決する */
  std::size_t (*resolve_path)(std::string_view, std::uint32_t*, std::size_t, std::size_t);
  /** @brief enum フィールドの列挙子名→整数解決（if 比較用） */
  std::optional<long long> (*enum_lookup)(std::uint32_t, std::string_view);
  /** @brief コンテキスト型がコンパイル時に既知か（false なら resolve 失敗を根拠にした最適化は不可） */
  bool known = false;
  /** @brief このコンテキストのセクションが実行時にループ束縛（binding_resolve）を生成するか（vector/map/set 等のコンテナ系） */
  bool binding = false;
  /** @brief セクション本体のコンテキストが親と同一型か（bool/string セクション＝親スタック探索で透過的にスキップ可能） */
  bool passthrough = false;
};

/** @brief 何も解決できないコンテキスト（型不明時のフォールバック） */
inline compile_ctx_ops null_compile_ctx_ops() noexcept {
  return {
      [](std::string_view) -> std::uint32_t { return UINT32_MAX; },
      [](std::string_view) { return null_compile_ctx_ops(); },
      [](std::string_view, std::uint32_t*, std::size_t, std::size_t) -> std::size_t { return 0; },
      [](std::uint32_t, std::string_view) { return std::optional<long long>{}; },
      false,
      false,
      false,
  };
}

template <class V>
compile_ctx_ops make_compile_ctx_ops();

/**
 * @brief セクションキーに対する本体コンテキスト型の ops を計算する
 * @details 分岐順は bc_executor の emit_section 処理と一致させること。
 *          コンテナ系は要素型、bool/string は同一コンテキスト、
 *          reflectable フィールド走査はフィールドごとに型が変わるため解決不能とする。
 */
template <class V>
compile_ctx_ops compile_ctx_section_child(std::string_view key) {
  auto result = null_compile_ctx_ops();
  if constexpr (ct_glz_reflectable<V>) {
    auto const fidx = compile_ctx_resolve_field<V>(key);
    compile_ctx_with_field_type<V>(fidx, [&]<class FT>() {
      if constexpr (ct_is_vector_like<FT>) {
        result = make_compile_ctx_ops<typename FT::value_type>();
        result.binding = true;
      } else if constexpr (std::same_as<FT, bool> || std::same_as<FT, std::string> ||
                           std::same_as<FT, std::string_view> || char_pointer_v<FT>) {
        result = make_compile_ctx_ops<V>();
        result.passthrough = true;
      } else if constexpr (is_std_optional_v<FT>) {
        result = make_compile_ctx_ops<typename FT::value_type>();
      } else if constexpr (ct_is_map_like<FT>) {
        result = make_compile_ctx_ops<typename FT::mapped_type>();
        result.binding = true;
      } else if constexpr (ct_is_set_like<FT>) {
        result = make_compile_ctx_ops<typename FT::value_type>();
        result.binding = true;
      } else if constexpr (forward_iterable<FT>) {
        result = make_compile_ctx_ops<typename FT::value_type>();
        result.binding = true;
      }
    });
  }
  return result;
}

/** @brief enum フィールドの列挙子名→int 範囲内整数解決（型消去版の実体）
 *  @details int 範囲外の 64bit enum 値（UINT64_MAX 等）は narrowing を防ぐため
 *           nullopt を返し、実行時の文字列比較（enum_name_to_underlying）へ委ねる。 */
template <class V>
std::optional<long long> compile_ctx_enum_lookup(std::uint32_t field_idx, std::string_view name) {
  std::optional<long long> result;
  compile_ctx_with_field_type<V>(field_idx, [&]<class FT>() {
    if constexpr (std::is_enum_v<FT>) {
      if (auto ev = enum_name_to_underlying<FT>(name)) {
        using U = std::underlying_type_t<FT>;
        if constexpr (std::is_unsigned_v<U>) {
          if (static_cast<unsigned long long>(*ev) <=
              static_cast<unsigned long long>(std::numeric_limits<int>::max())) {
            result = static_cast<long long>(*ev);
          }
        } else {
          auto const sv = static_cast<long long>(*ev);
          if (sv >= static_cast<long long>(std::numeric_limits<int>::min()) &&
              sv <= static_cast<long long>(std::numeric_limits<int>::max())) {
            result = sv;
          }
        }
      }
    }
  });
  return result;
}

/** @brief ルート型 T に単一キー key が存在し得るかを判定する
 *  @details ct_glz_reflectable かつ静的構造が確定している型（非 runtime_field_accessible /
 *           非 forward_iterable）のみコンパイル時フィールド解決で不在を証明する。
 *           それ以外の型（map / カスタム find 等）は保守的に true を返す。 */
template <class T>
bool root_may_have_key(std::string_view key) noexcept {
  if constexpr (ct_glz_reflectable<T> && !runtime_field_accessible<T> && !forward_iterable<T>) {
    return compile_ctx_resolve_field<T>(key) != UINT32_MAX;
  } else {
    return true;
  }
}

/** @brief 共有され得る partial バイトコードを判定関数に基づき COW 再帰正規化する（非テンプレート） */
inline void normalize_partial_bc(std::shared_ptr<bytecode>& bc_ptr,
                                 bytecode::root_key_probe_fn may_exist_in_root, int depth = 0) {
  if (!bc_ptr || depth > bytecode::max_partial_scope_depth) {
    return;
  }
  if (!bc_ptr->needs_partial_scope_update(may_exist_in_root, depth)) {
    return;
  }
  auto cloned = std::make_shared<bytecode>(*bc_ptr);
  cloned->mark_partial_scope_self(may_exist_in_root);
  for (auto& nested : cloned->partial_entries) {
    normalize_partial_bc(nested.bc, may_exist_in_root, depth + 1);
  }
  bc_ptr = std::move(cloned);
}

/** @brief バイトコードの全 partial エントリを判定関数に基づき正規化する（非テンプレート） */
inline void mark_partial_scopes_with(bytecode& bc, bytecode::root_key_probe_fn may_exist_in_root) {
  for (auto& entry : bc.partial_entries) {
    normalize_partial_bc(entry.bc, may_exist_in_root, 0);
  }
}

/** @brief 型 V のコンテキスト ops を生成する
 *  @details known は「コンパイル時の解決失敗＝実行時の走査失敗」が保証される型のみ true。
 *           runtime_field_accessible な型は実行時 find() で任意キーを解決しうるため false。 */
template <class V>
compile_ctx_ops make_compile_ctx_ops() {
  return {&compile_ctx_resolve_field<V>, &compile_ctx_section_child<V>, &compile_ctx_resolve_path_fixed<V>,
          &compile_ctx_enum_lookup<V>, !runtime_field_accessible<V>, false, false};
}

/**
 * @brief バイトコードコンパイラ
 * @tparam T コンテキスト型（glaze リフレクション対応）
 * @details テンプレート文字列をパースし、bc_template が実行可能なバイトコード列に変換する。
 *          セクション、if/else、@index/@first/@last、反転セクションをサポートする。
 *          コンパイル時に glaze::reflect を使ってフィールドインデックスを解決し、
 *          実行時のルックアップを高速化する。
 */
template <class T>
class bc_compiler {
  /** @brief 生成中のバイトコード */
  bytecode bc_;
  /** @brief コンパイル対象のテンプレート文字列 */
  std::string_view tmpl_;
  /** @brief コメント除去後のテンプレート文字列（所有権保持用） */
  std::string clean_tmpl_;
  /** @brief テンプレート文字列上の現在位置 */
  std::size_t pos_ = 0;
  /** @brief 閉じタグ後の改行を除去する */
  bool trim_blocks_ = false;
  /** @brief ブロックタグ前の空白を除去する */
  bool lstrip_blocks_ = false;
  /** @brief コンテキスト型スタック（末尾が現在のセクション本体コンテキスト） */
  std::vector<compile_ctx_ops> ctx_stack_{make_compile_ctx_ops<T>()};
  /** @brief 内包セクションのキー名スタック（ループ束縛の事前判定用） */
  std::vector<std::string> section_keys_;
  /** @brief ネスト深さ（スタックオーバーフロー対策） */
  int nesting_depth_ = 0;
  static constexpr int max_nesting_depth = 256;

  /** @brief {{#partialdef}} の定義位置と登録エントリ（compile_body が本体をスキップするため） */
  struct partial_def_site {
    std::size_t tag_start = 0;
    std::size_t entry_index = 0;
    bool immediate = false;
  };
  std::vector<partial_def_site> partial_def_sites_;
  /** @brief 前処理（コメント除去等）の出力→元テンプレートのオフセット写像。逆順に適用する */
  std::array<offset_map, 4> source_maps_{};
  std::size_t               source_map_count_ = 0;

  /**
   * @brief ループ束縛参照の事前判定を行い binding_first フラグを設定する
   * @details キーの先頭セグメントが内包セクション名と一致し、かつ現在の要素型に
   *          同名フィールドが存在しない場合、実行時のフィールド走査は必ず失敗して
   *          束縛解決にフォールバックする。これをコンパイル時に確定させ、
   *          さらにサブパスの field_index を要素型で事前解決する。
   */
  void mark_binding_first(std::uint32_t idx, std::string_view key) {
    if (section_keys_.empty() || classify_special_var(key) != special_var_kind::none) {
      return;
    }
    auto first_seg = key.substr(0, key.find('.'));
    bool matches = false;
    for (auto const& sk : section_keys_) {
      if (sk == first_seg) {
        matches = true;
        break;
      }
    }
    if (!matches) {
      return;
    }
    /** 要素型が不明な場合は実行時のフィールド走査結果を予測できないため何もしない */
    if (!ctx_stack_.back().known) {
      return;
    }
    /** 要素型に同名フィールドがある場合は従来のフィールド優先順を維持する */
    if (ctx_stack_.back().resolve(first_seg) != UINT32_MAX) {
      return;
    }
    auto& ref = bc_.var_refs[idx];
    ref.binding_first = true;
    /** サブパス（items.name の name 部分）を現在の要素型で事前解決する */
    if (key.size() > first_seg.size() + 1) {
      auto sub = key.substr(first_seg.size() + 1);
      if (sub.find('.') == std::string_view::npos) {
        ref.field_index = ctx_stack_.back().resolve(sub);
      }
    }
  }

  /**
   * @brief 現在のコンテキスト型でフィールドインデックスを解決する
   * @details セクション本体では要素型で解決する。要素型で見つからない場合は
   *          ルート型フォールバック（実行時の root_value_ 探索）に合わせて
   *          ルート型でも解決を試みる。
   */
  std::uint32_t ctx_resolve(std::string_view key) const noexcept {
    auto idx = ctx_stack_.back().resolve(key);
    if (idx == UINT32_MAX && ctx_stack_.size() > 1) {
      idx = resolve_field_index<T>(key);
    }
    return idx;
  }

  /**
   * @brief 現在コンテキストで解決不能なキーを内包セクションの束縛参照にリライトする
   * @details Mustache 互換の親スタック探索。ctx_stack_ を内側から外側へ辿り、
   *          最初に一致した束縛可能セクション（コンテナ系）の要素型で先頭セグメントが
   *          解決できたら、キーを "<セクション名>.<キー>" に書き換えて binding_first を設定する。
   *          実行時は既存の try_resolve_loop_binding（binding_name 一致）がそのまま機能する。
   *          型不明（known=false）のコンテキストや optional 等の非束縛セクションでは
   *          内側優先の保証ができないため、そこで探索を打ち切る（従来動作を維持）。
   * @return リライトを行った場合は true
   */
  bool try_rewrite_ancestor_binding(std::uint32_t idx, std::string_view key) {
    auto const n = ctx_stack_.size();
    if (n < 2 || !ctx_stack_.back().known) {
      return false;
    }
    auto first_seg = key.substr(0, key.find('.'));
    /** 内側（n-2）から外側（1）へ。ctx_stack_[0] はルートなので対象外。 */
    for (std::size_t i = n - 1; i-- > 1;) {
      auto const& ctx = ctx_stack_[i];
      if (!ctx.known) {
        return false;
      }
      if (!ctx.binding) {
        if (ctx.passthrough) {
          continue;
        }
        return false;
      }
      if (ctx.resolve(first_seg) == UINT32_MAX) {
        continue;
      }
      auto& ref        = bc_.var_refs[idx];
      ref.key          = section_keys_[i - 1] + '.' + std::string(key);
      ref.has_dot      = true;
      ref.binding_first = true;
      auto sub         = std::string_view{ref.key}.substr(section_keys_[i - 1].size() + 1);
      if (sub.find('.') == std::string_view::npos) {
        ref.field_index = ctx.resolve(sub);
      } else {
        std::array<std::uint32_t, 4> out{};
        auto const                   count = ctx.resolve_path(sub, out.data(), out.size(), 0);
        auto const                   m     = std::min<std::size_t>(count, ref.path_indices.size());
        for (std::size_t k = 0; k < m; ++k) {
          ref.path_indices[k] = out[k];
        }
        ref.path_hint_len = static_cast<std::uint8_t>(m);
      }
      return true;
    }
    return false;
  }

  /**
   * @brief 変数参照の field_index / path_indices を現在コンテキストで事前解決する
   * @details 単一キーは field_index、ドット区切りパスは階層別 path_indices を設定する。
   *          いずれも実行時に名前検証付きで使用されるため誤解決しても安全。
   *          現在コンテキスト（既知型）で解決できない場合は Mustache 互換の親スタック
   *          探索を行い、内包セクションの束縛参照へのリライトまたはルート型
   *          フォールバック（root_fallback）を設定する。
   */
  void resolve_ref_indices(std::uint32_t idx, std::string_view key) {
    auto local_idx = ctx_stack_.back().resolve(key);
    if (local_idx != UINT32_MAX) {
      bc_.set_field_index(idx, local_idx);
      return;
    }
    if (key.find('.') == std::string_view::npos) {
      /** 単一セグメント: 親セクション束縛リライト→ルート型フォールバックの順で解決 */
      if (classify_special_var(key) == special_var_kind::none) {
        if (try_rewrite_ancestor_binding(idx, key)) {
          return;
        }
        if (ctx_stack_.size() > 1 && ctx_stack_.back().known) {
          auto root_idx = resolve_field_index<T>(key);
          if (root_idx != UINT32_MAX) {
            bc_.set_field_index(idx, root_idx);
            bc_.var_refs[idx].root_fallback = root_fb_proven;
          }
        }
      }
      return;
    }
    auto const special = classify_special_var(key);
    /** 未知の loop.* / loop.parent.* は実在フィールドとして value → 束縛 → root の順で解決する
     *  （handle_emit_var / eval_var_truthy と同一規則）。既知メタデータは実行時解決に任せる。 */
    if (special != special_var_kind::none && special != special_var_kind::loop_unknown &&
        special != special_var_kind::lp_unknown) {
      return;
    }
    std::array<std::uint32_t, 4> out{};
    auto                         out_count = ctx_stack_.back().resolve_path(key, out.data(), out.size(), 0);
    bool const                   local_resolved = out_count != 0 && out[0] != UINT32_MAX;
    if (!local_resolved) {
      out_count = 0;
      if (!try_rewrite_ancestor_binding(idx, key)) {
        /** 現在コンテキストで解決できない場合はルート型チェーンを試す（セクションの root 探索に一致） */
        out_count = compile_ctx_resolve_path_fixed<T>(key, out.data(), out.size(), 0);
        if (out_count == 0 || out[0] == UINT32_MAX) {
          out_count = 0;
        } else if (ctx_stack_.size() > 1 && ctx_stack_.back().known) {
          bc_.var_refs[idx].root_fallback = root_fb_proven;
        }
      }
    }
    /** インライン固定長配列（4階層まで）にコピーする */
    auto& ref = bc_.var_refs[idx];
    auto  n   = std::min<std::size_t>(out_count, ref.path_indices.size());
    for (std::size_t i = 0; i < n; ++i) {
      ref.path_indices[i] = out[i];
    }
    ref.path_hint_len = static_cast<std::uint8_t>(n);
  }

  /** @brief compile_body_impl の戻り値型 */
  enum class body_result : int { close = 0, else_ = 1, eof = 2 };

  /**
   * @brief glaze リフレクションを用いてフィールドインデックスを解決する
   * @tparam V リフレクション対象の型
   * @param key フィールド名
   * @return フィールドインデックス（見つからない場合は UINT32_MAX）
   */
  template <class V>
  static std::uint32_t resolve_field_index(std::string_view key) noexcept {
    if constexpr (ct_glz_reflectable<V>) {
      constexpr auto sz = static_cast<std::size_t>(glz::reflect<V>::size);
      for (std::size_t i = 0; i < sz; ++i) {
        if (std::string_view{glz::reflect<V>::keys[i]} == key) {
          return static_cast<std::uint32_t>(i);
        }
      }
    }
    return UINT32_MAX;
  }

  /**
   * @brief glaze リフレクションを用いて、フィールドインデックスからフィールド型で関数を呼ぶ
   * @tparam V リフレクション対象の型
   * @tparam F `template<class FieldType>()` を受け取る関数型
   * @param field_idx フィールドインデックス（UINT32_MAX の場合は何もしない）
   * @param fn 各フィールド型で呼ばれるラムダ（`fn.template operator()<FieldType>()` 形式）
   * @details enum フィールドのコンパイル時型取得に使用する。
   */
  template <class V, class F>
  static void with_field_type_at(std::uint32_t field_idx, F&& fn) {
    if (field_idx == UINT32_MAX) return;
    if constexpr (ct_glz_reflectable<V>) {
      constexpr auto sz = static_cast<std::size_t>(glz::reflect<V>::size);
      [&]<std::size_t... I>(std::index_sequence<I...>) {
        (([&] {
           if (I == field_idx) {
             /** std::declval を使い未評価コンテキストで型を取得（null 逆参照を避ける） */
             using FT = glz_field_t<V, I>;
             fn.template operator()<FT>();
           }
         }()),
         ...);
      }(std::make_index_sequence<sz>{});
    }
  }

   /** @brief フィルタ文字列引数を bc_.literals へ移して string_view の安定性を確保
    *
    *  string_filter_entry::str_arg1/str_arg2 はテンプレート文字列の一部を指す
    *  string_view であり、bc_ の move 後はダングリングしうる。bc_.literals
    *  にコピーして string_view を再設定することで、move 後も有効な参照を維持する。
    *
    *  全 var_ref を一括処理し、先に必要容量を reserve する。逐次処理すると後続の
    *  add_literal（リテラル出力・他 var_ref の引数）で literals が再確保され、既に
    *  設定した string_view がダングリングする（format フィルタが std::format_error
    *  で落ちる既知バグ）。compile() 末尾で一度だけ呼ぶこと。
    */
  void stabilize_filter_strings() {
    std::size_t count = 0;
    for (auto const& ref : bc_.var_refs) {
      if (!ref.is_size_ref && ref.key.size() >= 2 && ref.key.front() == '"' && ref.key.back() == '"') ++count;
      for (auto const& f : ref.filters) {
        if (!f.str_arg1.empty()) ++count;
        if (!f.str_arg2.empty()) ++count;
      }
      for (std::uint8_t i = 0; i < ref.section_op_count; ++i)
        if (!ref.section_ops[i].str_arg1.empty()) ++count;
    }
    if (count == 0) return;
    bc_.literals.reserve(bc_.literals.size() + count);
    for (auto& ref : bc_.var_refs) {
      bool chrono_format_set = false;
      for (auto& f : ref.filters) {
        if (!f.str_arg1.empty()) {
          auto const idx = bc_.add_literal(f.str_arg1);
          f.str_arg1     = bc_.literals[idx];
          f.str_arg1_idx = idx;
        }
        if (!f.str_arg2.empty()) {
          auto const idx = bc_.add_literal(f.str_arg2);
          f.str_arg2     = bc_.literals[idx];
          f.str_arg2_idx = idx;
        }
        if (f.filter == string_filter::format && !chrono_format_set) {
          ref.chrono_format_idx = f.str_arg1_idx;
          chrono_format_set     = true;
        }
      }
      if (!ref.is_size_ref) {
        if (auto literal = parse_string_literal(ref.key)) {
          auto const idx = bc_.add_literal(*literal);
          ref.key_literal_idx = idx;
        }
      }
    }
    for (auto& ref : bc_.var_refs)
      for (std::uint8_t i = 0; i < ref.section_op_count; ++i)
        if (!ref.section_ops[i].str_arg1.empty()) {
          /** join 区切りは固定長エスケープ（\n \t \r \0 等）をここで解釈して
           *  literals へ materialize する（NUL を含む区切りも明示バイト長で安全に出力） */
          std::string sep{ref.section_ops[i].str_arg1};
          if (ref.section_ops[i].kind == section_filter_op_kind::join &&
              sep.find('\\') != std::string::npos) {
            sep = unescape_string_literal(sep);
          }
          auto const idx                  = bc_.add_literal(sep);
          ref.section_ops[i].str_arg1     = bc_.literals[idx];
          ref.section_ops[i].str_arg1_idx = idx;
        }
  }

  /**
   * @brief リテラル出力命令を発行する
   * @param lit 出力するリテラル文字列
   */
  void emit_literal(std::string_view lit) {
    if (lit.empty()) return;
    // 直前の命令が emit_literal なら同じリテラルに append して命令を纏める (D3 literal coalesce)
    if (!bc_.instructions.empty() && bc_.instructions.back().op == bc_opcode::emit_literal) {
      auto prev_idx = bc_.instructions.back().operand;
      (void)hot_append(bc_.literals[prev_idx], lit.data(), lit.size());
      return;
    }
    auto idx = bc_.add_literal(lit);
    bc_.add_instruction(bc_opcode::emit_literal, idx);
  }

  /**
   * @brief 変数参照命令を発行する
   * @details 直前が emit_literal の場合は融合命令 emit_litvar / emit_litvar_raw に置き換える。
   *          これにより実行時の命令デコード回数が削減される。
   *          フィルタが指定されている場合は resolve_filtered → filter_* → emit_filtered パスを使用する。
   * @param key 変数名
   * @param raw 生出力（エスケープなし）フラグ
   * @param filters 適用する文字列フィルタの列
   */
  void emit_var(std::string_view key, bool raw, std::vector<string_filter_entry> filters = {}, std::vector<int_filter_entry> int_filters = {}, std::vector<float_filter_entry> float_filters = {}, std::vector<std::uint8_t> filter_order = {}) {
    auto idx = add_resolved_var_ref(key);
    // safe / json / format フィルタの検出
    bool has_safe = false;
    bool has_json = false;
    bool has_chrono_format = false;
    for (auto const& f : filters) {
      if (f.filter == string_filter::safe) { has_safe = true; }
      else if (f.filter == string_filter::to_json) { has_json = true; }
      else if (f.filter == string_filter::format) { has_chrono_format = true; }
    }
    bool use_raw = raw || has_safe;
    // filter_flags を設定（ホットパスのループ排除）
    std::uint8_t flags = 0;
    if (has_json) flags |= 1;
    if (has_chrono_format) flags |= 2;
    // フィルタの有無で分岐
    if (filters.empty() && int_filters.empty() && float_filters.empty()) {
      // 既存の高速パス（変更なし）
      if (!bc_.instructions.empty()) {
        auto& last = bc_.instructions.back();
        if (last.op == bc_opcode::emit_literal) {
          last.op = use_raw ? bc_opcode::emit_litvar_raw : bc_opcode::emit_litvar;
          last.operand2 = idx;
        } else {
          bc_.add_instruction(use_raw ? bc_opcode::emit_var_raw : bc_opcode::emit_var, idx);
        }
      } else {
        bc_.add_instruction(use_raw ? bc_opcode::emit_var_raw : bc_opcode::emit_var, idx);
      }
    } else {
      // フィルタ専用パス: 後続フィルタ命令数を operand に格納（executor がスキップ用に使用）
      bc_.var_refs[idx].filter_flags = flags;
      auto filter_count = static_cast<std::uint32_t>(filters.size() + int_filters.size() + float_filters.size());
      bc_.add_instruction(bc_opcode::resolve_filtered, filter_count, idx);
      emit_filter_chain([this](bc_opcode op, std::uint32_t a = 0, std::uint32_t a2 = 0, std::uint32_t a3 = 0) {
        bc_.add_instruction(op, a, a2, a3);
      }, filters, int_filters, float_filters, filter_order);
      bc_.add_instruction(use_raw ? bc_opcode::emit_filtered_raw : bc_opcode::emit_filtered);
    }
    auto& ref = bc_.var_refs[idx];
    ref.filters = std::move(filters);
    ref.int_filters = std::move(int_filters);
    ref.float_filters = std::move(float_filters);
    ref.filter_order = std::move(filter_order);
  }

  /**
   * @brief root.field 参照命令を発行する
   * @param key root.xxx 形式のキー全体
   * @param raw 生出力フラグ
   * @details プレフィックス root. を除去し、残りのパスを var_ref として登録して
   *          emit_at_root_field 命令を発行する。
   */
  void emit_root_field(std::string_view key, bool raw) {
    auto rest = key.substr(5);
    auto idx = bc_.add_var_ref(rest);
    auto field_idx = resolve_field_index<T>(rest);
    if (field_idx != UINT32_MAX) {
      bc_.set_field_index(idx, field_idx);
    }
    bc_.add_instruction(raw ? bc_opcode::emit_at_root_field_raw : bc_opcode::emit_at_root_field, idx);
  }

  /**
   * @brief loop.index/loop.is_first/loop.is_last/loop.key 参照命令を発行する
   * @param key loop.index / loop.is_first / loop.is_last / loop.key のいずれか
   */
  void emit_at_var(std::string_view key) {
    auto k = parse_loop_kind(key);
    if (!k) {
      return;
    }
    switch (*k) {
      case at_var_kind::index:
        bc_.add_instruction(bc_opcode::emit_at_index);
        break;
      case at_var_kind::index1:
        bc_.add_instruction(bc_opcode::emit_at_index1);
        break;
      case at_var_kind::size:
        bc_.add_instruction(bc_opcode::emit_at_size);
        break;
      case at_var_kind::first:
        bc_.add_instruction(bc_opcode::emit_at_first);
        break;
      case at_var_kind::last:
        bc_.add_instruction(bc_opcode::emit_at_last);
        break;
      case at_var_kind::key:
        bc_.add_instruction(bc_opcode::emit_at_key);
        break;
      case at_var_kind::even:
      case at_var_kind::odd: {
        /** {{loop.is_even}} / {{loop.is_odd}} 変数出力: 既存 emit_if 系命令への脱糖。
         *  ホットな execute_impl（computed goto ディスパッチャ）に新オペコード・
         *  新ハンドラを追加するとコードレイアウト変動で既存テンプレートの
         *  性能が揺れるため、命令の追加は行わない。 */
        auto idx = bc_.add_var_ref(key);
        resolve_ref_indices(idx, key);
        auto t_idx = bc_.add_literal("true");
        auto f_idx = bc_.add_literal("false");
        bc_.add_instruction(bc_opcode::emit_if, 0, idx);
        auto if_idx = static_cast<std::uint32_t>(bc_.current_offset() - 1);
        bc_.add_instruction(bc_opcode::emit_literal, t_idx);
        auto else_idx = static_cast<std::uint32_t>(bc_.current_offset());
        bc_.add_instruction(bc_opcode::emit_else, 0, 0);
        bc_.add_instruction(bc_opcode::emit_literal, f_idx);
        auto endif_addr = static_cast<std::uint32_t>(bc_.current_offset());
        bc_.add_instruction(bc_opcode::emit_endif);
        bc_.patch_jump(if_idx, else_idx + 1);
        bc_.patch_jump(else_idx, endif_addr + 1);
        break;
      }
    }
  }

  /**
   * @brief 変数の要素数参照命令を発行する ({{field.size}})
   * @param key 変数名（末尾の .size は除去済み）
   * @param raw 生出力フラグ
   */
  template <class Emitter>
  void emit_filter_chain(Emitter&& emit, std::vector<string_filter_entry> const& filters,
                         std::vector<int_filter_entry> const& int_filters,
                         std::vector<float_filter_entry> const& float_filters,
                         std::vector<std::uint8_t> const& filter_order = {}) {
    /** 文字列フィルタ 1 件を発行する（種別 switch は従来どおり）。
     *  文字列引数を持つフィルタは literals に登録して operand3 = str1 のインデックスを渡す
     *  （実行時 handle_filter_string / to_bytecode の再構築と同一契約。replace / pluralize の
     *  str2 は str1 の直後のリテラル）。実行時は命令順に 1 件ずつ適用されるため
     *  var_ref.filters のグループ順には依存しない。 */
    auto emit_string_one = [this, &emit](string_filter_entry const& f) {
      auto const no_str = UINT32_MAX;
      std::uint32_t lit_idx = no_str;
      if (f.filter == string_filter::replace || f.filter == string_filter::pluralize) {
        /** replace/pluralize は str1 が空でも str1+str2 の 2 literal を必ず確保する。
         *  空 str1 を UINT32_MAX にすると実行時が空 str2 を失い、AOT と分岐する。 */
        auto i1 = bc_.add_literal(f.str_arg1);
        (void)bc_.add_literal(f.str_arg2);
        lit_idx = i1;
      } else if (!f.str_arg1.empty()) {
        lit_idx = bc_.add_literal(f.str_arg1);
      }
      switch (f.filter) {
        case string_filter::upper:      emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::upper), no_str); break;
        case string_filter::lower:      emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::lower), no_str); break;
        case string_filter::capitalize: emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::capitalize), no_str); break;
        case string_filter::title:      emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::title), no_str); break;
        case string_filter::trim:       emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::trim), lit_idx); break;
        case string_filter::ltrim:      emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::ltrim), lit_idx); break;
        case string_filter::rtrim:      emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::rtrim), lit_idx); break;
        case string_filter::left:       emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::left), no_str); break;
        case string_filter::right:      emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::right), no_str); break;
        case string_filter::center:     emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::center), no_str); break;
        case string_filter::truncate:   emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::truncate), no_str); break;
        case string_filter::substr:     emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::substr), static_cast<std::uint32_t>(f.arg2)); break;
        case string_filter::replace:
          emit(bc_opcode::filter_string, 0, static_cast<std::uint32_t>(string_filter::replace), lit_idx);
          break;
        case string_filter::default_value:
          emit(bc_opcode::filter_string, 0, static_cast<std::uint32_t>(string_filter::default_value), lit_idx);
          break;
        case string_filter::to_json:
          emit(bc_opcode::filter_string, 0, static_cast<std::uint32_t>(string_filter::to_json), no_str);
          break;
        case string_filter::safe:
          emit(bc_opcode::filter_string, 0, static_cast<std::uint32_t>(string_filter::safe), no_str);
          break;
        case string_filter::indent:     emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::indent), no_str); break;
        case string_filter::pad:        emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::pad), lit_idx); break;
        case string_filter::pluralize:  emit(bc_opcode::filter_string, 0, static_cast<std::uint32_t>(string_filter::pluralize), lit_idx); break;
        case string_filter::format:     emit(bc_opcode::filter_string, 0, static_cast<std::uint32_t>(string_filter::format), no_str); break;
        case string_filter::repeat:     emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::repeat), no_str); break;
        case string_filter::urlencode:  emit(bc_opcode::filter_string, 0, static_cast<std::uint32_t>(string_filter::urlencode), no_str); break;
        case string_filter::trim_left:  emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::trim_left), lit_idx); break;
        case string_filter::numify_precision: emit(bc_opcode::filter_string, static_cast<std::uint32_t>(f.arg1), static_cast<std::uint32_t>(string_filter::numify_precision), no_str); break;
      }
    };
    /** 混在チェーンはテンプレート記述順で発行する（filter_order が空の旧経路は従来のグループ順） */
    std::size_t si = 0, ii = 0, fi = 0;
    if (!filter_order.empty()) {
      for (auto tag : filter_order) {
        switch (tag) {
          case 0: emit_string_one(filters.at(si++)); break;
          case 1: {
            auto const& f = int_filters.at(ii++);
            emit(bc_opcode::filter_int, static_cast<std::uint32_t>(f.arg), static_cast<std::uint32_t>(f.filter), 0);
            break;
          }
          case 2: {
            auto const& f = float_filters.at(fi++);
            emit(bc_opcode::filter_float, static_cast<std::uint32_t>(f.arg), static_cast<std::uint32_t>(f.filter), 0);
            break;
          }
          default: break;
        }
      }
      return;
    }
    for (auto const& f : filters) {
      emit_string_one(f);
    }
    for (auto f : int_filters) {
      // 汎用 filter_int: operand = arg, operand2 = int_filter 種別
      emit(bc_opcode::filter_int, static_cast<std::uint32_t>(f.arg), static_cast<std::uint32_t>(f.filter), 0);
    }
    for (auto f : float_filters) {
      // 汎用 filter_float: operand = arg, operand2 = float_filter 種別
      emit(bc_opcode::filter_float, static_cast<std::uint32_t>(f.arg), static_cast<std::uint32_t>(f.filter), 0);
    }
  }

  void emit_var_size(std::string_view key, [[maybe_unused]] bool raw) {
    auto idx = add_resolved_var_ref(key);
    /** emit 経路は既に .size を剥がした base キーで来るため、ここで確定させる */
    bc_.var_refs[idx].is_size_ref = true;
    bc_.add_instruction(bc_opcode::emit_var_size, idx);
  }

  /**
   * @brief 変数参照を追加し、.size 正規化・フィールド解決・束縛判定を行う（全経路共通入口）
   * @details .size 終端キー（既知 loop メタ以外）は「base 参照 + size 操作」へ正規化する
   *          （emit / raw / filter / if / 比較 / section / inverted の全経路で共用）。
   *          .size 参照には mark_binding_first を適用しない（{{#fl}}[{{fl.size}}] の
           ような同一セクション参照は root のコンテナサイズを意味するため）。 */
  std::uint32_t add_resolved_var_ref(std::string_view key) {
    std::string   size_base;
    std::string_view effective = key;
    bool          root_forced = false;
    /** root.X はルート値の X を意味する（全経路共通。値側走査を skip するため proven） */
    if (effective.starts_with("root.") && effective.size() > 5) {
      effective = effective.substr(5);
      root_forced = true;
    }
    auto const    sp = root_forced ? special_var_kind::none : classify_special_var(effective);
    if ((sp == special_var_kind::none || sp == special_var_kind::loop_unknown ||
         sp == special_var_kind::lp_unknown) &&
        effective.size() > 5 && effective.ends_with(".size")) {
      size_base.assign(effective.substr(0, effective.size() - 5));
      effective = size_base;
    }
    auto idx = bc_.add_var_ref(effective);
    bool const is_size = !size_base.empty();
    if (is_size) {
      bc_.var_refs[idx].is_size_ref = true;
    }
    if (root_forced) {
      /** 明示 root.X はルート構造体の実フィールドであり、loop.* / loop.parent.* / this メタとして分類しない */
      auto& ref            = bc_.var_refs[idx];
      ref.is_explicit_root = true;
      ref.root_fallback    = root_fb_proven;
      ref.is_loop_parent   = false;
      ref.special          = special_var_kind::none;
      if (effective.find('.') == std::string_view::npos) {
        auto root_idx = resolve_field_index<T>(effective);
        if (root_idx != UINT32_MAX) {
          bc_.set_field_index(idx, root_idx);
        }
      } else {
        std::array<std::uint32_t, 4> out{};
        auto const                   count = compile_ctx_resolve_path_fixed<T>(effective, out.data(), out.size(), 0);
        if (count != 0 && out[0] != UINT32_MAX) {
          auto const n = std::min<std::size_t>(count, ref.path_indices.size());
          for (std::size_t i = 0; i < n; ++i) {
            ref.path_indices[i] = out[i];
          }
          ref.path_hint_len = static_cast<std::uint8_t>(n);
        }
      }
      return idx;
    }
    resolve_ref_indices(idx, effective);
    if (!is_size) {
      mark_binding_first(idx, effective);
    }
    return idx;
  }

  /**
   * @brief セクション（配列ループ）をコンパイルする
   * @param key セクション変数名
   * @details {{#section}}...{{/section}} の構文を emit_section / emit_end 命令に変換する。
   *          セクション命令には /section の次の命令位置がジャンプ先として書き込まれる。
   */
  void compile_section(std::string_view key, std::size_t tag_start) {
    if (nesting_depth_ >= max_nesting_depth) { bc_.error = error_ctx{pos_, error_code::syntax_error, "nesting too deep"}; return; }
    /** セクションキーをパイプ分割しセクションフィルタを検出する（ベースキー = parts[0]） */
    auto parts     = split_by_pipe(key);
    if (parts.overflow) {
      bc_.error = error_ctx{tag_start, error_code::syntax_error, "too many filters"};
      return;
    }
    key            = parts[0];
    std::vector<section_filter_op> pipeline;
    for (std::size_t fi = 1; fi < parts.size(); ++fi) {
      auto sf = parse_section_filter(parts[fi]);
      if (!sf) {
        bc_.error = error_ctx{pos_, error_code::unknown_filter, parts[fi]};
        return;
      }
      pipeline.push_back(*sf);
    }

    auto idx = add_resolved_var_ref(key);
    auto& ref = bc_.var_refs[idx];
    ref.section_op_count = static_cast<std::uint8_t>(std::min(pipeline.size(), static_cast<std::size_t>(bc_var_ref::max_section_ops)));
    for (std::uint8_t i = 0; i < ref.section_op_count; ++i) {
      ref.section_ops[i].kind    = pipeline[i].kind;
      ref.section_ops[i].arg     = pipeline[i].arg;
      ref.section_ops[i].arg2    = pipeline[i].arg2;
      ref.section_ops[i].str_arg1 = pipeline[i].str_arg1;
      /** join 区切りの固定長エスケープ（\n \t \r \0）は stabilize_filter_strings が
       *  literals へ materialize する際に解釈する（compile 中の literals 再確保で
       *  string_view が dangling しないよう、ここではテンプレートへのビューを保持） */
    }
    bc_.add_instruction(bc_opcode::emit_section, 0, idx);

    /** @brief 後でジャンプ先を書き込むための命令位置を記録 */
    auto section_instr_idx = bc_.current_offset() - 1;

    /** .size セクション（{{#items.size}}）は数値の真偽で本体を 1 回描画するため
     *  要素コンテキストへ切り替えない（本体は親と同じコンテキストで解決される） */
    if (bc_.var_refs[idx].is_size_ref) {
      bool reached_end = false;
      auto result = compile_body_impl(reached_end, key);
      if (result == body_result::else_) {
        auto jump_instr = static_cast<std::uint32_t>(bc_.current_offset());
        bc_.add_instruction(bc_opcode::emit_else, 0, 0);
        bc_.instructions[section_instr_idx].operand3 = static_cast<std::uint32_t>(bc_.current_offset());
        bool else_reached_end = false;
        auto else_result = compile_body_impl(else_reached_end, key);
        if (else_result == body_result::eof) {
          if (bc_.error.ec == error_code::none) bc_.error = error_ctx{tag_start, error_code::unexpected_end, key};
          return;
        }
        bc_.add_instruction(bc_opcode::emit_end);
        auto body_end = static_cast<std::uint32_t>(bc_.current_offset());
        bc_.patch_jump(section_instr_idx, body_end);
        bc_.patch_jump(jump_instr, body_end);
      } else if (result == body_result::close) {
        bc_.add_instruction(bc_opcode::emit_end);
        bc_.patch_jump(section_instr_idx, static_cast<std::uint32_t>(bc_.current_offset()));
      } else {
        if (bc_.error.ec == error_code::none) bc_.error = error_ctx{tag_start, error_code::unexpected_end, key};
        return;
      }
      if (trim_blocks_ && pos_ < tmpl_.size()) { if (tmpl_[pos_] == '\n') ++pos_; else if (tmpl_[pos_] == '\r') { if (pos_ + 1 < tmpl_.size() && tmpl_[pos_] == '\r' && pos_ + 1 < tmpl_.size() && tmpl_[pos_ + 1] == '\n') pos_ += 2; else ++pos_; } }
      return;
    }

    /** セクション本体は要素型コンテキストでコンパイルする（else 本体は親コンテキスト） */
    ++nesting_depth_;
    ctx_stack_.push_back(ctx_stack_.back().section_child(key));
    section_keys_.emplace_back(key);
    bool reached_end = false;
    auto result = compile_body_impl(reached_end, key);
    section_keys_.pop_back();
    ctx_stack_.pop_back();
    --nesting_depth_;

    if (result == body_result::else_) {
      // section が {{else}} を持つ場合は else 本体の先を飛び越えるトランポリンジャンプを発行する
      auto jump_instr = static_cast<std::uint32_t>(bc_.current_offset());
      bc_.add_instruction(bc_opcode::emit_else, 0, 0);

      // operand3 を else 本体の先頭命令のアドレスにパッチする
      bc_.instructions[section_instr_idx].operand3 =
          static_cast<std::uint32_t>(bc_.current_offset());

      // else 本体（閉じタグまで）をコンパイルする
      bool else_reached_end = false;
      auto else_result = compile_body_impl(else_reached_end, key);
      if (else_result == body_result::eof) {
        // 内側で既にエラー（mismatched closing tag 等）が設定されている場合は最初のエラーを優先する
        if (bc_.error.ec == error_code::none) bc_.error = error_ctx{tag_start, error_code::unexpected_end, key};
        return;
      }

      bc_.add_instruction(bc_opcode::emit_end);
      auto body_end = static_cast<std::uint32_t>(bc_.current_offset());
      bc_.patch_jump(section_instr_idx, body_end);
      bc_.patch_jump(jump_instr, body_end);

    } else if (result == body_result::close) {
      // else なし — 既存のパス
      bc_.add_instruction(bc_opcode::emit_end);
      bc_.patch_jump(section_instr_idx, static_cast<std::uint32_t>(bc_.current_offset()));
    } else {
      // 内側で既にエラー（mismatched closing tag 等）が設定されている場合は最初のエラーを優先する
      if (bc_.error.ec == error_code::none) bc_.error = error_ctx{tag_start, error_code::unexpected_end, key};
      return;
    }

    if (trim_blocks_ && pos_ < tmpl_.size()) { if (tmpl_[pos_] == '\n') ++pos_; else if (tmpl_[pos_] == '\r') { if (pos_ + 1 < tmpl_.size() && tmpl_[pos_ + 1] == '\n') pos_ += 2; else ++pos_; } }
  }

  /**
   * @brief 反転セクション（^section）をコンパイルする
   * @param key セクション変数名
   * @details {{^section}}...{{/section}} は変数が偽/空の場合に本体が描画される。
   */
  void compile_inverted(std::string_view key, std::size_t tag_start) {
    if (nesting_depth_ >= max_nesting_depth) { bc_.error = error_ctx{pos_, error_code::syntax_error, "nesting too deep"}; return; }
    ++nesting_depth_;
    struct depth_guard2 { int* p; ~depth_guard2() { --*p; } } guard2{&nesting_depth_};
    auto idx = add_resolved_var_ref(key);
    bc_.add_instruction(bc_opcode::emit_inverted, 0, idx);

    auto section_instr_idx = bc_.current_offset() - 1;

    /** .size 逆セクション（{{^items.size}}）も要素コンテキストへ切り替えない */
    if (bc_.var_refs[idx].is_size_ref) {
      bool reached_end = false;
      auto result = compile_body_impl(reached_end, key);
      if (result == body_result::else_) {
        auto jump_instr = static_cast<std::uint32_t>(bc_.current_offset());
        bc_.add_instruction(bc_opcode::emit_else, 0, 0);
        bc_.instructions[section_instr_idx].operand3 = static_cast<std::uint32_t>(bc_.current_offset());
        bool else_reached_end = false;
        auto else_result = compile_body_impl(else_reached_end, key);
        if (else_result == body_result::eof) {
          if (bc_.error.ec == error_code::none) bc_.error = error_ctx{tag_start, error_code::unexpected_end, key};
          return;
        }
        bc_.add_instruction(bc_opcode::emit_end);
        auto body_end = static_cast<std::uint32_t>(bc_.current_offset());
        bc_.patch_jump(section_instr_idx, body_end);
        bc_.patch_jump(jump_instr, body_end);
      } else if (result == body_result::close) {
        bc_.add_instruction(bc_opcode::emit_end);
        bc_.patch_jump(section_instr_idx, static_cast<std::uint32_t>(bc_.current_offset()));
      } else {
        if (bc_.error.ec == error_code::none) bc_.error = error_ctx{tag_start, error_code::unexpected_end, key};
        return;
      }
      if (trim_blocks_ && pos_ < tmpl_.size()) { if (tmpl_[pos_] == '\n') ++pos_; else if (tmpl_[pos_] == '\r') { if (pos_ + 1 < tmpl_.size() && tmpl_[pos_ + 1] == '\n') pos_ += 2; else ++pos_; } }
      return;
    }

    bool reached_end = false;
    auto result = compile_body_impl(reached_end, key);

    if (result == body_result::else_) {
      // section が {{else}} を持つ場合は else 本体の先を飛び越えるトランポリンジャンプを発行する
      auto jump_instr = static_cast<std::uint32_t>(bc_.current_offset());
      bc_.add_instruction(bc_opcode::emit_else, 0, 0);

      // operand3 を else 本体の先頭命令のアドレスにパッチする
      bc_.instructions[section_instr_idx].operand3 =
          static_cast<std::uint32_t>(bc_.current_offset());

      // else 本体（閉じタグまで）をコンパイルする
      bool else_reached_end = false;
      auto else_result = compile_body_impl(else_reached_end, key);
      if (else_result == body_result::eof) {
        // 内側で既にエラー（mismatched closing tag 等）が設定されている場合は最初のエラーを優先する
        if (bc_.error.ec == error_code::none) bc_.error = error_ctx{tag_start, error_code::unexpected_end, key};
        return;
      }

      bc_.add_instruction(bc_opcode::emit_end);
      auto body_end = static_cast<std::uint32_t>(bc_.current_offset());
      bc_.patch_jump(section_instr_idx, body_end);
      bc_.patch_jump(jump_instr, body_end);

    } else if (result == body_result::close) {
      // else なし — 既存のパス
      bc_.add_instruction(bc_opcode::emit_end);
      bc_.patch_jump(section_instr_idx, static_cast<std::uint32_t>(bc_.current_offset()));
    } else {
      // 内側で既にエラー（mismatched closing tag 等）が設定されている場合は最初のエラーを優先する
      if (bc_.error.ec == error_code::none) bc_.error = error_ctx{tag_start, error_code::unexpected_end, key};
      return;
    }

    if (trim_blocks_ && pos_ < tmpl_.size()) { if (tmpl_[pos_] == '\n') ++pos_; else if (tmpl_[pos_] == '\r') { if (pos_ + 1 < tmpl_.size() && tmpl_[pos_ + 1] == '\n') pos_ += 2; else ++pos_; } }
  }

  enum class skip_result { end, else_, eof };

  /**
   * @brief ブロックタグ本文をバイトコード生成なしでスキップする
   * @details depth 0 で {{else}} または閉じタグ {{/...}} に達するまで pos_ を進める。
   *          ネストしたブロックタグ {{#...}} / {{^...}} は対応する閉じタグを検証する。
   */
  skip_result skip_to_else_or_end(std::string_view expected_close, std::size_t open_tag_start) {
    std::vector<std::pair<std::string_view, std::size_t>> stack;
    stack.emplace_back(expected_close, open_tag_start);
    while (pos_ < tmpl_.size()) {
      auto tag_start = tmpl_.find("{{", pos_);
      if (tag_start == std::string_view::npos) {
        pos_ = tmpl_.size();
        break;
      }
      pos_ = tag_start;
      if (tag_start + 2 < tmpl_.size() && tmpl_[tag_start + 2] == '{') {
        auto end = tmpl_.find("}}}", tag_start + 3);
        if (end == std::string_view::npos) {
          pos_ = tag_start + 1;
          continue;
        }
        pos_ = end + 3;
        if (trim_blocks_ && pos_ < tmpl_.size()) { if (tmpl_[pos_] == '\n') ++pos_; else if (tmpl_[pos_] == '\r') { if (pos_ + 1 < tmpl_.size() && tmpl_[pos_ + 1] == '\n') pos_ += 2; else ++pos_; } }
        continue;
      }
      /** {{! ... }} / {{~! ... ~}} コメント: CT パーサと同じ 1 パス処理（lstrip_blocks の
       *  前後関係と未閉鎖コメントの扱いを一致させる）。 */
      if (auto bang = find_comment_bang(tmpl_, tag_start); bang != std::string_view::npos) {
        auto comment_end = find_bang_comment_end(tmpl_, bang);
        if (comment_end == std::string_view::npos) {
          pos_ = tag_start + 1;
          continue;
        }
        pos_ = comment_end;
        if (trim_blocks_ && pos_ < tmpl_.size()) { if (tmpl_[pos_] == '\n') ++pos_; else if (tmpl_[pos_] == '\r') { if (pos_ + 1 < tmpl_.size() && tmpl_[pos_ + 1] == '\n') pos_ += 2; else ++pos_; } }
        continue;
      }
      auto tag_end = tmpl_.find("}}", tag_start + 2);
      if (tag_end == std::string_view::npos) {
        pos_ = tag_start + 1;
        continue;
      }
      auto inner = trim_sv(tmpl_.substr(tag_start + 2, tag_end - tag_start - 2));
      pos_ = tag_end + 2;
      if (trim_blocks_ && pos_ < tmpl_.size()) { if (tmpl_[pos_] == '\n') ++pos_; else if (tmpl_[pos_] == '\r') { if (pos_ + 1 < tmpl_.size() && tmpl_[pos_ + 1] == '\n') pos_ += 2; else ++pos_; } }
      if (inner.empty()) continue;
      if (inner == "else") {
        if (stack.size() == 1) return skip_result::else_;
        continue;
      }
      if (inner.starts_with("/")) {
        auto close_name = trim_sv(inner.substr(1));
        auto const& expected = stack.back().first;
        if (!expected.empty() && close_name != expected) {
          if (bc_.error.ec == error_code::none)
            bc_.error = error_ctx{tag_start, error_code::syntax_error, "mismatched closing tag"};
          return skip_result::eof;
        }
        stack.pop_back();
        if (stack.empty()) return skip_result::end;
        continue;
      }
      if (inner.starts_with("#")) {
        auto key = trim_sv(inner.substr(1));
        if (key == "break" || key == "continue") continue;
        if (key.starts_with("partialdef ")) {
          auto close_tag = constexpr_find_close_partialdef(tmpl_, pos_);
          if (close_tag == std::string_view::npos) {
            if (bc_.error.ec == error_code::none)
              bc_.error = error_ctx{tag_start, error_code::unexpected_end, "partialdef"};
            return skip_result::eof;
          }
          pos_ = close_tag + 15;
          continue;
        }
        if (key.starts_with("partial ") || key.starts_with("partiallocal ")) continue;
        std::string_view block_key;
        if (key == "if" || (key.size() > 2 && key[2] == ' ' && key.starts_with("if"))) {
          block_key = "if";
        } else if (parse_loop_kind(key)) {
          block_key = key;
        } else {
          auto parts = split_by_pipe(key);
          block_key = parts.empty() ? key : parts[0];
        }
        stack.emplace_back(block_key, tag_start);
        continue;
      }
      if (inner.starts_with("^")) {
        stack.emplace_back(trim_sv(inner.substr(1)), tag_start);
        continue;
      }
    }
    if (bc_.error.ec == error_code::none && !stack.empty()) {
      auto const& top = stack.back();
      bc_.error = error_ctx{top.second, error_code::unexpected_end, top.first};
    }
    return skip_result::eof;
  }

  /**
   * @brief if 条件分岐をコンパイルする
   * @param expr 条件式の変数名
   * @details {{#if expr}}...{{else}}...{{/if}} の構文を emit_if / emit_else / emit_endif 命令に変換する。
   *          else がある場合とない場合の両方を処理する。
   *          定数条件（if 0 / if 1）はコンパイル時に解決し、到達不可能な分岐のバイトコード生成を省略する。
   */
  void compile_if(std::string_view expr_full, std::size_t tag_start, std::string_view close_key = "if") {
    if (nesting_depth_ >= max_nesting_depth) { bc_.error = error_ctx{pos_, error_code::syntax_error, "nesting too deep"}; return; }
    ++nesting_depth_;
    struct depth_guard { int* p; ~depth_guard() { --*p; } } guard{&nesting_depth_};
    /** 定数条件の最適化: リテラル整数はコンパイル時に真偽判定し、到達不可能な分岐をスキップ */
    if (expr_full.find('|') == std::string_view::npos &&
        find_unquoted(expr_full, "||") == std::string_view::npos &&
        find_unquoted(expr_full, "&&") == std::string_view::npos) {
      auto check_expr = trim_sv(expr_full);
      bool negate = false;
      if (check_expr.starts_with("!")) {
        negate = true;
        check_expr = trim_sv(check_expr.substr(1));
      }
      if (auto int_val = parse_int_literal(check_expr)) {
        bool cond = negate ? (*int_val == 0) : (*int_val != 0);
        if (!cond) {
          auto result = skip_to_else_or_end(close_key, tag_start);
          if (result == skip_result::eof) {
            if (bc_.error.ec == error_code::none) bc_.error = error_ctx{tag_start, error_code::unexpected_end, "if"};
            return;
          }
          if (result == skip_result::else_) {
            bool else_reached_end = false;
            auto else_result = compile_body_impl(else_reached_end, close_key);
            if (bc_.error.ec == error_code::none && else_result == body_result::eof) {
              bc_.error = error_ctx{tag_start, error_code::unexpected_end, "if"};
            }
          }
        } else {
          bool reached_end = false;
          auto result = compile_body_impl(reached_end, close_key);
          if (bc_.error.ec == error_code::none && reached_end) {
            bc_.error = error_ctx{tag_start, error_code::unexpected_end, "if"};
            return;
          }
          if (result == body_result::else_) {
            skip_to_else_or_end(close_key, tag_start);
          }
        }
        if (trim_blocks_ && pos_ < tmpl_.size()) { if (tmpl_[pos_] == '\n') ++pos_; else if (tmpl_[pos_] == '\r') { if (pos_ + 1 < tmpl_.size() && tmpl_[pos_ + 1] == '\n') pos_ += 2; else ++pos_; } }
        return;
      }
    }

    auto finish_if = [this, close_key, tag_start](std::size_t if_instr_idx) {
      bool reached_end = false;
      auto result = compile_body_impl(reached_end, close_key);

      if (result == body_result::else_) {
        auto else_jump_idx = static_cast<std::uint32_t>(bc_.current_offset());
        bc_.add_instruction(bc_opcode::emit_else, 0, 0);

        bool else_reached_end = false;
        auto else_result = compile_body_impl(else_reached_end, close_key);
        if (else_result == body_result::eof) reached_end = true;

        auto endif_addr = static_cast<std::uint32_t>(bc_.current_offset());
        bc_.add_instruction(bc_opcode::emit_endif);

        bc_.patch_jump(if_instr_idx, else_jump_idx + 1);
        bc_.patch_jump(else_jump_idx, endif_addr + 1);
      } else {
        auto endif_addr = static_cast<std::uint32_t>(bc_.current_offset());
        bc_.add_instruction(bc_opcode::emit_endif);
        bc_.patch_jump(if_instr_idx, endif_addr + 1);
      }

      if (bc_.error.ec == error_code::none && reached_end) {
        bc_.error = error_ctx{tag_start, error_code::unexpected_end, "if"};
      }
    };

    /** 論理 if のオペランドも通常参照と同じ解決規則（root. / .size / 束縛）を通す */
    auto add_if_var_ref = [this](std::string_view key) {
      return add_resolved_var_ref(key);
    };

    auto expr_trimmed = trim_sv(expr_full);
    auto parts        = split_by_pipe(expr_trimmed, /*allow_logical_or=*/true);
    if (parts.overflow) {
      bc_.error = error_ctx{tag_start, error_code::syntax_error, "too many filters"};
      return;
    }

    /** フィルタチェーンの解析（parts は上で分割済み） */
    auto expr = parts.empty() ? std::string_view{} : parts[0];
    std::vector<string_filter_entry> filters;
    std::vector<int_filter_entry> int_filters;
    std::vector<float_filter_entry> float_filters;
    std::vector<std::uint8_t> filter_order;
    for (std::size_t fi = 1; fi < parts.size(); ++fi) {
      auto sf = parse_string_filter(parts[fi]);
      if (sf) { filters.push_back(*sf); filter_order.push_back(0); continue; }
      auto ifl = parse_int_filter(parts[fi]);
      if (ifl) { int_filters.push_back(*ifl); filter_order.push_back(1); continue; }
      auto ffl = parse_float_filter(parts[fi]);
      if (ffl) { float_filters.push_back(*ffl); filter_order.push_back(2); continue; }
      bc_.error = error_ctx{pos_, error_code::unknown_filter, parts[fi]};
      return;
    }
    optimize_filter_chain(filters, int_filters, float_filters, filter_order);
    bool const has_filters_local = !filters.empty() || !int_filters.empty() || !float_filters.empty();

    auto emit_simple_logic = [&](bc_opcode op, std::string_view lhs, std::string_view rhs = {}) -> bool {
      lhs = trim_sv(lhs);
      rhs = trim_sv(rhs);
      if (lhs.empty()) {
        return false;
      }
      auto lhs_idx = add_if_var_ref(lhs);
      auto rhs_idx = std::uint32_t{0};
      if (op != bc_opcode::emit_if_not) {
        if (rhs.empty()) {
          return false;
        }
        rhs_idx = add_if_var_ref(rhs);
      }
      bc_.add_instruction(op, 0, lhs_idx, rhs_idx);
      finish_if(bc_.current_offset() - 1);
      return true;
    };

    /** 論理式はフィルタ区切りを除いた条件式部分で判定する（RHS にフィルタ部を混入させない。
     *  論理式のフィルタは構文検証のみ行い、評価時は適用しない） */
    if (auto or_pos = find_unquoted(expr, "||"); or_pos != std::string_view::npos) {
      if (emit_simple_logic(bc_opcode::emit_if_or, expr.substr(0, or_pos), expr.substr(or_pos + 2))) {
        return;
      }
    }
    if (auto and_pos = find_unquoted(expr, "&&"); and_pos != std::string_view::npos) {
      if (emit_simple_logic(bc_opcode::emit_if_and, expr.substr(0, and_pos), expr.substr(and_pos + 2))) {
        return;
      }
    }
    if (expr_trimmed.starts_with("!") && !has_filters_local) {
      if (emit_simple_logic(bc_opcode::emit_if_not, expr_trimmed.substr(1))) {
        return;
      }
    }
    /** フィルタ付き否定 (!x | filter) は NTTP と同じくフィルタ適用結果を否定する */
    bool const negate_filtered = has_filters_local && expr.starts_with("!");
    if (negate_filtered) expr = trim_sv(expr.substr(1));

    /** {{#if x == N}} / {{#if x != N}} の比較演算子検出 */
    bc_opcode compare_op = bc_opcode::emit_if;
    if (has_filters_local) {
      /* フィルタがある場合は比較演算子は使えない */
    } else {
      auto const cmp = find_compare_operator(expr);
      if (cmp.pos != std::string_view::npos) {
        auto lhs = trim_sv(expr.substr(0, cmp.pos));
        auto rhs = trim_sv(expr.substr(cmp.pos + cmp.token.size()));
        /** 右辺を整数リテラルとして解釈 */
        auto lit_val = parse_int_literal(rhs);
        if (!lhs.empty() && !rhs.empty()) {
          /** 左辺の変数参照を作り直す（.size 正規化・束縛判定込み） */
          auto cmp_idx = add_resolved_var_ref(lhs);
          auto cmp_field_idx = bc_.var_refs[cmp_idx].field_index;
          /** rhs は var_ref に保持する */
          auto& cmp_ref = bc_.var_refs[cmp_idx];
          if (lit_val) {
            cmp_ref.compare_rhs_kind = compare_operand_kind::int_literal;
            cmp_ref.int_filters.push_back({int_filter::eq, *lit_val});
          } else if (long long i64 = 0; parse_int_strict(rhs, i64)) {
            /** int 範囲外の符号付き整数リテラルは double へ丸めず 64bit のまま保持 */
            cmp_ref.compare_rhs_kind = compare_operand_kind::int64_literal;
            cmp_ref.compare_rhs_text.assign(rhs.data(), rhs.size());
            cmp_ref.compare_rhs_int64 = i64;
          } else if (unsigned long long u64 = 0; parse_u64_strict(rhs, u64)) {
            /** LLONG_MAX 超の正値は unsigned 64bit のまま保持（UINT64_MAX 近傍の比較） */
            cmp_ref.compare_rhs_kind = compare_operand_kind::uint64_literal;
            cmp_ref.compare_rhs_text.assign(rhs.data(), rhs.size());
            cmp_ref.compare_rhs_uint64 = u64;
          } else if (double flt_val = 0.0; parse_float_strict(rhs, flt_val)) {
            /** 浮動小数リテラル（{{#if price == 19.99}}） */
            cmp_ref.compare_rhs_kind = compare_operand_kind::float_literal;
            cmp_ref.compare_rhs_float = flt_val;
          } else if (auto str_lit = parse_string_literal(rhs)) {
            /** 文字列リテラルの場合: LHS フィールド型が enum なら列挙子名→整数に変換 */
            bool resolved_as_enum = false;
            if (cmp_field_idx != UINT32_MAX) {
              /** 現在のコンテキスト型で enum 解決を試み、失敗時はルート型でも試す */
              auto ev = ctx_stack_.back().enum_lookup(cmp_field_idx, *str_lit);
              if (!ev) {
                ev = compile_ctx_enum_lookup<T>(cmp_field_idx, *str_lit);
              }
              if (ev) {
                cmp_ref.compare_rhs_kind = compare_operand_kind::int_literal;
                cmp_ref.int_filters.push_back({int_filter::eq, static_cast<int>(*ev)});
                resolved_as_enum = true;
              }
            }
            if (!resolved_as_enum) {
              /** 通常の文字列リテラル比較として保持（空文字リテラルも string_literal） */
              cmp_ref.compare_rhs_kind = compare_operand_kind::string_literal;
              cmp_ref.compare_rhs_text.assign(str_lit->data(), str_lit->size());
            }
          } else {
            /** 変数 RHS を型付き種別へ分類（実行時の active state 判定に使用）:
             *  this / loop.* 既知メタ / loop.parent.* 既知メタ はループ状態から解決し、
             *  現在値へ解決できるキーは field、それ以外は variable（値 → root → 束縛）。 */
            /** root.X はルート値の X を意味する（RHS も全経路で正規化） */
            std::string_view rhs_eff = rhs;
            if (rhs_eff.starts_with("root.") && rhs_eff.size() > 5) {
              rhs_eff = rhs_eff.substr(5);
              cmp_ref.compare_rhs_root = true;
            }
            cmp_ref.compare_rhs_text.assign(rhs_eff.data(), rhs_eff.size());
            cmp_ref.compare_rhs_has_dot = (rhs_eff.find('.') != std::string_view::npos);
            auto const rhs_special = classify_special_var(rhs_eff);
            bool const rhs_meta_known = (rhs_special != special_var_kind::none &&
                                         rhs_special != special_var_kind::loop_unknown &&
                                         rhs_special != special_var_kind::lp_unknown);
            if (!cmp_ref.compare_rhs_root && rhs_special == special_var_kind::this_) {
              cmp_ref.compare_rhs_kind = compare_operand_kind::this_;
            } else if (!cmp_ref.compare_rhs_root && rhs_meta_known && rhs_special != special_var_kind::lp_key &&
                       rhs_special != special_var_kind::loop_key) {
              cmp_ref.compare_rhs_kind = rhs_eff.starts_with("loop.parent.")
                                             ? compare_operand_kind::parent_loop_special
                                             : compare_operand_kind::loop_special;
              cmp_ref.compare_rhs_special = rhs_special;
            } else {
              cmp_ref.compare_rhs_kind = compare_operand_kind::variable;
              if (rhs_special == special_var_kind::none && rhs_eff.size() > 5 && rhs_eff.ends_with(".size")) {
                cmp_ref.compare_rhs_is_size = true;
              }
              if (cmp_ref.compare_rhs_has_dot) {
                std::array<std::uint32_t, 4> out{};
                std::size_t                  out_count = 0;
                if (!cmp_ref.compare_rhs_root) {
                  out_count = ctx_stack_.back().resolve_path(rhs_eff, out.data(), out.size(), 0);
                  if (out_count == 0 || out[0] == UINT32_MAX) out_count = 0;
                }
                if (out_count == 0) {
                  out_count = compile_ctx_resolve_path_fixed<T>(rhs_eff, out.data(), out.size(), 0);
                  if (out_count == 0 || out[0] == UINT32_MAX) out_count = 0;
                }
                if (out_count != 0) {
                  cmp_ref.compare_rhs_field_index = out[0];
                  auto n = std::min<std::size_t>(out_count, cmp_ref.compare_rhs_path_indices.size());
                  for (std::size_t i = 0; i < n; ++i) cmp_ref.compare_rhs_path_indices[i] = out[i];
                  cmp_ref.compare_rhs_path_hint_len = static_cast<std::uint8_t>(n);
                }
              } else {
                cmp_ref.compare_rhs_field_index = cmp_ref.compare_rhs_root ? resolve_field_index<T>(rhs_eff) : ctx_resolve(rhs_eff);
              }
            }
          }

          if (cmp_ref.compare_rhs_kind != compare_operand_kind::none) {
            bc_.add_instruction(cmp.op, 0, cmp_idx);
            compare_op = bc_opcode::halt; /* dummy: 後続の emit_if 発行を抑止する */
          }
        }
      }
    }

    /** フィルタがある場合は resolve_filtered → filter_* 命令列を発行し、emit_if_filtered を使う */
    bool has_filters_actual = !filters.empty() || !int_filters.empty() || !float_filters.empty();
    if (compare_op == bc_opcode::emit_if) {
      auto idx = add_resolved_var_ref(expr);
      if (has_filters_actual) {
        std::uint8_t flags = 0;
        for (auto const& f : filters) {
          if (f.filter == string_filter::to_json) flags |= 1;
          else if (f.filter == string_filter::format) flags |= 2;
        }
        bc_.var_refs[idx].filter_flags = flags;
        auto filter_count = static_cast<std::uint32_t>(filters.size() + int_filters.size() + float_filters.size());
        bc_.add_instruction(bc_opcode::resolve_filtered, filter_count, idx);
        emit_filter_chain([this](bc_opcode op, std::uint32_t a = 0, std::uint32_t a2 = 0, std::uint32_t a3 = 0) {
          bc_.add_instruction(op, a, a2, a3);
        }, filters, int_filters, float_filters, filter_order);
        bc_.add_instruction(bc_opcode::emit_if_filtered, 0, idx, negate_filtered ? 1u : 0u);
      } else {
        bc_.add_instruction(bc_opcode::emit_if, 0, idx);
      }
      auto& ref = bc_.var_refs[idx];
      ref.filters = std::move(filters);
      ref.int_filters = std::move(int_filters);
      ref.float_filters = std::move(float_filters);
      ref.filter_order = std::move(filter_order);
    }

    auto if_instr_idx = bc_.current_offset() - 1;
    finish_if(if_instr_idx);
    if (trim_blocks_ && pos_ < tmpl_.size()) { if (tmpl_[pos_] == '\n') ++pos_; else if (tmpl_[pos_] == '\r') { if (pos_ + 1 < tmpl_.size() && tmpl_[pos_ + 1] == '\n') pos_ += 2; else ++pos_; } }
  }

  /**
   * @brief ループ状態を用いた反転セクション（{{^loop.is_first}}）をコンパイルする
   * @param key loop.index / loop.is_first / loop.is_last のいずれか
   * @details ループ状態の真偽で本体を条件描画する反転セクションをコンパイルする。
   *          全種別を {{#if !loop.X}} と同一の emit_if_not 命令列へ脱糖する
   *          （eval_var_truthy が special キーを解決するため {{else}} も既存 if 機構で扱える）。
   */
  void compile_at_inverted(std::string_view key, std::size_t tag_start) {
    if (!parse_loop_kind(key)) return;
    std::string negated;
    negated.reserve(key.size() + 1);
    negated.push_back('!');
    negated.append(key);
    /** compile_if 内でネスト深度を管理する（二重カウントを避けるためここでは加算しない） */
    compile_if(negated, tag_start, key);
  }

  /**
   * @brief ループ状態を用いたloopセクション（{{#loop.is_first}} 等）をコンパイルする
   * @param key loop.index / loop.is_first / loop.is_last のいずれか
   * @details ループ状態の値に応じて本体を条件描画するセクションをコンパイルする。
   *          全種別（loop.key を含む）を {{#if loop.X}} と同一の emit_if 命令列へ脱糖する
   *          （eval_var_truthy が special キーを解決するため {{else}} も既存 if 機構で扱える）。
   */
  void compile_at_section(std::string_view key, std::size_t tag_start) {
    if (!parse_loop_kind(key)) return;
    /** compile_if 内でネスト深度を管理する（二重カウントを避けるためここでは加算しない） */
    compile_if(key, tag_start, key);
  }

  /**
   * @brief テンプレート本体をコンパイルする
   * @param[out] reached_end テンプレート終端に到達した場合に true を設定
   * @return close: {{/xxx}} 検出、else_: {{else}} 検出、eof: 終端に到達
   * @details {{{var}}} の raw プレースホルダ、セクション、if、@変数、フィルタに対応。
   *          呼び出し元は {{else}} を適切に処理する責任を持つ。
   * @param expected_close 期待する閉じタグ名（空なら名前検証をスキップ）。不一致は
   *        syntax_error とし、{{#a}}...{{/b}} のような取り違えを検出する。
   */
  body_result compile_body_impl(bool& reached_end, std::string_view expected_close = {}) {
    reached_end = false;
    while (pos_ < tmpl_.size()) {
      auto tag_start = tmpl_.find("{{", pos_);
      if (tag_start == std::string_view::npos) {
        emit_literal(tmpl_.substr(pos_));
        reached_end = true;
        return body_result::eof;
      }

      if (tag_start > pos_) {
        auto literal = tmpl_.substr(pos_, tag_start - pos_);
        if (lstrip_blocks_ && is_block_tag_start(tmpl_, tag_start)) {
          literal = trim_tail_whitespace_for_lstrip(literal);
        }
        if (!literal.empty()) {
          emit_literal(literal);
        }
      }

      if (tag_start + 2 < tmpl_.size() && tmpl_[tag_start + 2] == '{') {
        auto end = tmpl_.find("}}}", tag_start + 3);
        if (end == std::string_view::npos) {
          emit_literal(tmpl_.substr(tag_start, 1));
          pos_ = tag_start + 1;
          continue;
        }
        auto key = trim_sv(tmpl_.substr(tag_start + 3, end - tag_start - 3));
        auto parts = split_by_pipe(key);
        if (parts.overflow) {
          bc_.error = error_ctx{tag_start, error_code::syntax_error, "too many filters"};
          return body_result::eof;
        }
        auto actual_key = parts[0];
        std::vector<string_filter_entry> filters;
        std::vector<int_filter_entry> int_filters;
        std::vector<float_filter_entry> float_filters;
        std::vector<std::uint8_t> filter_order;
        for (std::size_t fi = 1; fi < parts.size(); ++fi) {
          auto sf = parse_string_filter(parts[fi]);
          if (sf) { filters.push_back(*sf); filter_order.push_back(0); continue; }
          auto ifl = parse_int_filter(parts[fi]);
          if (ifl) { int_filters.push_back(*ifl); filter_order.push_back(1); continue; }
          auto ffl = parse_float_filter(parts[fi]);
          if (ffl) { float_filters.push_back(*ffl); filter_order.push_back(2); continue; }
          bc_.error = error_ctx{tag_start, error_code::unknown_filter, parts[fi]};
          return body_result::eof;
        }
        optimize_filter_chain(filters, int_filters, float_filters, filter_order);
        // {{{this}}} / {{{.}}} → emit_this(operand=1: 生出力)
        if ((actual_key == "this" || actual_key == ".") && filters.empty() && int_filters.empty() && float_filters.empty()) {
          bc_.add_instruction(bc_opcode::emit_this, 1);
        } else if (actual_key.ends_with(".size") && actual_key != "loop.size" && actual_key != "loop.parent.size" && filters.empty() && int_filters.empty() && float_filters.empty()) {
          // {{{field.size}}} → emit_var_size（raw。loop.size / loop.parent.size はメタデータとして分類）
          emit_var_size(actual_key, true);
        } else if (auto folded = try_fold_string_constant(actual_key, true, filters, int_filters, float_filters, filter_order)) {
          emit_literal(*folded);
        } else {
          emit_var(actual_key, true, std::move(filters), std::move(int_filters), std::move(float_filters), std::move(filter_order));
        }
        pos_ = end + 3;
        if (trim_blocks_ && pos_ < tmpl_.size()) { if (tmpl_[pos_] == '\n') ++pos_; else if (tmpl_[pos_] == '\r') { if (pos_ + 1 < tmpl_.size() && tmpl_[pos_ + 1] == '\n') pos_ += 2; else ++pos_; } }
        continue;
      }

      /** {{! ... }} / {{~! ... ~}} コメント: CT パーサと同じ 1 パス処理
       *  （lstrip_blocks はコメント直前のリテラルを対象にせず、未閉鎖は 1 文字ずつ進める）。 */
      if (auto bang = find_comment_bang(tmpl_, tag_start); bang != std::string_view::npos) {
        auto comment_end = find_bang_comment_end(tmpl_, bang);
        if (comment_end == std::string_view::npos) {
          emit_literal(tmpl_.substr(tag_start, 1));
          pos_ = tag_start + 1;
          continue;
        }
        pos_ = comment_end;
        if (trim_blocks_ && pos_ < tmpl_.size()) { if (tmpl_[pos_] == '\n') ++pos_; else if (tmpl_[pos_] == '\r') { if (pos_ + 1 < tmpl_.size() && tmpl_[pos_ + 1] == '\n') pos_ += 2; else ++pos_; } }
        continue;
      }

      auto tag_end = tmpl_.find("}}", tag_start + 2);
      if (tag_end == std::string_view::npos) {
        emit_literal(tmpl_.substr(tag_start, 1));
        pos_ = tag_start + 1;
        continue;
      }

      auto inner = trim_sv(tmpl_.substr(tag_start + 2, tag_end - tag_start - 2));
      pos_ = tag_end + 2;
      if (trim_blocks_ && pos_ < tmpl_.size()) { if (tmpl_[pos_] == '\n') ++pos_; else if (tmpl_[pos_] == '\r') { if (pos_ + 1 < tmpl_.size() && tmpl_[pos_ + 1] == '\n') pos_ += 2; else ++pos_; } }

      if (inner.empty()) continue;

      if (inner == "/partialdef") {
        continue;
      }
      if (inner.starts_with("/")) {
        if (!expected_close.empty() && trim_sv(inner.substr(1)) != expected_close) {
          // 最初のエラーを優先する（外側の unexpected_end で上書きしない）
          if (bc_.error.ec == error_code::none) bc_.error = error_ctx{tag_start, error_code::syntax_error, "mismatched closing tag"};
          return body_result::close;
        }
        return body_result::close;
      }

      if (inner == "else") {
        return body_result::else_;
      }

      if (inner.starts_with("#")) {
        auto key = trim_sv(inner.substr(1));
        if (key == "break") {
          bc_.add_instruction(bc_opcode::emit_break);
          continue;
        }
        if (key == "continue") {
          bc_.add_instruction(bc_opcode::emit_continue);
          continue;
        }
        if (key.starts_with("partialdef ")) {
          /** 本体はコンパイルしない。{{#partialdef name now}} / local は定義位置で即時展開する。 */
          for (auto const& site : partial_def_sites_) {
            if (site.tag_start != tag_start) continue;
            if (site.immediate)
              bc_.add_instruction(bc_opcode::call_partial, static_cast<std::uint32_t>(site.entry_index));
            break;
          }
          auto close_tag = constexpr_find_close_partialdef(tmpl_, pos_);
          if (close_tag == std::string_view::npos) {
            bc_.error = error_ctx{tag_start, error_code::unexpected_end, "partialdef"};
            return body_result::eof;
          }
          pos_ = close_tag + 15;
          continue;
        }
        if (key.starts_with("partiallocal ")) {
          // 内部タグ: local partial の即時呼び出し。local エントリのみ解決する。
          auto partial_name = trim_sv(key.substr(13));
          auto it = std::find_if(bc_.partial_entries.begin(), bc_.partial_entries.end(),
                                  [&](auto const& e) { return e.local && e.name == partial_name; });
          if (it == bc_.partial_entries.end()) {
            bc_.error = error_ctx{tag_start, error_code::unknown_key, partial_name};
            return body_result::eof;
          }
          bc_.add_instruction(bc_opcode::call_partial,
                              static_cast<std::uint32_t>(std::distance(bc_.partial_entries.begin(), it)));
          continue;
        }
        if (key.starts_with("partial ")) {
          auto partial_name = trim_sv(key.substr(8));
          // local partial は名前検索では参照不可
          auto it = std::find_if(bc_.partial_entries.begin(), bc_.partial_entries.end(),
                                  [&](auto const& e) { return !e.local && e.name == partial_name; });
          if (it == bc_.partial_entries.end()) {
            bc_.error = error_ctx{tag_start, error_code::unknown_key, partial_name};
            return body_result::eof;
          }
          bc_.add_instruction(bc_opcode::call_partial,
                              static_cast<std::uint32_t>(std::distance(bc_.partial_entries.begin(), it)));
          continue;
        }
        if (key.starts_with("if") && (key.size() == 2 || key[2] == ' ')) {
          auto expr = key.size() > 2 ? trim_sv(key.substr(3)) : std::string_view{};
          compile_if(expr, tag_start);
          if (bc_.error.ec != error_code::none) return body_result::eof;
          continue;
        }
        if (parse_loop_kind(key)) {
          compile_at_section(key, tag_start);
          if (bc_.error.ec != error_code::none) return body_result::eof;
          continue;
        }
        compile_section(key, tag_start);
        if (bc_.error.ec != error_code::none) return body_result::eof;
        continue;
      }

      if (inner.starts_with(">")) {
        auto partial_name = trim_sv(inner.substr(1));
        auto it = std::find_if(bc_.partial_entries.begin(), bc_.partial_entries.end(),
                                [&](auto const& e) { return !e.local && e.name == partial_name; });
        if (it == bc_.partial_entries.end()) {
          bc_.error = error_ctx{tag_start, error_code::unknown_key, partial_name};
          return body_result::eof;
        }
        bc_.add_instruction(bc_opcode::call_partial,
                             static_cast<std::uint32_t>(std::distance(bc_.partial_entries.begin(), it)));
        continue;
      }

      if (inner.starts_with("^")) {
        auto key = trim_sv(inner.substr(1));
        if (parse_loop_kind(key)) {
          compile_at_inverted(key, tag_start);
        } else {
          compile_inverted(key, tag_start);
        }
        if (bc_.error.ec != error_code::none) return body_result::eof;
        continue;
      }

      if (inner.starts_with("root.")) {
        /** root.X.size は .size 専用オペランド（root 強制）へ正規化する。
         *  非 .size の root.X（フィルタ含む）は後段の共通変数参照経路で処理する。 */
        auto const rk = trim_sv(inner.substr(5));
        if (rk.size() > 5 && rk.ends_with(".size") &&
            classify_special_var(rk) == special_var_kind::none) {
          emit_var_size(inner, false);
          continue;
        }
      }

      if (inner == "this" || inner == ".") {
        bc_.add_instruction(bc_opcode::emit_this);
        continue;
      }

      if (inner == "root") {
        bc_.add_instruction(bc_opcode::emit_at_root);
        continue;
      }

      if (parse_loop_kind(inner)) {
        emit_at_var(inner);
        continue;
      }

      {
        // {{&var}} → 生出力（{{{var}}} と同じ、HTML エスケープなし）
        bool raw_via_ampersand = false;
        auto effective_inner = inner;
        if (!effective_inner.empty() && effective_inner[0] == '&') {
          raw_via_ampersand = true;
          effective_inner = trim_sv(effective_inner.substr(1));
          if (effective_inner.empty()) {
            bc_.error = error_ctx{pos_, error_code::syntax_error, "& の後に変数がありません"};
            return body_result::eof;
          }
        }
        auto parts = split_by_pipe(effective_inner);
        if (parts.overflow) {
          bc_.error = error_ctx{tag_start, error_code::syntax_error, "too many filters"};
          return body_result::eof;
        }
        auto key = parts[0];
        std::vector<string_filter_entry> filters;
        std::vector<int_filter_entry> int_filters;
        std::vector<float_filter_entry> float_filters;
        std::vector<std::uint8_t> filter_order;
        for (std::size_t fi = 1; fi < parts.size(); ++fi) {
          auto sf = parse_string_filter(parts[fi]);
          if (sf) { filters.push_back(*sf); filter_order.push_back(0); continue; }
          auto ifl = parse_int_filter(parts[fi]);
          if (ifl) { int_filters.push_back(*ifl); filter_order.push_back(1); continue; }
          auto ffl = parse_float_filter(parts[fi]);
          if (ffl) { float_filters.push_back(*ffl); filter_order.push_back(2); continue; }
          bc_.error = error_ctx{pos_, error_code::unknown_filter, parts[fi]};
          return body_result::eof;
        }
        optimize_filter_chain(filters, int_filters, float_filters, filter_order);
        // {{&this}} / {{&.}} → emit_this(operand=1: 生出力)
        if ((key == "this" || key == ".") && filters.empty() && int_filters.empty() && float_filters.empty()) {
          bc_.add_instruction(bc_opcode::emit_this, raw_via_ampersand ? 1u : 0u);
        } else if (key.ends_with(".size") && key != "loop.size" && key != "loop.parent.size" && filters.empty() && int_filters.empty() && float_filters.empty()) {
          // {{field.size}} → emit_var_size（loop.size / loop.parent.size はメタデータとして分類）
          emit_var_size(key, raw_via_ampersand);
        } else if (auto folded = try_fold_string_constant(key, raw_via_ampersand, filters, int_filters, float_filters, filter_order)) {
          emit_literal(*folded);
        } else {
          emit_var(key, raw_via_ampersand, std::move(filters), std::move(int_filters), std::move(float_filters), std::move(filter_order));
        }
      }
    }
    reached_end = true;
    return body_result::eof;
  }

  /**
   * @brief テンプレートから {{#partialdef name}}...{{/partialdef}} を抽出し、
   *        各ボディを個別にバイトコードコンパイルして partial_entries に格納する。
   * @param tmpl_str クリーニング済みテンプレート文字列
   * @details テンプレート文字列自体は置換しない。定義位置は partial_def_sites_ に
   *   記録し、compile_body が本体を読み飛ばす（エラー位置を元テンプレートに保つ）。
   *   内部の vector/string 確保失敗（OOM）は bc_.error に out_of_memory を設定する。
   *   noexcept 保証のため実体は extract_partials_impl に分離した。
   */
  void extract_partials(std::string const& tmpl_str) noexcept {
#if INJAMM_HAS_EXCEPTIONS
    try {
      extract_partials_impl(tmpl_str);
    } catch (...) {
      bc_.error = error_ctx{0, error_code::out_of_memory, "Out of memory"};
    }
#else
    extract_partials_impl(tmpl_str);
#endif
  }

  void extract_partials_impl(std::string const& tmpl_str) {
    std::string_view tmpl = tmpl_str;
    /** set_partial_entries で注入済みのエントリ数を加味した登録インデックスの基点 */
    std::size_t const entry_base = bc_.partial_entries.size();

    struct pending_partial {
      std::string name;
      std::string body;
      bool immediate = false;
      bool local = false;
      std::size_t body_start = 0;
    };
    std::vector<pending_partial> pending;

    std::size_t pos = 0;
    while (pos < tmpl.size()) {
      auto pdef_start = tmpl.find("{{#partialdef", pos);
      if (pdef_start == std::string_view::npos) break;

      auto tag_end = tmpl.find("}}", pdef_start);
      if (tag_end == std::string_view::npos) break;

      auto inner = trim_sv(tmpl.substr(pdef_start + 2, tag_end - pdef_start - 2));
      if (!inner.starts_with("#partialdef ")) {
        pos = tag_end + 2;
        continue;
      }
      auto name = trim_sv(inner.substr(12));

      // {{#partialdef name [now] [local]}} の修飾子を検出（順不同、併用可）
      //   now   : 定義と同時に即時展開し、後で {{#partial name}} で再利用可能
      //   local : 即時展開のみ。名前検索では参照不可（外部から使えない）
      bool immediate = false;
      bool local = false;
      {
        auto sp = name.find(' ');
        if (sp != std::string_view::npos) {
          auto base = trim_sv(name.substr(0, sp));
          auto rest = name.substr(sp + 1);
          while (!rest.empty()) {
            auto nsp = rest.find(' ');
            auto tok = trim_sv(rest.substr(0, nsp));
            if (tok == "now")
              immediate = true;
            else if (tok == "local") {
              immediate = true;
              local = true;
            }
            rest = (nsp == std::string_view::npos) ? std::string_view{} : rest.substr(nsp + 1);
          }
          name = base;
        }
      }

      auto close_tag = constexpr_find_close_partialdef(tmpl, tag_end + 2);
      if (close_tag == std::string_view::npos) break;

      auto body = std::string_view{tmpl}.substr(tag_end + 2, close_tag - (tag_end + 2));
      partial_def_sites_.push_back({pdef_start, entry_base + pending.size(), immediate});
      pending.push_back({std::string(name), std::string(body), immediate, local, tag_end + 2});

      pos = close_tag + 15;
    }

    // 前方参照に対応するため、先に全エントリを名前のみ登録（bc は後で埋める）
    for (auto const& pp : pending) {
      bc_.partial_entries.push_back({pp.name, {}, pp.local});
    }

    // 依存関係を走査し、トポロジカル順を計算
    std::vector<std::size_t> order;
    {
      order.reserve(pending.size());
      std::vector<bool> visited(pending.size(), false);
      std::vector<bool> in_stack(pending.size(), false);
      /** 循環参照（a→b→a 等）を検出する。実行時に解決できないため構文エラーとする。 */
      bool cyclic = false;
      std::size_t cycle_pos = 0;
      auto dfs = [&](auto& self, std::size_t node) -> void {
        if (cyclic || visited[node]) return;
        visited[node]   = true;
        in_stack[node]  = true;
        for_each_partial_ref(pending[node].body, [&](std::string_view ref, std::size_t at) {
          if (cyclic) return;
          for (std::size_t j = 0; j < pending.size(); ++j) {
            if (pending[j].name == ref) {
              if (in_stack[j]) {
                cyclic = true;
                cycle_pos = pending[node].body_start + at;
              } else {
                self(self, j);
              }
              break;
            }
          }
        });
        in_stack[node] = false;
        order.push_back(node);
      };
      for (std::size_t i = 0; i < pending.size() && !cyclic; ++i)
        dfs(dfs, i);
      if (cyclic) {
        bc_.error = error_ctx{cycle_pos, error_code::syntax_error, "circular partial reference"};
        return;
      }
    }

    for (auto idx : order) {
      auto const& pp = pending[idx];
      bc_compiler<T> partial_compiler;
      partial_compiler.set_partial_entries(bc_.partial_entries);
      auto partial_bc = partial_compiler.compile_partial(pp.body, trim_blocks_, lstrip_blocks_);
      if (partial_bc.error.ec != error_code::none) {
        bc_.error = partial_bc.error;
        /** 子コンパイラの位置は本文先頭基準。メインテンプレート基準へ変換する */
        bc_.error.position += pp.body_start;
        /** message は partial_bc（この関数を抜けると消える）の storage を指すため、
         *  親の template_storage 内の同一内容へ再束縛する。見つからない場合は静的リテラル。 */
        auto const msg = bc_.error.custom_error_message;
        if (!msg.empty()) {
          auto const at = bc_.template_storage.find(msg);
          if (at != std::string::npos)
            bc_.error.custom_error_message = std::string_view(bc_.template_storage.data() + at, msg.size());
        }
        return;
      }
      // 登録済みエントリ（外部 partial + pending 順）の該当インデックスを直接埋める
      bc_.partial_entries[entry_base + idx].bc = std::make_shared<bytecode>(std::move(partial_bc));
    }

    promote_nested_partials(bc_.partial_entries);

  }

  bool compile_body(std::string_view expected_close = {}) {
    bool reached_end = false;
    return compile_body_impl(reached_end, expected_close) != body_result::eof;
  }

 public:
  /**
   * @brief partial エントリを注入して forward reference を可能にする
   *
   * @details 現在の partial_entries を compiler に渡すことで、
   *          後に宣言された partial が以前の partial を参照できるようになる。
   *          nttp_partial_bytecode_holder からも使用される。
   *
   * @param entries 注入する partial エントリのリスト
   */
  void set_partial_entries(std::vector<partial_entry> const& entries) noexcept {
#if INJAMM_HAS_EXCEPTIONS
    try {
      bc_.partial_entries = entries;
      mark_partial_scopes_with(bc_, &root_may_have_key<T>);
    } catch (...) {
      bc_.error = error_ctx{0, error_code::out_of_memory, "Out of memory"};
    }
#else
    bc_.partial_entries = entries;
    mark_partial_scopes_with(bc_, &root_may_have_key<T>);
#endif
  }

  /** @cond private */

  /**
   * @brief テンプレート文字列をバイトコードにコンパイルする
   * @param tmpl Mustache 形式のテンプレート文字列
   * @return コンパイル済みバイトコード
   * @details 内部の vector 確保失敗（OOM）は bc_.error に out_of_memory を設定して
   *   コンパイルを中断する。noexcept 保証のため実体は compile_impl に分離した。
   */
  bytecode compile(std::string_view tmpl, bool trim_blocks = false, bool lstrip_blocks = false) noexcept {
#if INJAMM_HAS_EXCEPTIONS
    try {
      return compile_impl(tmpl, trim_blocks, lstrip_blocks);
    } catch (...) {
      bc_.error = error_ctx{0, error_code::out_of_memory, "Out of memory"};
      return std::move(bc_);
    }
#else
    return compile_impl(tmpl, trim_blocks, lstrip_blocks);
#endif
  }

  /** @brief partial 本体としてテンプレートをコンパイルする */
  bytecode compile_partial(std::string_view tmpl, bool trim_blocks = false, bool lstrip_blocks = false) noexcept {
    auto bc = compile(tmpl, trim_blocks, lstrip_blocks);
    bc.mark_partial_scope_self(&root_may_have_key<T>);
    return bc;
  }

  bytecode compile_impl(std::string_view tmpl, bool trim_blocks = false, bool lstrip_blocks = false) {
    trim_blocks_ = trim_blocks;
    lstrip_blocks_ = lstrip_blocks;
    auto t1 = strip_standalone_whitespace_tildes(tmpl);
    auto t2 = strip_comments(t1.text);
    auto t3 = transform_exists_sections(t2.text);
    clean_tmpl_ = std::move(t3.text);
    // 前処理はテンプレート長を変えるため、エラー位置を元オフセットへ逆変換する
    source_map_count_ = 0;
    source_maps_[source_map_count_++] = std::move(t3.map);
    source_maps_[source_map_count_++] = std::move(t2.map);
    source_maps_[source_map_count_++] = std::move(t1.map);
    bc_.template_storage = clean_tmpl_;
    tmpl_ = bc_.template_storage;
    pos_ = 0;

    auto finish = [this]() -> bytecode {
      if (bc_.error.ec != error_code::none) {
        for (std::size_t i = 0; i < source_map_count_; ++i)
          bc_.error.position = source_maps_[i].map(bc_.error.position);
      }
      return std::move(bc_);
    };

    // メインコンパイルの前に partial を抽出する。
    // テンプレート文字列は置換せず、compile_body が partialdef 本体を読み飛ばす
    // （エラー位置を元テンプレートのオフセットに保つため）。
    extract_partials(bc_.template_storage);
    if (bc_.error.ec != error_code::none) {
      return finish();
    }
    tmpl_ = bc_.template_storage;
    pos_ = 0;

    bool found_close = compile_body();
    if (bc_.error.ec == error_code::none && found_close) {
      bc_.error = error_ctx{pos_, error_code::syntax_error, "stray closing tag"};
      return finish();
    }
    stabilize_filter_strings();
    bc_.add_instruction(bc_opcode::halt);
    for (auto const& lit : bc_.literals)
      bc_.literal_total_size += lit.size();
    // 単純テンプレ検出をコンパイル時に実施（実行時のオペコード走査を排除）
    bc_.is_simple = true;
    for (auto const& ins : bc_.instructions) {
      if (ins.op != bc_opcode::emit_litvar && ins.op != bc_opcode::emit_litvar_raw
          && ins.op != bc_opcode::emit_var && ins.op != bc_opcode::emit_var_raw
          && ins.op != bc_opcode::emit_literal && ins.op != bc_opcode::halt) {
        bc_.is_simple = false;
        break;
      }
    }
    /** 高速パスと通常パスで扱いが異なる参照（this_ / 非明示 root fallback）を含む場合は
     *  is_simple にしない（ローダーの is_simple メタデータ検証と整合させる） */
    if (bc_.is_simple) {
      for (auto const& ref : bc_.var_refs) {
        if (ref.special == special_var_kind::this_ ||
            (!ref.is_explicit_root && ref.root_fallback != root_fb_none)) {
          bc_.is_simple = false;
          break;
        }
      }
    }
    bc_.recompute_section_simple_flags_recursive();
    return finish();
  }
};

/**
 * @brief テンプレート文字列をバイトコードにコンパイルする
 * @tparam T コンテキスト型
 * @param tmpl テンプレート文字列
 * @return コンパイル済みバイトコード
 * @details 確保失敗（OOM）は例外ではなく bc.error の out_of_memory で報告する。
 */
template <class T>
bytecode bc_compile(std::string_view tmpl, bool trim_blocks = false, bool lstrip_blocks = false) noexcept {
#if INJAMM_HAS_EXCEPTIONS
  try {
    bc_compiler<T> compiler;
    return compiler.compile(tmpl, trim_blocks, lstrip_blocks);
  } catch (...) {
    bytecode err_bc;
    err_bc.error = error_ctx{0, error_code::out_of_memory, "Out of memory"};
    return err_bc;
  }
#else
  bc_compiler<T> compiler;
  return compiler.compile(tmpl, trim_blocks, lstrip_blocks);
#endif
}

template <class T>
bytecode bc_compile(std::string_view tmpl, std::vector<partial_entry> partials,
                    bool trim_blocks = false, bool lstrip_blocks = false) noexcept {
#if INJAMM_HAS_EXCEPTIONS
  try {
    bc_compiler<T> compiler;
    compiler.set_partial_entries(partials);
    return compiler.compile(tmpl, trim_blocks, lstrip_blocks);
  } catch (...) {
    bytecode err_bc;
    err_bc.error = error_ctx{0, error_code::out_of_memory, "Out of memory"};
    return err_bc;
  }
#else
  bc_compiler<T> compiler;
  compiler.set_partial_entries(partials);
  return compiler.compile(tmpl, trim_blocks, lstrip_blocks);
#endif
}

template <class T, class ConstMap>
bytecode bc_compile(std::string_view tmpl, ConstMap const& consts, bool trim_blocks = false, bool lstrip_blocks = false) noexcept {
#if INJAMM_HAS_EXCEPTIONS
  try {
#endif
    auto expanded = expand_vars_in_template(tmpl, consts);
    if (!expanded) {
      bytecode err_bc;
      err_bc.error = expanded.error();
      return err_bc;
    }
    auto bc = bc_compile<T>(expanded->text, trim_blocks, lstrip_blocks);
    /** @var 展開後の位置を元テンプレートへ変換する */
    if (bc.error.ec != error_code::none) bc.error.position = expanded->map.map(bc.error.position);
    return bc;
#if INJAMM_HAS_EXCEPTIONS
  } catch (...) {
    bytecode err_bc;
    err_bc.error = error_ctx{0, error_code::out_of_memory, "Out of memory"};
    return err_bc;
  }
#endif
}

} // namespace injamm::detail
