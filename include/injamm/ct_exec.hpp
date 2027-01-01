#pragma once

/**
 * @file ct_exec.hpp
 * @brief NTTP コンパイル時バイトコードのアンロール実行器（staged interpreter）
 *
 * @details 2 つの高速パスを提供する:
 *
 *  **1. フルアンロール（ct_executor）**:
 *     単純テンプレート（emit_litvar / emit_literal / emit_var / halt と、
 *     単一 upper/lower の resolve_filtered→filter_string→emit_filtered 列のみ、
 *     セクションなし。ドットパスは静的解決または動的探索で展開）では
 *     全命令をコンパイル時に展開する。
 *
 *  **2. ハイブリッドアンロール（ct_hybrid_executor）**:
 *     テンプレートが「直線コード + セクション/条件分岐」の組み合わせの場合、
 *     直線区間だけをコンパイル時に展開し、ブロック（セクション/条件）は
 *     ランタイム VM（bc_executor::execute_impl）に委譲する。
 *     ブロック内は VM が処理し、ブロック間の直線コードはアンロールされる。
 *
 *  値のシリアライズは bc_executor::emit_value_static を再利用するため
 *  ランタイム VM と出力が完全に一致する。
 */

#include "bytecode.hpp"
#include "bytecode_ct_compile.hpp"
#include "bytecode_exec.hpp"
#include "detail/simd_case.hpp"
#include "glz_dispatch.hpp"
#include "types.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

