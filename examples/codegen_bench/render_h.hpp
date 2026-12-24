#pragma once
#ifndef INJAMM_CODEGEN_NS_67656E657261746564_FN_72656E6465725F68_HPP
#define INJAMM_CODEGEN_NS_67656E657261746564_FN_72656E6465725F68_HPP
/**
 * @file render.hpp
 * @brief injamm_codegen によって自動生成されたレンダリング関数
 */

#include <expected>
#include <iterator>
#include <string>
#include <type_traits>
#include <vector>

#include <injamm/types.hpp>
#if !defined(INJAMM_CODEGEN_NO_GLAZE) && __has_include(<glaze/glaze.hpp>)
#include <glaze/glaze.hpp>
#ifndef INJAMM_CODEGEN_HAS_GLAZE
#define INJAMM_CODEGEN_HAS_GLAZE 1
#endif
#else
#ifndef INJAMM_CODEGEN_HAS_GLAZE
#define INJAMM_CODEGEN_HAS_GLAZE 0
#endif
#endif
#include <injamm/escape.hpp>
#include <injamm/codegen_helpers.hpp>

namespace generated {

namespace cgns_render_h {
struct control_slot {
  bool break_requested = false;
  bool continue_requested = false;
  bool failed = false;             /**< 本体内でエラーが発生した（ルートまで伝播する） */
  injamm::error_ctx error{};       /**< 伝播するエラー */
};
/**
 * @brief コンテナ要素を VM セクションの現在値へ変換する
 * @details VM は map 系コンテナのセクションで mapped value を現在値とするため、
 *          map 由来（key_type/mapped_type 持ち）のコンテナだけ second を参照する。
 *          vector<pair<...>> の要素は pair のまま渡す（VM も走査しない）。
 */
template <class C, class It>
inline decltype(auto) cg_elem_of(C const&, It const& it) {
  if constexpr (requires { typename C::key_type; typename C::mapped_type; }) {
    return (it->second);
  } else {
    return (*it);
  }
}
/**
 * @brief コンテナの要素数を取得する
 * @details size() を持たないコンテナ（std::forward_list 等）は
 *          begin()/end() で事前走査して数える。
 */
template <class C>
inline std::size_t cg_container_size(C const& c) {
  if constexpr (requires { c.size(); }) {
    return c.size();
  } else {
    std::size_t n = 0;
    for (auto it = c.begin(); it != c.end(); ++it) ++n;
    return n;
  }
}
/**
 * @brief VM eval_var_truthy と同一規則の汎用真偽評価
 * @details bool/optional/文字列/コンテナ/enum/算術型のみ真偽を評価し、
 *          それ以外（reflectable struct・unique_ptr・その他）は false。
 */
template <class T>
inline bool cg_truthy(T const& v) {
  using U = std::remove_cvref_t<T>;
  if constexpr (codegen_unsupported_string_v<U>) {
    static_assert(!codegen_unsupported_string_v<U>,
                  "raw char arrays and volatile C strings are not supported in codegen truthy");
  } else if constexpr (std::same_as<U, bool>) {
    return v;
  } else if constexpr (injamm::detail::is_std_optional_v<U>) {
    return v.has_value();
  } else if constexpr (std::same_as<U, std::string> || std::same_as<U, std::string_view> ||
                         codegen_c_string_pointer_v<U>) {
    return !injamm::detail::to_sv(v).empty();
  } else if constexpr (codegen_vector_like<U> || codegen_map_like<U> || codegen_set_like<U>) {
    return !v.empty();
  } else if constexpr (std::is_arithmetic_v<U>) {
    return v != 0;
  } else if constexpr (std::is_enum_v<U>) {
    return static_cast<std::underlying_type_t<U>>(v) != 0;
  } else {
    return false;
  }
}
} // namespace cgns_render_h

namespace cgns_render_h {
template <class T>
inline constexpr bool cg_has_seg_6974656D73 =
    codegen_field_detail::has_explicit_glaze_meta_v<T>
        ? (codegen_field_detail::reflect_key_index_v<T, "items"> >= 0)
        : (requires(T const& o) { o.items; } || (codegen_field_detail::reflect_key_index_v<T, "items"> >= 0));
template <class T>
inline decltype(auto) cg_seg_6974656D73(T const& o) {
  if constexpr (codegen_field_detail::has_explicit_glaze_meta_v<T>) {
    return codegen_field_detail::reflect_get<"items">(o);
  } else if constexpr (requires { o.items; }) {
    return (o.items);
  } else {
    return codegen_field_detail::reflect_get<"items">(o);
  }
}
template <class T>
inline constexpr bool cg_has_seg_7072696365 =
    codegen_field_detail::has_explicit_glaze_meta_v<T>
        ? (codegen_field_detail::reflect_key_index_v<T, "price"> >= 0)
        : (requires(T const& o) { o.price; } || (codegen_field_detail::reflect_key_index_v<T, "price"> >= 0));
template <class T>
inline decltype(auto) cg_seg_7072696365(T const& o) {
  if constexpr (codegen_field_detail::has_explicit_glaze_meta_v<T>) {
    return codegen_field_detail::reflect_get<"price">(o);
  } else if constexpr (requires { o.price; }) {
    return (o.price);
  } else {
    return codegen_field_detail::reflect_get<"price">(o);
  }
}
template <class T>
inline constexpr bool cg_has_seg_7175616E74697479 =
    codegen_field_detail::has_explicit_glaze_meta_v<T>
        ? (codegen_field_detail::reflect_key_index_v<T, "quantity"> >= 0)
        : (requires(T const& o) { o.quantity; } || (codegen_field_detail::reflect_key_index_v<T, "quantity"> >= 0));
template <class T>
inline decltype(auto) cg_seg_7175616E74697479(T const& o) {
  if constexpr (codegen_field_detail::has_explicit_glaze_meta_v<T>) {
    return codegen_field_detail::reflect_get<"quantity">(o);
  } else if constexpr (requires { o.quantity; }) {
    return (o.quantity);
  } else {
    return codegen_field_detail::reflect_get<"quantity">(o);
  }
}
template <class T>
consteval bool cg_has_path_6974656D73() noexcept {
  return cg_has_seg_6974656D73<T>;
}
template <class T>
inline decltype(auto) cg_path_6974656D73(T const& o) {
  return cg_seg_6974656D73(o);
}
template <class T>
consteval bool cg_has_path_7072696365() noexcept {
  return cg_has_seg_7072696365<T>;
}
template <class T>
inline decltype(auto) cg_path_7072696365(T const& o) {
  return cg_seg_7072696365(o);
}
template <class T>
consteval bool cg_has_path_7175616E74697479() noexcept {
  return cg_has_seg_7175616E74697479<T>;
}
template <class T>
inline decltype(auto) cg_path_7175616E74697479(T const& o) {
  return cg_seg_7175616E74697479(o);
}
/**
 * @brief 値側に @p key が無ければルート側へフォールバックする二段解決ヘルパ
 * @details VM (bytecode_exec.hpp) の value → root 二段走査と同一の解決順。
 */
template <class V, class R>
inline decltype(auto) cg_get_7072696365(V const& v, R const& r) {
  if constexpr (cg_has_path_7072696365<V>()) {
    return cg_path_7072696365(v);
  } else {
    return cg_path_7072696365(r);
  }
}
/**
 * @brief 値側に @p key が無ければルート側へフォールバックする二段解決ヘルパ
 * @details VM (bytecode_exec.hpp) の value → root 二段走査と同一の解決順。
 */
template <class V, class R>
inline decltype(auto) cg_get_7175616E74697479(V const& v, R const& r) {
  if constexpr (cg_has_path_7175616E74697479<V>()) {
    return cg_path_7175616E74697479(v);
  } else {
    return cg_path_7175616E74697479(r);
  }
}
} // namespace cgns_render_h


/**
 * @brief 名前付き partial をレンダリングする内部実装
 *
 * @details 値 (value) とルート (root) を分けて受け取り、本体は
 *          「値 → ルート」の二段解決で生成される（VM handle_call_partial と同一）。
 *          ループ内から呼ばれたグローバル partial も現在の要素を優先して解決する。
 *          ディスパッチは partial 本体ノードのインデックスで行い、同名の local / 非 local を区別する。
 */
template <std::size_t PartialIndex, typename V, typename R, typename Sink>
  requires injamm::detail::output_sink<Sink>
[[nodiscard]] std::expected<void, injamm::error_ctx>
render_h_partial_impl(const V& value, const R& root, const codegen_loop_context& _loop, const codegen_loop_context& _loop_parent, cgns_render_h::control_slot& _root_control, Sink& out);

template <std::size_t PartialIndex, typename V, typename R, typename Sink>
  requires injamm::detail::output_sink<Sink>
[[nodiscard]] std::expected<void, injamm::error_ctx>
render_h_partial_impl([[maybe_unused]] const V& value, [[maybe_unused]] const R& root, [[maybe_unused]] const codegen_loop_context& _loop, [[maybe_unused]] const codegen_loop_context& _loop_parent, [[maybe_unused]] cgns_render_h::control_slot& _root_control, [[maybe_unused]] Sink& out) {
  if constexpr (PartialIndex == 0u) {
    html_escape_append_value(out, cgns_render_h::cg_get_7175616E74697479(value, root));
    out.append("/", 1u);
    html_escape_append_value(out, cgns_render_h::cg_get_7072696365(value, root));
    out.append(";", 1u);
    return {};
}
  else {
    return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::unknown_key, .custom_error_message = "unknown partial index"});
}
}

