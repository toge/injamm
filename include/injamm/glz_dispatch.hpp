#pragma once

#include "filters.hpp"
#include "serialize_value.hpp"
#include <glaze/glaze.hpp>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace injamm::detail {

// -- ct_render.hpp から移動 --

template <class T>
concept ct_is_vector_like =
    !std::is_arithmetic_v<T> &&
    !std::same_as<T, std::string> &&
    !std::same_as<T, std::string_view> &&
    !single_pass_range<T> &&
    requires(T const& v) {
      typename T::value_type;
      { v.size() } -> std::convertible_to<std::size_t>;
      { v[0] };
      { v.begin() };
      { v.end() };
    };

template <class T>
concept ct_is_map_like =
    !single_pass_range<T> &&
    requires {
  typename T::key_type;
  typename T::mapped_type;
  typename T::value_type;
  { std::declval<T const&>().size() } -> std::convertible_to<std::size_t>;
  { std::declval<T const&>().begin() };
  { std::declval<T const&>().end() };
};

template <class T>
concept ct_is_set_like =
    !std::is_arithmetic_v<T> &&
    !std::same_as<T, std::string> &&
    !std::same_as<T, std::string_view> &&
    !single_pass_range<T> &&
    requires(T const& v) {
      typename T::value_type;
      { v.size() } -> std::convertible_to<std::size_t>;
      { v.begin() };
      { v.end() };
    } && !requires(T const& v, std::size_t i) {
      { v[i] };
    } && !requires {
      typename T::key_type;
      typename T::mapped_type;
    };

template <class T>
concept ct_glz_reflectable = requires {
  glz::reflect<T>::size;
} && !is_std_map_like_v<T>;

/**
 * @brief 明示的 glz::meta / glz::merge を持つ型かどうかを判定する
 *
 * @details glaze_object_t / glaze_merge_t は glz::reflect<T>::values と
 *          glz::get_member() 経由でメンバアクセスを行う必要がある。
 *          glz::to_tie() はアグリゲートの構造化束縛（pure reflection）に依存するため、
 *          const char* メンバを持つ型・非アグリゲート型・glz::meta で順序変更や
 *          部分公開を行った型では glz::reflect<T> と一致しない。
 */
template <class T>
inline constexpr bool has_explicit_glz_meta_v =
    glz::glaze_object_t<std::remove_cvref_t<T>> || glz::glaze_merge_t<std::remove_cvref_t<T>>;

// -- bind() 用コンテナ直接バインド型 --

/**
 * @brief NTTP 文字列から string_view を取得するヘルパ（bound_context 専用）
 *
 * @details fixed_string（.data メンバ）と FrozenString（.data() メソッド）の
 *          両方に対応する。escape_hatch.hpp の nttp_string_view と同等だが
 *          include 順序の問題を避けるため glz_dispatch.hpp 内に複製している。
 */
template <typename S>
constexpr std::string_view bc_nttp_sv(S const& s) noexcept {
  if constexpr (requires { s.data; }) {
    return {s.data, s.size()};
  } else {
    return {s.data(), s.size()};
  }
}

/**
 * @brief NTTP 文字列のリストを単一型に包むコンパイル時型
 *
 * @details bound_context のキーリストとして使用するタグ型。
 *          sizeof...(Names) 個の文字列を keys 配列として静的に保持する。
 *
 * @tparam Names バインド変数名の NTTP パック（auto）
 */
template <auto... Names>
struct name_list {
  static constexpr std::size_t size = sizeof...(Names);
  static constexpr std::array<std::string_view, size> keys = {
    bc_nttp_sv(Names)...
  };
};

/**
 * @brief コンテナ直接バインド用コンテキスト型
 *
 * @details NTTP 名で複数のコンテナ（または任意の型）をバインドし、
 *          injamm::render の第二引数として渡すためのコンテキスト型。
 *          refs は参照を保持するため、元コンテナの生存期間内で使用すること。
 *
 * @tparam NameList  name_list<Names...> 型
 * @tparam Containers バインドするコンテナ型パック
 */