namespace injamm::detail {

template <typename...>
inline constexpr bool ct_exec_dependent_false = false;

// ============================================================================
//  opcode 分類
// ============================================================================

constexpr bool ct_is_straight_op(bc_opcode op) noexcept {
  switch (op) {
    case bc_opcode::emit_literal:
    case bc_opcode::emit_var:
    case bc_opcode::emit_var_raw:
    case bc_opcode::emit_litvar:
    case bc_opcode::emit_litvar_raw:
    case bc_opcode::halt:
      return true;
    default:
      return false;
  }
}

/** @brief 単一 upper/lower フィルタチェーンの末尾命令（先頭は resolve_filtered） */
constexpr bool ct_is_filter_chain_tail_op(bc_opcode op) noexcept {
  return op == bc_opcode::filter_string || op == bc_opcode::emit_filtered || op == bc_opcode::emit_filtered_raw;
}

/** @brief 直線変数参照がコンパイル時アンロール可能か（単一セグメント or 非特殊ドットパス） */
template <std::size_t N, std::size_t PoolN, std::size_t LitN, std::size_t VarN>
constexpr bool ct_is_unrollable_var_ref(ct_bytecode<N, PoolN, LitN, VarN> const& bc, std::uint32_t ref_idx) {
  if (ref_idx >= bc.var_ref_count) return false;
  auto const& ref = bc.var_refs[ref_idx];
  if (ref.key.size == 0) return false;
  if (ref.has_dot) {
    std::string_view sv{ref.key.data, ref.key.size};
    if (sv.starts_with("loop.") || sv == "root" || sv.starts_with("root.")) return false;
  } else {
    if (ref.field_index == UINT32_MAX) return false;
  }
  if (ref.section_op_count != 0) return false;
  return true;
}

/** @brief 単一 upper/lower フィルタ 3 命令列の終端（不正なら start を返す）
 *  @details resolve_filtered(単一) → filter_string(upper|lower) → emit_filtered[_raw] を対象とし、
 *           非ドット・非 .size・非引用リテラル・非特殊・section_op_count == 0 の解決済みフィールドに限定する。 */
template <std::size_t N, std::size_t PoolN, std::size_t LitN, std::size_t VarN>
constexpr std::size_t ct_filter_chain_end(ct_bytecode<N, PoolN, LitN, VarN> const& bc, std::size_t start) noexcept {
  if (start + 2 >= bc.instr_count) return start;
  auto const& r = bc.instructions[start];
  if (r.op != bc_opcode::resolve_filtered || r.operand != 1) return start;
  if (r.operand2 >= bc.var_ref_count) return start;
  auto const& ref = bc.var_refs[r.operand2];
  if (ref.key.size == 0 || ref.field_index == UINT32_MAX) return start;
  if (ref.section_op_count != 0 || ref.is_size_ref || ref.is_explicit_root || ref.root_fallback != root_fb_none)
    return start;
  if (ref.has_dot) return start;
  std::string_view key{ref.key.data, ref.key.size};
  if (classify_special_var(key) != special_var_kind::none) return start;
  if (parse_string_literal(key).has_value()) return start;
  auto const& f = bc.instructions[start + 1];
  if (f.op != bc_opcode::filter_string) return start;
  auto const kind = static_cast<string_filter>(f.operand2);
  if (kind != string_filter::upper && kind != string_filter::lower) return start;
  auto const& e = bc.instructions[start + 2];
  if (e.op != bc_opcode::emit_filtered && e.op != bc_opcode::emit_filtered_raw) return start;
  return start + 3;
}

/** @brief start がコンパイル時アンロール可能な単一 upper/lower フィルタチェーン先頭か */
template <std::size_t N, std::size_t PoolN, std::size_t LitN, std::size_t VarN>
constexpr bool ct_is_unrollable_filter_chain(ct_bytecode<N, PoolN, LitN, VarN> const& bc, std::size_t start) noexcept {
  return ct_filter_chain_end(bc, start) != start;
}

/** @brief 型 T の各フィールドが std::string / std::string_view か（フィールドごとのコンパイル時マスク） */
template <class T>
consteval auto ct_string_field_mask() noexcept {
  if constexpr (!ct_glz_reflectable<T>) {
    return std::array<bool, 0>{};
  } else {
    constexpr auto           count = static_cast<std::size_t>(glz::reflect<T>::size);
    std::array<bool, count>  mask{};
    [&]<std::size_t... I>(std::index_sequence<I...>) {
      ((mask[I] = std::same_as<glz_field_t<T, I>, std::string> || std::same_as<glz_field_t<T, I>, std::string_view>), ...);
    }(std::make_index_sequence<count>{});
    return mask;
  }
}

/** @brief テンプレートが単一 upper/lower フィルタチェーン（resolve_filtered）を含むか */
template <std::size_t N, std::size_t PoolN, std::size_t LitN, std::size_t VarN>
constexpr bool ct_has_filter_chain(ct_bytecode<N, PoolN, LitN, VarN> const& bc) noexcept {
  for (std::size_t i = 0; i < bc.instr_count; ++i)
    if (bc.instructions[i].op == bc_opcode::resolve_filtered) return true;
  return false;
}

/** @brief ブロック開始命令（セクション/条件分岐）。span 区間の委譲対象。 */
constexpr bool ct_is_block_start_op(bc_opcode op) noexcept {
  switch (op) {
    case bc_opcode::emit_section:
    case bc_opcode::emit_inverted:
    case bc_opcode::emit_if:
    case bc_opcode::emit_if_eq:
    case bc_opcode::emit_if_ne:
    case bc_opcode::emit_if_gt:
    case bc_opcode::emit_if_gte:
    case bc_opcode::emit_if_lt:
    case bc_opcode::emit_if_lte:
    case bc_opcode::emit_if_not:
    case bc_opcode::emit_if_or:
    case bc_opcode::emit_if_and:
    case bc_opcode::emit_if_filtered:
    case bc_opcode::emit_at_section:
    case bc_opcode::emit_at_inverted:
      return true;
    default:
      return false;
  }
}

// ============================================================================
//  ブロック末尾の静的探索（ct_executor と ct_hybrid_executor の共通基盤）
// ============================================================================

/**
 * @brief ブロック開始命令の末尾（ terminator の次）を静的探索する
 * @param bc    コンパイル時バイトコード
 * @param start ブロック開始命令のインデックス
 * @return ブロック末尾のインデックス（ terminator の次）。不正な構造の場合は bc.instr_count
 */
template <std::size_t N, std::size_t PoolN, std::size_t LitN, std::size_t VarN>
constexpr std::size_t ct_span_end(ct_bytecode<N, PoolN, LitN, VarN> const& bc, std::size_t start) noexcept {
  std::size_t depth = 0;
  for (std::size_t i = start; i < bc.instr_count; ++i) {
    auto op = bc.instructions[i].op;
    if (ct_is_block_start_op(op)) {
      ++depth;
    } else if (op == bc_opcode::emit_end || op == bc_opcode::emit_endif) {
      if (depth > 0) --depth;
      if (depth == 0) return i + 1;
    }
  }
  return bc.instr_count;
}

/** @brief テンプレート内の全フィルタチェーンが std::string / std::string_view フィールドの単一 upper/lower で 1 パス実行可能か */
template <typename Data, typename T>
consteval bool ct_all_filters_one_pass() noexcept {
  if constexpr (!ct_has_filter_chain(Data::ct_bc)) {
    return true;
  } else {
    constexpr auto& bc = Data::ct_bc;
    constexpr auto  mask = ct_string_field_mask<T>();
    for (std::size_t i = 0; i < bc.instr_count;) {
      auto const op = bc.instructions[i].op;
      if (op == bc_opcode::resolve_filtered) {
        if (!ct_is_unrollable_filter_chain(bc, i)) return false;
        if constexpr (!ct_glz_reflectable<T>) {
          return false;
        } else {
          auto const& r = bc.instructions[i];
          if (r.operand2 >= bc.var_ref_count) return false;
          auto const& ref = bc.var_refs[r.operand2];
          if (ref.field_index >= mask.size() || !mask[ref.field_index]) return false;
          std::string_view key{ref.key.data, ref.key.size};
          if (std::string_view{glz::reflect<T>::keys[ref.field_index]} != key) return false;
        }
        i = ct_filter_chain_end(bc, i);
      } else if (ct_is_block_start_op(op)) {
        /** ブロック内はベクタセクションなら型依存側で検証済み、それ以外は VM 委譲 */
        i = ct_span_end(bc, i);
      } else {
        ++i;
      }
    }
    return true;
  }
}

// ============================================================================
//  フルアンロール: ct_executor（従来どおり）
// ============================================================================

/** @brief コンパイル時アンロール実行が可能な単純テンプレートか判定する */
template <std::size_t N, std::size_t PoolN, std::size_t LitN, std::size_t VarN>
constexpr bool ct_is_unrollable(ct_bytecode<N, PoolN, LitN, VarN> const& bc) {
  for (std::size_t i = 0; i < bc.instr_count; ++i) {
    auto const& instr = bc.instructions[i];
    if (instr.op == bc_opcode::resolve_filtered) {
      if (!ct_is_unrollable_filter_chain(bc, i)) return false;
      i = ct_filter_chain_end(bc, i) - 1;
      continue;
    }
    if (!ct_is_straight_op(instr.op)) return false;
    if (instr.op != bc_opcode::emit_literal && instr.op != bc_opcode::halt) {
      auto var_ref_idx = (instr.op == bc_opcode::emit_var || instr.op == bc_opcode::emit_var_raw) ? instr.operand : instr.operand2;
      if (!ct_is_unrollable_var_ref(bc, var_ref_idx)) return false;
    }
  }
  return true;
}

/** @brief リテラル文字列を取得する（インデックスはコンパイル時定数） */
template <typename Data, std::uint32_t LitIdx>
constexpr std::string_view ct_literal() {
  auto const& e = Data::ct_bc.lit_entries[LitIdx];
  return {Data::ct_bc.string_pool.data() + e.offset, e.size};
}

/** @brief 構造体型 V のフィールド名 segment をコンパイル時に検索する（見つからなければ UINT32_MAX） */
template <class V>
consteval std::uint32_t ct_find_field_index(std::string_view segment) {
  if constexpr (!ct_glz_reflectable<V>) {
    return UINT32_MAX;
  } else {
    constexpr auto count = static_cast<std::size_t>(glz::reflect<V>::size);
    for (std::size_t i = 0; i < count; ++i) {
      if (std::string_view{glz::reflect<V>::keys[i]} == segment) return static_cast<std::uint32_t>(i);
    }
    return UINT32_MAX;
  }
}

/** @brief ネストパスの現在セグメントの解決結果（index 未解決は UINT32_MAX、dot は残りパス内の位置） */
struct ct_nested_step {
  std::uint32_t index = UINT32_MAX;
  std::size_t   dot   = std::string_view::npos;
};

/** @brief キー Offset 以降のセグメントを型 V で解決する（静的解決・出力展開の共通評価） */
template <class V, class Data, std::uint32_t VarRefIdx, std::size_t Offset>
consteval ct_nested_step ct_nested_path_step() {
  auto const&      ref = Data::ct_bc.var_refs[VarRefIdx];
  std::string_view key{ref.key.data, ref.key.size};
  if (Offset > key.size()) return {};
  auto const sub = key.substr(Offset);
  auto const dot = constexpr_find(sub, '.');
  return {ct_find_field_index<V>(sub.substr(0, dot)), dot};
}

/** @brief ネストパスを全階層とも構造体型のフィールドとして静的に辿れるか判定する */
template <class V, class Data, std::uint32_t VarRefIdx, std::size_t Offset>
consteval bool ct_can_emit_nested_static() {
  if constexpr (!ct_glz_reflectable<V>) {
    return false;
  } else {
    constexpr auto step = ct_nested_path_step<V, Data, VarRefIdx, Offset>();
    if constexpr (step.index == UINT32_MAX) {
      return false;
    } else if constexpr (step.dot == std::string_view::npos) {
      return true;
    } else {
      using FT = glz_field_t<V, static_cast<std::size_t>(step.index)>;
      return ct_can_emit_nested_static<FT, Data, VarRefIdx, Offset + step.dot + 1>();
    }
  }
}

/** @brief 静的に解決済みのネストパスを glz_get_field の再帰で直接アクセスして出力する */
template <class Exec, class V, class Data, std::uint32_t VarRefIdx, std::size_t Offset>
void ct_emit_nested_static(V const& v, std::string& out, bool raw) {
  constexpr auto step  = ct_nested_path_step<V, Data, VarRefIdx, Offset>();
  decltype(auto) field = glz_get_field<static_cast<std::size_t>(step.index)>(v);
  if constexpr (step.dot == std::string_view::npos) {
    bc_executor<Exec>::emit_value_static(out, field, raw);
  } else {
    using FT = std::remove_cvref_t<decltype(field)>;
    ct_emit_nested_static<Exec, FT, Data, VarRefIdx, Offset + step.dot + 1>(field, out, raw);
  }
}

/** @brief ベクタセクション要素内のネストドットパスを安全に静的展開できるか判定する
 *  @details 全階層が reflectable かつ forward_iterable / runtime_field_accessible でない通常構造体で、
 *           各セグメントがフィールドとして解決できる場合のみ true。それ以外は VM にフォールバックする。 */
template <class V, class Data, std::uint32_t VarRefIdx, std::size_t Offset>
consteval bool ct_can_emit_vec_nested_static() {
  if constexpr (!ct_glz_reflectable<V> || forward_iterable<V> || runtime_field_accessible<V>) {
    return false;
  } else {
    constexpr auto step = ct_nested_path_step<V, Data, VarRefIdx, Offset>();
    if constexpr (step.index == UINT32_MAX) {
      return false;
    } else if constexpr (step.dot == std::string_view::npos) {
      return true;
    } else {
      using FT = glz_field_t<V, static_cast<std::size_t>(step.index)>;
      return ct_can_emit_vec_nested_static<FT, Data, VarRefIdx, Offset + step.dot + 1>();
    }
  }
}

/** @brief 変数値を出力する（フィールドインデックスはコンパイル時定数）
 *  @details forward_iterable なルート型は VM (for_each_field) がドットパス・単一キーとも
 *           何も出力しないため早期リターンする。 */
template <typename Data, typename T, std::uint32_t VarRefIdx>
void ct_emit_var(T const& value, std::string& out, bool raw) {
  if constexpr (forward_iterable<T>) {
    (void)value;
    (void)out;
    (void)raw;
    return;
  }
  constexpr auto& ref     = Data::ct_bc.var_refs[VarRefIdx];
  constexpr bool  has_dot = ref.has_dot;
  if constexpr (has_dot) {
    if constexpr (ct_can_emit_nested_static<T, Data, VarRefIdx, 0>()) {
      ct_emit_nested_static<T, T, Data, VarRefIdx, 0>(value, out, raw);
    } else {
      std::string_view key{ref.key.data, ref.key.size};
      (void)bc_executor<T>::ct_for_each_field(value, key,
        [&](auto const& field) { bc_executor<T>::emit_value_static(out, field, raw); });
    }
  } else {
    constexpr std::size_t field_index = static_cast<std::size_t>(ref.field_index);
    auto const&           field       = glz_get_field<field_index>(value);
    bc_executor<T>::emit_value_static(out, field, raw);
  }
}

inline void ct_append_escaped_entity(std::string& out, char c) {
  switch (c) {
  case '&':  out.append("&amp;", 5); break;
  case '<':  out.append("&lt;", 4); break;
  case '>':  out.append("&gt;", 4); break;
  case '"':  out.append("&quot;", 6); break;
  case '\'': out.append("&#x27;", 6); break;
  default:   out.append(&c, 1); break;
  }
}

/** @brief sv が out の内部バッファと重なるか（同一オブジェクト・部分 view を含む） */
inline bool ct_view_aliases_string(std::string const& out, std::string_view sv) noexcept {
  if (sv.empty()) return false;
  auto const* const      begin = out.data();
  auto const* const      end   = begin + out.size();
  std::less<char const*> less;
  return !less(sv.data(), begin) && less(sv.data(), end);
}

/** @brief 大文字/小文字変換した文字列を std::string::resize_and_overwrite で直接追記する */
template <bool Upper>
inline void ct_append_case_raw(std::string& out, std::string_view sv) {
  if (sv.empty()) return;
  if (ct_view_aliases_string(out, sv)) {
    std::string const copy(sv);
    ct_append_case_raw<Upper>(out, std::string_view{copy});
    return;
  }
  auto const base = out.size();
  out.resize_and_overwrite(base + sv.size(), [&](char* p, std::size_t) -> std::size_t {
    simd_case_range<Upper>(sv.data(), p + base, sv.size());
    return base + sv.size();
  });
}

/** @brief 大文字/小文字変換 + HTML エスケープをチャンク単位で追記する（SIMD 対応） */
template <bool Upper>
inline void ct_append_case_escaped_chunks(std::string& out, std::string_view sv) {
  if (sv.empty()) return;
  if (ct_view_aliases_string(out, sv)) {
    std::string const copy(sv);
    ct_append_case_escaped_chunks<Upper>(out, std::string_view{copy});
    return;
  }
  char        buf[256];
  std::size_t pos = 0;
  while (pos < sv.size()) {
    std::size_t const remaining = sv.size() - pos;
    std::size_t const chunk     = remaining < sizeof(buf) ? remaining : sizeof(buf);
    std::size_t const esc       = simd_copy_cased_until_escape<Upper>(sv.data() + pos, buf, chunk);
    if (esc > 0) out.append(buf, esc);
    if (esc == chunk) {
      pos += chunk;
      continue;
    }
    ct_append_escaped_entity(out, sv[pos + esc]);
    pos += esc + 1;
  }
}

/** @brief 大文字/小文字変換 + HTML エスケープを 1 パスで追記する（エンティティは小文字のまま） */
template <bool Upper>
inline void ct_append_case_escaped(std::string& out, std::string_view sv) {
  if (sv.empty()) return;
  if (ct_view_aliases_string(out, sv)) {
    std::string const copy(sv);
    ct_append_case_escaped<Upper>(out, std::string_view{copy});
    return;
  }
  if (sv.size() <= 64) {
    ct_append_case_escaped_chunks<Upper>(out, sv);
    return;
  }
  auto const base = out.size();
  std::size_t esc = sv.size();
  out.resize_and_overwrite(base + sv.size(), [&](char* p, std::size_t) -> std::size_t {
    esc = simd_copy_cased_until_escape<Upper>(sv.data(), p + base, sv.size());
    return base + esc;
  });
  if (esc == sv.size()) return;
  ct_append_escaped_entity(out, sv[esc]);
  if (esc + 1 < sv.size()) ct_append_case_escaped_chunks<Upper>(out, sv.substr(esc + 1));
}

/** @brief コンパイル時アンロール用: 単一 upper/lower フィルタチェーンを 1 パスで出力する */
template <typename Data, typename T, std::size_t PC>
void ct_emit_filtered_chain(T const& value, std::string& out) {
  static constexpr auto&     r = Data::ct_bc.instructions[PC];
  static constexpr auto&     f = Data::ct_bc.instructions[PC + 1];
  static constexpr auto&     e = Data::ct_bc.instructions[PC + 2];
  static constexpr auto&     ref = Data::ct_bc.var_refs[r.operand2];
  constexpr std::size_t      fi  = ref.field_index;
  constexpr bool             upper = static_cast<string_filter>(f.operand2) == string_filter::upper;
  decltype(auto)             field = glz_get_field<fi>(value);
  std::string_view const     sv    = field;
  if constexpr (e.op == bc_opcode::emit_filtered_raw) ct_append_case_raw<upper>(out, sv);
  else ct_append_case_escaped<upper>(out, sv);
}

/** @brief 単一の直線命令をコンパイル時に展開する。戻り true = halt に到達 */
template <typename Data, typename T, std::size_t I>
constexpr bool ct_emit_straight(T const& value, std::string& out) {
  static constexpr auto&     instr = Data::ct_bc.instructions[I];
  static constexpr bc_opcode op    = instr.op;
  if constexpr (op == bc_opcode::emit_literal) {
    out.append(ct_literal<Data, instr.operand>());
    return false;
  } else if constexpr (op == bc_opcode::emit_var || op == bc_opcode::emit_var_raw) {
    ct_emit_var<Data, T, instr.operand>(value, out, op == bc_opcode::emit_var_raw);
    return false;
  } else if constexpr (op == bc_opcode::emit_litvar || op == bc_opcode::emit_litvar_raw) {
    out.append(ct_literal<Data, instr.operand>());
    ct_emit_var<Data, T, instr.operand2>(value, out, op == bc_opcode::emit_litvar_raw);
    return false;
  } else if constexpr (op == bc_opcode::halt) {
    return true;
  } else {
    static_assert(ct_exec_dependent_false<T>, "ct_emit_straight: unsupported opcode");
  }
}

/** @brief 直線命令 1 ステップのコンパイル時実行（単一 upper/lower フィルタチェーンは 3 命令まとめて展開） */
template <typename Data, typename T, std::size_t I>
struct ct_straight_step {
  static void run(T const& value, std::string& out) {
    static constexpr auto& bc = Data::ct_bc;
    static constexpr auto  op = bc.instructions[I].op;
    if constexpr (ct_is_unrollable_filter_chain(bc, I)) {
      ct_emit_filtered_chain<Data, T, I>(value, out);
    } else if constexpr (ct_is_filter_chain_tail_op(op)) {
      (void)value;
      (void)out;
    } else {
      (void)ct_emit_straight<Data, T, I>(value, out);
    }
  }
};

template <std::size_t N, std::size_t PoolN, std::size_t LitN, std::size_t VarN>
consteval std::size_t ct_estimate_for(ct_bytecode<N, PoolN, LitN, VarN> const& bc) {
  std::size_t lit_total = 0;
  for (std::size_t i = 0; i < bc.literal_count; ++i)
    lit_total += bc.lit_entries[i].size;
  return lit_total + bc.var_ref_count * 32;
}

/** @brief コンパイル時アンロール実行器（単純テンプレート専用） */
template <typename Data, typename T>
struct ct_executor {
  static constexpr std::size_t kEstimate = ct_estimate_for(Data::ct_bc);
  static constexpr std::size_t estimate() { return kEstimate; }