struct render_h_partial_tag {};

template <injamm::fixed_string PartialName, typename T, typename Sink = std::string>
  requires injamm::detail::output_sink<Sink>
[[nodiscard]] std::expected<void, injamm::error_ctx>
render_h_partial([[maybe_unused]] const T& data, [[maybe_unused]] Sink& out) {
  [[maybe_unused]] cgns_render_h::control_slot _root_control;
  if constexpr (std::string_view(PartialName.data) == "h") {
    return render_h_partial_impl<0u>(data, data, codegen_loop_context{}, codegen_loop_context{}, _root_control, out);
  }
  else {
    return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::unknown_key, .custom_error_message = "unknown partial: " + std::string(PartialName.data)});
  }
}

/**
 * @brief 名前付き partial を NTTP で指定してレンダリングする
 *
 * @details injamm_codegen によって自動生成された関数。
 *          PartialName に partial 名を NTTP 文字列として渡す。
 *          存在しない名前の場合は unknown_key エラーを返す。
 *
 * @tparam T          データ型
 * @tparam PartialName partial 名（fixed_string 互換 NTTP）
 * @tparam Sink       出力先型（std::string または output_sink を満たす型）
 * @param data レンダリング対象のデータ
 * @param out  出力先バッファ（内容は追記される）
 * @return 正常時: void。エラー時: error_ctx
 *
 * @code
 *   // 使い方例:
 *   std::string out;
 *   auto result = generated::render_partial<"header">(data, out);
 * @endcode
 */
