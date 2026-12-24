#pragma once
#ifndef INJAMM_CODEGEN_NS_67656E657261746564_FN_72656E6465725F65_HPP
#define INJAMM_CODEGEN_NS_67656E657261746564_FN_72656E6465725F65_HPP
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

namespace cgns_render_e {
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
} // namespace cgns_render_e

namespace cgns_render_e {
template <class T>
inline constexpr bool cg_has_seg_616374697665 =
    codegen_field_detail::has_explicit_glaze_meta_v<T>
        ? (codegen_field_detail::reflect_key_index_v<T, "active"> >= 0)
        : (requires(T const& o) { o.active; } || (codegen_field_detail::reflect_key_index_v<T, "active"> >= 0));
template <class T>
inline decltype(auto) cg_seg_616374697665(T const& o) {
  if constexpr (codegen_field_detail::has_explicit_glaze_meta_v<T>) {
    return codegen_field_detail::reflect_get<"active">(o);
  } else if constexpr (requires { o.active; }) {
    return (o.active);
  } else {
    return codegen_field_detail::reflect_get<"active">(o);
  }
}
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
consteval bool cg_has_path_616374697665() noexcept {
  return cg_has_seg_616374697665<T>;
}
template <class T>
inline decltype(auto) cg_path_616374697665(T const& o) {
  return cg_seg_616374697665(o);
}
template <class T>
consteval bool cg_has_path_6974656D73() noexcept {
  return cg_has_seg_6974656D73<T>;
}
template <class T>
inline decltype(auto) cg_path_6974656D73(T const& o) {
  return cg_seg_6974656D73(o);
}
/**
 * @brief 値側に @p key が無ければルート側へフォールバックする二段解決ヘルパ
 * @details VM (bytecode_exec.hpp) の value → root 二段走査と同一の解決順。
 */
template <class V, class R>
inline decltype(auto) cg_get_616374697665(V const& v, R const& r) {
  if constexpr (cg_has_path_616374697665<V>()) {
    return cg_path_616374697665(v);
  } else {
    return cg_path_616374697665(r);
  }
}
} // namespace cgns_render_e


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
render_e([[maybe_unused]] const T& data, Sink& out) {
  if constexpr (std::is_same_v<Sink, std::string>) {
    out.clear();
  }
  [[maybe_unused]] cgns_render_e::control_slot _root_control;

  auto _body1 = [&]([[maybe_unused]] const auto& _item1, [[maybe_unused]] const codegen_loop_context& _loop1, [[maybe_unused]] const codegen_loop_context& _loopp1, [[maybe_unused]] cgns_render_e::control_slot& _control1, [[maybe_unused]] const auto& _rt1) {
    auto _body2 = [&]([[maybe_unused]] const auto& _item2, [[maybe_unused]] const codegen_loop_context& _loop2, [[maybe_unused]] const codegen_loop_context& _loopp2, [[maybe_unused]] cgns_render_e::control_slot& _control2) {
      out.append("Y", 1u);
    };
    auto _else3 = [&]([[maybe_unused]] cgns_render_e::control_slot& _control_else2) -> bool {
      out.append("N", 1u);
      return false;
    };
    if constexpr (codegen_unsupported_string_v<decltype(cgns_render_e::cg_get_616374697665(_item1, data))>) {
      static_assert(!codegen_unsupported_string_v<decltype(cgns_render_e::cg_get_616374697665(_item1, data))>, "raw char arrays and volatile C strings are not supported in codegen sections");
    } else if constexpr (codegen_string_section_v<decltype(cgns_render_e::cg_get_616374697665(_item1, data))>) {
      if (!value_empty(cgns_render_e::cg_get_616374697665(_item1, data))) {
        _body2(_item1, codegen_loop_context{true, 0, 0}, _loop1, _control1);
      } else {
        _else3(_control1);
      }
    } else if constexpr (codegen_optional_section_v<decltype(cgns_render_e::cg_get_616374697665(_item1, data))>) {
      if (cgns_render_e::cg_get_616374697665(_item1, data).has_value()) {
        _body2(*cgns_render_e::cg_get_616374697665(_item1, data), _loop1, _loopp1, _control1);
      } else {
        _else3(_control1);
      }
    } else if constexpr (codegen_scalar_section_v<decltype(cgns_render_e::cg_get_616374697665(_item1, data))>) {
      if (static_cast<bool>(cgns_render_e::cg_get_616374697665(_item1, data))) {
        _body2(_item1, _loop1, _loopp1, _control1);
      } else {
        _else3(_control1);
      }
    #if INJAMM_CODEGEN_HAS_GLAZE
    } else if constexpr (codegen_reflectable_section_v<decltype(cgns_render_e::cg_get_616374697665(_item1, data))>) {
      {
        using _sec_type2 = std::remove_cvref_t<decltype(cgns_render_e::cg_get_616374697665(_item1, data))>;
        constexpr std::size_t _sec_size2 = ::glz::reflect<_sec_type2>::size;
        if constexpr (_sec_size2 != 0) {
          auto const& _sec_val2 = cgns_render_e::cg_get_616374697665(_item1, data);
          auto _fields2 = injamm::detail::glz_prepare_fields(_sec_val2);
          constexpr std::size_t _count2 = _sec_size2;
          std::size_t _i2 = 0;
          bool _stop2 = false;
          [&]<std::size_t... I>(std::index_sequence<I...>) {
            ([&] {
              if (_stop2) return;
              constexpr std::size_t _src = I;
              auto const& _f = injamm::detail::glz_field_at<_src>(_fields2);
              const codegen_loop_context _loop2{true, _i2, _count2};
              _body2(_f, _loop2, _loop1, _control1);
              ++_i2;
            }(), ...);
          }(std::make_index_sequence<_sec_size2>{});
        }
      }
    #endif
    } else {
      if (value_empty(cgns_render_e::cg_get_616374697665(_item1, data))) {
        _else3(_control1);
      } else {
        for (auto _it2 = cgns_render_e::cg_get_616374697665(_item1, data).begin(); _it2 != cgns_render_e::cg_get_616374697665(_item1, data).end(); ++_it2) {
          _body2(cgns_render_e::cg_elem_of(cgns_render_e::cg_get_616374697665(_item1, data), _it2), _loop1, _loop1, _control1);
        }
      }
    }
  };
  if constexpr (codegen_unsupported_string_v<decltype(cgns_render_e::cg_path_6974656D73(data))>) {
    static_assert(!codegen_unsupported_string_v<decltype(cgns_render_e::cg_path_6974656D73(data))>, "raw char arrays and volatile C strings are not supported in codegen sections");
  } else if constexpr (codegen_string_section_v<decltype(cgns_render_e::cg_path_6974656D73(data))>) {
    if (!value_empty(cgns_render_e::cg_path_6974656D73(data))) {
      _body1(data, codegen_loop_context{true, 0, 0}, codegen_loop_context{}, _root_control, data);
    }
  } else if constexpr (codegen_optional_section_v<decltype(cgns_render_e::cg_path_6974656D73(data))>) {
    if (cgns_render_e::cg_path_6974656D73(data).has_value()) {
      _body1(*cgns_render_e::cg_path_6974656D73(data), codegen_loop_context{}, codegen_loop_context{}, _root_control, data);
    }
  } else if constexpr (codegen_scalar_section_v<decltype(cgns_render_e::cg_path_6974656D73(data))>) {
    if (static_cast<bool>(cgns_render_e::cg_path_6974656D73(data))) {
      _body1(data, codegen_loop_context{}, codegen_loop_context{}, _root_control, data);
    }
  #if INJAMM_CODEGEN_HAS_GLAZE
  } else if constexpr (codegen_reflectable_section_v<decltype(cgns_render_e::cg_path_6974656D73(data))>) {
    {
      using _sec_type1 = std::remove_cvref_t<decltype(cgns_render_e::cg_path_6974656D73(data))>;
      constexpr std::size_t _sec_size1 = ::glz::reflect<_sec_type1>::size;
      if constexpr (_sec_size1 != 0) {
        auto const& _sec_val1 = cgns_render_e::cg_path_6974656D73(data);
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
            _body1(_f, _loop1, codegen_loop_context{}, _root_control, data);
            ++_i1;
          }(), ...);
        }(std::make_index_sequence<_sec_size1>{});
      }
    }
  #endif
  } else {
    for (auto _it1 = cgns_render_e::cg_path_6974656D73(data).begin(); _it1 != cgns_render_e::cg_path_6974656D73(data).end(); ++_it1) {
      _body1(cgns_render_e::cg_elem_of(cgns_render_e::cg_path_6974656D73(data), _it1), codegen_loop_context{}, codegen_loop_context{}, _root_control, data);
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
render_e(const T& data) {
  std::string out;
  auto result = render_e(data, out);
  if (!result) return std::unexpected(result.error());
  return out;
}

} // namespace generated

#endif // INJAMM_CODEGEN_NS_67656E657261746564_FN_72656E6465725F65_HPP