  static expected<std::string> run(T const& value) {
    std::string out;
    if constexpr (kEstimate > 32) out.reserve(kEstimate);
    exec_seq(value, out, std::make_index_sequence<Data::ct_bc.instr_count>{});
    return out;
  }

  static expected<void> run_into(T const& value, std::string& out) {
    out.clear();
    if constexpr (kEstimate > 32) {
      if (out.capacity() < kEstimate) out.reserve(kEstimate);
    }
    exec_seq(value, out, std::make_index_sequence<Data::ct_bc.instr_count>{});
    return {};
  }

private:
  template <std::size_t... I>
  static void exec_seq(T const& value, std::string& out, std::index_sequence<I...>) {
    (ct_straight_step<Data, T, I>::run(value, out), ...);
  }
};

// ============================================================================
//  ハイブリッドアンロール: ct_hybrid_executor（セクション/条件含むテンプレート用）
// ============================================================================

/** ベクタセクション本体でインライン展開を許可する命令 */
constexpr bool ct_is_vec_body_op(bc_opcode op) noexcept {
  switch (op) {
  case bc_opcode::emit_literal:
  case bc_opcode::emit_this:
  case bc_opcode::emit_var:
  case bc_opcode::emit_var_raw:
  case bc_opcode::emit_litvar:
  case bc_opcode::emit_litvar_raw:
    return true;
  default:
    return false;
  }
}

/** @brief セクション参照・本体内変数参照が静的フィールド解決だけで済むか
 *  @details ドットを含むキーは型側の静的解決判定（ct_vec_body_resolvable）で検証する。 */
template <std::size_t N, std::size_t PoolN, std::size_t LitN, std::size_t VarN>
constexpr bool ct_is_simple_section_ref(ct_bytecode<N, PoolN, LitN, VarN> const& bc, std::uint32_t ref_idx) {
  if (ref_idx >= bc.var_ref_count) return false;
  auto const& ref = bc.var_refs[ref_idx];
  if (ref.key.size == 0) return false;
  std::string_view key{ref.key.data, ref.key.size};
  if (key == "this" || key.starts_with("this.") || key.starts_with("loop.") || key == "root" || key.starts_with("root.")) return false;
  if (ref.section_op_count != 0 || ref.is_size_ref || ref.is_explicit_root || ref.root_fallback != root_fb_none) return false;
  if (classify_special_var(key) != special_var_kind::none) return false;
  return true;
}

/** @brief ベクタセクション本体の単一 upper/lower フィルタチェーン終端（不正なら start）
 *  @details resolve_filtered(単一) → filter_string(upper|lower) → emit_filtered[_raw] の 3 命令。
 *           本体フィールドの解決は型依存側（ct_vec_body_one_resolvable）で検証する。 */
template <std::size_t N, std::size_t PoolN, std::size_t LitN, std::size_t VarN>
constexpr std::size_t ct_vec_filter_chain_end(ct_bytecode<N, PoolN, LitN, VarN> const& bc,
                                              std::size_t start) noexcept {
  if (start + 2 >= bc.instr_count) return start;
  auto const& r = bc.instructions[start];
  if (r.op != bc_opcode::resolve_filtered || r.operand != 1) return start;
  if (r.operand2 >= bc.var_ref_count) return start;
  auto const& ref = bc.var_refs[r.operand2];
  if (ref.key.size == 0 || ref.has_dot) return start;
  if (!ct_is_simple_section_ref(bc, r.operand2)) return start;
  std::string_view key{ref.key.data, ref.key.size};
  if (classify_special_var(key) != special_var_kind::none) return start;
  if (parse_string_literal(key).has_value()) return start;
  auto const& f = bc.instructions[start + 1];
  if (f.op != bc_opcode::filter_string) return start;
  auto const kind = static_cast<string_filter>(f.operand2);
  if (kind != string_filter::upper && kind != string_filter::lower) return start;
  auto const& e = bc.instructions[start + 2];
  if (e.op != bc_opcode::emit_filtered && e.op != bc_opcode::emit_filtered_raw) return start;
  return start + 3;
}

/** @brief トップレベルの直線変数命令（emit_var* / emit_litvar*）の参照が VM 直線展開可能か */
template <std::size_t N, std::size_t PoolN, std::size_t LitN, std::size_t VarN>
constexpr bool ct_is_hybrid_straight_var_valid(ct_bytecode<N, PoolN, LitN, VarN> const& bc, bc_instruction const& instr) {
  auto const op = instr.op;
  std::uint32_t ref_idx;
  if (op == bc_opcode::emit_litvar || op == bc_opcode::emit_litvar_raw) {
    if (instr.operand >= bc.literal_count) return false;
    ref_idx = instr.operand2;
  } else {
    ref_idx = instr.operand;
  }
  if (!ct_is_unrollable_var_ref(bc, ref_idx)) return false;
  auto const& ref = bc.var_refs[ref_idx];
  if (ref.root_fallback != root_fb_none || ref.is_explicit_root || ref.is_size_ref) return false;
  return true;
}

/** テンプレートが単純ベクタセクションのコンパイル時アンロール対象ブロックか判定する（型非依存） */
template <std::size_t N, std::size_t PoolN, std::size_t LitN, std::size_t VarN>
constexpr bool ct_is_simple_vec_section_block(ct_bytecode<N, PoolN, LitN, VarN> const& bc, std::size_t start, std::size_t end) {
  auto const& instr = bc.instructions[start];
  if (instr.op != bc_opcode::emit_section || instr.operand3 != 0) return false;
  if (!ct_is_simple_section_ref(bc, instr.operand2)) return false;
  if (end <= start + 1 || end > bc.instr_count) return false;
  if (bc.instructions[end - 1].op != bc_opcode::emit_end) return false;
  for (std::size_t j = start + 1; j + 1 < end; ++j) {
    auto const& bi = bc.instructions[j];
    if (bi.op == bc_opcode::resolve_filtered) {
      auto const chain_end = ct_vec_filter_chain_end(bc, j);
      if (chain_end == j || chain_end > end - 1) return false;
      j += 2;
      continue;
    }
    if (!ct_is_vec_body_op(bi.op)) return false;
    if (bi.op == bc_opcode::emit_literal) {
      if (bi.operand >= bc.literal_count) return false;
    } else if (bi.op == bc_opcode::emit_this) {
      continue;
    } else if (bi.op == bc_opcode::emit_var || bi.op == bc_opcode::emit_var_raw) {
      if (!ct_is_simple_section_ref(bc, bi.operand)) return false;
    } else if (bi.op == bc_opcode::emit_litvar || bi.op == bc_opcode::emit_litvar_raw) {
      if (bi.operand >= bc.literal_count || !ct_is_simple_section_ref(bc, bi.operand2)) return false;
    } else {
      return false;
    }
  }
  return true;
}

/** @brief テンプレートがハイブリッド実行に適しているか判定する
 *
 *  直線命令と任意のブロック（単純ベクタセクションはアンロール、それ以外は VM 委譲）で
 *  構成されていれば true。テンプレート実体化コスト肥大を避けるため、
 *  実際にハイブリッド経路を選ぶかは ct_can_hybrid_nttp 側で
 *  アンロール可能なベクタセクションの有無も併せて判定する。
 */
template <std::size_t N, std::size_t PoolN, std::size_t LitN, std::size_t VarN>
constexpr bool ct_is_hybrid_eligible(ct_bytecode<N, PoolN, LitN, VarN> const& bc) {
  if (bc.error.ec != error_code::none) return false;
  for (std::size_t i = 0; i < bc.instr_count;) {
    auto const op = bc.instructions[i].op;
    if (op == bc_opcode::resolve_filtered) {
      if (!ct_is_unrollable_filter_chain(bc, i)) return false;
      i = ct_filter_chain_end(bc, i);
    } else if (ct_is_block_start_op(op)) {
      /** 任意ブロック（#if / 逆セクション / else 付き等）は VM 委譲可 */
      auto const end = ct_span_end(bc, i);
      if (end <= i) return false;
      i = end;
    } else if (ct_is_straight_op(op)) {
      if (op == bc_opcode::emit_literal || op == bc_opcode::halt) {
        ++i;
        continue;
      }
      if (op == bc_opcode::emit_end || op == bc_opcode::emit_endif || op == bc_opcode::emit_else) return false;
      if (!ct_is_hybrid_straight_var_valid(bc, bc.instructions[i])) return false;
      ++i;
    } else {
      return false;
    }
  }
  return true;
}

/** @brief ElemT の文字列フィールド名が std::string / std::string_view かを判定する */
template <typename ElemT>
constexpr bool ct_elem_field_key_is_string(std::string_view key) noexcept {
  if constexpr (!ct_glz_reflectable<ElemT> || forward_iterable<ElemT> || runtime_field_accessible<ElemT>) {
    return false;
  } else {
    constexpr auto count = static_cast<std::size_t>(glz::reflect<ElemT>::size);
    bool           found = false;
    bool           ok    = false;
    [&]<std::size_t... J>(std::index_sequence<J...>) {
      (([&] {
         if (std::string_view{glz::reflect<ElemT>::keys[J]} == key) {
           using FT = std::remove_cvref_t<glz_field_t<ElemT, J>>;
           found    = true;
           ok       = std::same_as<FT, std::string> || std::same_as<FT, std::string_view>;
         }
       }()),
       ...);
    }(std::make_index_sequence<count>{});
    return found && ok;
  }
}

/** @brief ベクタセクション本体内フィルタチェーンの対象が ElemT の文字列フィールドか */
template <typename Data, typename ElemT, std::size_t I>
consteval bool ct_vec_filter_target_resolvable() {
  constexpr auto& bc = Data::ct_bc;
  constexpr auto& r  = bc.instructions[I];
  if constexpr (r.op != bc_opcode::resolve_filtered || r.operand2 >= bc.var_ref_count) {
    return false;
  } else {
    constexpr auto& ref = bc.var_refs[r.operand2];
    if constexpr (ref.has_dot) {
      return false;
    } else {
      std::string_view key{ref.key.data, ref.key.size};
      return ct_elem_field_key_is_string<ElemT>(key);
    }
  }
}

/** @brief ベクタセクション本体の単一命令が要素型 ElemT でコンパイル時展開可能か */
template <typename Data, typename ElemT, std::size_t I>
consteval bool ct_vec_body_one_resolvable() {
  constexpr auto&      bc = Data::ct_bc;
  constexpr auto&      in = bc.instructions[I];
  constexpr bc_opcode  op = in.op;
  if constexpr (op == bc_opcode::emit_literal) {
    return in.operand < bc.literal_count;
  } else if constexpr (op == bc_opcode::resolve_filtered) {
    return ct_vec_filter_chain_end(bc, I) != I && ct_vec_filter_target_resolvable<Data, ElemT, I>();
  } else if constexpr (op == bc_opcode::filter_string || op == bc_opcode::emit_filtered || op == bc_opcode::emit_filtered_raw) {
    /** チェーンの後続 2 命令。構造は ct_is_simple_vec_section_block で検証済み */
    return true;
  } else if constexpr (op == bc_opcode::emit_this) {
    return std::same_as<ElemT, std::string> || std::same_as<ElemT, std::string_view> || char_pointer_v<ElemT>;
  } else if constexpr (op == bc_opcode::emit_var || op == bc_opcode::emit_var_raw || op == bc_opcode::emit_litvar ||
                       op == bc_opcode::emit_litvar_raw) {
    if constexpr (op == bc_opcode::emit_litvar || op == bc_opcode::emit_litvar_raw) {
      if (in.operand >= bc.literal_count) return false;
    }
    constexpr std::uint32_t ref_idx = (op == bc_opcode::emit_var || op == bc_opcode::emit_var_raw) ? in.operand : in.operand2;
    if (!ct_is_simple_section_ref(bc, ref_idx)) return false;
    constexpr auto& ref = bc.var_refs[ref_idx];
    if constexpr (!ct_glz_reflectable<ElemT> || forward_iterable<ElemT> || runtime_field_accessible<ElemT>) {
      return false;
    } else if constexpr (ref.has_dot) {
      return ct_can_emit_vec_nested_static<ElemT, Data, ref_idx, 0>();
    } else {
      std::string_view key{ref.key.data, ref.key.size};
      return ct_find_field_index<ElemT>(key) != UINT32_MAX;
    }
  } else {
    return false;
  }
}

/** @brief アンロールするベクタセクション本体の要素型に対して変数参照を解決できるか */
template <typename Data, typename ElemT, std::size_t PC>
consteval bool ct_vec_body_resolvable() {
  constexpr auto& bc  = Data::ct_bc;
  constexpr auto  end = ct_span_end(bc, PC);
  if constexpr (end <= PC + 1 || end > bc.instr_count) {
    return false;
  } else {
    return []<std::size_t... I>(std::index_sequence<I...>) {
      return (ct_vec_body_one_resolvable<Data, ElemT, PC + 1 + I>() && ...);
    }(std::make_index_sequence<end - PC - 2>{});
  }
}

/** @brief 指定ブロックが型 T のベクタセクションとしてコンパイル時アンロール可能か判定する */
template <typename Data, typename T, std::size_t PC>
consteval bool ct_is_unrollable_vec_section() {
  constexpr auto& bc    = Data::ct_bc;
  constexpr auto& instr = bc.instructions[PC];
  if (instr.op != bc_opcode::emit_section || instr.operand3 != 0) return false;
  if (instr.operand2 >= bc.var_ref_count) return false;
  if (!ct_is_simple_section_ref(bc, instr.operand2)) return false;
  if constexpr (!ct_is_simple_vec_section_block(bc, PC, ct_span_end(bc, PC))) {
    return false;
  } else if constexpr (!ct_glz_reflectable<T> || forward_iterable<T> || runtime_field_accessible<T>) {
    return false;
  } else {
    constexpr auto count = static_cast<std::size_t>(glz::reflect<T>::size);
    constexpr auto fi    = bc.var_refs[instr.operand2].field_index;
    if constexpr (fi >= count) {
      return false;
    } else {
      std::string_view key{bc.var_refs[instr.operand2].key.data, bc.var_refs[instr.operand2].key.size};
      if (std::string_view{glz::reflect<T>::keys[fi]} != key) return false;
      using FieldT = glz_field_t<T, fi>;
      if constexpr (!ct_is_vector_like<FieldT>) {
        return false;
      } else {
        using ElemT = std::remove_cvref_t<typename FieldT::value_type>;
        return ct_vec_body_resolvable<Data, ElemT, PC>();
      }
    }
  }
}

/** @brief 直線命令が続く区間を consteval でスキップして次の非直線命令位置を返す */
template <typename Data, std::size_t I>
consteval std::size_t ct_skip_straight() {
  constexpr auto& bc = Data::ct_bc;
  std::size_t     j  = I;
  while (j < bc.instr_count) {
    auto const op = bc.instructions[j].op;
    if (ct_is_unrollable_filter_chain(bc, j)) {
      j = ct_filter_chain_end(bc, j);
      continue;
    }
    if (ct_is_straight_op(op)) {
      ++j;
      continue;
    }
    break;
  }
  return j;
}

/** @brief ハイブリッド実行時に VM 実行器が必要か（全ブロックがアンロール可能なら不要） */
template <typename Data, typename T, std::size_t I>
consteval bool ct_hybrid_needs_vm_impl() {
  constexpr auto& bc = Data::ct_bc;
  if constexpr (I >= bc.instr_count) {
    return false;
  } else {
    constexpr std::size_t J = ct_skip_straight<Data, I>();
    if constexpr (J >= bc.instr_count) {
      return false;
    } else {
      constexpr auto op = bc.instructions[J].op;
      if constexpr (op == bc_opcode::emit_section) {
        if constexpr (!ct_is_unrollable_vec_section<Data, T, J>()) return true;
        else return ct_hybrid_needs_vm_impl<Data, T, ct_span_end(bc, J)>();
      } else {
        return true;
      }
    }
  }
}

template <typename Data, typename T>
consteval bool ct_hybrid_needs_vm() {
  return ct_hybrid_needs_vm_impl<Data, T, 0>();
}

/** @brief ハイブリッド対象テンプレートにアンロール可能なベクタセクションが 1 つ以上あるか */
template <typename Data, typename T, std::size_t I>
consteval bool ct_hybrid_has_unrollable_impl() {
  constexpr auto& bc = Data::ct_bc;
  if constexpr (I >= bc.instr_count) {
    return false;
  } else {
    constexpr std::size_t J = ct_skip_straight<Data, I>();
    if constexpr (J >= bc.instr_count) {
      return false;
    } else {
      constexpr auto op = bc.instructions[J].op;
      if constexpr (op == bc_opcode::emit_section) {
        if constexpr (ct_is_unrollable_vec_section<Data, T, J>()) return true;
        else return ct_hybrid_has_unrollable_impl<Data, T, ct_span_end(bc, J)>();
      } else if constexpr (ct_is_block_start_op(op)) {
        return ct_hybrid_has_unrollable_impl<Data, T, ct_span_end(bc, J)>();
      } else {
        return false;
      }
    }
  }
}

template <typename Data, typename T>
consteval bool ct_hybrid_has_unrollable_vec_section() {
  return ct_hybrid_has_unrollable_impl<Data, T, 0>();
}

/** @brief フィールド型に応じた 1 フィールドあたり予約バイト数概算 */
template <class FT>
consteval std::size_t ct_field_estimate_bytes() {
  using U = std::remove_cvref_t<FT>;
  if constexpr (std::same_as<U, bool>) return 5;
  else if constexpr (std::same_as<U, std::string> || std::same_as<U, std::string_view> || char_pointer_v<U>) return 16;
  else if constexpr (std::is_arithmetic_v<U> || std::is_enum_v<U>) return 24;
  else return 12;
}

template <class ElemT>
consteval std::size_t ct_field_key_estimate_bytes(std::string_view key) {
  if constexpr (!ct_glz_reflectable<ElemT> || forward_iterable<ElemT> || runtime_field_accessible<ElemT>) {
    return 0;
  } else {
    constexpr auto count  = static_cast<std::size_t>(glz::reflect<ElemT>::size);
    std::size_t    result = 0;
    [&]<std::size_t... J>(std::index_sequence<J...>) {
      (([&] {
         if (std::string_view{glz::reflect<ElemT>::keys[J]} == key) {
           using FT = std::remove_cvref_t<glz_field_t<ElemT, J>>;
           result   = ct_field_estimate_bytes<FT>();
         }
       }()),
       ...);
    }(std::make_index_sequence<count>{});
    return result;
  }
}

template <typename V, typename Data, std::uint32_t VarRefIdx, std::size_t Offset>
consteval std::size_t ct_nested_field_estimate_bytes() {
  constexpr auto step = ct_nested_path_step<V, Data, VarRefIdx, Offset>();
  if constexpr (step.index == UINT32_MAX) {
    return 0;
  } else if constexpr (step.dot == std::string_view::npos) {
    using FT = std::remove_cvref_t<glz_field_t<V, static_cast<std::size_t>(step.index)>>;
    return ct_field_estimate_bytes<FT>();
  } else {
    using FT = std::remove_cvref_t<glz_field_t<V, static_cast<std::size_t>(step.index)>>;
    return ct_nested_field_estimate_bytes<FT, Data, VarRefIdx, Offset + step.dot + 1>();
  }
}

template <typename Data, typename ElemT, std::size_t I>
consteval std::size_t ct_vec_body_inst_estimate() {
  constexpr auto& bc = Data::ct_bc;
  constexpr auto& in = bc.instructions[I];
  if constexpr (in.op == bc_opcode::emit_literal) {
    return in.operand < bc.literal_count ? bc.lit_entries[in.operand].size : 0;
  } else if constexpr (in.op == bc_opcode::emit_this) {
    return ct_field_estimate_bytes<ElemT>();
  } else if constexpr (in.op == bc_opcode::emit_var || in.op == bc_opcode::emit_var_raw) {
    constexpr auto& ref = bc.var_refs[in.operand];
    if constexpr (ref.has_dot) {
      return ct_nested_field_estimate_bytes<ElemT, Data, in.operand, 0>();
    } else {
      std::string_view key{ref.key.data, ref.key.size};
      return ct_field_key_estimate_bytes<ElemT>(key);
    }
  } else if constexpr (in.op == bc_opcode::emit_litvar || in.op == bc_opcode::emit_litvar_raw) {
    std::size_t total = in.operand < bc.literal_count ? bc.lit_entries[in.operand].size : 0;
    constexpr auto& ref = bc.var_refs[in.operand2];
    if constexpr (ref.has_dot) {
      total += ct_nested_field_estimate_bytes<ElemT, Data, in.operand2, 0>();
    } else {
      std::string_view key{ref.key.data, ref.key.size};
      total += ct_field_key_estimate_bytes<ElemT>(key);
    }
    return total;
  } else if constexpr (in.op == bc_opcode::resolve_filtered) {
    constexpr auto& ref = bc.var_refs[in.operand2];
    std::string_view key{ref.key.data, ref.key.size};
    return ct_field_key_estimate_bytes<ElemT>(key);
  } else {
    return 0;
  }
}

/** @brief ベクタセクション本体の 1 要素あたり予約バイト数概算 */
template <typename Data, typename ElemT, std::size_t PC>
consteval std::size_t ct_vec_body_estimate() {
  constexpr auto& bc  = Data::ct_bc;
  constexpr auto  end = ct_span_end(bc, PC);
  if constexpr (end <= PC + 1) {
    return 0;
  } else {
    return []<std::size_t... J>(std::index_sequence<J...>) {
      return (std::size_t{0} + ... + ct_vec_body_inst_estimate<Data, ElemT, PC + 1 + J>());
    }(std::make_index_sequence<end - PC - 2>{});
  }
}

/** @brief ベクタセクション本体命令 I の変数参照を要素型 ElemT で解決したフィールドインデックス */
template <typename Data, typename ElemT, std::size_t I>
consteval std::size_t ct_vec_body_var_index() {
  constexpr auto& bc    = Data::ct_bc;
  constexpr auto& instr = bc.instructions[I];
  constexpr auto  ref_idx = (instr.op == bc_opcode::emit_var || instr.op == bc_opcode::emit_var_raw) ? instr.operand : instr.operand2;
  return static_cast<std::size_t>(ct_find_field_index<ElemT>(
    std::string_view{bc.var_refs[ref_idx].key.data, bc.var_refs[ref_idx].key.size}));
}

/** @brief ベクタセクション本体の単一命令をコンパイル時展開する */
template <typename Data, typename Exec, typename ElemT, std::size_t I>
void ct_emit_vec_body_one(ElemT const& elem, std::string& out) {
  static constexpr auto&     instr = Data::ct_bc.instructions[I];
  static constexpr bc_opcode op    = instr.op;
  if constexpr (op == bc_opcode::emit_literal) {
    out.append(ct_literal<Data, instr.operand>());
  } else if constexpr (op == bc_opcode::emit_this) {
    bc_executor<Exec>::emit_value_static(out, elem, instr.operand != 0);
  } else if constexpr (op == bc_opcode::emit_var || op == bc_opcode::emit_var_raw) {
    constexpr std::uint32_t ref_idx = instr.operand;
    constexpr auto&         ref     = Data::ct_bc.var_refs[ref_idx];
    if constexpr (ref.has_dot) {
      ct_emit_nested_static<Exec, ElemT, Data, ref_idx, 0>(elem, out, op == bc_opcode::emit_var_raw);
    } else {
      constexpr std::size_t idx   = ct_vec_body_var_index<Data, ElemT, I>();
      decltype(auto)        field = glz_get_field<idx>(elem);
      bc_executor<Exec>::emit_value_static(out, field, op == bc_opcode::emit_var_raw);
    }
  } else if constexpr (op == bc_opcode::emit_litvar || op == bc_opcode::emit_litvar_raw) {
    out.append(ct_literal<Data, instr.operand>());
    constexpr std::uint32_t ref_idx = instr.operand2;
    constexpr auto&         ref     = Data::ct_bc.var_refs[ref_idx];
    if constexpr (ref.has_dot) {
      ct_emit_nested_static<Exec, ElemT, Data, ref_idx, 0>(elem, out, op == bc_opcode::emit_litvar_raw);
    } else {
      constexpr std::size_t idx   = ct_vec_body_var_index<Data, ElemT, I>();
      decltype(auto)        field = glz_get_field<idx>(elem);
      bc_executor<Exec>::emit_value_static(out, field, op == bc_opcode::emit_litvar_raw);
    }
  } else if constexpr (op == bc_opcode::resolve_filtered) {
    constexpr auto&     ref = Data::ct_bc.var_refs[instr.operand2];
    static_assert(!ref.has_dot, "ct_emit_vec_body_one: filtered vec body expects direct field");
    constexpr std::size_t idx   = ct_vec_body_var_index<Data, ElemT, I>();
    decltype(auto)        field = glz_get_field<idx>(elem);
    std::string_view const sv   = field;
    constexpr auto&        f    = Data::ct_bc.instructions[I + 1];
    constexpr auto&        e    = Data::ct_bc.instructions[I + 2];
    constexpr bool         upper = static_cast<string_filter>(f.operand2) == string_filter::upper;
    if constexpr (e.op == bc_opcode::emit_filtered_raw) ct_append_case_raw<upper>(out, sv);
    else ct_append_case_escaped<upper>(out, sv);
  } else if constexpr (op == bc_opcode::filter_string || op == bc_opcode::emit_filtered || op == bc_opcode::emit_filtered_raw) {
    /** resolve_filtered と同一チェーンの後続命令（出力済み） */
  } else {
    static_assert(ct_exec_dependent_false<ElemT>, "ct_emit_vec_body_one: unsupported opcode");
  }
}

/** @brief ベクタセクション本体を要素ごとにコンパイル時展開する（再帰深度 1） */
template <typename Data, typename Exec, typename ElemT, std::size_t Begin, std::size_t Count>
void ct_emit_vec_body(ElemT const& elem, std::string& out) {
  [&]<std::size_t... J>(std::index_sequence<J...>) {
    (ct_emit_vec_body_one<Data, Exec, ElemT, Begin + J>(elem, out), ...);
  }(std::make_index_sequence<Count>{});
}

/** @brief ベクタセクションを直接ループ展開して出力する */
template <typename Data, typename T, std::size_t PC>
void ct_emit_vec_section(T const& value, std::string& out) {
  static constexpr auto&      instr = Data::ct_bc.instructions[PC];
  static constexpr auto&      ref   = Data::ct_bc.var_refs[instr.operand2];
  constexpr std::size_t       fi    = ref.field_index;
  decltype(auto)              field = glz_get_field<fi>(value);
  using FieldT                      = std::remove_cvref_t<decltype(field)>;
  using ElemT                       = std::remove_cvref_t<typename FieldT::value_type>;
  constexpr std::size_t span_end   = ct_span_end(Data::ct_bc, PC);
  constexpr std::size_t begin      = PC + 1;
  constexpr std::size_t body_count = span_end - 1 - begin;
  constexpr std::size_t per        = ct_vec_body_estimate<Data, ElemT, PC>();
  if constexpr (per > 0) {
    auto const count = field.size();
    if (count != 0) {
      auto const cur = out.size();
      if (count <= (out.max_size() - cur) / per) {
        auto const need = cur + count * per;
        if (need > out.capacity()) out.reserve(need);
      }
    }
  }
  for (auto const& elem : field) ct_emit_vec_body<Data, T, ElemT, begin, body_count>(elem, out);
}

/** @brief ハイブリッド実行の 1 ステップ
 *
 *  直線命令 → インライン展開、単純ベクタセクション → 直接ループ展開、
 *  アンロール対象外ブロック → ランタイム VM に委譲。
 */
template <typename Data, typename T, std::size_t PC, std::size_t END, bool NoVm = false>
struct ct_hybrid_step {
  template <class ExecRef>
  static expected<void> run(T const& value, std::string& out, ExecRef&& exec) {
    if constexpr (PC >= END) {
      return {};
    } else {
      static constexpr auto&     instr = Data::ct_bc.instructions[PC];
      static constexpr bc_opcode op    = instr.op;
      if constexpr (ct_is_unrollable_filter_chain(Data::ct_bc, PC)) {
        ct_emit_filtered_chain<Data, T, PC>(value, out);
        return ct_hybrid_step<Data, T, ct_filter_chain_end(Data::ct_bc, PC), END, NoVm>::run(value, out, std::forward<ExecRef>(exec));
      } else if constexpr (ct_is_straight_op(op)) {
        if (ct_emit_straight<Data, T, PC>(value, out))
          return {};
        return ct_hybrid_step<Data, T, PC + 1, END, NoVm>::run(value, out, std::forward<ExecRef>(exec));
      } else if constexpr (ct_is_block_start_op(op)) {
        static constexpr std::size_t span_end = ct_span_end(Data::ct_bc, PC);
        if constexpr (op == bc_opcode::emit_section && ct_is_unrollable_vec_section<Data, T, PC>()) {
          ct_emit_vec_section<Data, T, PC>(value, out);
          return ct_hybrid_step<Data, T, span_end, END, NoVm>::run(value, out, std::forward<ExecRef>(exec));
        } else if constexpr (NoVm) {
          static_assert(ct_exec_dependent_false<T>, "ct_hybrid_step: unexpected non-unrollable block in no-VM mode");
        } else {
          auto r = exec.execute_impl(PC, span_end);
          if (!r)
            return r;
          return ct_hybrid_step<Data, T, span_end, END, NoVm>::run(value, out, std::forward<ExecRef>(exec));
        }
      } else {
        static_assert(ct_exec_dependent_false<T>, "ct_hybrid_step: unexpected opcode");
      }
    }
  }
};

/** @brief ハイブリッドアンロール実行器
 *
 *  ブロック開始命令（セクション/条件分岐）が含まれるテンプレートを処理する。
 *  直線区間はコンパイル時にアンロール、アンロール可能なベクタセクションは
 *  その場で展開し、それ以外のブロックはランタイム VM に委譲する。
 *
 *  @note run_no_vm / run_into_no_vm は全ブロックがアンロール可能な場合に
 *        bc_executor を構築せず実行する。
 */
template <typename Data, typename T>
struct ct_hybrid_executor {
  static constexpr std::size_t kEstimate = ct_executor<Data, T>::kEstimate;
  static void prepare_out(std::string& out) {
    out.clear();
    if constexpr (kEstimate > 32) {
      if (out.capacity() < kEstimate) out.reserve(kEstimate);
    }
  }
  /** @brief out は内容がクリアされる。exec.out_ は out に束縛されていること。 */
  static expected<void> run_into(T const& value, std::string& out, bc_executor<T>& exec) {
    prepare_out(out);
    auto r = ct_hybrid_step<Data, T, 0, Data::ct_bc.instr_count, false>::run(value, out, exec);
    if (!r)
      return r;
    return {};
  }
  /** @brief VM 実行器不要版（全ブロックがコンパイル時アンロール可能） */
  static expected<void> run_into_no_vm(T const& value, std::string& out) {
    prepare_out(out);
    return ct_hybrid_step<Data, T, 0, Data::ct_bc.instr_count, true>::run(value, out, nullptr);
  }
  static expected<std::string> run_no_vm(T const& value) {
    std::string out;
    auto        r = run_into_no_vm(value, out);
    if (!r) return std::unexpected(r.error());
    return out;
  }
};

} // namespace injamm::detail