template <typename NameList, typename... Containers>
struct bound_context {
  /** @brief glz::reflect による自動反映を無効化（専用の特殊化を使用） */
  static constexpr bool glaze_reflect = false;
  /** @brief 各コンテナへの const 参照を保持するタプル */
  std::tuple<Containers const&...> refs;
  /** @brief C++23 で std::tuple が aggregate 化したことに伴い、本型が aggregate
   *         だと glaze::count_members が any_t{} 経由で結合を試み、
   *         Xcode 16.4 libc++ の static_assert に抵触するため、
   *         明示的コンストラクタで非 aggregate 化する。 */
  constexpr bound_context(std::tuple<Containers const&...> r) noexcept : refs(std::move(r)) {}
};

} // namespace injamm::detail

namespace glz {

/**
 * @brief bound_context 用 reflect 特殊化
 *
 * @details name_list<Names...> のキー配列と要素数を提供することで、
 *          injamm::detail の ct_glz_reflectable コンセプトを満足させる。
 *          bound_context を injamm::render の T として使用可能にする。
 *
 * @tparam Names      バインド変数名パック（auto NTTP）
 * @tparam Containers バインドコンテナ型パック
 */
template <auto... Names, typename... Containers>
struct reflect<
  injamm::detail::bound_context<
    injamm::detail::name_list<Names...>,
    Containers...
  >> {
  static constexpr auto size = sizeof...(Names);
  static constexpr std::array<std::string_view, size> keys = {
    injamm::detail::bc_nttp_sv(Names)...
  };
};

/**
 * @brief bound_context 用 to_tie 特殊化
 *
 * @details refs タプル（std::tuple<Containers const&...>）を
 *          glz::get<I> でアクセス可能な glz::tuple に変換して返す。
 *          bytecode_exec の dispatch_field から呼び出される。
 *
 * @tparam Names      バインド変数名パック（auto NTTP）
 * @tparam Containers バインドコンテナ型パック
 * @param  ctx        bound_context インスタンス
 * @return glz::tuple<Containers const&...>
 */
template <auto... Names, typename... Containers>
auto to_tie(
  injamm::detail::bound_context<
    injamm::detail::name_list<Names...>,
    Containers...
  > const& ctx
) -> glz::tuple<Containers const&...> {
  return std::apply([](Containers const&... refs) {
    return glz::tie(refs...);
  }, ctx.refs);
}

} // namespace glz

