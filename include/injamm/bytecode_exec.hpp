#pragma once

/**
 * @brief GCC + C++23 以上の環境では computed goto ディスパッチを自動有効化する。
 * @details CMake 経由でビルドした場合は INJAMM_THREADED_DISPATCH が定義済みのため
 *          このブロックは実質 no-op となる。ヘッダオンリーで直接インクルードする
 *          ユーザー（vcpkg 取得後に直接 include する場合など）でも自動的に
 *          computed goto の恩恵を受けられるようにする。
 *          無効化したい場合は INJAMM_NO_THREADED_DISPATCH を定義する。
 */
#if defined(__GNUC__) && !defined(__clang__) && !defined(INJAMM_NO_THREADED_DISPATCH) && !defined(INJAMM_THREADED_DISPATCH)
#define INJAMM_THREADED_DISPATCH 1
#endif

#ifndef INJAMM_FAST_PATH
#define INJAMM_FAST_PATH 1
#endif

// handle_* は computed goto ラベルから呼ばれる。execute_impl が巨大なため GCC の
// サイズベースインライナがスキップし、呼び出しコストがホットパスに乗る（計測で
// section_loop が ~20% 劣化）。always_inline で強制インライン化し、直書きラベルと
// 同等のコードにする。MSVC 等未対応コンパイラでは空マクロに退化する。
#if defined(__GNUC__) || defined(__clang__)
#define INJAMM_ALWAYS_INLINE [[gnu::always_inline]]
#define INJAMM_NOINLINE [[gnu::noinline]]
#else
#define INJAMM_ALWAYS_INLINE
#define INJAMM_NOINLINE
#endif

#include "bytecode.hpp"
#include "compare_ops.hpp"
#include "enum_io.hpp"
#include "escape.hpp"
#include "detail/append_guard.hpp"
#include "filters.hpp"
#include "glz_dispatch.hpp"
#include "serialize_value.hpp"
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <expected>
#include <span>
#include <string>

namespace injamm::detail {

/**
 * @brief ループ状態を保持する構造体
 * @details セクション内の反復処理で使用する。現在のインデックス、総要素数、
 *          親ループへのポインタを持つ。これによりネストしたループにおける
 *          @index / @first / @last の解決が可能になる。
 */
struct bc_loop_state;

/** @brief セクションのループ束縛解決で型消去ハンドラへ渡す実行文脈 */
struct bc_section_binding_ctx {
  bytecode const*      bc               = nullptr;
  void const*          root_ptr         = nullptr;
  bc_loop_state const* loop             = nullptr;
  std::size_t          pc               = 0;
  std::size_t          body_end         = 0;
  std::string*         out_str          = nullptr;
  std::string*         filtered_scratch = nullptr;
  bool*                entered          = nullptr;
  bool*                is_falsy         = nullptr;
  void*                exec_ptr         = nullptr;
  std::expected<void, error_ctx> (*run_current_body)(void*, std::size_t, std::size_t, bc_loop_state const*) = nullptr;
};

struct bc_loop_state {
  std::uint32_t index = 0;
  /**< 現在のループインデックス（0始まり） */
  std::uint32_t count = 0;
  /**< ループ内の総要素数 */
  std::string_view key{};
  /**< 現在の要素のキー名（@key 用、マップ反復時のみ設定） */
  bc_loop_state const* parent = nullptr;
  /**< 親ループ状態へのポインタ。ネスト時のみ使用 */
  mutable bool break_flag = false;
  /**< break 要求フラグ（子 executor からセット） */
  mutable bool continue_flag = false;
  /**< continue 要求フラグ（子 executor からセット） */
  std::string_view binding_name{};
  /**< 現在ループのセクションキー名（ループ内で配列名＝現在要素として束縛） */
  void const* binding_elem = nullptr;
  /**< 現在要素へのポインタ（ループ内束縛用） */
  bool (*binding_resolve)(std::string&, std::string_view, bool, void const*, std::string_view, std::uint32_t) = nullptr;
  /**< 現在要素を key に従って出力する型消去リゾルバ（末尾はサブパスの field_index ヒント） */
  std::optional<bool> (*binding_truthy)(void const*, std::string_view) = nullptr;
  /**< 現在要素（のサブパス）の真偽を評価する型消去リゾルバ（未発見時は nullopt） */
  std::expected<std::optional<std::uint64_t>, error_ctx> (*binding_size)(void const*, std::string_view, std::string_view, std::uint32_t) = nullptr;
  /**< 現在要素（のサブパス）のコンテナ/文字列サイズを返す型消去リゾルバ（未発見時は nullopt） */
  std::expected<bool, error_ctx> (*binding_filter_resolve)(
      std::string&, std::string_view, void const*, std::string_view, std::uint32_t, bool, bool, std::string_view) = nullptr;
  /**< 現在要素（のサブパス）をフィルタ入力用にシリアライズする型消去リゾルバ（未発見時は false） */
  std::expected<void, error_ctx> (*binding_section)(
      bc_section_binding_ctx const&, bc_var_ref const&, void const*, std::string_view) = nullptr;
  /**< 現在要素（のサブパス）をセクションとして実行する型消去リゾルバ */
};

/**
 * @brief バイトコード VM の実行コンテキスト
 * @tparam T コンテキスト値の型
 * @tparam RootT ルートコンテキスト値の型（デフォルトは T）
 * @details Glaze リフレクションを用いた O(1) フィールドアクセスと
 *           computed goto（GCC）による高速ディスパッチを特徴とする。
 *          Mustache/inja サブセットの全命令を実行する。
 */
template <class T, class RootT = T, class Sink = std::string>
  requires output_sink<Sink>
class bc_executor {
  bytecode const&      bc_;
  T const*             value_ptr_ = nullptr;
  RootT const&         root_value_;
  bc_loop_state const* loop_ = nullptr;
  Sink&                out_;
  std::string          emit_this_scratch_;
  std::string          filtered_scratch_;
  std::string*         filtered_shared_ = nullptr;

  /**
   * @brief フィールドインデックス指定で visitor を適用する共通ヘルパ
   * @details fold 式でインデックスをコンパイル時定数化して直接アクセスする。
   *          呼び出し側で index の妥当性（範囲・名前一致）を検証済みであること。
   */
  template <class V, class F>
  static auto visit_field_by_index(V const& v, std::uint32_t field_index, F&& visitor) -> std::expected<void, error_ctx> {
    constexpr auto sz = static_cast<std::size_t>(glz::reflect<V>::size);
    if constexpr (sz == 0) {
      return {};
    } else {
      auto           fields = glz_prepare_fields(v);
      using visitor_t       = decltype(visitor(glz_field_at<0>(fields)));
      std::expected<void, error_ctx> result{};
      switch (field_index) {
      case 0: if constexpr (0 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<0>(fields)); else result = visitor(glz_field_at<0>(fields)); break; } [[fallthrough]];
      case 1: if constexpr (1 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<1>(fields)); else result = visitor(glz_field_at<1>(fields)); break; } [[fallthrough]];
      case 2: if constexpr (2 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<2>(fields)); else result = visitor(glz_field_at<2>(fields)); break; } [[fallthrough]];
      case 3: if constexpr (3 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<3>(fields)); else result = visitor(glz_field_at<3>(fields)); break; } [[fallthrough]];
      case 4: if constexpr (4 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<4>(fields)); else result = visitor(glz_field_at<4>(fields)); break; } [[fallthrough]];
      case 5: if constexpr (5 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<5>(fields)); else result = visitor(glz_field_at<5>(fields)); break; } [[fallthrough]];
      case 6: if constexpr (6 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<6>(fields)); else result = visitor(glz_field_at<6>(fields)); break; } [[fallthrough]];
      case 7: if constexpr (7 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<7>(fields)); else result = visitor(glz_field_at<7>(fields)); break; } [[fallthrough]];
      case 8: if constexpr (8 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<8>(fields)); else result = visitor(glz_field_at<8>(fields)); break; } [[fallthrough]];
      case 9: if constexpr (9 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<9>(fields)); else result = visitor(glz_field_at<9>(fields)); break; } [[fallthrough]];
      case 10: if constexpr (10 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<10>(fields)); else result = visitor(glz_field_at<10>(fields)); break; } [[fallthrough]];
      case 11: if constexpr (11 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<11>(fields)); else result = visitor(glz_field_at<11>(fields)); break; } [[fallthrough]];
      case 12: if constexpr (12 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<12>(fields)); else result = visitor(glz_field_at<12>(fields)); break; } [[fallthrough]];
      case 13: if constexpr (13 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<13>(fields)); else result = visitor(glz_field_at<13>(fields)); break; } [[fallthrough]];
      case 14: if constexpr (14 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<14>(fields)); else result = visitor(glz_field_at<14>(fields)); break; } [[fallthrough]];
      case 15: if constexpr (15 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<15>(fields)); else result = visitor(glz_field_at<15>(fields)); break; } [[fallthrough]];
      case 16: if constexpr (16 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<16>(fields)); else result = visitor(glz_field_at<16>(fields)); break; } [[fallthrough]];
      case 17: if constexpr (17 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<17>(fields)); else result = visitor(glz_field_at<17>(fields)); break; } [[fallthrough]];
      case 18: if constexpr (18 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<18>(fields)); else result = visitor(glz_field_at<18>(fields)); break; } [[fallthrough]];
      case 19: if constexpr (19 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<19>(fields)); else result = visitor(glz_field_at<19>(fields)); break; } [[fallthrough]];
      case 20: if constexpr (20 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<20>(fields)); else result = visitor(glz_field_at<20>(fields)); break; } [[fallthrough]];
      case 21: if constexpr (21 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<21>(fields)); else result = visitor(glz_field_at<21>(fields)); break; } [[fallthrough]];
      case 22: if constexpr (22 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<22>(fields)); else result = visitor(glz_field_at<22>(fields)); break; } [[fallthrough]];
      case 23: if constexpr (23 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<23>(fields)); else result = visitor(glz_field_at<23>(fields)); break; } [[fallthrough]];
      case 24: if constexpr (24 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<24>(fields)); else result = visitor(glz_field_at<24>(fields)); break; } [[fallthrough]];
      case 25: if constexpr (25 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<25>(fields)); else result = visitor(glz_field_at<25>(fields)); break; } [[fallthrough]];
      case 26: if constexpr (26 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<26>(fields)); else result = visitor(glz_field_at<26>(fields)); break; } [[fallthrough]];
      case 27: if constexpr (27 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<27>(fields)); else result = visitor(glz_field_at<27>(fields)); break; } [[fallthrough]];
      case 28: if constexpr (28 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<28>(fields)); else result = visitor(glz_field_at<28>(fields)); break; } [[fallthrough]];
      case 29: if constexpr (29 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<29>(fields)); else result = visitor(glz_field_at<29>(fields)); break; } [[fallthrough]];
      case 30: if constexpr (30 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<30>(fields)); else result = visitor(glz_field_at<30>(fields)); break; } [[fallthrough]];
      case 31: if constexpr (31 < sz) { if constexpr (std::same_as<visitor_t, void>) visitor(glz_field_at<31>(fields)); else result = visitor(glz_field_at<31>(fields)); break; } [[fallthrough]];
        default: break;
      }
      if (field_index >= 32) {
        [&]<std::size_t... I>(std::index_sequence<I...>) {
          auto try_index = [&]<std::size_t Idx>() -> bool {
            if (field_index == Idx) {
              if constexpr (std::same_as<visitor_t, void>) {
                visitor(glz_field_at<Idx>(fields));
              } else {
                result = visitor(glz_field_at<Idx>(fields));
              }
              return true;
            }
            return false;
          };
          (void)(try_index.template operator()<I>() || ...);
        }(std::make_index_sequence<sz>{});
      }
      return result;
    }
  }

  /**
   * @brief 末端ノードの処理：パス全体をキーとしてフィールドを探索しvisitorを適用
   * @param hint コンパイル時解決済みフィールドインデックス（UINT32_MAX で線形探索）
   */
  template <class V, class F>
  static auto process_terminal_node(V const& v, std::string_view path, F&& visitor, std::uint32_t hint = UINT32_MAX) -> std::expected<void, error_ctx> {
    if constexpr (ct_glz_reflectable<V>) {
      constexpr auto sz = static_cast<std::size_t>(glz::reflect<V>::size);
      if constexpr (sz > 0) {
        /** ヒントが有効なら名前検証のみで O(1) アクセス */
        if (hint < sz && std::string_view{glz::reflect<V>::keys[hint]} == path) {
          return visit_field_by_index(v, hint, std::forward<F>(visitor));
        }
        auto           fields = glz_prepare_fields(v);
        using visitor_r       = decltype(visitor(glz_field_at<0>(fields)));
        if constexpr (std::same_as<visitor_r, void>) {
          [&]<std::size_t... I>(std::index_sequence<I...>) {
            auto try_one = [&]<std::size_t Idx>() -> bool {
              if (std::string_view{glz::reflect<V>::keys[Idx]} == path) {
                visitor(glz_field_at<Idx>(fields));
                return true;
              }
              return false;
            };
            (void)(try_one.template operator()<I>() || ...);
          }(std::make_index_sequence<sz>{});
        } else {
          std::expected<void, error_ctx> result{};
          bool found = false;
          [&]<std::size_t... I>(std::index_sequence<I...>) {
            auto try_one = [&]<std::size_t Idx>() -> bool {
              if (!result) return true;
              if (found) return true;
              if (std::string_view{glz::reflect<V>::keys[Idx]} == path) {
                result = visitor(glz_field_at<Idx>(fields));
                found = true;
                return true;
              }
              return false;
            };
            (void)(try_one.template operator()<I>() || ...);
          }(std::make_index_sequence<sz>{});
          return result;
        }
      }
    }
    return {};
  }

  /**
   * @brief 配列インデックスアクセスの処理
   */
  template <class FT, class F>
  static auto process_vector_index_access(FT const& field, std::string_view rest_path, std::size_t idx_dot, std::string_view idx_str, F&& visitor) -> std::expected<void, error_ctx> {
    if (!idx_str.empty() && idx_str.find_first_not_of("0123456789") == std::string_view::npos) {
      std::size_t idx = 0;
      auto [ptr, ec] = std::from_chars(idx_str.data(), idx_str.data() + idx_str.size(), idx);
      if (ec == std::errc{} && idx < field.size()) {
        auto const& elem = field[idx];
        using ET = std::remove_cvref_t<decltype(elem)>;
        using visitor_r = decltype(visitor(elem));
        
        if (idx_dot == std::string_view::npos) {
          if constexpr (std::same_as<visitor_r, void>) {
            visitor(elem);
            return {};
          } else {
            return visitor(elem);
          }
        } else if constexpr (ct_glz_reflectable<ET>) {
          return resolve_nested_path(elem, rest_path.substr(idx_dot + 1), std::forward<F>(visitor));
        }
      }
    }
    return {};
  }

  /**
   * @brief 中間ノードの処理：最初のキーでフィールドを検索し、残りのパスで再帰
   * @param hints 階層別フィールドインデックスヒント / depth 現在の階層
   */
  template <class V, class F>
  static auto process_intermediate_node(V const& v, std::string_view first_key, std::string_view rest_path, F&& visitor,
                                        std::span<std::uint32_t const> hints = {}, std::size_t depth = 0) -> std::expected<void, error_ctx> {
    if constexpr (ct_glz_reflectable<V>) {
      constexpr auto sz = static_cast<std::size_t>(glz::reflect<V>::size);
      if constexpr (sz > 0) {
        /** 発見したフィールドに対する再帰処理（O(1) パスと線形パスで共用） */
        auto descend = [&](auto const& field) -> std::expected<void, error_ctx> {
          using FT = std::remove_cvref_t<decltype(field)>;
          if constexpr (ct_glz_reflectable<FT>) {
            return resolve_nested_path(field, rest_path, std::forward<F>(visitor), hints, depth + 1);
          } else if constexpr (ct_is_vector_like<FT>) {
            auto idx_dot = rest_path.find('.');
            auto idx_str = rest_path.substr(0, idx_dot);
            return process_vector_index_access(field, rest_path, idx_dot, idx_str, std::forward<F>(visitor));
          } else {
            return {};
          }
        };
        /** ヒントが有効なら名前検証のみで O(1) アクセス */
        auto const hint = depth < hints.size() ? hints[depth] : UINT32_MAX;
        if (hint < sz && std::string_view{glz::reflect<V>::keys[hint]} == first_key) {
          return visit_field_by_index(v, hint, descend);
        }
        auto           fields = glz_prepare_fields(v);
        using visitor_r       = decltype(visitor(glz_field_at<0>(fields)));

        if constexpr (std::same_as<visitor_r, void>) {
          [&]<std::size_t... I>(std::index_sequence<I...>) {
            auto try_one = [&]<std::size_t Idx>() -> bool {
              if (std::string_view{glz::reflect<V>::keys[Idx]} == first_key) {
                (void)descend(glz_field_at<Idx>(fields));
                return true;
              }
              return false;
            };
            (void)(try_one.template operator()<I>() || ...);
          }(std::make_index_sequence<sz>{});
        } else {
          std::expected<void, error_ctx> result{};
          bool found = false;
          [&]<std::size_t... I>(std::index_sequence<I...>) {
            auto try_one = [&]<std::size_t Idx>() -> bool {
              if (!result) return true;
              if (found) return true;
              if (std::string_view{glz::reflect<V>::keys[Idx]} == first_key) {
                result = descend(glz_field_at<Idx>(fields));
                found = true;
                return true;
              }
              return false;
            };
            (void)(try_one.template operator()<I>() || ...);
          }(std::make_index_sequence<sz>{});
          return result;
        }
      }
    }
    return {};
  }

  /**
   * @brief ネストされたドット区切りパスを再帰的に解決し visitor を呼び出す
   * @tparam V 現在のフィールドの型
   * @tparam F visitor の型
   * @param v 現在の値
   * @param path ドット区切りのパス文字列（例: "founder.address.city"）
   * @param visitor 各フィールドに対して呼ばれるコールバック
   * @param hints コンパイル時解決済みの階層別フィールドインデックス（名前検証付きで使用）
   * @param depth 現在の階層（hints の添字）
   * @return std::expected<void, error_ctx> エラー発生時に unexpected を返す
   * @details パスを最初のキーと残りのパスに分割し、最初のキーでフィールドを検索してから
   *          残りのパスで再帰する。Glaze のコンパイル時リフレクションにより
   *          フィールド名の比較を展開する。
   */
template <class V, class F>
static auto resolve_nested_path(V const& v, std::string_view path, F&& visitor,
                                std::span<std::uint32_t const> hints = {}, std::size_t depth = 0) -> std::expected<void, error_ctx> {
  /** ドットの位置で分割: 末端に達したか判定 */
  auto dot_pos = path.find('.');
  if (dot_pos == std::string_view::npos) {
    /** 末端: パス全体をキーとして一致するフィールドを探し visitor を適用 */
    return process_terminal_node(v, path, std::forward<F>(visitor), depth < hints.size() ? hints[depth] : UINT32_MAX);
  }

  /** 中間ノード: 最初のキーを取得し、残りのパスで再帰 */
  auto first_key = path.substr(0, dot_pos);
  auto rest_path = path.substr(dot_pos + 1);
  return process_intermediate_node(v, first_key, rest_path, std::forward<F>(visitor), hints, depth);
}

/**
 * @brief 指定されたキーでフィールドを検索し visitor を呼び出す
 * @tparam V 検索対象の型
 * @tparam F visitor の型
 * @param v 検索対象の値
 * @param key フィールド名またはドット区切りパス
 * @param field_index プリコンパイルされたフィールドインデックス（不明なら UINT32_MAX）
 * @param visitor 発見時に呼ばれるコールバック
 * @return std::expected<void, error_ctx> エラー伝搬用
 * @details field_index が有効なら O(1) アクセス、そうでなければ線形探索を行う。
 *          キーにドットが含まれる場合は resolve_nested_path に委譲する。
 */
