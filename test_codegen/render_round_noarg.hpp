#pragma once
#ifndef INJAMM_CODEGEN_NS_67656E657261746564_FN_72656E6465725F726F756E645F6E6F617267_HPP
#define INJAMM_CODEGEN_NS_67656E657261746564_FN_72656E6465725F726F756E645F6E6F617267_HPP
/**
 * @file render.hpp
 * @brief injamm_codegen によって自動生成されたレンダリング関数
 */

#include <expected>
#include <string>

#include <injamm/types.hpp>
#include <glaze/glaze.hpp>
#include <injamm/escape.hpp>
#include <injamm/codegen_helpers.hpp>

namespace generated {

namespace cgns_render_round_noarg {
struct control_slot {
  bool break_requested = false;
  bool continue_requested = false;
};
} // namespace cgns_render_round_noarg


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
render_round_noarg(const T& data, Sink& out) {
  if constexpr (std::is_same_v<Sink, std::string>) {
    out.clear();
  }
  std::string _filtered;
  _filtered.reserve(64);
  cgns_render_round_noarg::control_slot _root_control;

  if constexpr (::injamm::detail::serializable_v<std::remove_cvref_t<decltype(data.total)>>) {
    _filtered.clear(); ::injamm::detail::serialize_value(_filtered, data.total);
  } else if constexpr (::injamm::detail::ct_glz_reflectable<std::remove_cvref_t<decltype(data.total)>>) {
    (void)::glz::write_json(data.total, _filtered);
  } else {
    _filtered.assign((data.total).data(), (data.total).size());
  }
  filter_float_round(_filtered, 0);
  html_escape_append(out, _filtered);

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
render_round_noarg(const T& data) {
  std::string out;
  auto result = render_round_noarg(data, out);
  if (!result) return std::unexpected(result.error());
  return out;
}

} // namespace generated

#endif // INJAMM_CODEGEN_NS_67656E657261746564_FN_72656E6465725F726F756E645F6E6F617267_HPP