namespace injamm::detail {

/**
 * @brief 明示的 glz::meta / glz::merge のインデックス I のメンバ値を取得する
 *
 * @details メンバオブジェクトポインタは直接 `v.*elem` で参照し、`glz::get_member` の
 *          不要なテンプレート実体化を避ける。merge_accessor やラムダ等は `glz::get_member` を呼ぶ。
 */
template <class U, std::size_t I>
constexpr decltype(auto) glz_meta_member(U const& v) {
  auto const& elem = glz::get<I>(glz::reflect<U>::values);
  if constexpr (std::is_member_object_pointer_v<std::remove_cvref_t<decltype(elem)>>) {
    return (v.*elem);
  } else {
    return glz::get_member(v, elem);
  }
}

template <class U>
struct glz_lazy_fields {
  U const& ref;
};

/**
 * @brief glz::reflect<V> のフィールド参照準備（遅延アクセス対応）
 *
 * @details pure reflection / bound_context は glz::to_tie() を 1 回だけ構築し、
 *          明示的 glz::meta / glz::merge は対象への参照のみを保持する glz_lazy_fields<U> を返す。
 *          インデックス確定前に全 glz::reflect<U>::values を評価すると未使用の callable metadata
 *          や glz::merge accessor が実行されてしまうため、明示的メタ型は glz_field_at<I>() 呼び出し時に
 *          該当インデックスのみを遅延評価する。
 *          V のみに依存する非ローカル関数へ集約することで、呼び出し側（bytecode_exec 等）で
 *          visitor F ごとに重複ラムダ型を展開しないようにする。
 *          bound_context 用の glz::to_tie オーバーロードより後に定義することで
 *          2-phase lookup で確実に解決させる。
 */
template <class V>
constexpr decltype(auto) glz_prepare_fields(V const& v) {
  using U = std::remove_cvref_t<V>;
  if constexpr (has_explicit_glz_meta_v<U>) {
    return glz_lazy_fields<U>{v};
  } else {
    return glz::to_tie(v);
  }
}

/**
 * @brief glz_prepare_fields(v) の結果からインデックス I のメンバ値を遅延取得する
 */
template <std::size_t I, class U>
constexpr decltype(auto) glz_field_at(glz_lazy_fields<U> const& fields) {
  return glz_meta_member<U, I>(fields.ref);
}

template <std::size_t I, class Tuple>
constexpr decltype(auto) glz_field_at(Tuple const& fields) {
  return glz::get<I>(fields);
}

/**
 * @brief glz::reflect<V> のインデックス I に対応するメンバ値へアクセスする
 */
template <std::size_t I, class V>
constexpr decltype(auto) glz_get_field(V const& v) {
  using U = std::remove_cvref_t<V>;
  if constexpr (has_explicit_glz_meta_v<U>) {
    return glz_meta_member<U, I>(v);
  } else {
    return glz::get<I>(glz::to_tie(v));
  }
}

/**
 * @brief glz::reflect<V> のインデックス I に対応するメンバの cvref 除去済み型
 */
template <class V, std::size_t I>
using glz_field_t = std::remove_cvref_t<decltype(glz_get_field<I>(std::declval<V const&>()))>;

/** @brief glaze リフレクションでフィールド名→インデックスを解決する（型消去版の実体） */
template <class V>
std::uint32_t compile_ctx_resolve_field(std::string_view key) noexcept {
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

/** @brief フィールドインデックスからフィールド型で関数を呼び出す（型消去版の実体） */
template <class V, class F>
void compile_ctx_with_field_type(std::uint32_t field_idx, F&& fn) {
  if (field_idx == UINT32_MAX) {
    return;
  }
  if constexpr (ct_glz_reflectable<V>) {
    constexpr auto sz = static_cast<std::size_t>(glz::reflect<V>::size);
    [&]<std::size_t... I>(std::index_sequence<I...>) {
      (([&] {
         if (I == field_idx) {
           using FT = glz_field_t<V, I>;
           fn.template operator()<FT>();
         }
       }()),
       ...);
    }(std::make_index_sequence<sz>{});
  }
}

/**
 * @brief ドット区切りパスの階層別フィールドインデックスを型チェーンに沿って解決する
 * @details 各階層でセグメント名をフィールドインデックスに変換し out に追記する。
 *          解決できない階層（ベクタ添字・型不明）に達したらそこで打ち切る。
 *          実行時は名前検証付きで使用されるため、途中までの解決でも安全。
 */
template <class V>
void compile_ctx_resolve_path(std::string_view path, std::vector<std::uint32_t>& out) {
  if constexpr (ct_glz_reflectable<V>) {
    auto const dot = path.find('.');
    auto const seg = path.substr(0, dot);
    auto const idx = compile_ctx_resolve_field<V>(seg);
    out.push_back(idx);
    if (dot == std::string_view::npos || idx == UINT32_MAX) {
      return;
    }
    compile_ctx_with_field_type<V>(idx, [&]<class FT>() {
      if constexpr (ct_glz_reflectable<FT>) {
        compile_ctx_resolve_path<FT>(path.substr(dot + 1), out);
      }
    });
  }
}

/** @brief 固定長配列へパスヒントを解決する（ヒープ確保なし・最大4階層） */
template <class V>
std::size_t compile_ctx_resolve_path_fixed(std::string_view path, std::uint32_t* out, std::size_t cap,
                                           std::size_t count = 0) {
  if constexpr (ct_glz_reflectable<V>) {
    if (count >= cap) return count;
    auto const dot = path.find('.');
    auto const seg = path.substr(0, dot);
    auto const idx = compile_ctx_resolve_field<V>(seg);
    out[count++] = idx;
    if (dot == std::string_view::npos || idx == UINT32_MAX) return count;
    compile_ctx_with_field_type<V>(idx, [&]<class FT>() {
      if constexpr (ct_glz_reflectable<FT>) {
        count = compile_ctx_resolve_path_fixed<FT>(path.substr(dot + 1), out, cap, count);
      }
    });
  }
  return count;
}

} // namespace injamm::detail