template <class V, class F>
static auto for_each_field(V const& v, std::string_view key, std::uint32_t field_index, bool has_dot, F&& visitor,
                           std::span<std::uint32_t const> path_hints = {}) -> std::expected<void, error_ctx> {
  if constexpr (forward_iterable<V>) {
    if (key == ".") {
      if constexpr (std::same_as<decltype(visitor(v)), void>) {
        visitor(v);
        return {};
      } else {
        return visitor(v);
      }
    }
    return {};
  }

  /** ネストパスが含まれている場合は再帰解決に委譲（階層別インデックスヒント付き） */
  if (has_dot) {
    return resolve_nested_path(v, key, std::forward<F>(visitor), path_hints);
  }

  if constexpr (runtime_field_accessible<V>) {
    auto val = v.find(key);
    if constexpr (std::same_as<decltype(visitor(val)), void>) {
      visitor(val);
      return {};
    } else {
      return visitor(val);
    }
  } else if constexpr (ct_glz_reflectable<V>) {
    constexpr auto sz = static_cast<std::size_t>(glz::reflect<V>::size);
    if constexpr (sz == 0) {
      if constexpr (requires(F& f, int const& dummy) {
        { f(dummy) } -> std::same_as<void>;
      }) {
        if (!key.empty() && !key.starts_with('@')) {
          return std::unexpected(error_ctx{.ec = error_code::unknown_key});
        }
      }
      return {};
    } else {
      if (field_index != UINT32_MAX && field_index < sz && std::string_view{glz::reflect<V>::keys[field_index]} == key) {
        return visit_field_by_index(v, field_index, std::forward<F>(visitor));
      }
      auto       fields = glz_prepare_fields(v);
      using visitor_t   = decltype(visitor(glz_field_at<0>(fields)));

      /**
       * フォールバック: フィールド数の少ない構造は線形探索が速い。
       */
      if constexpr (std::same_as<visitor_t, void>) {
        bool found = false;
        [&]<std::size_t... I>(std::index_sequence<I...>) {
          auto try_one = [&]<std::size_t Idx>() -> bool {
            if (std::string_view{glz::reflect<V>::keys[Idx]} == key) {
              visitor(glz_field_at<Idx>(fields));
              found = true;
              return true;
            }
            return false;
          };
          (void)(try_one.template operator()<I>() || ...);
        }(std::make_index_sequence<sz>{});
        if (!found && !key.empty() && !key.starts_with('@'))
          return std::unexpected(error_ctx{.ec = error_code::unknown_key});
        return {};
      } else {
        std::expected<void, error_ctx> result{};
        bool found = false;
        [&]<std::size_t... I>(std::index_sequence<I...>) {
          auto try_one = [&]<std::size_t Idx>() -> bool {
            if (!result) return true;
            if (found) return true;
            if (std::string_view{glz::reflect<V>::keys[Idx]} == key) {
              result = visitor(glz_field_at<Idx>(fields));
              found = true;
              return true;
            }
            return false;
          };
          (void)(try_one.template operator()<I>() || ...);
        }(std::make_index_sequence<sz>{});
        return result;
      }
    }
  }
  return {};
}

  /** @brief bc_var_ref からヒント込みで for_each_field を呼ぶ簡易ラッパ
   *  @details 非ドット参照（大多数）では path_indices のロードを行わず、
   *           従来と同一のコードパスを維持する。 */
  template <class V, class F>
  static auto for_each_field_ref(V const& v, bc_var_ref const& ref, F&& visitor) -> std::expected<void, error_ctx> {
    return for_each_field(v, ref.key, ref.field_index, ref.has_dot, std::forward<F>(visitor),
                          std::span<std::uint32_t const>{ref.path_indices.data(), ref.path_hint_len});
  }

  /** @brief root_fallback 参照をルート型から解決する（現在コンテキストで解決不能なキーのフォールバック）
   *  @details コンパイル時に現在コンテキスト（既知型）に存在しないことが保証されているため、
   *           呼び出し側は要素型の走査をスキップしてこの関数を先に試せる。
   *           root_fallback が未設定なら何もせず false を返す（ホットパスに影響なし）。 */
  template <class F>
  static bool for_each_root_field_ref(bc_executor const& ex, bc_var_ref const& ref, F&& visitor) {
    if (ref.root_fallback == root_fb_none) {
      return false;
    }
    bool found = false;
    (void)for_each_field_ref(ex.root_value_, ref, [&](auto const& field) {
      found = true;
      visitor(field);
    });
    return found;
  }

  /**
   * @brief フィールドの値を出力バッファに追記する
   * @param field 出力対象のフィールド
   * @param raw HTMLエスケープを行わない場合は true
   * @details 型に応じて適切なシリアライズを行う:
   *          - bool → "true" / "false"
   *          - std::string / std::string_view → raw フラグに応じてエスケープ有無
   *          - 算術型 → std::to_chars による高速変換
   *          - enum → serialize_enum (enchantum)
   *          - カスタムstruct → serializable_v<FT> なら serialize_value、ct_glz_reflectable なら glz::write_json
   */
  /** @brief フィールド値を指定バッファに追記する（束縛リゾルバ兼用の静的版）
   *
   *  @note ct_exec.hpp のコンパイル時アンロール実行器からも再利用するため public。
   */
 public:
   /** @brief NTTP dot パス用の公開ラッパ（ct_exec.hpp から利用） */
   template <class V, class F>
   static auto ct_for_each_field(V const& v, std::string_view key, F&& visitor) -> std::expected<void, error_ctx> {
     return for_each_field(v, key, UINT32_MAX, true, std::forward<F>(visitor), {});
   }

   template <class Buffer>
   static bool emit_value_static(Buffer& out, auto const& field, bool raw) {
    using FT = std::remove_cvref_t<decltype(field)>;
    if constexpr (std::same_as<FT, bool>) {
      if (field) {
        if (!hot_append(out, "true", 4)) return false;
      } else {
        if (!hot_append(out, "false", 5)) return false;
      }
    } else if constexpr (std::same_as<FT, std::string> || std::same_as<FT, std::string_view> || char_pointer_v<FT>) {
      auto sv = to_sv(field);
      if (raw) {
        if (!hot_append(out, sv.data(), sv.size())) return false;
      } else {
        if (!html_escape_into(out, sv)) return false;
      }
    } else if constexpr (std::is_enum_v<FT>) {
      if (!serialize_enum(out, field, raw)) return false;
    } else if constexpr (is_chrono_time_point_v<FT>) {
      serialize_chrono(out, field);
    } else if constexpr (std::is_arithmetic_v<FT> && !std::same_as<FT, bool>) {
      if constexpr (std::floating_point<FT>) {
        std::array<char, glz::zmij::double_buffer_size> buf;
        auto end = glz::to_chars(buf.data(), field);
        if (!hot_append(out, buf.data(), static_cast<std::size_t>(end - buf.data()))) return false;
      } else {
        std::array<char, 32> buf;
        auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), field);
        if (ec == std::errc{}) {
          auto const n = static_cast<std::size_t>(ptr - buf.data());
          if (!hot_append(out, buf.data(), n)) return false;
        }
      }
    } else if constexpr (is_std_optional_v<FT>) {
      if (field.has_value()) {
        if (!emit_value_static(out, *field, raw)) return false;
      }
    } else if constexpr (serializable_v<FT>) {
      if (raw) {
        serialize_value(out, field);
      } else {
        std::string scratch;
        serialize_value(scratch, field);
        if (!html_escape_into(out, scratch)) return false;
      }
    } else if constexpr (ct_glz_reflectable<FT> && glz::write_supported<FT, glz::JSON>) {
      if constexpr (std::same_as<Buffer, std::string>) {
        if (raw) {
          std::string scratch;
          (void)glz::write_json(field, scratch);
          if (!hot_append(out, scratch)) return false;
        } else {
          std::string scratch;
          (void)glz::write_json(field, scratch);
          if (!html_escape_into(out, scratch)) return false;
        }
      } else {
        std::string scratch;
        (void)glz::write_json(field, scratch);
        if (raw) {
          if (!hot_append(out, scratch)) return false;
        } else {
          if (!html_escape_into(out, scratch)) return false;
        }
      }
    }
    return true;
}
  bool emit_var_value(auto const& field, bool raw) { return emit_value_static(out_, field, raw); }

  /** @brief 数値を出力バッファに追記する共通ヘルパ */
  template <class Buffer>
  static bool append_number(Buffer& out, std::uint32_t v) {
    std::array<char, 16> buf;
    auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), v);
    if (ec == std::errc{}) {
      if (!hot_append(out, buf.data(), static_cast<std::size_t>(ptr - buf.data()))) return false;
    }
    return true;
  }

  /** @brief loop.parent.* 変数の解決。解決できれば true を返す（kind はコンパイル時分類済み） */
  static bool resolve_loop_parent_var(bc_executor const& ex, special_var_kind kind, bool raw) {
    // 呼び出し側で ref.is_loop_parent により事前ゲート済み。文字列比較は不要。
    if (!ex.loop_) return false;
    auto parent = ex.loop_->parent;
    if (!parent) return false;
    switch (kind) {
    case special_var_kind::lp_index:
      append_number(ex.out_, parent->index);
      return true;
    case special_var_kind::lp_index1:
      append_number(ex.out_, parent->index + 1);
      return true;
    case special_var_kind::lp_size:
      append_number(ex.out_, parent->count);
      return true;
    case special_var_kind::lp_is_first:
      if (!hot_append(ex.out_, parent->index == 0 ? "true" : "false")) return false;
      return true;
    case special_var_kind::lp_is_last:
      if (!hot_append(ex.out_, (parent->index + 1 == parent->count) ? "true" : "false")) return false;
      return true;
    case special_var_kind::lp_is_even:
      if (!hot_append(ex.out_, (parent->index % 2 == 0) ? "true" : "false")) return false;
      return true;
    case special_var_kind::lp_is_odd:
      if (!hot_append(ex.out_, (parent->index % 2 == 1) ? "true" : "false")) return false;
      return true;
    case special_var_kind::lp_key:
      if (!parent->key.empty()) {
        if (raw) { if (!hot_append(ex.out_, parent->key)) return false; } else { if (!html_escape_into(ex.out_, parent->key)) return false; }
      }
      return true;
    default:
      return false;
    }
  }

  /** @brief 現在ループの loop.* 変数の解決。解決できれば true を返す（kind はコンパイル時分類済み） */
  static bool resolve_loop_var(bc_executor const& ex, special_var_kind kind, bool raw) {
    if (!ex.loop_) return false;
    auto lp = ex.loop_;
    switch (kind) {
    case special_var_kind::loop_index:
      append_number(ex.out_, lp->index);
      return true;
    case special_var_kind::loop_index1:
      append_number(ex.out_, lp->index + 1);
      return true;
    case special_var_kind::loop_size:
      append_number(ex.out_, lp->count);
      return true;
    case special_var_kind::loop_is_first:
      if (!hot_append(ex.out_, lp->index == 0 ? "true" : "false")) return false;
      return true;
    case special_var_kind::loop_is_last:
      if (!hot_append(ex.out_, (lp->index + 1 == lp->count) ? "true" : "false")) return false;
      return true;
    case special_var_kind::loop_is_even:
      if (!hot_append(ex.out_, (lp->index % 2 == 0) ? "true" : "false")) return false;
      return true;
    case special_var_kind::loop_is_odd:
      if (!hot_append(ex.out_, (lp->index % 2 == 1) ? "true" : "false")) return false;
      return true;
    case special_var_kind::loop_key:
      if (!lp->key.empty()) {
        if (raw) { if (!hot_append(ex.out_, lp->key)) return false; } else { if (!html_escape_into(ex.out_, lp->key)) return false; }
      } else {
        append_number(ex.out_, lp->index);
      }
      return true;
    default:
      return false;
    }
  }

  /** @brief loop / loop.parent メタ変数の出力をコンパイル時分類に応じて解決する */
  static bool resolve_loop_special(bc_executor const& ex, bc_var_ref const& ref, bool raw) {
    if (ref.is_explicit_root) return false;
    return ref.is_loop_parent ? resolve_loop_parent_var(ex, ref.special, raw)
                              : resolve_loop_var(ex, ref.special, raw);
  }

  /**
   * @brief 変数参照の truthiness を評価する共通実装
   * @details special kind のコンパイル時分類により this / loop.* / loop.parent.* を
   *          整数比較のみで判定する。通常キーはフィールド走査＋ループ束縛フォールバック。
   */
  static std::expected<bool, error_ctx> eval_var_truthy(bc_executor const& ex, bc_var_ref const& ref, std::size_t pc = 0) {
    /** .size 参照（{{#if items.size}}）: base のサイズが非ゼロなら真 */
    if (ref.is_size_ref) {
      std::uint64_t sz = 0;
      auto r = resolve_size_ref_value(ex, ref, [&](std::uint64_t v) { sz = v; }, pc);
      if (!r) return std::unexpected(r.error());
      return *r && sz != 0;
    }

    /** 明示 root.X はルート型のみを走査し、特殊ループ値・値側・束縛へフォールバックしない */
    if (ref.root_fallback == root_fb_proven && ref.is_explicit_root) {
      bool result = false;
      bool found  = false;
      auto eval_root = [&](auto const& field) {
        using FT = std::remove_cvref_t<decltype(field)>;
        if constexpr (std::same_as<FT, bool>) { result = field; }
        else if constexpr (ct_is_vector_like<FT>) { result = !field.empty(); }
        else if constexpr (std::same_as<FT, std::string> || std::same_as<FT, std::string_view> || char_pointer_v<FT>) { result = !to_sv(field).empty(); }
        else if constexpr (std::is_arithmetic_v<FT>) { result = (field != 0); }
        else if constexpr (std::is_enum_v<FT>) { result = (static_cast<std::underlying_type_t<FT>>(field) != 0); }
        else if constexpr (is_std_optional_v<FT>) { result = field.has_value(); }
        else if constexpr (ct_is_map_like<FT>) { result = !field.empty(); }
        else if constexpr (ct_is_set_like<FT>) { result = !field.empty(); }
        else if constexpr (single_pass_range<FT>) {
          if constexpr (requires { field.empty(); }) { result = !field.empty(); }
          else if constexpr (requires { field.size(); }) { result = (field.size() != 0); }
          else { result = (field.begin() != field.end()); }
        }
        found = true;
      };
      (void)for_each_root_field_ref(ex, ref, eval_root);
      return found ? result : false;
    }

    auto* lp0 = ex.loop_;
    switch (ref.special) {
    case special_var_kind::this_:
      if (lp0 && lp0->binding_truthy) {
        if (auto bt = lp0->binding_truthy(lp0->binding_elem, std::string_view{}); bt.has_value()) {
          return *bt;
        }
      }
      return false;
    case special_var_kind::loop_index:    return lp0 && lp0->index != 0;
    case special_var_kind::loop_index1:   return lp0 != nullptr;
    case special_var_kind::loop_size:     return lp0 && lp0->count != 0;
    case special_var_kind::loop_is_first: return lp0 && lp0->index == 0;
    case special_var_kind::loop_is_last:  return lp0 && lp0->index + 1 == lp0->count;
    case special_var_kind::loop_is_even:  return lp0 && lp0->index % 2 == 0;
    case special_var_kind::loop_is_odd:   return lp0 && lp0->index % 2 == 1;
    case special_var_kind::loop_key:      return lp0 && !lp0->key.empty();
    case special_var_kind::lp_index:      return lp0 && lp0->parent && lp0->parent->index != 0;
    case special_var_kind::lp_index1:     return lp0 && lp0->parent != nullptr;
    case special_var_kind::lp_size:       return lp0 && lp0->parent && lp0->parent->count != 0;
    case special_var_kind::lp_is_first:   return lp0 && lp0->parent && lp0->parent->index == 0;
    case special_var_kind::lp_is_last:    return lp0 && lp0->parent && lp0->parent->index + 1 == lp0->parent->count;
    case special_var_kind::lp_is_even:    return lp0 && lp0->parent && lp0->parent->index % 2 == 0;
    case special_var_kind::lp_is_odd:     return lp0 && lp0->parent && lp0->parent->index % 2 == 1;
    case special_var_kind::lp_key:        return lp0 && lp0->parent && !lp0->parent->key.empty();
    case special_var_kind::loop_unknown:
    case special_var_kind::lp_unknown:
      /** 未知の loop.* / loop.parent.* メンバー: 実在フィールド（value/root のドットパス）として解決する
       *  （do_section の loop.parent.* フォールバックと同じ規則）。走査は special none と同じ。 */
      break;
    case special_var_kind::none:
    default:
      break;
    }
    bool result = false;
    bool found  = false;
    auto eval_field = [&](auto const& field) {
      using FT = std::remove_cvref_t<decltype(field)>;
      if constexpr (std::same_as<FT, bool>) { result = field; }
      else if constexpr (ct_is_vector_like<FT>) { result = !field.empty(); }
      else if constexpr (std::same_as<FT, std::string> || std::same_as<FT, std::string_view> || char_pointer_v<FT>) { result = !to_sv(field).empty(); }
      else if constexpr (std::is_arithmetic_v<FT>) { result = (field != 0); }
      else if constexpr (std::is_enum_v<FT>) { result = (static_cast<std::underlying_type_t<FT>>(field) != 0); }
      else if constexpr (is_std_optional_v<FT>) { result = field.has_value(); }
      else if constexpr (ct_is_map_like<FT>) { result = !field.empty(); }
      else if constexpr (ct_is_set_like<FT>) { result = !field.empty(); }
      else if constexpr (single_pass_range<FT>) {
        if constexpr (requires { field.empty(); }) { result = !field.empty(); }
        else if constexpr (requires { field.size(); }) { result = (field.size() != 0); }
        else { result = (field.begin() != field.end()); }
      }
      found = true;
    };
    /** 明示 root.X はルート型のみを走査し、値側・束縛へフォールバックしない */
    if (ref.root_fallback == root_fb_proven && ref.is_explicit_root) {
      (void)for_each_root_field_ref(ex, ref, eval_field);
      return found ? result : false;
    }
    auto try_binding_truthy = [&]() -> std::optional<bool> {
      for (auto* lp = ex.loop_; lp; lp = lp->parent) {
        if (lp->binding_truthy && (ref.key == lp->binding_name ||
            (ref.key.starts_with(lp->binding_name) && ref.key.size() > lp->binding_name.size() &&
             ref.key[lp->binding_name.size()] == '.'))) {
          std::string_view sub = (ref.key == lp->binding_name)
                                     ? std::string_view{}
                                     : std::string_view{ref.key.data() + lp->binding_name.size() + 1,
                                                        ref.key.size() - lp->binding_name.size() - 1};
          if (auto bt = lp->binding_truthy(lp->binding_elem, sub); bt.has_value()) {
            return *bt;
          }
        }
      }
      return std::nullopt;
    };
    if (ref.binding_first && ref.special == special_var_kind::none) {
      if (auto bt = try_binding_truthy(); bt.has_value()) {
        return *bt;
      }
    }
    /** root. 明示 / コンパイル時実証済みはルート側を優先（要素フィールドで影にならない）。
     *  束縛名と一致する参照は binding_first 確定時に上で解決済み。 */
    if (!ref.binding_first && ref.root_fallback == root_fb_proven && for_each_root_field_ref(ex, ref, eval_field)) {
      return result;
    }
    (void)for_each_field_ref(ex.value(), ref, eval_field);
    if (found) return result;
    if (ref.special == special_var_kind::none) {
      if (auto bt = try_binding_truthy(); bt.has_value()) {
        return *bt;
      }
    }
    if (for_each_root_field_ref(ex, ref, eval_field)) {
      return result;
    }
    return false;
  }

  /** @brief ループ内束縛の型消去リゾルバ: 現在要素を key に従って出力する */
  template <class ElemT>
  static bool resolve_binding_var(std::string& out, std::string_view key, bool raw, void const* elem, std::string_view binding_name, std::uint32_t sub_field_index) {
    std::string_view sub = (key == binding_name)
                               ? std::string_view{}
                               : std::string_view{key.data() + binding_name.size() + 1,
                                                  key.size() - binding_name.size() - 1};
    auto const& e = *static_cast<ElemT const*>(elem);
    if constexpr (ct_glz_reflectable<ElemT>) {
      if (sub.empty()) {
        /** 現在要素そのもの（{{#items}}{{items}}）。emit_this と同一規則:
         *  スカラーは serialize_value、reflectable 構造体は JSON で描画する */
        if constexpr (serializable_v<ElemT>) {
          serialize_value(out, e);
        } else if constexpr (ct_glz_reflectable<ElemT> && glz::write_supported<ElemT, glz::JSON>) {
          /** {{this}} と同一規則: JSON 描画は HTML エスケープする */
          std::string scratch;
          (void)glz::write_json(e, scratch);
          (void)html_escape_into(out, scratch);
        }
        return true;
      }
      bool found = false;
      (void)for_each_field(e, sub, sub_field_index, sub.find('.') != std::string_view::npos,
        [&](auto const& f) { emit_value_static(out, f, raw); found = true; });
      return found;
    } else {
      if (!sub.empty()) return false;
      emit_value_static(out, e, raw);
      return true;
    }
  }

  /** @brief ループ内束縛の型消去リゾルバ: 現在要素の真偽を評価する（未発見時は nullopt） */
  template <class ElemT>
  static std::optional<bool> eval_binding_truthy(void const* elem, std::string_view sub) {
    auto const& e = *static_cast<ElemT const*>(elem);
    auto eval_one = [](auto const& f) -> bool {
      using FT = std::remove_cvref_t<decltype(f)>;
      if constexpr (std::same_as<FT, bool>) return f;
      else if constexpr (ct_is_vector_like<FT>) return !f.empty();
      else if constexpr (std::same_as<FT, std::string> || std::same_as<FT, std::string_view> || char_pointer_v<FT>) return !to_sv(f).empty();
      else if constexpr (std::is_arithmetic_v<FT>) return (f != 0);
      else if constexpr (std::is_enum_v<FT>) return (static_cast<std::underlying_type_t<FT>>(f) != 0);
      else if constexpr (is_std_optional_v<FT>) return f.has_value();
      else if constexpr (ct_is_map_like<FT> || ct_is_set_like<FT>) return !f.empty();
      else if constexpr (forward_iterable<FT>) {
        if constexpr (requires { f.empty(); }) return !f.empty();
        else if constexpr (requires { f.size(); }) return f.size() != 0;
        else return f.begin() != f.end();
      }
      else return true;
    };
    if (sub.empty()) return eval_one(e);
    if constexpr (ct_glz_reflectable<ElemT>) {
      std::optional<bool> res;
      (void)for_each_field(e, sub, UINT32_MAX, sub.find('.') != std::string_view::npos, [&](auto const& f) {
        res = eval_one(f);
      });
      return res;
    } else {
      return std::nullopt;
    }
  }

  /** @brief ループ内束縛の型消去リゾルバ: 現在要素（のサブパス）のサイズを返す（.size 束縛参照用、未発見時は nullopt） */
  template <class ElemT>
  static std::expected<std::optional<std::uint64_t>, error_ctx> resolve_binding_size(void const* elem, std::string_view key, std::string_view binding_name, std::uint32_t sub_field_index) {
    std::string_view sub = (key == binding_name)
                               ? std::string_view{}
                               : std::string_view{key.data() + binding_name.size() + 1,
                                                  key.size() - binding_name.size() - 1};
    auto const& e = *static_cast<ElemT const*>(elem);
    auto reject_single_pass = [](auto const& field) -> std::optional<error_ctx> {
      using FT = std::remove_cvref_t<decltype(field)>;
      if constexpr (single_pass_range<FT> && !requires { field.size(); }) {
        return error_ctx{.ec = error_code::type_mismatch,
                         .custom_error_message = "single-pass range without size() does not support .size"};
      } else {
        return std::nullopt;
      }
    };
    if (sub.empty()) {
      if (auto err = reject_single_pass(e)) return std::unexpected(*err);
      return std::optional<std::uint64_t>{size_of_field(e)};
    }
    if constexpr (ct_glz_reflectable<ElemT>) {
      std::optional<std::uint64_t> sz;
      std::optional<error_ctx> unsupported;
      (void)for_each_field(e, sub, sub_field_index, sub.find('.') != std::string_view::npos, [&](auto const& f) {
        if (auto err = reject_single_pass(f)) {
          unsupported = err;
        } else {
          sz = size_of_field(f);
        }
      });
      if (unsupported) return std::unexpected(*unsupported);
      return sz;
    }
    return std::optional<std::uint64_t>{};
  }

  /** @brief フィルタ入力用に任意のフィールド値を文字列へシリアライズする共通ヘルパ */
  template <class FT>
  static std::expected<void, error_ctx> serialize_for_filter(
      std::string& filtered, FT const& field, bool use_json, bool use_chrono_format, std::string_view chrono_fmt) {
    using FTV = std::remove_cvref_t<FT>;
    if (use_json) {
      json_serialize_value(filtered, field);
    } else if constexpr (is_chrono_time_point_v<FTV>) {
      if (use_chrono_format) {
        serialize_chrono(filtered, field, chrono_fmt);
      } else {
        serialize_chrono(filtered, field);
      }
    } else if constexpr (std::is_arithmetic_v<FTV> && !std::same_as<FTV, bool>) {
      if (use_chrono_format) {
        return serialize_formatted(filtered, field, chrono_fmt);
      }
      serialize_value(filtered, field);
    } else if constexpr (std::same_as<FTV, std::string> || std::same_as<FTV, std::string_view> || char_pointer_v<FTV>) {
      auto sv = to_sv(field);
      if (use_chrono_format) {
        return serialize_formatted(filtered, sv, chrono_fmt);
      }
      serialize_value(filtered, sv);
    } else if constexpr (is_std_optional_v<FTV>) {
      if (field.has_value()) {
        using inner_t = std::remove_cvref_t<decltype(*field)>;
        if constexpr (is_chrono_time_point_v<inner_t>) {
          if (use_chrono_format) {
            serialize_chrono(filtered, *field, chrono_fmt);
          } else {
            serialize_chrono(filtered, *field);
          }
        } else if constexpr (std::is_arithmetic_v<inner_t> && !std::same_as<inner_t, bool>) {
          if (use_chrono_format) {
            return serialize_formatted(filtered, *field, chrono_fmt);
          }
          serialize_value(filtered, *field);
        } else if constexpr (std::same_as<inner_t, std::string> || std::same_as<inner_t, std::string_view> ||
                             char_pointer_v<inner_t>) {
          auto sv = to_sv(*field);
          if (use_chrono_format) {
            return serialize_formatted(filtered, sv, chrono_fmt);
          }
          serialize_value(filtered, sv);
        } else {
          serialize_value(filtered, *field);
        }
      }
    } else if constexpr (serializable_v<FTV>) {
      serialize_value(filtered, field);
    } else if constexpr (ct_glz_reflectable<FTV> && glz::write_supported<FTV, glz::JSON>) {
      (void)glz::write_json(field, filtered);
    }
    return {};
  }

  /** @brief フィルタ入力用の共通 visitor（do_resolve_filtered とループ束縛解決でテンプレート実体化を共有） */
  struct filter_visitor {
    std::string&     filtered;
    bool             use_json;
    bool             use_chrono_format;
    std::string_view chrono_fmt;
    bool&            found;

    template <class FieldT>
    std::expected<void, error_ctx> operator()(FieldT const& field) const {
      found = true;
      return serialize_for_filter(filtered, field, use_json, use_chrono_format, chrono_fmt);
    }
  };

 public:
  /** @brief ループ内束縛の型消去リゾルバ: フィルタ入力用に現在要素（のサブパス）をシリアライズする */
  INJAMM_NOINLINE static std::expected<bool, error_ctx> resolve_binding_filtered(
      std::string& out, std::string_view key, void const* elem, std::string_view binding_name,
      std::uint32_t sub_field_index, bool use_json, bool use_chrono_format, std::string_view chrono_fmt)
      requires std::same_as<Sink, std::string> {
    std::string_view sub = (key == binding_name)
                               ? std::string_view{}
                               : std::string_view{key.data() + binding_name.size() + 1,
                                                  key.size() - binding_name.size() - 1};
    auto const& e = *static_cast<T const*>(elem);
    if (sub.empty()) {
      auto r = serialize_for_filter(out, e, use_json, use_chrono_format, chrono_fmt);
      if (!r) return std::unexpected(r.error());
      return true;
    }
    if constexpr (ct_glz_reflectable<T>) {
      bool found = false;
      filter_visitor visitor{out, use_json, use_chrono_format, chrono_fmt, found};
      auto r = for_each_field(e, sub, sub_field_index, sub.find('.') != std::string_view::npos, visitor);
      if (!r && r.error().ec != error_code::unknown_key) return std::unexpected(r.error());
      return found;
    }
    return false;
  }

 private:

  /** @brief ループスコープの束縛を探索し、key が配列名に一致すればフィルタ入力バッファへ書き込む */
  static std::expected<bool, error_ctx> try_resolve_loop_binding_filtered(
      bc_executor const& ex, bc_var_ref const& ref, std::string& filtered,
      bool use_json, bool use_chrono_format, std::string_view chrono_fmt) {
    for (auto* lp = ex.loop_; lp; lp = lp->parent) {
      if (!lp->binding_filter_resolve) continue;
      if (ref.key == lp->binding_name ||
          (ref.key.starts_with(lp->binding_name) && ref.key.size() > lp->binding_name.size() &&
           ref.key[lp->binding_name.size()] == '.')) {
        auto r = lp->binding_filter_resolve(filtered, ref.key, lp->binding_elem, lp->binding_name,
                                            ref.field_index, use_json, use_chrono_format, chrono_fmt);
        if (!r) return std::unexpected(r.error());
        if (*r) return true;
      }
    }
    return false;
  }

  /** @brief ループスコープの束縛を探索し、key が配列名に一致すれば真偽評価する（do_inverted 共用） */
  static bool try_resolve_loop_binding_truthy(bc_executor const& ex, bc_var_ref const& ref, bool& entered, bool& empty) {
    for (auto* lp = ex.loop_; lp; lp = lp->parent) {
      if (!lp->binding_truthy) continue;
      if (ref.key == lp->binding_name ||
          (ref.key.starts_with(lp->binding_name) && ref.key.size() > lp->binding_name.size() &&
           ref.key[lp->binding_name.size()] == '.')) {
        std::string_view sub = (ref.key == lp->binding_name)
                                   ? std::string_view{}
                                   : std::string_view{ref.key.data() + lp->binding_name.size() + 1,
                                                      ref.key.size() - lp->binding_name.size() - 1};
        if (auto bt = lp->binding_truthy(lp->binding_elem, sub); bt.has_value()) {
          entered = true;
          empty = !*bt;
          return true;
        }
      }
    }
    return false;
  }

  /** @brief ループスコープの束縛を探索し、key が配列名に一致すれば現在要素を出力する */
  static bool try_resolve_loop_binding(bc_executor const& ex, bc_var_ref const& ref, bool raw) {
    for (auto* lp = ex.loop_; lp; lp = lp->parent) {
      if (!lp->binding_resolve) continue;
      if (ref.key == lp->binding_name ||
          (ref.key.starts_with(lp->binding_name) && ref.key[lp->binding_name.size()] == '.')) {
        if constexpr (std::is_same_v<Sink, std::string>) {
          // std::string 出力は直接書き込み（scratch 経由だと余分な確保+コピーが発生する）
          return lp->binding_resolve(ex.out_, ref.key, raw, lp->binding_elem, lp->binding_name, ref.field_index);
        } else {
          // 型消去リゾルバは std::string& にしか書けないため scratch 経由で sink に流す
          std::string scratch;
          bool ok = lp->binding_resolve(scratch, ref.key, raw, lp->binding_elem, lp->binding_name, ref.field_index);
          if (ok && !hot_append(ex.out_, scratch)) return false;
          return ok;
        }
      }
    }
    return false;
  }

  // -- section / inverted / filter 共通実装（双方のディスパッチパスから委譲される） --

  /** @brief セクションフィルタパイプラインの方向・join 状態
   *  @details kept 判定はパイプライン関数側で行うため、ここでは出力方向と
   *           join の有無・区切り文字だけを保持する。 */
  struct section_window {
    bool bwd = false;              /**< reverse の適用回数が奇数（降順出力） */
    bool has_join = false;         /**< join オペコードが含まれるか（join("") 空区切りも区別） */
    std::string_view join_sep;     /**< join の区切り文字 */
  };

  static section_window fold_section_ops(bc_var_ref const& ref) noexcept {
    section_window w{};
    for (std::uint8_t i = 0; i < ref.section_op_count; ++i) {
      auto const& op = ref.section_ops[i];
      switch (op.kind) {
        case section_filter_op_kind::reverse:
          w.bwd = !w.bwd;
          break;
        case section_filter_op_kind::join: {
          // 最後の join 指定が有効
          w.has_join = true;
          w.join_sep = op.str_arg1;
          break;
        }
        default:
          break;
      }
    }
    return w;
  }

  /** @brief 単一パスレンジで扱えない（逆順・末尾基準の）セクションフィルタを含むか */
  static bool section_requires_reverse(bc_var_ref const& ref) noexcept {
    for (std::uint8_t i = 0; i < ref.section_op_count; ++i) {
      switch (ref.section_ops[i].kind) {
        case section_filter_op_kind::reverse:
        case section_filter_op_kind::take_last:
        case section_filter_op_kind::skip_last:
          return true;
        default:
          break;
      }
    }
    return false;
  }

  /** @brief ops を左から右に畳み込んだとき abs_idx の要素が最終的に残るか判定する
   *  @details 各 op は「現在シーケンス内の位置 i と長さ len」を変換する。
   *           適用順に畳み込むため stride(1,1)|skip(1) は stride 結果の先頭 1 を捨てる
   *           （{1,2,3,4,5,6} → [1,3,5] → [3,5]）。 */
  static bool kept(bc_var_ref const& ref, std::uint32_t abs_idx, std::uint32_t sz) noexcept {
    std::uint32_t i   = abs_idx;
    std::uint32_t len = sz;
    for (std::uint8_t k = 0; k < ref.section_op_count; ++k) {
      auto const& op = ref.section_ops[k];
      // ponytail: clamp negative to 0 to avoid uint wrap (take(-1) -> 0)
      auto n = op.arg < 0 ? 0u : static_cast<std::uint32_t>(op.arg);
      switch (op.kind) {
        case section_filter_op_kind::reverse:
          i = len - 1u - i;
          break;
        case section_filter_op_kind::take:
          if (i >= n) return false;
          if (len > n) len = n;
          break;
        case section_filter_op_kind::skip:
          if (i < n) return false;
          i -= n;
          len = len > n ? len - n : 0u;
          break;
        case section_filter_op_kind::take_last:
          if (i + n < len) return false;
          i -= len > n ? len - n : 0u;
          len = len > n ? n : len;
          break;
        case section_filter_op_kind::skip_last:
          if (i + n >= len) return false;
          if (len > n) len -= n;
          break;
        case section_filter_op_kind::stride: {
          auto t     = static_cast<std::uint32_t>(std::max(op.arg, 0));
          auto s     = static_cast<std::uint32_t>(std::max(op.arg2, 0));
          auto block = t + s;
          if (block == 0) return false;  // stride(0,0) → 1 つも取得しない（ゼロ除算回避）
          if (i % block >= t) return false;
          i   = (i / block) * t + i % block;
          len = t == 0 ? 0u : (len / block) * t + std::min(t, len % block);
          break;
        }
        case section_filter_op_kind::join:
          break;
      }
    }
    return true;
  }

  /** @brief 単一パスレンジの前方ストリーミングで abs_idx を採用するかと、以降も採用し得るかを判定する
   *  @details reverse / take_last / skip_last は呼び出し前に拒否済み。take の上限到達や
   *  stride(0, ...) のように以降の abs_idx が二度と kept にならない場合は exhausted=true。 */
  struct kept_stream_result {
    bool keep = false;
    bool exhausted = false;
  };
  static kept_stream_result kept_stream(bc_var_ref const& ref, std::uint32_t abs_idx) noexcept {
    std::uint32_t i = abs_idx;
    bool keep = true;
    for (std::uint8_t k = 0; k < ref.section_op_count; ++k) {
      auto const& op = ref.section_ops[k];
      auto n = op.arg < 0 ? 0u : static_cast<std::uint32_t>(op.arg);
      switch (op.kind) {
        case section_filter_op_kind::take:
          if (i >= n) return {.keep = false, .exhausted = true};
          break;
        case section_filter_op_kind::skip:
          if (i < n) {
            keep = false;
            i = 0;
          } else {
            i -= n;
          }
          break;
        case section_filter_op_kind::stride: {
          auto t     = static_cast<std::uint32_t>(std::max(op.arg, 0));
          auto s     = static_cast<std::uint32_t>(std::max(op.arg2, 0));
          auto block = t + s;
          if (t == 0 || block == 0) return {.keep = false, .exhausted = true};
          auto in_block = i % block;
          if (in_block >= t) keep = false;
          i = (i / block) * t + std::min(in_block, t);
          break;
        }
        case section_filter_op_kind::join:
          break;
        default:
          break;
      }
    }
    return {.keep = keep, .exhausted = false};
  }

  /** @brief 1 つのセクションフィルタ op を適用した後の要素数 */
  static std::uint32_t section_op_next_len(bc_var_ref::section_op const& op, std::uint32_t len) noexcept {
    auto n = op.arg < 0 ? 0u : static_cast<std::uint32_t>(op.arg);
    switch (op.kind) {
      case section_filter_op_kind::take:
      case section_filter_op_kind::take_last:
        if (len > n) len = n;
        break;
      case section_filter_op_kind::skip:
      case section_filter_op_kind::skip_last:
        len = len > n ? len - n : 0u;
        break;
      case section_filter_op_kind::stride: {
        auto t     = static_cast<std::uint32_t>(std::max(op.arg, 0));
        auto s     = static_cast<std::uint32_t>(std::max(op.arg2, 0));
        auto block = t + s;
        if (block == 0) {
          len = 0;
          break;
        }
        len = t == 0 ? 0u : (len / block) * t + std::min(t, len % block);
        break;
      }
      case section_filter_op_kind::reverse:
      case section_filter_op_kind::join:
        break;
    }
    return len;
  }

  /** @brief 出力要素数をフィルタ列の長さ変換から O(1) 解析計算する */
  static std::uint32_t kept_count(bc_var_ref const& ref, std::uint32_t sz) noexcept {
    std::uint32_t len = sz;
    for (std::uint8_t k = 0; k < ref.section_op_count; ++k) len = section_op_next_len(ref.section_ops[k], len);
    return len;
  }

  /** @brief stride を含まないフィルタ列を連続スライス [lo, hi) と走査方向へ O(1) で畳み込む
   *  @return stride を含む場合は false（呼び出し側は kept() スキャンへフォールバック） */
  static bool compute_contiguous_window(bc_var_ref const& ref, std::uint32_t sz, std::uint32_t& lo, std::uint32_t& hi,
                                        bool& rev) noexcept {
    lo  = 0;
    hi  = sz;
    rev = false;
    for (std::uint8_t k = 0; k < ref.section_op_count; ++k) {
      auto const& op = ref.section_ops[k];
      auto        n  = op.arg < 0 ? 0u : static_cast<std::uint32_t>(op.arg);
      switch (op.kind) {
        case section_filter_op_kind::stride:
          return false;
        case section_filter_op_kind::reverse:
          rev = !rev;
          break;
        case section_filter_op_kind::join:
          break;
        case section_filter_op_kind::take:
        case section_filter_op_kind::take_last: {
          auto const len  = hi - lo;
          auto const keep = len < n ? len : n;
          if (op.kind == section_filter_op_kind::take) {
            if (rev) lo = hi - keep;
            else hi = lo + keep;
          } else {
            if (rev) hi = lo + keep;
            else lo = hi - keep;
          }
          break;
        }
        case section_filter_op_kind::skip:
        case section_filter_op_kind::skip_last: {
          auto const len  = hi - lo;
          auto const drop = len < n ? len : n;
          if (op.kind == section_filter_op_kind::skip) {
            if (rev) hi -= drop;
            else lo += drop;
          } else {
            if (rev) lo += drop;
            else hi -= drop;
          }
          break;
        }
      }
    }
    return true;
  }

  /** @brief ループ状態の束縛フィールドのうちループ不変項目を一括設定するヘルパ */
  template <class ElemT>
  static void bind_loop_elem_init(bc_loop_state& ls, std::string_view name) noexcept {
    ls.binding_name           = name;
    ls.binding_resolve        = &resolve_binding_var<ElemT>;
    ls.binding_size           = &resolve_binding_size<ElemT>;
    ls.binding_truthy         = &eval_binding_truthy<ElemT>;
    ls.binding_filter_resolve = &bc_executor<ElemT, RootT, std::string>::resolve_binding_filtered;
    ls.binding_section        = &bc_executor<ElemT, RootT, std::string>::resolve_binding_section;
  }

  /** @brief ループ状態の束縛フィールドを一括設定するヘルパ */
  template <class ElemT>
  static void bind_loop_elem(bc_loop_state& ls, std::string_view name, ElemT const* elem) noexcept {
    bind_loop_elem_init<ElemT>(ls, name);
    ls.binding_elem = elem;
  }

  /** @brief セクション実行の共通 visitor（do_section とループ束縛解決でテンプレート実体化を共有） */
  struct section_visitor {
    bc_executor&      ex;
    bc_var_ref const& ref;
    std::size_t       pc;
    std::size_t       body_end;
    bool&             entered;
    bool&             is_falsy;
    void*             cur_exec_ptr = nullptr;
    std::expected<void, error_ctx> (*run_cur_body)(void*, std::size_t, std::size_t, bc_loop_state const*) = nullptr;

    std::expected<void, error_ctx> call_current_body(bc_loop_state const* ov) const {
      if (run_cur_body) {
        return run_cur_body(cur_exec_ptr, pc + 1, body_end - 1, ov);
      }
      auto const* saved = ex.loop_;
      if (ov) ex.loop_ = ov;
      auto r2 = ex.execute_impl(pc + 1, body_end - 1);
      ex.loop_ = saved;
      return r2;
    }

    template <class FieldT>
    std::expected<void, error_ctx> operator()(FieldT const& field) const {
      return run_section_on_field(ex, ref, field, pc, body_end, entered, is_falsy, *this);
    }
  };

  /** @brief フィルタ付きベクタセクションの実行本体
   *  @details 非フィルタ経路の I-cache 圧迫を避けるため run_section_on_field から分離する。
   *          stride を含まないフィルタ列は compute_contiguous_window の連続スライスを直接走査し、
   *          kept() の線形スキャンを排除する。 */
  template <class FieldT>
  INJAMM_NOINLINE static std::expected<void, error_ctx> run_section_filtered_vec(
      bc_executor& ex, bc_var_ref const& ref, FieldT const& field,
      std::size_t pc, std::size_t body_end, std::uint32_t sz, std::string* shared) {
    using elem_t = typename std::remove_cvref_t<FieldT>::value_type;
    bool const simple_body = is_section_simple_range(ex.bc_, pc + 1, body_end - 1);
    auto w = fold_section_ops(ref);
    std::uint32_t lo = 0, hi = 0;
    bool          rev = false;
    bool const    contiguous = compute_contiguous_window(ref, sz, lo, hi, rev);
    std::array<std::uint32_t, bc_var_ref::max_section_ops + 1> op_len{};
    op_len[0] = sz;
    std::uint32_t count = 0;
    if (contiguous) {
      count = hi - lo;
    } else {
      for (std::uint8_t k = 0; k < ref.section_op_count; ++k) op_len[k + 1] = section_op_next_len(ref.section_ops[k], op_len[k]);
      count = op_len[ref.section_op_count];
    }
    if (count == 0) return {};
    bc_loop_state ls;
    ls.parent = ex.loop_;
    ls.count  = count;
    bind_loop_elem_init<elem_t>(ls, ref.key);
    auto select_index = [&](std::uint32_t out_idx) -> std::uint32_t {
      if (contiguous) return rev ? (hi - 1u - out_idx) : (lo + out_idx);
      /** stride を含むフィルタ列は出力 index から各 op を逆順に O(ops) で逆算する */
      std::uint32_t j = out_idx;
      for (std::size_t k = ref.section_op_count; k-- > 0;) {
        auto const& op = ref.section_ops[k];
        auto const  n  = op.arg < 0 ? 0u : static_cast<std::uint32_t>(op.arg);
        switch (op.kind) {
          case section_filter_op_kind::reverse:
            j = op_len[k] - 1u - j;
            break;
          case section_filter_op_kind::skip:
            j += n;
            break;
          case section_filter_op_kind::take_last:
            j += op_len[k] > n ? op_len[k] - n : 0u;
            break;
          case section_filter_op_kind::stride: {
            auto const t = static_cast<std::uint32_t>(std::max(op.arg, 0));
            auto const s = static_cast<std::uint32_t>(std::max(op.arg2, 0));
            if (t != 0) j += (j / t) * s;
            break;
          }
          default:
            break;
        }
      }
      return j;
    };
    if (w.has_join) {
      /** join あり: 各要素の本体出力を一時バッファに受けて「描画出力の間だけ」
       *  区切りを挟む（末尾要素が continue しても trailing delimiter を残さない） */
      std::string join_scratch;
      bc_executor<elem_t, RootT, std::string> child_exec(ex.bc_, ex.root_value_, &ls, join_scratch, shared);
      bool rendered_any = false;
      for (ls.index = 0; ls.index < count; ++ls.index) {
        ls.continue_flag = false;
        elem_t const& elem = field[select_index(ls.index)];
        ls.binding_elem    = &elem;
        child_exec.set_value(elem);
        join_scratch.clear();
        auto r2 = simple_body ? child_exec.execute_section_simple_range(pc + 1, body_end - 1)
                              : child_exec.execute_impl(pc + 1, body_end - 1);
        if (!r2) return r2;
        /** continue した要素は出力も区切りも破棄する（非空出力の間だけ区切りを挟む） */
        if (!ls.continue_flag && !join_scratch.empty()) {
          if (rendered_any) {
            if (!hot_append(ex.out_, w.join_sep)) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
          }
          if (!hot_append(ex.out_, join_scratch)) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
          rendered_any = true;
        }
        if (ls.continue_flag) { ls.continue_flag = false; continue; }
        if (ls.break_flag) break;
      }
    } else {
      bc_executor<elem_t, RootT, Sink> child_exec(ex.bc_, ex.root_value_, &ls, ex.out_, shared);
      for (ls.index = 0; ls.index < count; ++ls.index) {
        ls.continue_flag = false;
        elem_t const& elem = field[select_index(ls.index)];
        ls.binding_elem    = &elem;
        child_exec.set_value(elem);
        auto r2 = simple_body ? child_exec.execute_section_simple_range(pc + 1, body_end - 1)
                              : child_exec.execute_impl(pc + 1, body_end - 1);
        if (!r2) return r2;
        if (ls.continue_flag) { ls.continue_flag = false; continue; }
        if (ls.break_flag) break;
      }
    }
    return {};
  }

  /** @brief セクション対象フィールドに対する実行本体（do_section とループ束縛解決で共用） */
  template <class FieldT>
  INJAMM_NOINLINE static std::expected<void, error_ctx> run_section_on_field(
      bc_executor& ex, bc_var_ref const& ref, FieldT const& field,
      std::size_t pc, std::size_t body_end, bool& entered, bool& is_falsy,
      section_visitor const& caller) {
      entered = true;
      using FT = std::remove_cvref_t<FieldT>;
      if constexpr (ct_is_vector_like<FT>) {
        if (field.empty()) return {};
        is_falsy = false;
        auto const sz = static_cast<std::uint32_t>(field.size());
        using elem_t  = typename FT::value_type;
        std::string* shared = ex.filtered_shared_ ? ex.filtered_shared_ : &ex.filtered_scratch_;
        if (ref.section_op_count == 0) {
          bool const simple_body = is_section_simple_range(ex.bc_, pc + 1, body_end - 1);
          /** セクション演算なし: fold/kept/join を省略し child_exec と束縛不変値をループ外へ括り出す */
          bc_loop_state ls;
          ls.parent = ex.loop_;
          ls.count  = sz;
          bind_loop_elem_init<elem_t>(ls, ref.key);
          bc_executor<elem_t, RootT, Sink> child_exec(ex.bc_, ex.root_value_, &ls, ex.out_, shared);
          for (ls.index = 0; ls.index < sz; ++ls.index) {
            ls.continue_flag = false;
            elem_t const& elem = field[ls.index];
            ls.binding_elem    = &elem;
            child_exec.set_value(elem);
            auto r2 = simple_body ? child_exec.execute_section_simple_range(pc + 1, body_end - 1)
                                  : child_exec.execute_impl(pc + 1, body_end - 1);
            if (!r2) return r2;
            if (ls.continue_flag) { ls.continue_flag = false; continue; }
            if (ls.break_flag) break;
          }
          return {};
        }
        return run_section_filtered_vec(ex, ref, field, pc, body_end, sz, shared);
      } else if constexpr (std::same_as<FT, bool>) {
        is_falsy = !field;
        if (field) { auto r2 = caller.call_current_body(nullptr); if (!r2) return r2; }
      } else if constexpr (std::is_arithmetic_v<FT> || std::is_enum_v<FT>) {
        /** 数値/enum セクション: {{^x}} と {{#if x}} は非ゼロを真として扱うため、
         *  {{#x}} も同じセマンティクスに揃える（非ゼロなら本体を 1 回だけ実行）。
         *  旧実装は算術型ブランチがなく常に偽扱いで三方不一致だった。 */
        bool truthy = [&] {
          if constexpr (std::is_enum_v<FT>) return static_cast<std::underlying_type_t<FT>>(field) != 0;
          else return field != 0;
        }();
        is_falsy = !truthy;
        if (truthy) { auto r2 = caller.call_current_body(nullptr); if (!r2) return r2; }
      } else if constexpr (is_std_optional_v<FT>) {
        is_falsy = !field.has_value();
        if (field.has_value()) {
          using inner_t = typename FT::value_type;
          bc_executor<inner_t, RootT, Sink> child_exec(ex.bc_, *field, ex.root_value_, ex.loop_, ex.out_, ex.filtered_shared_ ? ex.filtered_shared_ : &ex.filtered_scratch_);
          auto r2 = child_exec.execute_impl(pc + 1, body_end - 1);
          if (!r2) return r2;
        }
      } else if constexpr (ct_is_map_like<FT>) {
        if (field.empty()) return {};
        is_falsy = false;
        auto const sz = static_cast<std::uint32_t>(field.size());
        auto w = fold_section_ops(ref);
        auto count = kept_count(ref, sz);
        if (count == 0) return {};
        std::string* shared = ex.filtered_shared_ ? ex.filtered_shared_ : &ex.filtered_scratch_;
        bc_loop_state ls;
        ls.parent = ex.loop_;
        ls.count = count;
        using val_t = std::remove_cvref_t<typename FT::mapped_type>;
        bind_loop_elem_init<val_t>(ls, ref.key);
        std::uint32_t emitted = 0;
        /** join あり: 本体出力を一時バッファに受けて「描画出力の間だけ」区切りを挟む
         *  （vector_like 分岐と同一規則。末尾 continue 時に trailing delimiter を残さない） */
        std::optional<std::string> join_scratch;
        if (w.has_join) join_scratch.emplace();
        bool rendered_any = false;
        auto run_loop = [&](auto& child_exec, std::string* js) -> std::expected<void, error_ctx> {
          auto visit = [&](auto const& k, auto const& v) -> std::expected<void, error_ctx> {
            if (emitted >= count) return {};
            ls.continue_flag = false; /**< map 分岐は join/non-join とも訪問ごとに continue をリセット */
            ls.key = std::string_view{k};
            ls.binding_elem = &v;
            child_exec.set_value(v);
            if (js) {
              js->clear();
              auto r2 = child_exec.execute_impl(pc + 1, body_end - 1);
              if (!r2) return r2;
              /** continue した要素は出力も区切りも破棄する（非空出力の間だけ区切りを挟む） */
              if (!ls.continue_flag && !js->empty()) {
                if (rendered_any) {
                  if (!hot_append(ex.out_, w.join_sep)) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
                }
                if (!hot_append(ex.out_, *js)) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
                rendered_any = true;
              }
              ++emitted;
              ++ls.index;
              return {};
            }
            auto r2 = child_exec.execute_impl(pc + 1, body_end - 1);
            if (r2) { ++emitted; ++ls.index; }
            return r2;
          };
          std::expected<void, error_ctx> map_res{};
          if (w.bwd) {
            if constexpr (requires { field.rbegin(); field.rend(); }) {
              auto r_it = field.rbegin();
              std::uint32_t pos = sz;
              while (r_it != field.rend() && pos > 0 && map_res && !ls.break_flag && emitted < count) {
                --pos;
                if (!kept(ref, pos, sz)) {
                  ++r_it;
                  continue;
                }
                map_res = visit(r_it->first, r_it->second);
                if (!map_res || ls.break_flag) break;
                ++r_it;
              }
            } else {
              /** move-only 要素をコピーしないため、pair ではなくイテレータを実体化する */
              std::vector<decltype(field.begin())> temp;
              temp.reserve(sz);
              for (auto cit = field.begin(); cit != field.end(); ++cit) temp.push_back(cit);
              for (std::uint32_t pos = sz; pos > 0 && map_res && !ls.break_flag && emitted < count;) {
                --pos;
                if (!kept(ref, pos, sz)) continue;
                auto const& kv = *temp[pos];
                map_res = visit(kv.first, kv.second);
              }
            }
          } else {
            std::uint32_t pos = 0;
            for (auto const& [k, v] : field) {
              if (pos >= sz) break;
              if (!kept(ref, pos, sz)) { ++pos; continue; }
              ++pos;
              map_res = visit(k, v);
              if (!map_res || ls.break_flag) break;
            }
          }
          return map_res;
        };
        if (w.has_join) {
          bc_executor<val_t, RootT, std::string> child_exec(ex.bc_, ex.root_value_, &ls, *join_scratch, shared);
          auto r = run_loop(child_exec, &*join_scratch);
          if (!r) return r;
        } else {
          bc_executor<val_t, RootT, Sink> child_exec(ex.bc_, ex.root_value_, &ls, ex.out_, shared);
          auto r = run_loop(child_exec, nullptr);
          if (!r) return r;
        }
      } else if constexpr (ct_is_set_like<FT>) {
        if (field.empty()) return {};
        is_falsy = false;
        using elem_t = typename FT::value_type;
        auto const sz = static_cast<std::uint32_t>(field.size());
        auto w = fold_section_ops(ref);
        auto count = kept_count(ref, sz);
        if (count == 0) return {};
        std::string* shared = ex.filtered_shared_ ? ex.filtered_shared_ : &ex.filtered_scratch_;
        bc_loop_state ls;
        ls.parent = ex.loop_;
        ls.count = count;
        bind_loop_elem_init<elem_t>(ls, ref.key);
        std::uint32_t emitted = 0;
        /** join あり: 本体出力を一時バッファに受けて「描画出力の間だけ」区切りを挟む（vector_like 分岐と同一規則） */
        std::optional<std::string> join_scratch;
        if (w.has_join) join_scratch.emplace();
        bool rendered_any = false;
        auto run_loop = [&](auto& child_exec, std::string* js) -> std::expected<void, error_ctx> {
          auto run_elem = [&](elem_t const& elem) -> std::expected<void, error_ctx> {
            ls.binding_elem = &elem;
            child_exec.set_value(elem);
            if (js) {
              js->clear();
              auto r2 = child_exec.execute_impl(pc + 1, body_end - 1);
              if (!r2) return r2;
              /** continue した要素は出力も区切りも破棄する（非空出力の間だけ区切りを挟む） */
              if (!ls.continue_flag && !js->empty()) {
                if (rendered_any) {
                  if (!hot_append(ex.out_, w.join_sep)) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
                }
                if (!hot_append(ex.out_, *js)) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
                rendered_any = true;
              }
              return {};
            }
            return child_exec.execute_impl(pc + 1, body_end - 1);
          };
          if (w.bwd) {
            if constexpr (requires { field.rbegin(); field.rend(); }) {
              auto r_it = field.rbegin();
              std::uint32_t pos = sz;
              std::uint32_t visited = 0; /**< continue しても loop.index が重複しないよう訪問ごとに進める */
              while (r_it != field.rend() && pos > 0 && emitted < count) {
                --pos;
                if (!kept(ref, pos, sz)) {
                  ++r_it;
                  continue;
                }
                elem_t const& elem = *r_it;
                ls.index = visited++;
                ls.continue_flag = false;
                auto r2 = run_elem(elem);
                if (!r2) return r2;
                if (ls.continue_flag) {
                  ls.continue_flag = false;
                  ++r_it;
                  continue;
                }
                if (ls.break_flag) break;
                ++emitted;
                ++r_it;
              }
            } else {
              /** move-only 要素をコピーしないため、要素ではなくイテレータを実体化する */
              std::vector<decltype(field.begin())> temp;
              temp.reserve(sz);
              for (auto cit = field.begin(); cit != field.end(); ++cit) temp.push_back(cit);
              std::uint32_t visited = 0; /**< continue しても loop.index が重複しないよう訪問ごとに進める */
              for (std::uint32_t pos = sz; pos > 0 && emitted < count;) {
                --pos;
                if (!kept(ref, pos, sz)) continue;
                elem_t const& elem = *temp[pos];
                ls.index = visited++;
                ls.continue_flag = false;
                auto r2 = run_elem(elem);
                if (!r2) return r2;
                if (ls.continue_flag) { ls.continue_flag = false; continue; }
                if (ls.break_flag) break;
                ++emitted;
              }
            }
          } else {
            std::uint32_t pos = 0;
            std::uint32_t visited = 0; /**< continue しても loop.index が重複しないよう訪問ごとに進める */
            for (auto const& elem_proxy : field) {
              if (pos >= sz) break;
              if (!kept(ref, pos, sz)) { ++pos; continue; }
              ++pos;
              elem_t const& elem = elem_proxy;
              ls.index = visited++;
              ls.continue_flag = false;
              auto r2 = run_elem(elem);
              if (!r2) return r2;
              if (ls.continue_flag) { ls.continue_flag = false; continue; }
              if (ls.break_flag) break;
              ++emitted;
            }
          }
          return {};
        };
        if (w.has_join) {
          bc_executor<elem_t, RootT, std::string> child_exec(ex.bc_, ex.root_value_, &ls, *join_scratch, shared);
          auto r = run_loop(child_exec, &*join_scratch);
          if (!r) return r;
        } else {
          bc_executor<elem_t, RootT, Sink> child_exec(ex.bc_, ex.root_value_, &ls, ex.out_, shared);
          auto r = run_loop(child_exec, nullptr);
          if (!r) return r;
        }
      } else if constexpr (std::same_as<FT, std::string> || std::same_as<FT, std::string_view> || char_pointer_v<FT>) {
        if (!to_sv(field).empty()) {
          is_falsy = false;
          bc_loop_state guard;
          guard.parent = ex.loop_;
          auto r2 = caller.call_current_body(&guard);
          if (!r2) return r2;
        }
      } else if constexpr (forward_iterable<FT>) {
        using elem_t = typename FT::value_type;
        constexpr bool single_pass = single_pass_range<FT>;
        /** reverse / take_last / skip_last は末尾要素や再走査が必要なため、
         *  単一パスレンジでは begin() を消費する前にエラーを返す。 */
        if constexpr (single_pass) {
          if (section_requires_reverse(ref)) {
            return std::unexpected(error_ctx{
                .position = pc,
                .ec = error_code::type_mismatch,
                .custom_error_message = "single-pass range does not support reverse/take_last/skip_last"});
          }
        }
        auto it = field.begin();
        auto end_field = field.end();
        if (!(it != end_field)) return {};
        is_falsy = false;
        if constexpr (requires { field.size(); }) {
          if (kept_count(ref, static_cast<std::uint32_t>(field.size())) == 0) return {};
        }
        bc_loop_state ls;
        ls.parent = ex.loop_;
        ls.count = 0;
        ls.index = 0;
        bind_loop_elem_init<elem_t>(ls, ref.key);
        auto w = fold_section_ops(ref);
        std::string* shared = ex.filtered_shared_ ? ex.filtered_shared_ : &ex.filtered_scratch_;
        /** join あり: 本体出力を一時バッファに受けて「描画出力の間だけ」区切りを挟む（vector_like 分岐と同一規則） */
        std::optional<std::string> join_scratch;
        if (w.has_join) join_scratch.emplace();
        bool rendered_any = false;
        auto run_loop = [&](auto& child_exec, std::string* js) -> std::expected<void, error_ctx> {
          auto run_elem = [&](elem_t const& elem) -> std::expected<void, error_ctx> {
            ls.binding_elem = &elem;
            child_exec.set_value(elem);
            if (js) {
              js->clear();
              auto r2 = child_exec.execute_impl(pc + 1, body_end - 1);
              if (!r2) return r2;
              /** continue した要素は出力も区切りも破棄する（非空出力の間だけ区切りを挟む） */
              if (!ls.continue_flag && !js->empty()) {
                if (rendered_any) {
                  if (!hot_append(ex.out_, w.join_sep)) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
                }
                if (!hot_append(ex.out_, *js)) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
                rendered_any = true;
              }
              return {};
            }
            return child_exec.execute_impl(pc + 1, body_end - 1);
          };
          if constexpr (single_pass) {
            // 単一パス: 事前走査・逆順用のイテレータ実体化は行わず前方へ流す。
            // take/skip/stride/join は先頭基準で畳み込めるが、総数は不明なため
            // loop.size / loop.is_last は確定できない（旧ストリーミング経路と同じ近似）。
            if constexpr (requires { field.size(); }) {
              ls.count = kept_count(ref, static_cast<std::uint32_t>(field.size()));
            } else {
              ls.count = 999999u;
            }
            std::uint32_t emitted = 0;
            std::uint32_t visited = 0; /**< continue しても loop.index が重複しないよう訪問ごとに進める */
            std::uint32_t pos = 0;
            while (it != end_field) {
              auto const kr = kept_stream(ref, pos);
              if (!kr.keep) {
                if (kr.exhausted) break;
                ++pos;
                if (kept_stream(ref, pos).exhausted) break;
                ++it;
                continue;
              }
              elem_t const& elem = *it;
              ls.index = visited++;
              ls.continue_flag = false;
              auto r2 = run_elem(elem);
              if (!r2) return r2;
              ++pos;
              bool const exhausted = kept_stream(ref, pos).exhausted;
              if (ls.continue_flag) {
                ls.continue_flag = false;
                if (exhausted) break;
                ++it;
                continue;
              }
              if (ls.break_flag) break;
              ++emitted;
              if (exhausted) break;
              ++it;
            }
            ls.count = emitted;
          } else {
            /** size() を持たないコンテナ（std::forward_list 等）も AOT と同じウィンドウ計算が
             * できるよう要素数を求める。bwd では 1 パスでイテレータを実体化して件数と格納を
             * 兼ね、前方走査は追加確保を避けて直接走査する（仮サイズ 999999 も使わない）。 */
            std::vector<decltype(it)> temp;
            std::uint32_t sz;
            if constexpr (requires { field.size(); }) {
              sz = static_cast<std::uint32_t>(field.size());
              if (w.bwd) {
                temp.reserve(sz);
                for (auto cit = it; cit != end_field; ++cit) temp.push_back(cit);
              }
            } else if (w.bwd) {
              for (auto cit = it; cit != end_field; ++cit) temp.push_back(cit);
              sz = static_cast<std::uint32_t>(temp.size());
            } else {
              std::uint32_t n = 0;
              for (auto cit = it; cit != end_field; ++cit) ++n;
              sz = n;
            }
            auto count = kept_count(ref, sz);
            if (count == 0) return {};
            ls.count = count;
            if (w.bwd) {
              /** 後方走査: 双方向イテレータが無いコンテナ（std::forward_list 等）は
               *  move-only 要素をコピーしないようイテレータを実体化してから逆順に訪問する。 */
              std::uint32_t emitted = 0;
              std::uint32_t visited = 0; /**< continue しても loop.index が重複しないよう訪問ごとに進める */
              auto pos = sz;
              for (; pos > 0 && emitted < count;) {
                --pos;
                if (!kept(ref, pos, sz)) continue;
                elem_t const& elem = *temp[pos];
                ls.index = visited++;
                ls.continue_flag = false;
                auto r2 = run_elem(elem);
                if (!r2) return r2;
                if (ls.continue_flag) { ls.continue_flag = false; continue; }
                if (ls.break_flag) break;
                ++emitted;
              }
              ls.count = emitted;
            } else {
              // forward
              std::uint32_t emitted = 0;
              std::uint32_t pos = 0;
              std::uint32_t visited = 0; /**< continue しても loop.index が重複しないよう訪問ごとに進める */
              for (; it != end_field; ++it) {
                if (pos >= sz) break;
                if (!kept(ref, pos, sz)) { ++pos; continue; }
                ++pos;
                elem_t const& elem = *it;
                ls.index = visited++;
                ls.continue_flag = false;
                auto r2 = run_elem(elem);
                if (!r2) return r2;
                if (ls.continue_flag) { ls.continue_flag = false; continue; }
                if (ls.break_flag) break;
                ++emitted;
              }
              ls.count = emitted;
            }
          }
          return {};
        };
        if (w.has_join) {
          bc_executor<elem_t, RootT, std::string> child_exec(ex.bc_, ex.root_value_, &ls, *join_scratch, shared);
          auto r = run_loop(child_exec, &*join_scratch);
          if (!r) return r;
        } else {
          bc_executor<elem_t, RootT, Sink> child_exec(ex.bc_, ex.root_value_, &ls, ex.out_, shared);
          auto r = run_loop(child_exec, nullptr);
          if (!r) return r;
        }
      } else if constexpr (ct_glz_reflectable<FT>) {
        is_falsy = false;
        constexpr auto sz = static_cast<std::size_t>(glz::reflect<FT>::size);
        if constexpr (sz == 0) {
          return {};
        } else {
          auto w = fold_section_ops(ref);
          auto count = kept_count(ref, static_cast<std::uint32_t>(sz));
          if (count == 0) return {};
          auto fields = glz_prepare_fields(field);
          std::string* shared = ex.filtered_shared_ ? ex.filtered_shared_ : &ex.filtered_scratch_;
          bc_loop_state ls;
          ls.parent = ex.loop_;
          ls.count = count;
          std::expected<void, error_ctx> res{};
          std::uint32_t emitted = 0;
          bool stop = false;
          std::optional<std::string> join_scratch;
          if (w.has_join) join_scratch.emplace();
          bool rendered_any = false;
          auto step = [&]<std::size_t Src>() {
            if (!res || stop) return;
            if (!kept(ref, static_cast<std::uint32_t>(Src), static_cast<std::uint32_t>(sz))) return;
            auto const& elem_ref = glz_field_at<Src>(fields);
            using elem_t = std::remove_cvref_t<decltype(elem_ref)>;
            ls.index = emitted;
            ls.key   = glz::reflect<FT>::keys[Src];
            bind_loop_elem(ls, ref.key, &elem_ref);
            if (w.has_join) {
              join_scratch->clear();
              bc_executor<elem_t, RootT, std::string> child_exec(ex.bc_, elem_ref, ex.root_value_, &ls, *join_scratch, shared);
              res = child_exec.execute_impl(pc + 1, body_end - 1);
              if (!res) return;
              /** continue した要素は出力も区切りも破棄する（vector_like 分岐と同一規則） */
              if (!ls.continue_flag && !join_scratch->empty()) {
                if (rendered_any && !hot_append(ex.out_, w.join_sep)) {
                  res = std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
                  return;
                }
                if (!hot_append(ex.out_, *join_scratch)) {
                  res = std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
                  return;
                }
                rendered_any = true;
              }
            } else {
              bc_executor<elem_t, RootT, Sink> child_exec(ex.bc_, elem_ref, ex.root_value_, &ls, ex.out_, shared);
              res = child_exec.execute_impl(pc + 1, body_end - 1);
              if (!res) return;
            }
            ++emitted;
            if (ls.continue_flag) {
              ls.continue_flag = false;
              return;
            }
            if (ls.break_flag) stop = true;
          };
          if (w.bwd) {
            // リバース: I=0→最後の要素、I=1→その前... のように評価
            [&]<std::size_t... I>(std::index_sequence<I...>) {
              (step.template operator()<static_cast<std::size_t>(glz::reflect<FT>::size) - 1u - I>(), ...);
            }(std::make_index_sequence<sz>{});
          } else {
            // フォワード
            [&]<std::size_t... I>(std::index_sequence<I...>) {
              (step.template operator()<I>(), ...);
            }(std::make_index_sequence<sz>{});
          }
          return res;
        }
      }
      return {};
  }

 public:
  /** @brief ループ内束縛の型消去リゾルバ: 束縛要素（またはそのサブパス）をセクション実行する */
  INJAMM_NOINLINE static std::expected<void, error_ctx> resolve_binding_section(
      bc_section_binding_ctx const& ctx, bc_var_ref const& ref,
      void const* elem, std::string_view binding_name) requires std::same_as<Sink, std::string> {
    std::string_view sub = (ref.key == binding_name)
                               ? std::string_view{}
                               : std::string_view{ref.key.data() + binding_name.size() + 1,
                                                  ref.key.size() - binding_name.size() - 1};
    auto const& e    = *static_cast<T const*>(elem);
    auto const& root = *static_cast<RootT const*>(ctx.root_ptr);
    bc_executor<T, RootT, std::string> tmp_exec(*ctx.bc, e, root, ctx.loop, *ctx.out_str, ctx.filtered_scratch);
    section_visitor visitor{tmp_exec, ref, ctx.pc, ctx.body_end, *ctx.entered, *ctx.is_falsy,
                            ctx.exec_ptr, ctx.run_current_body};
    if (sub.empty()) {
      /** コンテナ・スカラー・文字列・optional 要素の自己参照セクション（例: vector<vector<int>> の {{#rows}}{{#rows}}）は
       *  要素自身をセクション対象として実行する。reflectable 構造体自身への自己参照（例: {{#items}} 内 partial の {{#items}}）は
       *  束縛対象にせずルート側コレクションへのフォールバックを維持する（AOT と同一規則）。 */
      if constexpr (ct_is_vector_like<T> || ct_is_map_like<T> || ct_is_set_like<T> || forward_iterable<T> ||
                    is_std_optional_v<T> || std::same_as<T, bool> || std::is_arithmetic_v<T> ||
                    std::is_enum_v<T> || std::same_as<T, std::string> || std::same_as<T, std::string_view> ||
                    char_pointer_v<T>) {
        return visitor(e);
      }
      return {};
    }
    if constexpr (ct_glz_reflectable<T>) {
      auto r = for_each_field(e, sub, ref.field_index, sub.find('.') != std::string_view::npos, visitor);
      if (!r && r.error().ec != error_code::unknown_key) return std::unexpected(r.error());
    }
    return {};
  }

 private:
  /** @brief ループスコープの束縛を探索し、key が配列名に一致すればセクションを実行する */
  static std::expected<void, error_ctx> try_resolve_loop_binding_section(
      bc_executor& ex, bc_var_ref const& ref, std::size_t pc, std::size_t body_end,
      bool& entered, bool& is_falsy) {
    auto run_current_fn = [](void* p, std::size_t s, std::size_t e, bc_loop_state const* ov) -> std::expected<void, error_ctx> {
      auto& self = *static_cast<bc_executor*>(p);
      auto const* saved = self.loop_;
      if (ov) self.loop_ = ov;
      auto r = self.execute_impl(s, e);
      self.loop_ = saved;
      return r;
    };
    for (auto* lp = ex.loop_; lp && !entered; lp = lp->parent) {
      if (!lp->binding_section) continue;
      if (ref.key == lp->binding_name ||
          (ref.key.starts_with(lp->binding_name) && ref.key.size() > lp->binding_name.size() &&
           ref.key[lp->binding_name.size()] == '.')) {
        if constexpr (std::is_same_v<Sink, std::string>) {
          bc_section_binding_ctx ctx{
              &ex.bc_, &ex.root_value_, ex.loop_, pc, body_end, &ex.out_,
              ex.filtered_shared_ ? ex.filtered_shared_ : &ex.filtered_scratch_,
              &entered, &is_falsy, &ex, run_current_fn};
          auto r = lp->binding_section(ctx, ref, lp->binding_elem, lp->binding_name);
          if (!r) return std::unexpected(r.error());
        } else {
          std::string scratch;
          bc_section_binding_ctx ctx{
              &ex.bc_, &ex.root_value_, ex.loop_, pc, body_end, &scratch,
              ex.filtered_shared_ ? ex.filtered_shared_ : &ex.filtered_scratch_,
              &entered, &is_falsy, &ex, run_current_fn};
          auto r = lp->binding_section(ctx, ref, lp->binding_elem, lp->binding_name);
          if (!r) return std::unexpected(r.error());
          if (!scratch.empty() && !hot_append(ex.out_, scratch)) {
            return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
          }
        }
      }
    }
    return {};
  }

  static std::expected<void, error_ctx> do_section(bc_executor& ex, std::size_t& pc) {
    auto const& instr = ex.bc_.instructions[pc];
    auto const& ref   = ex.bc_.var_refs[instr.operand2];
    auto        body_end = instr.operand;
    auto        else_pc  = instr.operand3;
    bool        is_falsy = true;
    bool        entered = false;
    if (body_end <= pc + 1 || body_end > ex.bc_.instructions.size())
      return std::unexpected(error_ctx{.position = pc, .ec = error_code::syntax_error});
    if (ref.is_size_ref) {
      /** .size セクション（{{#items.size}}）: サイズが非ゼロなら本体を親コンテキストのまま 1 回描画 */
      std::uint64_t sz = 0;
      auto rs = resolve_size_ref_value(ex, ref, [&](std::uint64_t v) { sz = v; }, pc);
      if (!rs) return std::unexpected(rs.error());
      if (*rs && sz != 0) {
        auto r2 = ex.execute_impl(pc + 1, body_end - 1);
        if (!r2) return std::unexpected(r2.error());
        pc = body_end;
      } else if (else_pc > 0) {
        pc = else_pc;
      } else {
        pc = body_end;
      }
      return {};
    }
    if (!ref.is_explicit_root && ref.is_loop_parent && ref.special != special_var_kind::lp_unknown) {
      /** loop.parent.* メタデータセクション（{{#loop.parent.is_first}} 等）:
       *  親ループが実在するときは {{#if loop.parent.*}} と同じ親ループ真偽で本体を
       *  1 回だけ実行する。親が無い（VM emit と同じ）場合は実在フィールド走査へフォールバック */
      if (ex.loop_ && ex.loop_->parent) {
        auto truthy_r = eval_var_truthy(ex, ref, pc);
        if (!truthy_r) return std::unexpected(truthy_r.error());
        is_falsy = !*truthy_r;
        if (*truthy_r) {
          auto r2 = ex.execute_impl(pc + 1, body_end - 1);
          if (!r2) return r2;
        }
        if (else_pc > 0 && is_falsy) {
          pc = else_pc;
        } else {
          pc = body_end;
        }
        return {};
      }
    }
    section_visitor section_body{ex, ref, pc, body_end, entered, is_falsy};
    /** canonical 順: 明示 root → binding_first 束縛 → root 実証 → 現在値 → 束縛 → root */
    if (ref.root_fallback == root_fb_proven && ref.is_explicit_root) {
      auto r = for_each_field_ref(ex.root_value_, ref, section_body);
      if (!r) return std::unexpected(r.error());
    } else {
      if (ref.binding_first && ref.special == special_var_kind::none) {
        auto rb = try_resolve_loop_binding_section(ex, ref, pc, body_end, entered, is_falsy);
        if (!rb) return std::unexpected(rb.error());
      }
      if (!entered && ref.root_fallback == root_fb_proven) {
        auto r = for_each_field_ref(ex.root_value_, ref, section_body);
        if (!r) return std::unexpected(r.error());
      }
      if (!entered) {
        auto r = for_each_field_ref(ex.value(), ref, section_body);
        if (!r) return std::unexpected(r.error());
      }
      if (!entered && ref.special == special_var_kind::none) {
        auto rb = try_resolve_loop_binding_section(ex, ref, pc, body_end, entered, is_falsy);
        if (!rb) return std::unexpected(rb.error());
      }
      if (!entered) {
        auto r2 = for_each_field_ref(ex.root_value_, ref, section_body);
        if (!r2) return std::unexpected(r2.error());
      }
    }
    if (else_pc > 0 && is_falsy) {
      pc = else_pc;
    } else {
      pc = body_end;
    }
    return {};
  }

  static std::expected<void, error_ctx> do_inverted(bc_executor& ex, std::size_t& pc) {
    auto const& instr = ex.bc_.instructions[pc];
    auto const& ref   = ex.bc_.var_refs[instr.operand2];
    auto        else_pc = instr.operand3;
    bool empty = true;
    /** 現在コンテキストでキーが解決できたか。未解決なら束縛・ルート型で再試行する（do_section と同じ canonical 順） */
    bool entered = false;
    auto eval_empty = [&](auto const& field) {
      entered = true;
      using FT = std::remove_cvref_t<decltype(field)>;
      if constexpr (ct_is_vector_like<FT>) { empty = field.empty(); }
      else if constexpr (std::same_as<FT, bool>) { empty = !field; }
      else if constexpr (is_std_optional_v<FT>) { empty = !field.has_value(); }
      else if constexpr (ct_is_map_like<FT>) { empty = field.empty(); }
      else if constexpr (ct_is_set_like<FT>) { empty = field.empty(); }
      else if constexpr (std::same_as<FT, std::string> || std::same_as<FT, std::string_view> || char_pointer_v<FT>) { empty = to_sv(field).empty(); }
      else if constexpr (std::is_arithmetic_v<FT>) { empty = (field == 0); }
      else if constexpr (std::is_enum_v<FT>) { empty = (static_cast<std::underlying_type_t<FT>>(field) == 0); }
      else if constexpr (forward_iterable<FT>) {
        if constexpr (requires { field.empty(); }) { empty = field.empty(); }
        else if constexpr (requires { field.size(); }) { empty = (field.size() == 0); }
        else { empty = !(field.begin() != field.end()); }
      }
      else if constexpr (ct_glz_reflectable<FT>) { empty = false; }
    };
    auto body_end = instr.operand;
    if (body_end <= pc + 1 || body_end > ex.bc_.instructions.size())
      return std::unexpected(error_ctx{.position = pc, .ec = error_code::syntax_error});
    if (ref.is_size_ref) {
      /** .size 逆セクション（{{^items.size}}）: サイズが 0 のとき本体を 1 回描画 */
      std::uint64_t sz = 0;
      auto rs = resolve_size_ref_value(ex, ref, [&](std::uint64_t v) { sz = v; }, pc);
      if (!rs) return std::unexpected(rs.error());
      empty = !(*rs && sz != 0);
    } else if (!ref.is_explicit_root && ref.is_loop_parent && ref.special != special_var_kind::lp_unknown && ex.loop_ && ex.loop_->parent) {
      /** loop.parent.* メタデータ逆セクション: 親ループ真偽の逆で本体を 1 回だけ実行する。
       *  親が無い場合は実在フィールド走査へフォールバックする（下の通常経路） */
      auto truthy_r = eval_var_truthy(ex, ref, pc);
      if (!truthy_r) return std::unexpected(truthy_r.error());
      empty = !*truthy_r;
    } else if (ref.root_fallback == root_fb_proven && ref.is_explicit_root) {
      /** 明示 root.X はルート型のみを走査する（値側・束縛へフォールバックしない） */
      (void)for_each_field_ref(ex.root_value_, ref, eval_empty);
    } else {
      if (ref.binding_first && ref.special == special_var_kind::none) {
        (void)try_resolve_loop_binding_truthy(ex, ref, entered, empty);
      }
      if (!entered && ref.root_fallback == root_fb_proven) {
        (void)for_each_field_ref(ex.root_value_, ref, eval_empty);
      }
      if (!entered) {
        (void)for_each_field_ref(ex.value(), ref, eval_empty);
      }
      if (!entered && ref.special == special_var_kind::none) {
        (void)try_resolve_loop_binding_truthy(ex, ref, entered, empty);
      }
      if (!entered) {
        /** ルートのみに存在するキーの逆セクション（{{#items}}{{^verbose}}... 等）を do_section と同じ挙動に揃える */
        (void)for_each_field_ref(ex.root_value_, ref, eval_empty);
      }
    }
    if (empty) {
      auto r = ex.execute_impl(pc + 1, body_end - 1);
      if (!r) return std::unexpected(r.error());
      pc = body_end;
    } else if (else_pc > 0) {
      auto r = ex.execute_impl(else_pc, body_end - 1);
      if (!r) return std::unexpected(r.error());
      pc = body_end;
    } else {
      pc = body_end;
    }
    return {};
  }

  /** @brief コンテナ/文字列の要素数を文字列として追記する（filtered バッファ用）。
   *  サイズ取得は size_of_field（.size() → iterator distance → optional）と同一規則。 */
  template <class V>
  static void append_size_string(std::string& out, V const& field) {
    std::array<char, 24> buf;
    auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), size_of_field(field));
    if (ec == std::errc{}) out.append(buf.data(), static_cast<std::size_t>(ptr - buf.data()));
  }

  /** @brief loop / loop.parent メタ変数をフィルタ入力文字列へシリアライズする */
  static std::expected<bool, error_ctx> resolve_loop_special_filtered(
      bc_executor const& ex, bc_var_ref const& ref, std::string& filtered,
      bool use_json, bool use_chrono_format, std::string_view chrono_fmt) {
    if (ref.is_explicit_root || !ex.loop_) return false;
    auto* lp = ref.is_loop_parent ? ex.loop_->parent : ex.loop_;
    if (!lp) return false;
    auto emit = [&](auto const& value) -> std::expected<bool, error_ctx> {
      auto r = serialize_for_filter(filtered, value, use_json, use_chrono_format, chrono_fmt);
      if (!r) return std::unexpected(r.error());
      return true;
    };
    switch (ref.special) {
    case special_var_kind::loop_index:
    case special_var_kind::lp_index:      return emit(lp->index);
    case special_var_kind::loop_index1:
    case special_var_kind::lp_index1:     return emit(lp->index + 1);
    case special_var_kind::loop_size:
    case special_var_kind::lp_size:       return emit(lp->count);
    case special_var_kind::loop_is_first:
    case special_var_kind::lp_is_first:   return emit(lp->index == 0);
    case special_var_kind::loop_is_last:
    case special_var_kind::lp_is_last:    return emit(lp->index + 1 == lp->count);
    case special_var_kind::loop_is_even:
    case special_var_kind::lp_is_even:    return emit(lp->index % 2 == 0);
    case special_var_kind::loop_is_odd:
    case special_var_kind::lp_is_odd:     return emit(lp->index % 2 == 1);
    case special_var_kind::loop_key:
      if (lp->key.empty()) return emit(lp->index);
      return emit(std::string_view{lp->key});
    case special_var_kind::lp_key:
      return emit(std::string_view{lp->key});
    default:
      return false;
    }
  }

  static std::expected<void, error_ctx> do_resolve_filtered(bc_executor& ex, std::size_t& pc, std::string& filtered) {
    auto const& instr  = ex.bc_.instructions[pc];
    auto const& var_ref = ex.bc_.var_refs[instr.operand2];
    filtered.clear();
    // コンパイル時事前計算済みフラグで判定（ループ不要）
    bool use_json = (var_ref.filter_flags & 1) != 0;
    bool use_chrono_format = (var_ref.filter_flags & 2) != 0;
    std::string_view chrono_fmt;
    if (use_chrono_format) {
      for (auto const& f : var_ref.filters) {
        if (f.filter == string_filter::format) { chrono_fmt = f.str_arg1; break; }
      }
    }
    /** 文字列リテラルに実行時特殊処理フィルタ（format/json 等）を付けた場合、
     *  コンパイル時に畳み込めずキー全体が引用符付きリテラルのまま渡ってくる。 */
    bool literal_resolved = false;
    if (!var_ref.is_size_ref) {
      if (auto literal = parse_string_literal(var_ref.key)) {
        if (use_json) {
          json_serialize_value(filtered, std::string_view{*literal});
        } else if (use_chrono_format) {
          auto r = serialize_formatted(filtered, std::string_view{*literal}, chrono_fmt);
          if (!r) return std::unexpected(r.error());
        } else {
          filtered = std::move(*literal);
        }
        literal_resolved = true;
      }
    }
    /** {{field.size | filter}}: base のサイズを filtered に載せ、後続フィルタへ渡す。
     *  v7 からは .size が is_size_ref（base 参照 + size 操作）へ正規化されるため、
     *  resolve_size_ref_value と同一規則で解決する。 */
    bool size_resolved = literal_resolved;
    if (var_ref.is_size_ref) {
      std::uint64_t sz = 0;
      auto rs = resolve_size_ref_value(ex, var_ref, [&](std::uint64_t v) { sz = v; }, pc);
      if (!rs) return std::unexpected(rs.error());
      if (!*rs) return std::unexpected(error_ctx{.position = pc, .ec = error_code::unknown_key});
      std::array<char, 24> buf;
      auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), sz);
      if (ec == std::errc{}) filtered.append(buf.data(), static_cast<std::size_t>(ptr - buf.data()));
      size_resolved = true;
    }
    bool resolved = size_resolved;
    if (!size_resolved && !var_ref.is_explicit_root && var_ref.special != special_var_kind::none) {
      auto lr = resolve_loop_special_filtered(ex, var_ref, filtered, use_json, use_chrono_format, chrono_fmt);
      if (!lr) return std::unexpected(lr.error());
      resolved = *lr;
    }
    bool found = false;
    filter_visitor serialize_field{filtered, use_json, use_chrono_format, chrono_fmt, found};
    if (!size_resolved && !resolved) {
      /** canonical 順: 明示 root → binding_first 束縛 → root 実証 → 現在値 → 束縛 → root */
      if (var_ref.root_fallback == root_fb_proven && var_ref.is_explicit_root) {
        auto rr = for_each_field_ref(ex.root_value_, var_ref, serialize_field);
        if (!rr && rr.error().ec != error_code::unknown_key) return std::unexpected(rr.error());
        resolved = found;
      } else {
        if (var_ref.binding_first && var_ref.special == special_var_kind::none) {
          auto rb = try_resolve_loop_binding_filtered(ex, var_ref, filtered, use_json, use_chrono_format, chrono_fmt);
          if (!rb) return std::unexpected(rb.error());
          resolved = *rb;
        }
        if (!resolved && var_ref.root_fallback == root_fb_proven) {
          found = false;
          auto rr = for_each_field_ref(ex.root_value_, var_ref, serialize_field);
          if (!rr && rr.error().ec != error_code::unknown_key) return std::unexpected(rr.error());
          resolved = found;
        }
        if (!resolved) {
          found = false;
          auto r = for_each_field_ref(ex.value(), var_ref, serialize_field);
          if (!r && r.error().ec != error_code::unknown_key) return std::unexpected(r.error());
          resolved = found;
        }
        if (!resolved && var_ref.special == special_var_kind::none) {
          auto rb = try_resolve_loop_binding_filtered(ex, var_ref, filtered, use_json, use_chrono_format, chrono_fmt);
          if (!rb) return std::unexpected(rb.error());
          resolved = *rb;
        }
        if (!resolved && var_ref.root_fallback != root_fb_none) {
          found = false;
          auto rr = for_each_field_ref(ex.root_value_, var_ref, serialize_field);
          if (!rr && rr.error().ec != error_code::unknown_key) return std::unexpected(rr.error());
          resolved = found;
        }
      }
      if (!resolved) {
        return std::unexpected(error_ctx{.position = pc, .ec = error_code::unknown_key});
      }
    }
    /** フィルタの適用は後続の filter_* 命令を 1 件ずつ実行する（テンプレート記述順。
     *  旧実装は種別ごとのグループ順で適用していたため、add(1) | repeat(2) のような
     *  混在チェーンで順序が失われていた）。operand は旧互換のスキップ数として保持。 */
    ++pc;
    return {};
  }

  // -- ハンドラ関数群（双方のディスパッチパスで共有） --

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_literal(bc_executor& ex, std::size_t& pc, std::string&) {
    if (!hot_append(ex.out_, ex.bc_.literals[ex.bc_.instructions[pc].operand])) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_var(bc_executor& ex, std::size_t& pc, std::string&) {
    bool raw = ex.bc_.instructions[pc].op == bc_opcode::emit_var_raw;
    auto const& ref = ex.bc_.var_refs[ex.bc_.instructions[pc].operand];
    if (ref.is_dead) { ++pc; return {}; }
    if (!ref.is_explicit_root && ref.special == special_var_kind::this_) {
      ex.emit_var_value(ex.value(), raw);
      ++pc;
      return {};
    }
    if (ref.special != special_var_kind::none && resolve_loop_special(ex, ref, raw)) { ++pc; return {}; }
    if (ref.binding_first && ref.special == special_var_kind::none && try_resolve_loop_binding(ex, ref, raw)) {
      ++pc;
      return {};
    }
    if (ref.root_fallback == root_fb_proven && ref.is_explicit_root) {
      /** 明示 root.X: ルート型のみを走査し、値側・束縛へフォールバックしない */
      bool root_found = false;
      auto rr = for_each_field_ref(ex.root_value_, ref, [&](auto const& field) { root_found = true; ex.emit_var_value(field, raw); });
      if (!rr) return std::unexpected(rr.error());
      if (!root_found) return std::unexpected(error_ctx{.position = pc, .ec = error_code::unknown_key});
      ++pc;
      return {};
    }
    if (ref.root_fallback == root_fb_proven &&
        for_each_root_field_ref(ex, ref, [&](auto const& field) { ex.emit_var_value(field, raw); })) {
      /** 実証済みルート参照: 要素型の走査をスキップしてルート型を直接走査 */
      ++pc;
      return {};
    }
    bool        found = false;
    auto        r = for_each_field_ref(ex.value(), ref,[&](auto const& field) { found = true; ex.emit_var_value(field, raw); });
    if (!r && r.error().ec != error_code::unknown_key) return std::unexpected(r.error());
    if (found) { ++pc; return {}; }
    if (try_resolve_loop_binding(ex, ref, raw)) { ++pc; return {}; }
    if (ref.root_fallback != root_fb_none &&
        for_each_root_field_ref(ex, ref, [&](auto const& field) { ex.emit_var_value(field, raw); })) {
      ++pc;
      return {};
    }
    if (!r) return std::unexpected(r.error());
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_litvar(bc_executor& ex, std::size_t& pc, std::string&) {
    bool raw = ex.bc_.instructions[pc].op == bc_opcode::emit_litvar_raw;
    if (!hot_append(ex.out_, ex.bc_.literals[ex.bc_.instructions[pc].operand])) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
    auto const& ref = ex.bc_.var_refs[ex.bc_.instructions[pc].operand2];
    if (ref.is_dead) { ++pc; return {}; }
    if (!ref.is_explicit_root && ref.special == special_var_kind::this_) {
      ex.emit_var_value(ex.value(), raw);
      ++pc;
      return {};
    }
    if (ref.special != special_var_kind::none && resolve_loop_special(ex, ref, raw)) { ++pc; return {}; }
    if (ref.binding_first && ref.special == special_var_kind::none && try_resolve_loop_binding(ex, ref, raw)) {
      ++pc;
      return {};
    }
    if (ref.root_fallback == root_fb_proven && ref.is_explicit_root) {
      /** 明示 root.X: ルート型のみを走査し、値側・束縛へフォールバックしない */
      bool root_found = false;
      auto rr = for_each_field_ref(ex.root_value_, ref, [&](auto const& field) { root_found = true; ex.emit_var_value(field, raw); });
      if (!rr) return std::unexpected(rr.error());
      if (!root_found) return std::unexpected(error_ctx{.position = pc, .ec = error_code::unknown_key});
      ++pc;
      return {};
    }
    if (ref.root_fallback == root_fb_proven &&
        for_each_root_field_ref(ex, ref, [&](auto const& field) { ex.emit_var_value(field, raw); })) {
      /** 実証済みルート参照: 要素型の走査をスキップしてルート型を直接走査 */
      ++pc;
      return {};
    }
    bool        found = false;
    auto        r = for_each_field_ref(ex.value(), ref,[&](auto const& field) { found = true; ex.emit_var_value(field, raw); });
    if (!r && r.error().ec != error_code::unknown_key) return std::unexpected(r.error());
    if (found) { ++pc; return {}; }
    if (try_resolve_loop_binding(ex, ref, raw)) { ++pc; return {}; }
    if (ref.root_fallback != root_fb_none &&
        for_each_root_field_ref(ex, ref, [&](auto const& field) { ex.emit_var_value(field, raw); })) {
      ++pc;
      return {};
    }
    if (!r) return std::unexpected(r.error());
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_at_root(bc_executor& ex, std::size_t& pc, std::string&) {
    if constexpr (std::same_as<RootT, std::string> || std::same_as<RootT, std::string_view> || char_pointer_v<RootT>) {
      if (!html_escape_into(ex.out_, to_sv(ex.root_value_))) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
    } else if constexpr (serializable_v<RootT>) {
      serialize_value(ex.out_, ex.root_value_);
    }
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_at_root_field(bc_executor& ex, std::size_t& pc, std::string&) {
    bool raw = ex.bc_.instructions[pc].op == bc_opcode::emit_at_root_field_raw;
    auto const& ref = ex.bc_.var_refs[ex.bc_.instructions[pc].operand];
    auto r = for_each_field_ref(ex.root_value_, ref,[&](auto const& field) { ex.emit_var_value(field, raw); });
    if (!r) return std::unexpected(r.error());
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_this(bc_executor& ex, std::size_t& pc, std::string&) {
    bool const raw = (ex.bc_.instructions[pc].operand != 0);
    if constexpr (std::same_as<T, std::string> || std::same_as<T, std::string_view> || char_pointer_v<T>) {
      auto sv = to_sv(ex.value());
      if (raw) {
        if (!hot_append(ex.out_, sv.data(), sv.size())) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
      } else {
        if (!html_escape_into(ex.out_, sv)) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
      }
    } else {
      ex.emit_this_scratch_.clear();
      if constexpr (serializable_v<T>) {
        serialize_value(ex.emit_this_scratch_, ex.value());
      } else if constexpr (ct_glz_reflectable<T> && glz::write_supported<T, glz::JSON>) {
        if (auto ec = glz::write_json(ex.value(), ex.emit_this_scratch_)) {
          return std::unexpected(error_ctx{.position = pc, .ec = error_code::syntax_error});
        }
      }
      if (raw) {
        if (!hot_append(ex.out_, ex.emit_this_scratch_.data(), ex.emit_this_scratch_.size()))
          return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
      } else {
        if (!html_escape_into(ex.out_, ex.emit_this_scratch_))
          return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
      }
    }
    ++pc;
    return {};
  }

  /** @brief フィールド値のサイズを得る（1. .size() 利用 2. iterator distance）。
   *  文字列はバイト長、optional は 1/0、forward_list 等は走査で数える（VM/AOT 共通規則）。 */
  template <class FT>
  static std::uint64_t size_of_field(FT const& field) noexcept {
    using FTv = std::remove_cvref_t<FT>;
    if constexpr (requires { field.size(); }) {
      return static_cast<std::uint64_t>(field.size());
    } else if constexpr (char_pointer_v<FTv>) {
      return static_cast<std::uint64_t>(to_sv(field).size());
    } else if constexpr (forward_iterable<FTv>) {
      std::uint64_t n = 0;
      auto it = field.begin();
      auto end = field.end();
      for (; it != end; ++it) ++n;
      return n;
    } else if constexpr (is_std_optional_v<FTv>) {
      return field.has_value() ? 1u : 0u;
    } else {
      return 0;
    }
  }

  /** @brief .size 参照の値を解決する（canonical 順: root 実証 → 現在値 → 束縛（先祖リライト）→ root）。
   *  @param fn サイズ値（std::uint64_t）を受け取るコールバック
   *  @return 解決した場合は true、走査エラーは error を伝播する */
  template <class F>
  static std::expected<bool, error_ctx> resolve_size_ref_key(
      bc_executor const& ex, std::string_view key, std::uint32_t field_index, bool has_dot,
      std::uint8_t root_fallback, bool is_explicit_root, bool binding_first,
      std::span<std::uint32_t const> path_hints, F&& fn, std::size_t pc = 0) {
    std::optional<error_ctx> unsupported;
    auto visit = [&](auto const& field) {
      using FT = std::remove_cvref_t<decltype(field)>;
      if constexpr (single_pass_range<FT> && !requires { field.size(); }) {
        if (!unsupported) {
          unsupported = error_ctx{.position = pc,
                                  .ec = error_code::type_mismatch,
                                  .custom_error_message = "single-pass range without size() does not support .size"};
        }
      } else {
        fn(size_of_field(field));
      }
    };
    auto try_root = [&](auto const& visitor) -> bool {
      if (root_fallback == root_fb_none) return false;
      bool found_root = false;
      (void)for_each_field(ex.root_value_, key, field_index, has_dot, [&](auto const& field) {
        found_root = true;
        visitor(field);
      }, path_hints);
      return found_root;
    };
    if (root_fallback == root_fb_proven && try_root(visit)) {
      if (unsupported) return std::unexpected(*unsupported);
      return true;
    }
    /** 明示 root.X.size はルート型のみを走査する（値側・束縛へフォールバックしない） */
    if (root_fallback == root_fb_proven && is_explicit_root) return false;
    bool found = false;
    auto visit_found = [&](auto const& field) {
      found = true;
      visit(field);
    };
    auto r = for_each_field(ex.value(), key, field_index, has_dot, visit_found, path_hints);
    if (!r && r.error().ec != error_code::unknown_key) return std::unexpected(r.error());
    if (unsupported) return std::unexpected(*unsupported);
    if (!found) {
      /** 束縛パス（例: {{#outer}}{{inner.size}} → outer.inner、または {{#items}}{{items.children.size}}）は
       *  束縛要素のサブフィールド サイズを解決する。自己参照（{{#fl}}{{fl.size}}）は
       *  root のコンテナサイズを意味するため binding_first 時のみ束縛へ落とす。 */
      for (auto* lp = ex.loop_; lp && !found; lp = lp->parent) {
        if (lp->binding_size == nullptr) continue;
        bool const is_self = (key == lp->binding_name);
        bool const is_sub  = (key.starts_with(lp->binding_name) && key.size() > lp->binding_name.size() &&
                              key[lp->binding_name.size()] == '.');
        if ((is_self && binding_first) || is_sub) {
          auto bsz = lp->binding_size(lp->binding_elem, key, lp->binding_name, field_index);
          if (!bsz) {
            return std::unexpected(error_ctx{.position = pc, .ec = bsz.error().ec, .custom_error_message = bsz.error().custom_error_message});
          }
          if (bsz->has_value()) {
            fn(**bsz);
            found = true;
          }
        }
      }
    }
    if (!found && root_fallback != root_fb_none) {
      if (try_root(visit)) {
        if (unsupported) return std::unexpected(*unsupported);
        found = true;
      }
    }
    return found;
  }

  template <class F>
  static std::expected<bool, error_ctx> resolve_size_ref_value(bc_executor const& ex, bc_var_ref const& ref, F&& fn, std::size_t pc = 0) {
    return resolve_size_ref_key(ex, ref.key, ref.field_index, ref.has_dot, ref.root_fallback, ref.is_explicit_root,
                                ref.binding_first,
                                std::span<std::uint32_t const>{ref.path_indices.data(), ref.path_hint_len},
                                std::forward<F>(fn), pc);
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_var_size(bc_executor& ex, std::size_t& pc, std::string&) {
    auto const& ref = ex.bc_.var_refs[ex.bc_.instructions[pc].operand];
    std::uint64_t sz = 0;
    auto r = resolve_size_ref_value(ex, ref, [&](std::uint64_t v) { sz = v; }, pc);
    if (!r) return std::unexpected(r.error());
    if (!*r) return std::unexpected(error_ctx{.position = pc, .ec = error_code::unknown_key});
    std::array<char, 24> buf;
    auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), sz);
    if (ec == std::errc{}) {
      (void)hot_append(ex.out_, buf.data(), static_cast<std::size_t>(ptr - buf.data()));
    }
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_break(bc_executor& ex, std::size_t& pc, std::string&) {
    if (ex.loop_) ex.loop_->break_flag = true;
    pc = SIZE_MAX;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_continue(bc_executor& ex, std::size_t& pc, std::string&) {
    if (ex.loop_) ex.loop_->continue_flag = true;
    pc = SIZE_MAX;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_at_index(bc_executor& ex, std::size_t& pc, std::string&) {
    if (ex.loop_) {
      std::array<char, 16> buf;
      auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), ex.loop_->index);
      if (ec == std::errc{}) { if (!hot_append(ex.out_, buf.data(), static_cast<std::size_t>(ptr - buf.data()))) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory}); }
    }
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_at_index1(bc_executor& ex, std::size_t& pc, std::string&) {
    if (ex.loop_) {
      std::array<char, 16> buf;
      auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), ex.loop_->index + 1);
      if (ec == std::errc{}) { if (!hot_append(ex.out_, buf.data(), static_cast<std::size_t>(ptr - buf.data()))) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory}); }
    }
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_at_size(bc_executor& ex, std::size_t& pc, std::string&) {
    if (ex.loop_) {
      std::array<char, 16> buf;
      auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), ex.loop_->count);
      if (ec == std::errc{}) { if (!hot_append(ex.out_, buf.data(), static_cast<std::size_t>(ptr - buf.data()))) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory}); }
    }
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_at_first(bc_executor& ex, std::size_t& pc, std::string&) {
    if (ex.loop_ && ex.loop_->index == 0) { if (!hot_append(ex.out_, "true")) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory}); } else { if (!hot_append(ex.out_, "false")) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory}); }
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_at_last(bc_executor& ex, std::size_t& pc, std::string&) {
    if (ex.loop_ && ex.loop_->index + 1 == ex.loop_->count) { if (!hot_append(ex.out_, "true")) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory}); } else { if (!hot_append(ex.out_, "false")) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory}); }
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_at_key(bc_executor& ex, std::size_t& pc, std::string&) {
    if (ex.loop_) {
      if (!ex.loop_->key.empty()) {
        if (!html_escape_into(ex.out_, ex.loop_->key)) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory});
      } else {
        std::array<char, 16> buf;
        auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), ex.loop_->index);
        if (ec == std::errc{}) { if (!hot_append(ex.out_, buf.data(), static_cast<std::size_t>(ptr - buf.data()))) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory}); }
      }
    }
    ++pc;
    return {};
  }

  /** @brief 汎用文字列フィルタ（operand2 = string_filter 種別） */
  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_filter_string(bc_executor& ex, std::size_t& pc, std::string& filtered) {
    auto const& instr = ex.bc_.instructions[pc];
    auto        kind  = static_cast<string_filter>(instr.operand2);
    auto        arg   = static_cast<int>(instr.operand);
    string_filter_entry entry{kind, arg, 0};
    if (kind == string_filter::substr)
      entry.arg2 = static_cast<int>(instr.operand3);
    if (instr.operand3 != UINT32_MAX) {
      auto lit_idx = instr.operand3;
      if (lit_idx < ex.bc_.literals.size())
        entry.str_arg1 = ex.bc_.literals[lit_idx];
      if ((kind == string_filter::replace || kind == string_filter::pluralize) && lit_idx + 1 < ex.bc_.literals.size())
        entry.str_arg2 = ex.bc_.literals[lit_idx + 1];
    }
    if (auto r = apply_string_filter(filtered, entry); !r) return std::unexpected(r.error());
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_filter_int(bc_executor& ex, std::size_t& pc, std::string& filtered) {
    auto const& instr = ex.bc_.instructions[pc];
    auto        kind  = static_cast<int_filter>(instr.operand2);
    if (auto r = apply_int_filter(filtered, {kind, static_cast<int>(instr.operand)}); !r)
      return std::unexpected(r.error());
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_filter_float(bc_executor& ex, std::size_t& pc, std::string& filtered) {
    auto const& instr = ex.bc_.instructions[pc];
    auto        kind  = static_cast<float_filter>(instr.operand2);
    if (auto r = apply_float_filter(filtered, {kind, static_cast<int>(instr.operand)}); !r) return std::unexpected(r.error());
    ++pc;
    return {};
  }

  /** @brief JSONシリアライズヘルパー（glz::write_json を呼ぶ） */
  template <class Buffer, class V>
  static void json_serialize_value(Buffer& out, V const& value) {
    using U = std::remove_cvref_t<V>;
    if constexpr (is_std_optional_v<U>) {
      if (value.has_value()) {
        json_serialize_value(out, *value);
      } else {
        (void)hot_append(out, "null");
      }
    } else if constexpr (char_pointer_v<U>) {
      if (value) {
        std::string_view const sv{value};
        if constexpr (glz::write_supported<std::string_view, glz::JSON>) {
          (void)glz::write_json(sv, out);
        } else {
          serialize_value(out, sv);
        }
      } else {
        (void)hot_append(out, "null");
      }
    } else if constexpr (glz::write_supported<U, glz::JSON>) {
      (void)glz::write_json(value, out);
    } else if constexpr (serializable_v<U>) {
      serialize_value(out, value);
    }
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_resolve_filtered(bc_executor& ex, std::size_t& pc, std::string& filtered) {
    return do_resolve_filtered(ex, pc, filtered);
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_filtered(bc_executor& ex, std::size_t& pc, std::string& filtered) {
    bool raw = ex.bc_.instructions[pc].op == bc_opcode::emit_filtered_raw;
    if (raw) { if (!hot_append(ex.out_, filtered)) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory}); } else { if (!html_escape_into(ex.out_, filtered)) return std::unexpected(error_ctx{.position = pc, .ec = error_code::out_of_memory}); }
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_end(bc_executor&, std::size_t& pc, std::string&) {
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_halt(bc_executor&, std::size_t& pc, std::string&) {
    ++pc;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_section(bc_executor& ex, std::size_t& pc, std::string&) {
    return do_section(ex, pc);
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_inverted(bc_executor& ex, std::size_t& pc, std::string&) {
    return do_inverted(ex, pc);
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_if(bc_executor& ex, std::size_t& pc, std::string&) {
    auto const& instr = ex.bc_.instructions[pc];
    auto const& ref   = ex.bc_.var_refs[instr.operand2];
    auto cond_r = eval_var_truthy(ex, ref, pc);
    if (!cond_r) return std::unexpected(cond_r.error());
    bool cond = *cond_r;
    if (!cond) { pc = instr.operand; } else { ++pc; }
    return {};
  }

  /** @brief 数値比較は compare_ops.hpp の compare_values（VM/AOT 共用）を使用する */

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_if_cmp(bc_executor& ex, std::size_t& pc, std::string&) {
    auto const& instr = ex.bc_.instructions[pc];
    auto const& ref   = ex.bc_.var_refs[instr.operand2];
    bool cond = false;

    /** 型付き RHS オペランドの状態。数値化は compare_ops.hpp の parse_int_strict /
     *  parse_float_strict を整数・浮動小数で分離して使用する（AOT と同一規則）。
     *  inactive な loop メタ RHS は未解決のまま（0 と比較しない）。 */
    long long       rhs_num = 0;
    double          rhs_dbl = 0.0;
    bool            rhs_is_float = false; /**< RHS が浮動小数値を持つ（double で比較） */
    bool            rhs_num_ok = false;   /**< RHS が整数値を持つ */
    std::string_view rhs_str{};
    bool            rhs_str_ok = false;   /**< RHS が文字列値を持つ */
    bool            rhs_active = false;   /**< RHS が解決済み（未解決時は比較しない） */
    std::string     rhs_scratch{};        /**< ループ束縛由来の文字列 RHS の保持領域 */
    unsigned long long rhs_u64 = 0;       /**< RHS の unsigned 64bit 値（rhs_is_u64 が有効時） */
    bool            rhs_is_u64 = false;   /**< RHS が unsigned 64bit を持つ（桁落ち防止） */

    auto visit_rhs = [&](auto const& f) {
      using RT = std::remove_cvref_t<decltype(f)>;
      if constexpr (std::is_arithmetic_v<RT> || std::is_enum_v<RT>) {
        if constexpr (std::is_enum_v<RT>) {
          using UT = std::underlying_type_t<RT>;
          if constexpr (std::is_unsigned_v<UT> && sizeof(UT) == 8) {
            rhs_num    = static_cast<long long>(static_cast<UT>(f));
            rhs_u64    = static_cast<unsigned long long>(static_cast<UT>(f));
            rhs_is_u64 = true;
          } else {
            rhs_num = static_cast<long long>(static_cast<UT>(f));
          }
        } else if constexpr (std::floating_point<RT>) {
          rhs_dbl = static_cast<double>(f);
          rhs_is_float = true;
        } else if constexpr (std::is_unsigned_v<RT> && sizeof(RT) == 8) {
          /** unsigned 64bit は long long へのキャストで桁落ちするため u64 でも保持する */
          rhs_num       = static_cast<long long>(f);
          rhs_u64       = static_cast<unsigned long long>(f);
          rhs_is_u64    = true;
        } else {
          rhs_num = static_cast<long long>(f);
        }
        rhs_num_ok = true;
        rhs_active = true;
      } else if constexpr (std::same_as<RT, std::string> || std::same_as<RT, std::string_view> || char_pointer_v<RT>) {
        rhs_str = to_sv(f);
        rhs_str_ok = true;
        rhs_active = true;
        /** 数値文字列は数値比較にも使う（{{#if int_var == str_var}} を成立させる） */
        long long parsed = 0;
        if (parse_int_strict(rhs_str, parsed)) {
          rhs_num = parsed;
          rhs_num_ok = true;
        } else if (unsigned long long parsed_u = 0; parse_u64_strict(rhs_str, parsed_u)) {
          rhs_num    = static_cast<long long>(parsed_u);
          rhs_u64    = parsed_u;
          rhs_is_u64 = true;
          rhs_num_ok = true;
        } else if (double parsed_f = 0.0; parse_float_strict(rhs_str, parsed_f)) {
          rhs_dbl = parsed_f;
          rhs_is_float = true;
          rhs_num_ok = true;
        }
      } else if constexpr (is_std_optional_v<RT>) {
        if (f.has_value()) {
          using inner_t = std::remove_cvref_t<decltype(*f)>;
          if constexpr (std::is_arithmetic_v<inner_t> || std::is_enum_v<inner_t>) {
            if constexpr (std::floating_point<inner_t>) { rhs_dbl = static_cast<double>(*f); rhs_is_float = true; }
            else if constexpr (std::is_enum_v<inner_t>) {
              using UT = std::underlying_type_t<inner_t>;
              if constexpr (std::is_unsigned_v<UT> && sizeof(UT) == 8) {
                rhs_num    = static_cast<long long>(static_cast<UT>(*f));
                rhs_u64    = static_cast<unsigned long long>(static_cast<UT>(*f));
                rhs_is_u64 = true;
              } else {
                rhs_num = static_cast<long long>(static_cast<UT>(*f));
              }
            }
            else if constexpr (std::is_unsigned_v<inner_t> && sizeof(inner_t) == 8) {
              /** optional<unsigned 64bit> も桁落ちしないよう u64 で保持する */
              rhs_num    = static_cast<long long>(*f);
              rhs_u64    = static_cast<unsigned long long>(*f);
              rhs_is_u64 = true;
            }
            else { rhs_num = static_cast<long long>(*f); }
            rhs_num_ok = true;
            rhs_active = true;
          } else if constexpr (std::same_as<inner_t, std::string> || std::same_as<inner_t, std::string_view> || char_pointer_v<inner_t>) {
            rhs_str = to_sv(*f);
            rhs_str_ok = true;
            rhs_active = true;
            long long parsed = 0;
            if (parse_int_strict(rhs_str, parsed)) {
              rhs_num = parsed;
              rhs_num_ok = true;
            } else if (unsigned long long parsed_u = 0; parse_u64_strict(rhs_str, parsed_u)) {
              rhs_num    = static_cast<long long>(parsed_u);
              rhs_u64    = parsed_u;
              rhs_is_u64 = true;
              rhs_num_ok = true;
            } else if (double parsed_f = 0.0; parse_float_strict(rhs_str, parsed_f)) {
              rhs_dbl = parsed_f;
              rhs_is_float = true;
              rhs_num_ok = true;
            }
          }
        }
      }
    };

    switch (ref.compare_rhs_kind) {
      case compare_operand_kind::int_literal:
        rhs_num    = ref.int_filters.empty() ? 0 : ref.int_filters[0].arg;
        rhs_num_ok = true;
        rhs_active = true;
        break;
      case compare_operand_kind::int64_literal:
        rhs_num    = ref.compare_rhs_int64;
        rhs_num_ok = true;
        rhs_active = true;
        break;
      case compare_operand_kind::uint64_literal:
        rhs_num    = static_cast<long long>(ref.compare_rhs_uint64);
        rhs_u64    = ref.compare_rhs_uint64;
        rhs_is_u64 = true;
        rhs_num_ok = true;
        rhs_active = true;
        break;
      case compare_operand_kind::float_literal:
        rhs_dbl     = ref.compare_rhs_float;
        rhs_is_float = true;
        rhs_active  = true;
        break;
      case compare_operand_kind::string_literal:
        rhs_str    = ref.compare_rhs_text;
        rhs_str_ok = true;
        rhs_active = true;
        break;
      case compare_operand_kind::field:
      case compare_operand_kind::variable: {
        /** field / variable: 値 → root の順（variable はさらに外側ループ束縛）。
         *  コンパイル時の解決コンテキストは現在値型なので value() を先頭に、未解決ならルート型で再試行 */
        bool rhs_found = false;
        auto visit_rhs_found = [&](auto const& f) { rhs_found = true; visit_rhs(f); };
        auto const rhs_hints = std::span<std::uint32_t const>{ref.compare_rhs_path_indices.data(), ref.compare_rhs_path_hint_len};
        /** .size 右辺（{{#if x == items.size}}）: base のサイズを数値 RHS にする（値 → root の順） */
        if (ref.compare_rhs_is_size) {
          auto const rhs_text = std::string_view{ref.compare_rhs_text};
          std::string_view base_key = rhs_text.substr(0, rhs_text.size() - 5);
          /** root.X.size はルート値の X サイズ（値側走査を skip） */
          bool base_explicit_root = ref.compare_rhs_root;
          if (!base_explicit_root && base_key.starts_with("root.") && base_key.size() > 5) {
            base_key = base_key.substr(5);
            base_explicit_root = true;
          }
          auto const base_has_dot = (base_key.find('.') != std::string_view::npos);
          /** ドット付き基底の field_index は先頭セグメント基準のため、束縛サブパス解決のヒントには使わない */
          auto const base_field_index = base_has_dot ? UINT32_MAX : ref.compare_rhs_field_index;
          std::uint64_t rhs_sz = 0;
          auto rs = resolve_size_ref_key(
              ex, base_key, base_field_index, base_has_dot,
              base_explicit_root ? root_fb_proven : root_fb_unproven, base_explicit_root, false,
              rhs_hints, [&](std::uint64_t v) { rhs_sz = v; }, pc);
          if (!rs) return std::unexpected(rs.error());
          if (*rs) {
            rhs_found = true;
            rhs_num = static_cast<long long>(rhs_sz);
            rhs_num_ok = true;
            rhs_active = true;
            break;
          }
        }
        /** 明示 root.X の RHS は値側・束縛を走査せずルートのみ */
        if (!ref.compare_rhs_root) {
          (void)for_each_field(ex.value(), ref.compare_rhs_text, ref.compare_rhs_field_index, ref.compare_rhs_has_dot, visit_rhs_found, rhs_hints);
        }
        if (!rhs_found) {
          (void)for_each_field(ex.root_value_, ref.compare_rhs_text, ref.compare_rhs_field_index, ref.compare_rhs_has_dot, visit_rhs_found, rhs_hints);
        }
        if (!rhs_found && !ref.compare_rhs_root && ref.compare_rhs_kind == compare_operand_kind::variable) {
          /** 変数右辺がループ束縛（内包セクションの要素）の場合: 親スタックから数値/文字列を取り出して比較。
           *  binding_resolve は完全キーを受け取り内部で束縛名を除去する契約（eval_var_truthy と同一） */
          for (auto* lp = ex.loop_; lp && !rhs_found; lp = lp->parent) {
            if (!lp->binding_resolve) continue;
            if (ref.compare_rhs_text == lp->binding_name ||
                (ref.compare_rhs_text.starts_with(lp->binding_name) && ref.compare_rhs_text.size() > lp->binding_name.size() &&
                 ref.compare_rhs_text[lp->binding_name.size()] == '.')) {
              rhs_scratch.clear();
              if (lp->binding_resolve(rhs_scratch, ref.compare_rhs_text, false, lp->binding_elem, lp->binding_name, UINT32_MAX)) {
                rhs_found = true;
                rhs_active = true;
                std::string_view const val = rhs_scratch;
                long long lv{};
                double    dv{};
                if (parse_int_strict(val, lv)) {
                  rhs_num    = lv;
                  rhs_num_ok = true;
                } else if (unsigned long long uv{}; parse_u64_strict(val, uv)) {
                  rhs_num    = static_cast<long long>(uv);
                  rhs_u64    = uv;
                  rhs_is_u64 = true;
                  rhs_num_ok = true;
                } else if (parse_float_strict(val, dv)) {
                  rhs_dbl     = dv;
                  rhs_is_float = true;
                  rhs_num_ok  = true;
                } else {
                  rhs_str    = rhs_scratch;
                  rhs_str_ok = true;
                  rhs_num_ok = false;
                }
              }
            }
          }
        }
        break;
      }
      case compare_operand_kind::this_:
        /** 変数右辺が this: 現在要素そのものを RHS にする（数値/enum/文字列/optional を visit_rhs に適用）。
         *  ループ外では未解決（0 と比較しない） */
        if (ex.loop_) {
          visit_rhs(ex.value());
        }
        break;
      case compare_operand_kind::loop_special:
      case compare_operand_kind::parent_loop_special: {
        /** loop.* / loop.parent.* メタ右辺: ループ状態から数値化。ループ/親が非アクティブなら未解決 */
        auto* lp1  = ex.loop_;
        auto* par1 = lp1 ? lp1->parent : nullptr;
        bool  const want_parent = (ref.compare_rhs_kind == compare_operand_kind::parent_loop_special);
        bool        ok = want_parent ? (par1 != nullptr) : (lp1 != nullptr);
        if (ok) {
          auto const meta = ref.compare_rhs_special;
          long long lv = 0;
          if (want_parent) {
            switch (meta) {
            case special_var_kind::lp_index:    lv = par1->index; break;
            case special_var_kind::lp_index1:   lv = par1->index + 1; break;
            case special_var_kind::lp_size:     lv = par1->count; break;
            case special_var_kind::lp_is_first: lv = par1->index == 0 ? 1 : 0; break;
            case special_var_kind::lp_is_last:  lv = par1->index + 1 == par1->count ? 1 : 0; break;
            case special_var_kind::lp_is_even:  lv = par1->index % 2 == 0 ? 1 : 0; break;
            case special_var_kind::lp_is_odd:   lv = par1->index % 2 == 1 ? 1 : 0; break;
            default: ok = false; break;
            }
          } else {
            switch (meta) {
            case special_var_kind::loop_index:    lv = lp1->index; break;
            case special_var_kind::loop_index1:   lv = lp1->index + 1; break;
            case special_var_kind::loop_size:     lv = lp1->count; break;
            case special_var_kind::loop_is_first: lv = lp1->index == 0 ? 1 : 0; break;
            case special_var_kind::loop_is_last:  lv = lp1->index + 1 == lp1->count ? 1 : 0; break;
            case special_var_kind::loop_is_even:  lv = lp1->index % 2 == 0 ? 1 : 0; break;
            case special_var_kind::loop_is_odd:   lv = lp1->index % 2 == 1 ? 1 : 0; break;
            default: ok = false; break;
            }
          }
          if (ok) {
            rhs_num    = lv;
            rhs_num_ok = true;
            rhs_active = true;
          }
        }
        break;
      }
      case compare_operand_kind::none:
      default:
        break;
    }

    auto do_cmp_field = [&](auto const& field) {
      using FT = std::remove_cvref_t<decltype(field)>;
      if constexpr (std::is_arithmetic_v<FT>) {
        if (rhs_is_float) {
          /** いずれかが浮動小数なら double で比較 */
          cond = compare_values<double>(instr.op, static_cast<double>(field), rhs_dbl);
        } else if (rhs_num_ok) {
          if constexpr (std::floating_point<FT>) {
            cond = compare_values<double>(instr.op, static_cast<double>(field),
                                          rhs_is_u64 ? static_cast<double>(rhs_u64) : static_cast<double>(rhs_num));
          } else if constexpr (std::is_unsigned_v<FT> && sizeof(FT) == 8) {
            /** unsigned 64bit 同士はそのまま、符号付き RHS は混在比較（桁落ち防止） */
            if (rhs_is_u64) {
              cond = compare_values<unsigned long long>(instr.op, static_cast<unsigned long long>(field), rhs_u64);
            } else {
              cond = compare_unsigned_vs_ll(instr.op, field, rhs_num);
            }
          } else if (rhs_is_u64) {
            /** 符号付き LHS vs unsigned 64bit RHS: 負 LHS は非負 RHS より小さい（桁落ち防止） */
            cond = compare_ll_vs_unsigned(instr.op, static_cast<long long>(field), rhs_u64);
          } else {
            cond = compare_values<long long>(instr.op, static_cast<long long>(field), rhs_num);
          }
        } else if (rhs_str_ok && instr.op == bc_opcode::emit_if_ne) {
          /** 数値 LHS と非数値文字列 RHS は等しくない */
          cond = true;
        }
        /** 未解決 RHS（inactive な loop メタ等）は値 0 と比較せず cond は false のまま */
      } else if constexpr (std::is_enum_v<FT>) {
        /** enum LHS: underlying 整数に変換して算術比較と同じロジックで評価 */
        if (rhs_is_float) {
          cond = compare_values<double>(
              instr.op, static_cast<double>(static_cast<std::underlying_type_t<FT>>(field)), rhs_dbl);
        } else if (rhs_num_ok) {
          using underlying_type = std::underlying_type_t<FT>;
          auto const ev = static_cast<underlying_type>(field);
          if constexpr (std::is_unsigned_v<underlying_type>) {
            auto const uev = static_cast<unsigned long long>(ev);
            cond = rhs_is_u64 ? compare_values<unsigned long long>(instr.op, uev, rhs_u64)
                              : compare_unsigned_vs_ll(instr.op, uev, rhs_num);
          } else {
            auto const sev = static_cast<long long>(ev);
            cond = rhs_is_u64 ? compare_ll_vs_unsigned(instr.op, sev, rhs_u64)
                              : compare_values<long long>(instr.op, sev, rhs_num);
          }
        } else if (rhs_str_ok) {
          /** 文字列 RHS は列挙子名として narrowing なしで解決する（{{#if color == color_name}}） */
          if (auto ev = enum_name_to_underlying<FT>(rhs_str)) {
            using underlying_type = std::underlying_type_t<FT>;
            cond = compare_values<underlying_type>(instr.op, static_cast<underlying_type>(field), *ev);
          } else if (instr.op == bc_opcode::emit_if_ne) {
            cond = true;
          }
        }
      } else if constexpr (std::same_as<FT, std::string> || std::same_as<FT, std::string_view> || char_pointer_v<FT>) {
        auto sv = to_sv(field);
        if (rhs_str_ok) {
          /** RHS が文字列: 文字列として辞書順比較 */
          cond = compare_values(instr.op, sv, rhs_str);
        } else if (rhs_num_ok) {
          /** RHS が数値: LHS 文字列が数値として解釈できるなら数値比較（整数・浮動小数を分離）。
           *  unsigned 64bit RHS は符号/桁落ちしないよう専用経路で比較する（AOT と同一）。
           *  int/int64/uint64 リテラル RHS に対して LHS が整数として解釈できない場合は
           *  AOT と同じく浮動小数へフォールバックせず「等しくない」とする。 */
          bool const rhs_integer_literal = (ref.compare_rhs_kind == compare_operand_kind::int_literal ||
                                            ref.compare_rhs_kind == compare_operand_kind::int64_literal ||
                                            ref.compare_rhs_kind == compare_operand_kind::uint64_literal);
          long long lv{};
          unsigned long long uv{};
          if (parse_int_strict(sv, lv)) {
            if (rhs_is_float) {
              cond = compare_values<double>(instr.op, static_cast<double>(lv), rhs_dbl);
            } else if (rhs_is_u64) {
              cond = compare_ll_vs_unsigned(instr.op, lv, rhs_u64);
            } else {
              cond = compare_values<long long>(instr.op, lv, rhs_num);
            }
          } else if (parse_u64_strict(sv, uv)) {
            if (rhs_is_float) {
              cond = compare_values<double>(instr.op, static_cast<double>(uv), rhs_dbl);
            } else if (rhs_is_u64) {
              cond = compare_values<unsigned long long>(instr.op, uv, rhs_u64);
            } else {
              cond = compare_unsigned_vs_ll(instr.op, uv, rhs_num);
            }
          } else if (double dv{}; !rhs_integer_literal && parse_float_strict(sv, dv)) {
            cond = compare_values<double>(instr.op, dv, rhs_is_float ? rhs_dbl
                                               : rhs_is_u64 ? static_cast<double>(rhs_u64)
                                                            : static_cast<double>(rhs_num));
          } else if (instr.op == bc_opcode::emit_if_ne) {
            cond = true;
          }
        } else if (rhs_is_float) {
          /** RHS が浮動小数リテラル（{{#if s != 1.5}}）: LHS を数値として解釈して比較
           *  （AOT compareString の float_literal 経路と同一規則） */
          long long lv{};
          unsigned long long uv{};
          if (parse_int_strict(sv, lv)) {
            cond = compare_values<double>(instr.op, static_cast<double>(lv), rhs_dbl);
          } else if (parse_u64_strict(sv, uv)) {
            cond = compare_values<double>(instr.op, static_cast<double>(uv), rhs_dbl);
          } else if (double dv{}; parse_float_strict(sv, dv)) {
            cond = compare_values<double>(instr.op, dv, rhs_dbl);
          } else if (instr.op == bc_opcode::emit_if_ne) {
            cond = true;
          }
        }
      }
    };
    auto do_cmp = [&](auto const& field) {
      using FT = std::remove_cvref_t<decltype(field)>;
      if constexpr (is_std_optional_v<FT>) {
        /** optional LHS は有効値を展開して比較する（無効値は未解決 = 偽） */
        if (field.has_value()) {
          do_cmp_field(*field);
        }
      } else {
        do_cmp_field(field);
      }
    };
    if (!ref.is_explicit_root && ref.special == special_var_kind::this_ && ex.loop_) {
      /** ループ要素自身との比較: ループボディ executor の value() が現在要素 */
      do_cmp(ex.value());
    } else if (ref.is_size_ref) {
      /** .size 左辺（{{#if items.size == 2}}）: サイズ値との数値比較 */
      std::uint64_t sz = 0;
      auto r = resolve_size_ref_value(ex, ref, [&](std::uint64_t v) { sz = v; }, pc);
      if (!r) return std::unexpected(r.error());
      if (*r) {
        if (rhs_is_float) {
          cond = compare_values<double>(instr.op, static_cast<double>(sz), rhs_dbl);
        } else if (rhs_num_ok) {
          if (rhs_is_u64) {
            cond = compare_values<unsigned long long>(instr.op, static_cast<unsigned long long>(sz), rhs_u64);
          } else {
            cond = compare_unsigned_vs_ll(instr.op, static_cast<unsigned long long>(sz), rhs_num);
          }
        } else if (rhs_str_ok && instr.op == bc_opcode::emit_if_ne) {
          cond = true;
        }
      }
    } else if (!ref.is_explicit_root && ref.special != special_var_kind::none &&
               ref.special != special_var_kind::loop_unknown &&
               ref.special != special_var_kind::lp_unknown && ex.loop_) {
      /** loop.* / loop.parent.* メタ値の数値比較（真偽系は 0/1 に数値化）。
       *  未知メンバー（loop.foo 等）はメタ値でないため実在フィールド走査へフォールバック。 */
      long long lv = 0;
      bool      ok = true;
      auto*     par = ex.loop_->parent;
      switch (ref.special) {
      case special_var_kind::loop_index:    lv = ex.loop_->index; break;
      case special_var_kind::loop_index1:   lv = ex.loop_->index + 1; break;
      case special_var_kind::loop_size:     lv = ex.loop_->count; break;
      case special_var_kind::loop_is_first: lv = ex.loop_->index == 0 ? 1 : 0; break;
      case special_var_kind::loop_is_last:  lv = ex.loop_->index + 1 == ex.loop_->count ? 1 : 0; break;
      case special_var_kind::loop_is_even:  lv = ex.loop_->index % 2 == 0 ? 1 : 0; break;
      case special_var_kind::loop_is_odd:   lv = ex.loop_->index % 2 == 1 ? 1 : 0; break;
      case special_var_kind::lp_index:      ok = par != nullptr; lv = par ? par->index : 0; break;
      case special_var_kind::lp_index1:     ok = par != nullptr; lv = par ? par->index + 1 : 0; break;
      case special_var_kind::lp_size:       ok = par != nullptr; lv = par ? par->count : 0; break;
      case special_var_kind::lp_is_first:   ok = par != nullptr; lv = par && par->index == 0 ? 1 : 0; break;
      case special_var_kind::lp_is_last:    ok = par != nullptr; lv = par && par->index + 1 == par->count ? 1 : 0; break;
      case special_var_kind::lp_is_even:    ok = par != nullptr; lv = par && par->index % 2 == 0 ? 1 : 0; break;
      case special_var_kind::lp_is_odd:     ok = par != nullptr; lv = par && par->index % 2 == 1 ? 1 : 0; break;
      default: ok = false; break;
      }
      if (ok) {
        if (rhs_is_float) {
          cond = compare_values<double>(instr.op, static_cast<double>(lv), rhs_dbl);
        } else if (rhs_num_ok) {
          cond = rhs_is_u64 ? compare_ll_vs_unsigned(instr.op, lv, rhs_u64)
                            : compare_values<long long>(instr.op, lv, rhs_num);
        } else if (rhs_str_ok && instr.op == bc_opcode::emit_if_ne) {
          cond = true;
        }
        /** 未解決 RHS は 0 と比較しない */
      }
    } else {
      /** canonical 順: 束縛（binding_first 実証時は最優先）→ root 実証 → 現在値 → 束縛 → root */
      bool lhs_found = false;
      auto cmp_binding = [&]() -> bool {
        for (auto* lp = ex.loop_; lp; lp = lp->parent) {
          if (!lp->binding_resolve) continue;
          if (ref.key == lp->binding_name ||
              (ref.key.starts_with(lp->binding_name) && ref.key.size() > lp->binding_name.size() &&
               ref.key[lp->binding_name.size()] == '.')) {
            /** binding_resolve は完全キーを受け取り内部で束縛名を除去する契約 */
            std::string scratch;
            if (lp->binding_resolve(scratch, ref.key, false, lp->binding_elem, lp->binding_name, UINT32_MAX)) {
              long long lv{};
              double    dv{};
              unsigned long long bu{};
              if (parse_int_strict(scratch, lv)) {
                if (rhs_is_float) {
                  cond = compare_values<double>(instr.op, static_cast<double>(lv), rhs_dbl);
                } else if (rhs_is_u64) {
                  cond = compare_ll_vs_unsigned(instr.op, lv, rhs_u64);
                } else if (rhs_num_ok) {
                  cond = compare_values<long long>(instr.op, lv, rhs_num);
                } else if (rhs_str_ok && instr.op == bc_opcode::emit_if_ne) {
                  cond = true;
                }
              } else if (parse_u64_strict(scratch, bu)) {
                if (rhs_is_float) {
                  cond = compare_values<double>(instr.op, static_cast<double>(bu), rhs_dbl);
                } else if (rhs_is_u64) {
                  cond = compare_values<unsigned long long>(instr.op, bu, rhs_u64);
                } else if (rhs_num_ok) {
                  cond = compare_unsigned_vs_ll(instr.op, bu, rhs_num);
                } else if (rhs_str_ok && instr.op == bc_opcode::emit_if_ne) {
                  cond = true;
                }
              } else if (parse_float_strict(scratch, dv)) {
                if (rhs_is_float) {
                  cond = compare_values<double>(instr.op, dv, rhs_dbl);
                } else if (rhs_num_ok) {
                  cond = compare_values<double>(instr.op, dv, rhs_is_u64 ? static_cast<double>(rhs_u64)
                                                                          : static_cast<double>(rhs_num));
                } else if (rhs_str_ok && instr.op == bc_opcode::emit_if_ne) {
                  cond = true;
                }
              } else if (rhs_str_ok) {
                std::string_view bsv{scratch};
                cond = compare_values(instr.op, bsv, rhs_str);
              } else if (rhs_active && instr.op == bc_opcode::emit_if_ne) {
                cond = true;
              }
              return true;
            }
          }
        }
        return false;
      };
      if (ref.root_fallback == root_fb_proven && ref.is_explicit_root) {
        /** 明示 root.X はルート型のみを走査する（値側・束縛へフォールバックしない） */
        (void)for_each_root_field_ref(ex, ref, do_cmp);
      } else {
        if (ref.binding_first && ref.special == special_var_kind::none) {
          lhs_found = cmp_binding();
        }
        if (!lhs_found && ref.root_fallback == root_fb_proven) {
          lhs_found = for_each_root_field_ref(ex, ref, do_cmp);
        }
        if (!lhs_found) {
          auto do_cmp_found = [&](auto const& field) { lhs_found = true; do_cmp(field); };
          (void)for_each_field_ref(ex.value(), ref, do_cmp_found);
        }
        if (!lhs_found) {
          lhs_found = cmp_binding();
        }
        if (!lhs_found && ref.root_fallback != root_fb_none) {
          (void)for_each_root_field_ref(ex, ref, do_cmp);
        }
      }
    }
    if (!cond) { pc = instr.operand; } else { ++pc; }
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_if_logic(bc_executor& ex, std::size_t& pc, std::string&) {
    auto const& instr = ex.bc_.instructions[pc];
    auto const& lhs_ref = ex.bc_.var_refs[instr.operand2];
    bool cond = false;
    auto lhs_r = eval_var_truthy(ex, lhs_ref, pc);
    if (!lhs_r) return std::unexpected(lhs_r.error());
    bool lhs = *lhs_r;
    if (instr.op == bc_opcode::emit_if_not) {
      cond = !lhs;
    } else {
      auto const& rhs_ref = ex.bc_.var_refs[instr.operand3];
      auto rhs_r = eval_var_truthy(ex, rhs_ref, pc);
      if (!rhs_r) return std::unexpected(rhs_r.error());
      bool rhs_val = *rhs_r;
      cond = (instr.op == bc_opcode::emit_if_or) ? (lhs || rhs_val) : (lhs && rhs_val);
    }
    if (!cond) { pc = instr.operand; } else { ++pc; }
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_else(bc_executor& ex, std::size_t& pc, std::string&) {
    pc = ex.bc_.instructions[pc].operand;
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_endif(bc_executor&, std::size_t& pc, std::string&) {
    ++pc;
    return {};
  }

  static std::expected<void, error_ctx> handle_emit_at_section(bc_executor& ex, std::size_t& pc, std::string&) {
    auto const& instr = ex.bc_.instructions[pc];
    bool cond = false;
    if (ex.loop_) {
      auto kind = instr.operand2;
      if (kind == 0) { cond = ex.loop_->index > 0; }
      else if (kind == 1) { cond = ex.loop_->index == 0; }
      else if (kind == 2) { cond = ex.loop_->index + 1 == ex.loop_->count; }
      else if (kind == 3) { cond = true; }                            // loop.index1 はループ内で常に真
      else if (kind == 4) { cond = ex.loop_->count != 0; }            // loop.size
    }
    if (cond) {
      auto body_end = instr.operand;
      auto r = ex.execute_impl(pc + 1, body_end - 1);
      if (!r) return std::unexpected(r.error());
      pc = body_end;
    } else {
      pc = instr.operand;
    }
    return {};
  }

  static std::expected<void, error_ctx> handle_emit_at_inverted(bc_executor& ex, std::size_t& pc, std::string&) {
    auto const& instr = ex.bc_.instructions[pc];
    bool cond = false;
    if (ex.loop_) {
      auto kind = instr.operand2;
      if (kind == 0) { cond = ex.loop_->index != 0; }
      else if (kind == 1) { cond = ex.loop_->index == 0; }
      else if (kind == 2) { cond = ex.loop_->index + 1 == ex.loop_->count; }
      else if (kind == 3) { cond = true; }                            // loop.index1
      else if (kind == 4) { cond = ex.loop_->count != 0; }            // loop.size
    }
    if (cond) {
      pc = instr.operand;
    } else {
      auto body_end = instr.operand;
      auto r = ex.execute_impl(pc + 1, body_end - 1);
      if (!r) return std::unexpected(r.error());
      pc = body_end;
    }
    return {};
  }

  INJAMM_ALWAYS_INLINE static std::expected<void, error_ctx> handle_emit_if_filtered(bc_executor& ex, std::size_t& pc, std::string& filtered) {
    auto const& instr = ex.bc_.instructions[pc];
    bool cond = !filtered.empty() && filtered != "false" && filtered != "0";
    if (instr.operand3 != 0) cond = !cond;  // !x | filter: フィルタ結果を否定して判定
    if (!cond) { pc = instr.operand; } else { ++pc; }
    return {};
  }

  static std::expected<void, error_ctx> handle_call_partial(bc_executor& ex, std::size_t& pc, std::string&) {
    auto const& instr = ex.bc_.instructions[pc];
    if (instr.operand >= ex.bc_.partial_entries.size()) {
      return std::unexpected(error_ctx{.position = pc, .ec = error_code::syntax_error});
    }
    auto const& entry = ex.bc_.partial_entries[instr.operand];
    if (!entry.bc) {
      return std::unexpected(error_ctx{.position = pc, .ec = error_code::syntax_error});
    }
    /** partial 本体のコンパイルエラー（循環参照等）は実行時エラーとして表面化させる */
    if (entry.bc->error.ec != error_code::none) [[unlikely]] {
      return std::unexpected(entry.bc->error);
    }
    bc_executor<T, RootT, Sink> child_exec(*entry.bc, ex.value(), ex.root_value_, ex.loop_, ex.out_, ex.filtered_shared_ ? ex.filtered_shared_ : &ex.filtered_scratch_);
    auto r = child_exec.execute();
    if (!r)
      return std::unexpected(r.error());
    ++pc;
    return {};
  }

public:
  bc_executor(bytecode const& bc, T const& value, RootT const& root_value, bc_loop_state const* loop, Sink& out, std::string* shared_filtered = nullptr) : bc_(bc), value_ptr_(&value), root_value_(root_value), loop_(loop), out_(out), filtered_shared_(shared_filtered) {}

  /** @brief 現在値を後から set_value で設定する再利用向けコンストラクタ */
  bc_executor(bytecode const& bc, RootT const& root_value, bc_loop_state const* loop, Sink& out, std::string* shared_filtered = nullptr) : bc_(bc), value_ptr_(nullptr), root_value_(root_value), loop_(loop), out_(out), filtered_shared_(shared_filtered) {}

  /** @brief 現在値参照を差し替える（セクションループで子 executor を再利用するため） */
  void set_value(T const& value) noexcept { value_ptr_ = &value; }
  void set_value(T const&&) = delete;

  /** @brief 現在値参照 */
  T const& value() const noexcept { return *value_ptr_; }

  /**
   * @brief バイトコードの実行を開始する
   * @return std::expected<void, error_ctx> 実行結果
   */
  std::expected<void, error_ctx> execute() { return execute_impl(0, bc_.instructions.size()); }

  /** @brief 指定範囲が直線の litvar/リテラル出力のみで構成されているか（セクション子ボディ高速パス用） */
  static bool is_section_simple_range(bytecode const& bc, std::size_t start, std::size_t end) noexcept {
    for (std::size_t i = start; i < end; ++i) {
      switch (bc.instructions[i].op) {
      case bc_opcode::emit_literal:
      case bc_opcode::emit_litvar:
      case bc_opcode::emit_litvar_raw:
        break;
      default:
        /** 通常の emit_var / emit_var_raw を含むボディは execute_section_simple_range より
         *  execute_impl の threaded dispatch の方が速い（Config テンプレート回帰 #132）。 */
        return false;
      }
    }
    return true;
  }

  /** @brief 直線ボディ専用の軽量ディスパッチ（execute_impl の分岐 switch を経由しない） */
  std::expected<void, error_ctx> execute_section_simple_range(std::size_t start, std::size_t end) {
    std::string& filtered_value_ = filtered_shared_ ? *filtered_shared_ : filtered_scratch_;
    std::size_t  pc = start;
    while (pc < end) {
      std::expected<void, error_ctx> r;
      switch (bc_.instructions[pc].op) {
      case bc_opcode::emit_literal:
        r = handle_emit_literal(*this, pc, filtered_value_);
        break;
      case bc_opcode::emit_var:
      case bc_opcode::emit_var_raw:
        r = handle_emit_var(*this, pc, filtered_value_);
        break;
      case bc_opcode::emit_litvar:
      case bc_opcode::emit_litvar_raw:
        r = handle_emit_litvar(*this, pc, filtered_value_);
        break;
      default:
        return execute_impl(pc, end);
      }
      if (!r) return r;
    }
    return {};
  }

  /**
   * @brief バイトコードを指定範囲で実行する（内部実装）
   * @param start 開始インデックス
   * @param end 終了インデックス（排他）
   * @return std::expected<void, error_ctx> 実行結果
   * @details GCC の computed goto（threaded code）を用いた高速ディスパッチと、
   *          汎用性のための switch ベースのフォールバックを #if で切り替える。
   *          各命令ハンドラは L_emit_* ラベルとして実装され、DISPATCH マクロで
   *          次の命令にジャンプする。
   */
  std::expected<void, error_ctx> execute_impl(std::size_t start, std::size_t end) {
    std::size_t pc = start;
    std::string& filtered_value_ = filtered_shared_ ? *filtered_shared_ : filtered_scratch_;
    filtered_value_.clear();

    // 高速パス: emit_litvar + emit_literal + halt のみの単純テンプレート
    // ありふれた自明なテンプレートでは computed-goto のディスパッチオーバーヘッドをスキップする
    // is_simple はコンパイル時に決定済み（実行時走査なし）。
    if constexpr (INJAMM_FAST_PATH) {
      if (bc_.is_simple) {
          for (auto i = start; i < end; ++i) {
            auto const& instr = bc_.instructions[i];
            switch (instr.op) {
              case bc_opcode::emit_literal:
                if (!hot_append(out_, bc_.literals[instr.operand])) return std::unexpected(error_ctx{.position = i, .ec = error_code::out_of_memory});
                break;
              case bc_opcode::emit_litvar:
              case bc_opcode::emit_litvar_raw: {
                if (!hot_append(out_, bc_.literals[instr.operand])) return std::unexpected(error_ctx{.position = i, .ec = error_code::out_of_memory});
                auto const& ref = bc_.var_refs[instr.operand2];
                if (ref.is_dead) break;
                bool raw = (instr.op == bc_opcode::emit_litvar_raw);
                if (ref.special == special_var_kind::none || !resolve_loop_special(*this, ref, raw)) {
                  bool found = false;
                  if (ref.root_fallback == root_fb_proven && ref.is_explicit_root) {
                    /** 明示 root.X はルート型のみを走査する（partial 内でも値側へ落とさない） */
                    auto rr = for_each_field_ref(root_value_, ref,
                      [&](auto const& field) { found = true; emit_var_value(field, raw); });
                    if (!rr) return std::unexpected(rr.error());
                    if (!found) return std::unexpected(error_ctx{.position = i, .ec = error_code::unknown_key});
                  } else if (ref.binding_first && ref.special == special_var_kind::none && try_resolve_loop_binding(*this, ref, raw)) [[unlikely]] {
                    found = true;
                  } else {
                    auto r = for_each_field_ref(value(), ref,
                      [&](auto const& field) { found = true; emit_var_value(field, raw); });
                    if (!r && r.error().ec != error_code::unknown_key) [[unlikely]] return std::unexpected(r.error());
                    if (!found) [[unlikely]] {
                      if (try_resolve_loop_binding(*this, ref, raw)) found = true;
                      else if (!r) return std::unexpected(r.error());
                    }
                  }
                  (void)found;
                }
                break;
              }
              case bc_opcode::emit_var:
              case bc_opcode::emit_var_raw: {
                auto const& ref = bc_.var_refs[instr.operand];
                if (ref.is_dead) break;
                bool raw = (instr.op == bc_opcode::emit_var_raw);
                if (ref.special == special_var_kind::none || !resolve_loop_special(*this, ref, raw)) {
                  bool        found = false;
                  if (ref.root_fallback == root_fb_proven && ref.is_explicit_root) {
                    /** 明示 root.X はルート型のみを走査する（partial 内でも値側へ落とさない） */
                    auto rr = for_each_field_ref(root_value_, ref,
                      [&](auto const& field) { found = true; emit_var_value(field, raw); });
                    if (!rr) return std::unexpected(rr.error());
                    if (!found) return std::unexpected(error_ctx{.position = i, .ec = error_code::unknown_key});
                  } else if (ref.binding_first && ref.special == special_var_kind::none && try_resolve_loop_binding(*this, ref, raw)) {
                    found = true;
                  } else {
                    auto r = for_each_field_ref(value(), ref,
                      [&](auto const& field) { found = true; emit_var_value(field, raw); });
                    if (!r && r.error().ec != error_code::unknown_key) return std::unexpected(r.error());
                    if (!found && try_resolve_loop_binding(*this, ref, raw)) found = true;
                    else if (!r) return std::unexpected(r.error());
                  }
                  (void)found;
                }
                break;
              }
              case bc_opcode::halt:
                return {};
              default:
                // is_simple 保証の破れ。黙って出力を打ち切らずエラーを返す。
                return std::unexpected(error_ctx{.position = i, .ec = error_code::syntax_error});
            }
          }
          return {};
        }
      }

#if defined(__GNUC__) && !defined(__clang__) && defined(INJAMM_THREADED_DISPATCH)
    /**
     * GCC computed goto（threaded code dispatch）
     * 各バイトコードにラベルアドレスを割り当て、DISPATCH マクロで直接ジャンプする。
     * switch 文と比較して分岐予測の精度が向上し実行が高速化する。
     * 対応: GCC のみ（Clang は computed goto をサポートしない）
     */
    static void* const dispatch_table[] = {
        &&L_emit_literal,
        &&L_emit_var,
        &&L_emit_var_raw,
        &&L_emit_section,
        &&L_emit_end,
        &&L_emit_inverted,
        &&L_emit_at_index,
        &&L_emit_at_first,
        &&L_emit_at_last,
        &&L_emit_if,
        &&L_emit_if_cmp,
        &&L_emit_if_cmp,
        &&L_emit_if_cmp,
        &&L_emit_if_cmp,
        &&L_emit_if_cmp,
        &&L_emit_if_cmp,
        &&L_emit_else,
        &&L_emit_endif,
        &&L_emit_at_section,
        &&L_emit_at_inverted,
        &&L_emit_litvar,
        &&L_emit_litvar_raw,
        &&L_emit_at_root,
        &&L_emit_at_root_field,
        &&L_emit_at_root_field_raw,
        &&L_emit_at_key,
        &&L_emit_this,
        &&L_resolve_filtered,
        &&L_filter_string,
        &&L_filter_int,
        &&L_filter_float,
        &&L_emit_filtered,
        &&L_emit_filtered_raw,
        &&L_emit_if_filtered,
        &&L_emit_break,
        &&L_emit_continue,
        &&L_emit_at_index1,
        &&L_emit_at_size,
        &&L_emit_var_size,
        &&L_emit_if_logic,
        &&L_emit_if_logic,
        &&L_emit_if_not,
        &&L_call_partial,
        &&L_halt,
    };
    static_assert(std::size(dispatch_table) == static_cast<std::size_t>(bc_opcode::halt) + 1, "dispatch_table size mismatch");

/** @brief 現在の命令のオペコードに対応するラベルにジャンプする（実行範囲外なら終了） */
#define DISPATCH()                                                         \
  do {                                                                     \
    if (pc >= end)                                                         \
      goto L_halt;                                                         \
    auto _op = static_cast<unsigned>(bc_.instructions[pc].op);             \
    if (_op >= std::size(dispatch_table)) [[unlikely]]                     \
      return std::unexpected(error_ctx{.position = pc, .ec = error_code::syntax_error}); \
    goto* dispatch_table[_op];                                             \
  } while (0)

#define HANDLE(fn)                                                         \
  do {                                                                     \
    if (auto _r = fn(*this, pc, filtered_value_); !_r)                     \
      return _r;                                                           \
  } while (0)

    if (pc >= end)
      goto L_halt;
    DISPATCH();

  L_emit_literal: { HANDLE(handle_emit_literal); DISPATCH(); }

  L_emit_var:
  L_emit_var_raw: { HANDLE(handle_emit_var); DISPATCH(); }

  L_emit_section: { HANDLE(handle_emit_section); DISPATCH(); }

  L_emit_end: { HANDLE(handle_emit_end); DISPATCH(); }

  L_emit_inverted: { HANDLE(handle_emit_inverted); DISPATCH(); }

  L_emit_at_index: { HANDLE(handle_emit_at_index); DISPATCH(); }

  L_emit_at_index1: { HANDLE(handle_emit_at_index1); DISPATCH(); }

  L_emit_at_size: { HANDLE(handle_emit_at_size); DISPATCH(); }

  L_emit_var_size: { HANDLE(handle_emit_var_size); DISPATCH(); }

  L_emit_at_first: { HANDLE(handle_emit_at_first); DISPATCH(); }

  L_emit_at_last: { HANDLE(handle_emit_at_last); DISPATCH(); }

  L_emit_if: { HANDLE(handle_emit_if); DISPATCH(); }

  L_emit_if_cmp: { HANDLE(handle_emit_if_cmp); DISPATCH(); }

  L_emit_if_not: { HANDLE(handle_emit_if_logic); DISPATCH(); }

  L_emit_if_logic: { HANDLE(handle_emit_if_logic); DISPATCH(); }

  L_emit_else: { HANDLE(handle_emit_else); DISPATCH(); }

  L_emit_endif: { HANDLE(handle_emit_endif); DISPATCH(); }

  L_emit_at_section: { HANDLE(handle_emit_at_section); DISPATCH(); }

  L_emit_at_inverted: { HANDLE(handle_emit_at_inverted); DISPATCH(); }

  L_emit_litvar:
  L_emit_litvar_raw: { HANDLE(handle_emit_litvar); DISPATCH(); }

  L_emit_at_root: { HANDLE(handle_emit_at_root); DISPATCH(); }

  L_emit_at_root_field:
  L_emit_at_root_field_raw: { HANDLE(handle_emit_at_root_field); DISPATCH(); }

  L_emit_at_key: { HANDLE(handle_emit_at_key); DISPATCH(); }

  L_emit_this: { HANDLE(handle_emit_this); DISPATCH(); }

  L_resolve_filtered: { HANDLE(handle_resolve_filtered); DISPATCH(); }

  L_filter_string: { HANDLE(handle_filter_string); DISPATCH(); }

  L_filter_int: { HANDLE(handle_filter_int); DISPATCH(); }

  L_filter_float: { HANDLE(handle_filter_float); DISPATCH(); }

  L_emit_filtered: { HANDLE(handle_emit_filtered); DISPATCH(); }

  L_emit_filtered_raw: { HANDLE(handle_emit_filtered); DISPATCH(); }

  L_emit_if_filtered: { HANDLE(handle_emit_if_filtered); DISPATCH(); }

  L_emit_break: { HANDLE(handle_emit_break); return {}; }

  L_emit_continue: { HANDLE(handle_emit_continue); return {}; }

  L_call_partial: { HANDLE(handle_call_partial); DISPATCH(); }

  /** @brief プログラム終端 */
  L_halt: { return {}; }

#undef DISPATCH
#undef HANDLE

#else
    /**
     * Clang 等 computed goto 非対応コンパイラ向けフォールバック。
     * 関数ポインタテーブルではなく switch による直接呼び出しにすることで、
     * コンパイラのジャンプテーブル生成とハンドラのインライン展開を可能にする。
     */
    while (pc < end) {
      std::expected<void, error_ctx> r;
      switch (bc_.instructions[pc].op) {
      case bc_opcode::emit_literal:           r = handle_emit_literal(*this, pc, filtered_value_); break;
      case bc_opcode::emit_var:
      case bc_opcode::emit_var_raw:           r = handle_emit_var(*this, pc, filtered_value_); break;
      case bc_opcode::emit_section:           r = handle_emit_section(*this, pc, filtered_value_); break;
      case bc_opcode::emit_end:               r = handle_emit_end(*this, pc, filtered_value_); break;
      case bc_opcode::emit_inverted:          r = handle_emit_inverted(*this, pc, filtered_value_); break;
      case bc_opcode::emit_at_index:          r = handle_emit_at_index(*this, pc, filtered_value_); break;
      case bc_opcode::emit_at_first:          r = handle_emit_at_first(*this, pc, filtered_value_); break;
      case bc_opcode::emit_at_last:           r = handle_emit_at_last(*this, pc, filtered_value_); break;
      case bc_opcode::emit_if:                r = handle_emit_if(*this, pc, filtered_value_); break;
      case bc_opcode::emit_if_eq:
      case bc_opcode::emit_if_ne:
      case bc_opcode::emit_if_gt:
      case bc_opcode::emit_if_gte:
      case bc_opcode::emit_if_lt:
      case bc_opcode::emit_if_lte:            r = handle_emit_if_cmp(*this, pc, filtered_value_); break;
      case bc_opcode::emit_else:              r = handle_emit_else(*this, pc, filtered_value_); break;
      case bc_opcode::emit_endif:             r = handle_emit_endif(*this, pc, filtered_value_); break;
      case bc_opcode::emit_at_section:        r = handle_emit_at_section(*this, pc, filtered_value_); break;
      case bc_opcode::emit_at_inverted:       r = handle_emit_at_inverted(*this, pc, filtered_value_); break;
      case bc_opcode::emit_litvar:
      case bc_opcode::emit_litvar_raw:        r = handle_emit_litvar(*this, pc, filtered_value_); break;
      case bc_opcode::emit_at_root:           r = handle_emit_at_root(*this, pc, filtered_value_); break;
      case bc_opcode::emit_at_root_field:
      case bc_opcode::emit_at_root_field_raw: r = handle_emit_at_root_field(*this, pc, filtered_value_); break;
      case bc_opcode::emit_at_key:            r = handle_emit_at_key(*this, pc, filtered_value_); break;
      case bc_opcode::emit_this:              r = handle_emit_this(*this, pc, filtered_value_); break;
      case bc_opcode::resolve_filtered:       r = handle_resolve_filtered(*this, pc, filtered_value_); break;
      case bc_opcode::filter_string:          r = handle_filter_string(*this, pc, filtered_value_); break;
      case bc_opcode::filter_int:             r = handle_filter_int(*this, pc, filtered_value_); break;
      case bc_opcode::filter_float:           r = handle_filter_float(*this, pc, filtered_value_); break;
      case bc_opcode::emit_filtered:
      case bc_opcode::emit_filtered_raw:      r = handle_emit_filtered(*this, pc, filtered_value_); break;
      case bc_opcode::emit_if_filtered:       r = handle_emit_if_filtered(*this, pc, filtered_value_); break;
      case bc_opcode::emit_break:             r = handle_emit_break(*this, pc, filtered_value_); break;
      case bc_opcode::emit_continue:          r = handle_emit_continue(*this, pc, filtered_value_); break;
      case bc_opcode::emit_at_index1:         r = handle_emit_at_index1(*this, pc, filtered_value_); break;
      case bc_opcode::emit_at_size:           r = handle_emit_at_size(*this, pc, filtered_value_); break;
      case bc_opcode::emit_var_size:          r = handle_emit_var_size(*this, pc, filtered_value_); break;
      case bc_opcode::emit_if_or:
      case bc_opcode::emit_if_and:
      case bc_opcode::emit_if_not:            r = handle_emit_if_logic(*this, pc, filtered_value_); break;
      case bc_opcode::call_partial:           r = handle_call_partial(*this, pc, filtered_value_); break;
      case bc_opcode::halt:                   r = handle_emit_halt(*this, pc, filtered_value_); break;
      default:
        return std::unexpected(error_ctx{.position = pc, .ec = error_code::syntax_error});
      }
      if (!r) return std::unexpected(r.error());
    }
    return {};
#endif
  }

private:
};

/**
 * @brief 出力バッファのサイズ見積もりを計算する
 * @tparam T コンテキスト値の型
 * @param bc バイトコード
 * @param value コンテキスト値
 * @return 推定出力サイズ
 */
template <class T>
std::size_t estimate_output_size(bytecode const& bc, T const&) {
  return bc.literal_total_size * 4 + bc.var_refs.size() * 32;
}

/** @brief OOM 例外を expected の out_of_memory へ変換する共通実行ガード（NTTP ハイブリッド実行用） */
template <class R, class Fn>
R run_with_oom_guard(Fn&& fn) {
#if INJAMM_HAS_EXCEPTIONS
  try {
    return std::forward<Fn>(fn)();
  } catch (...) { /* TRAP BOUNDARY (approved): OOM => expected */
    return std::unexpected(error_ctx{.ec = error_code::out_of_memory});
  }
#else
  return std::forward<Fn>(fn)();
#endif
}

/**
 * @brief バイトコードを実行してレンダリング結果を取得する
 * @tparam T コンテキスト値の型
 * @param bc バイトコード
 * @param value コンテキスト値
 * @return std::expected<std::string, error_ctx> レンダリング結果
 */
template <class T>
std::expected<std::string, error_ctx> bc_execute(bytecode const& bc, T const& value, std::size_t size_hint) {
#if INJAMM_HAS_EXCEPTIONS
  try {
#endif
  if (bc.error.ec != error_code::none)
    return std::unexpected(bc.error);
  std::string out;
  auto        estimated = estimate_output_size(bc, value);
  /** 前回レンダリングの実測サイズ（engine が渡す）を優先して再確保を防ぐ */
  if (size_hint > estimated) estimated = size_hint;
  if (estimated > 32) out.reserve(estimated);
  bc_executor<T> exec(bc, value, value, nullptr, out);
  auto           r = exec.execute();
  if (!r) {
    return std::unexpected(r.error());
  }
  return out;
#if INJAMM_HAS_EXCEPTIONS
  } catch (...) { /* TRAP BOUNDARY (approved): OOM => expected */
    return std::unexpected(error_ctx{.ec = error_code::out_of_memory});
  }
#endif
}

/**
 * @brief バイトコードを実行して既存の出力バッファに追記する（バッファ再利用用）
 * @tparam T コンテキスト値の型
 * @param bc バイトコード
 * @param value コンテキスト値
 * @param out 出力先バッファ（内容はクリアされる）
 * @return std::expected<void, error_ctx> 実行結果
 */
template <class T>
std::expected<void, error_ctx> bc_execute_into(bytecode const& bc, T const& value, std::string& out) {
#if INJAMM_HAS_EXCEPTIONS
  try {
#endif
  out.clear();
  auto estimated = estimate_output_size(bc, value);
  if (estimated > 32 && out.capacity() < estimated) out.reserve(estimated);
  bc_executor<T> exec(bc, value, value, nullptr, out);
  return exec.execute();
#if INJAMM_HAS_EXCEPTIONS
  } catch (...) { /* TRAP BOUNDARY (approved): OOM => expected */
    return std::unexpected(error_ctx{.ec = error_code::out_of_memory});
  }
#endif
}

/**
 * @brief バイトコードを実行して任意の sink に出力する（コールバック/ストリーミング用）
 * @tparam T    コンテキスト値の型
 * @tparam Sink detail::output_sink を満たす出力先（append(std::string_view) と
 *              append(char const*, std::size_t) を持つ。std::string も可）
 * @param bc    バイトコード
 * @param value コンテキスト値
 * @param sink  出力先 sink（内容はクリアされない）
 * @return std::expected<void, error_ctx> 実行結果
 */
template <class T, class Sink>
  requires output_sink<Sink>
std::expected<void, error_ctx> bc_execute_into_sink(bytecode const& bc, T const& value, Sink& sink) {
#if INJAMM_HAS_EXCEPTIONS
  try {
#endif
  bc_executor<T, T, Sink> exec(bc, value, value, nullptr, sink);
  return exec.execute();
#if INJAMM_HAS_EXCEPTIONS
  } catch (...) { /* TRAP BOUNDARY (approved): OOM => expected */
    return std::unexpected(error_ctx{.ec = error_code::out_of_memory});
  }
#endif
}

}  // namespace injamm::detail