template <injamm::fixed_string PartialName, typename T, typename Sink = std::string>
  requires injamm::detail::output_sink<Sink> && (std::string_view(PartialName.data) == "h")
        && std::same_as<render_h_partial_tag, render_h_partial_tag>
[[nodiscard]] std::expected<void, injamm::error_ctx>
render_partial([[maybe_unused]] const T& data, [[maybe_unused]] Sink& out) {
  return render_h_partial<PartialName>(data, out);
}

#ifndef INJAMM_CODEGEN_PARTIAL_FALLBACK_NS_67656E657261746564_HPP
#define INJAMM_CODEGEN_PARTIAL_FALLBACK_NS_67656E657261746564_HPP
template <injamm::fixed_string PartialName, typename T, typename Sink = std::string>
  requires injamm::detail::output_sink<Sink>
[[nodiscard]] std::expected<void, injamm::error_ctx>
render_partial(const T&, Sink&) {
  return std::unexpected(injamm::error_ctx{.ec = injamm::error_code::unknown_key, .custom_error_message = "unknown partial: " + std::string(PartialName.data)});
}
#endif // INJAMM_CODEGEN_PARTIAL_FALLBACK_NS_67656E657261746564_HPP


/**
 * @brief テンプレート文字列から生成されたレンダリング関数（バッファ再利用版）
 *
 * @details injamm_codegen によって自動生成された関数。
 *          出力先を引数で受け取る。std::string ならバッファを再利用し、
 *          injamm::detail::output_sink を満たす型（callback_sink 等）なら
 *          ストリーミング出力する。
 *
 * @tparam T    データ型（フィールドへのアクセスが必要）
 * @tparam Sink 出力先型（std::string または output_sink を満たす型）
 * @param data レンダリング対象のデータ
 * @param out  出力先（std::string なら内容はクリアされる）
 * @return 正常時: void。エラー時: error_ctx
 */
template <typename T, typename Sink = std::string>
  requires injamm::detail::output_sink<Sink>
[[nodiscard]] std::expected<void, injamm::error_ctx>
render_h([[maybe_unused]] const T& data, Sink& out) {
  if constexpr (std::is_same_v<Sink, std::string>) {
    out.clear();
  }
  [[maybe_unused]] cgns_render_h::control_slot _root_control;

  auto _body1 = [&]([[maybe_unused]] const auto& _item1, [[maybe_unused]] const codegen_loop_context& _loop1, [[maybe_unused]] const codegen_loop_context& _loopp1, [[maybe_unused]] cgns_render_h::control_slot& _control1) {
    (void)render_h_partial_impl<0u>(_item1, data, _loop1, _loopp1, _control1, out);
  };
  if constexpr (codegen_unsupported_string_v<decltype(cgns_render_h::cg_path_6974656D73(data))>) {
    static_assert(!codegen_unsupported_string_v<decltype(cgns_render_h::cg_path_6974656D73(data))>, "raw char arrays and volatile C strings are not supported in codegen sections");
  } else if constexpr (codegen_string_section_v<decltype(cgns_render_h::cg_path_6974656D73(data))>) {
    if (!value_empty(cgns_render_h::cg_path_6974656D73(data))) {
      _body1(data, codegen_loop_context{true, 0, 0}, codegen_loop_context{}, _root_control);
    }
  } else if constexpr (codegen_optional_section_v<decltype(cgns_render_h::cg_path_6974656D73(data))>) {
    if (cgns_render_h::cg_path_6974656D73(data).has_value()) {
      _body1(*cgns_render_h::cg_path_6974656D73(data), codegen_loop_context{}, codegen_loop_context{}, _root_control);
    }
  } else if constexpr (codegen_scalar_section_v<decltype(cgns_render_h::cg_path_6974656D73(data))>) {
    if (static_cast<bool>(cgns_render_h::cg_path_6974656D73(data))) {
      _body1(data, codegen_loop_context{}, codegen_loop_context{}, _root_control);
    }
  #if INJAMM_CODEGEN_HAS_GLAZE
  } else if constexpr (codegen_reflectable_section_v<decltype(cgns_render_h::cg_path_6974656D73(data))>) {
    {
      using _sec_type1 = std::remove_cvref_t<decltype(cgns_render_h::cg_path_6974656D73(data))>;
      constexpr std::size_t _sec_size1 = ::glz::reflect<_sec_type1>::size;
      if constexpr (_sec_size1 != 0) {
        auto const& _sec_val1 = cgns_render_h::cg_path_6974656D73(data);
        auto _fields1 = injamm::detail::glz_prepare_fields(_sec_val1);
        constexpr std::size_t _count1 = _sec_size1;
        std::size_t _i1 = 0;
        bool _stop1 = false;
        [&]<std::size_t... I>(std::index_sequence<I...>) {
          ([&] {
            if (_stop1) return;
            constexpr std::size_t _src = I;
            auto const& _f = injamm::detail::glz_field_at<_src>(_fields1);
            const codegen_loop_context _loop1{true, _i1, _count1};
            _body1(_f, _loop1, codegen_loop_context{}, _root_control);
            ++_i1;
          }(), ...);
        }(std::make_index_sequence<_sec_size1>{});
      }
    }
  #endif
  } else {
    auto _size1 = cgns_render_h::cg_container_size(cgns_render_h::cg_path_6974656D73(data));
    if constexpr (requires { cgns_render_h::cg_path_6974656D73(data)[std::size_t{}]; }) {
      for (std::size_t _i1 = 0; _i1 < _size1; ++_i1) {
        _body1(cgns_render_h::cg_path_6974656D73(data)[_i1], codegen_loop_context{true, _i1, _size1}, codegen_loop_context{}, _root_control);
      }
    } else {
      std::size_t _i1 = 0;
      for (auto _it1 = cgns_render_h::cg_path_6974656D73(data).begin(); _it1 != cgns_render_h::cg_path_6974656D73(data).end(); ++_it1, ++_i1) {
        _body1(cgns_render_h::cg_elem_of(cgns_render_h::cg_path_6974656D73(data), _it1), codegen_loop_context{true, _i1, _size1}, codegen_loop_context{}, _root_control);
      }
    }
  }

  return {};
}

/**
 * @brief テンプレート文字列から生成されたレンダリング関数
 *
 * @details injamm_codegen によって自動生成された関数。
 *          バッファ再利用版 (render(data, out)) のラッパー。
 *
 * @tparam T データ型（フィールドへのアクセスが必要）
 * @param data レンダリング対象のデータ
 * @return 正常時: レンダリング結果文字列。エラー時: error_ctx
 *
 * @code
 *   // 使い方例:
 *   #include "render.hpp"
 *
 *   struct UserData { std::string name; int age; };
 *   UserData user{"Alice", 30};
 *   auto result = generated::render(user);
 *   if (result) std::cout << *result << std::endl;
 * @endcode
 */
template <typename T>
[[nodiscard]] std::expected<std::string, injamm::error_ctx>
render_h(const T& data) {
  std::string out;
  auto result = render_h(data, out);
  if (!result) return std::unexpected(result.error());
  return out;
}

} // namespace generated

#endif // INJAMM_CODEGEN_NS_67656E657261746564_FN_72656E6465725F68_HPP
