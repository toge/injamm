#pragma once

#include "ct_chunk.hpp"
#include "compare_ops.hpp"
#include "escape.hpp"
#include "filters.hpp"
#include "glz_dispatch.hpp"
#include "parse.hpp"
#include "types.hpp"
#include "bytecode.hpp"
#include "bytecode_exec.hpp"
// enum_io.hpp は enum_name_to_int と serialize_enum を提供する

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace injamm::detail {

struct string_ref {
  const char* data = nullptr;
  std::size_t size = 0;
  constexpr string_ref() = default;
  constexpr string_ref(const char* d, std::size_t s) : data(d), size(s) {}
};

struct ct_var_ref {
  string_ref key;
  std::uint32_t field_index = UINT32_MAX;
  /** @brief key に '.' が含まれるか（add_var_ref 時に 1 回だけ計算） */
  bool has_dot = false;
  /** @brief 比較演算子の RHS 整数値（emit_if_eq/ne 等で使用） */
  int compare_rhs = 0;
  /** @brief compare_rhs が有効かどうか */
  bool has_compare_rhs = false;
  /** @brief 浮動小数リテラル RHS（{{#if price == 19.99}} 用） */
  double compare_rhs_float = 0.0;
  /** @brief compare_rhs_float が有効かどうか */
  bool has_compare_rhs_float = false;
  /** @brief 文字列比較用 RHS（has_compare_rhs_str で有効性を判定。空文字リテラルも区別する） */
  string_ref compare_rhs_str{};
  /** @brief compare_rhs_str が有効かどうか（空 = RHS なし） */
  bool has_compare_rhs_str = false;
  /** @brief compare_rhs_str が文字列リテラルではなく変数参照か（to_bytecode で variable 種別に変換） */
  bool compare_rhs_is_var = false;
  /** @brief 文字列リテラル RHS にエスケープを含むか（to_bytecode で unescape_string_literal を適用） */
  bool has_compare_rhs_str_escapes = false;
  /** @brief 64bit 整数リテラル RHS の種別（0=なし, 1=int64, 2=uint64。to_bytecode で型付き種別へ変換） */
  std::uint8_t compare_rhs_int_kind = 0;
  /** @brief セクションフィルタパイプライン */
  bc_var_ref::section_op section_ops[bc_var_ref::max_section_ops]{};
  std::uint8_t section_op_count = 0;
  /** @brief ルート型フォールバックのモード（root_fb_*） */
  std::uint8_t root_fallback = root_fb_none;
  /** @brief .size 専用オペランド（key は base キー。emit / if / 比較 / セクション共用） */
  bool is_size_ref = false;
  /** @brief 明示 root.X（partial 内でも値側へフォールバックしない） */
  bool is_explicit_root = false;
  /** @brief 比較 RHS が明示 root.X（値側を走査しない） */
  bool compare_rhs_root = false;
};

struct ct_lit_entry {
  std::size_t offset = 0;
  std::size_t size = 0;
};

/** @brief コンパイル時に計測した命令・var_ref・文字列プール・リテラル容量 */
struct ct_bytecode_capacity {
  std::size_t instr_count{};
  std::size_t var_ref_count{};
  std::size_t pool_size{};
  std::size_t literal_count{};
};

template <std::size_t N, std::size_t PoolN = N * 4, std::size_t LitN = N, std::size_t VarN = N>
struct ct_bytecode {
  std::array<bc_instruction, N> instructions{};
  std::array<ct_lit_entry, LitN> lit_entries{};
  std::array<ct_var_ref, VarN> var_refs{};
  std::size_t instr_count{};
  std::size_t literal_count{};
  std::size_t var_ref_count{};
  std::array<char, PoolN> string_pool{};
  std::size_t string_pool_size{};
  error_ctx error{};
};

constexpr bool ct_string_ref_has_dot(string_ref key) noexcept {
  for (std::size_t i = 0; i < key.size; ++i)
    if (key.data[i] == '.') return true;
  return false;
}

template <typename Bytecode>
struct ct_bytecode_builder {
  Bytecode& bc;

  constexpr std::uint32_t add_literal(string_ref lit) {
    auto idx = static_cast<std::uint32_t>(bc.literal_count);
    auto& entry = bc.lit_entries[bc.literal_count];
    entry.offset = bc.string_pool_size;
    entry.size = lit.size;
    auto* dest = bc.string_pool.data() + bc.string_pool_size;
    for (std::size_t i = 0; i < lit.size; ++i)
      dest[i] = lit.data[i];
    bc.string_pool_size += lit.size;
    ++bc.literal_count;
    return idx;
  }

  constexpr std::uint32_t add_var_ref(string_ref key, std::uint32_t field_index, std::uint8_t root_fb = root_fb_none,
                                      bool explicit_root = false) {
    auto idx = static_cast<std::uint32_t>(bc.var_ref_count);
    auto& r  = bc.var_refs[bc.var_ref_count];
    r.key = key;
    r.field_index = field_index;
    r.has_dot = ct_string_ref_has_dot(key);
    r.root_fallback = root_fb;
    r.is_explicit_root = explicit_root;
    ++bc.var_ref_count;
    return idx;
  }

  /** @brief 比較 RHS 整数値を保持する var_ref を追加する（emit_if_cmp 用） */
  constexpr std::uint32_t add_var_ref_cmp(string_ref key, std::uint32_t field_index, int compare_rhs,
                                          std::uint8_t root_fb = root_fb_none) {
    auto idx = static_cast<std::uint32_t>(bc.var_ref_count);
    auto& r  = bc.var_refs[bc.var_ref_count];
    r.key = key;
    r.field_index = field_index;
    r.has_dot = ct_string_ref_has_dot(key);
    r.compare_rhs = compare_rhs;
    r.has_compare_rhs = true;
    r.root_fallback = root_fb;
    ++bc.var_ref_count;
    return idx;
  }

  /** @brief 浮動小数リテラル比較 RHS を保持する var_ref を追加する（emit_if_cmp 用） */
  constexpr std::uint32_t add_var_ref_cmp_float(string_ref key, std::uint32_t field_index, double compare_rhs_float,
                                                std::uint8_t root_fb = root_fb_none) {
    auto idx = static_cast<std::uint32_t>(bc.var_ref_count);
    auto& r  = bc.var_refs[bc.var_ref_count];
    r.key = key;
    r.field_index = field_index;
    r.has_dot = ct_string_ref_has_dot(key);
    r.compare_rhs_float = compare_rhs_float;
    r.has_compare_rhs_float = true;
    r.root_fallback = root_fb;
    ++bc.var_ref_count;
    return idx;
  }

  /** @brief 文字列比較 RHS を保持する var_ref を追加する（emit_if_cmp 用。空文字リテラルも有効） */
  constexpr std::uint32_t add_var_ref_cmp_str(string_ref key, std::uint32_t field_index, string_ref compare_rhs_str,
                                              std::uint8_t root_fb = root_fb_none,
                                              bool is_var = false, bool str_escapes = false) {
    auto idx = static_cast<std::uint32_t>(bc.var_ref_count);
    auto& r  = bc.var_refs[bc.var_ref_count];
    r.key = key;
    r.field_index = field_index;
    r.has_dot = ct_string_ref_has_dot(key);
    r.compare_rhs_str = compare_rhs_str;
    r.has_compare_rhs_str = true;
    r.compare_rhs_is_var = is_var;
    r.has_compare_rhs_str_escapes = str_escapes;
    r.root_fallback = root_fb;
    ++bc.var_ref_count;
    return idx;
  }

  constexpr void emit(bc_opcode op, std::uint32_t operand = 0, std::uint32_t operand2 = 0, std::uint32_t operand3 = 0) {
    bc.instructions[bc.instr_count] = {op, false, operand, operand2, operand3};
    ++bc.instr_count;
  }

  constexpr std::size_t current_offset() const noexcept { return bc.instr_count; }

  constexpr void patch_jump(std::size_t idx, std::uint32_t target) noexcept {
    bc.instructions[idx].operand = target;
  }

  constexpr void patch_operand3(std::size_t idx, std::uint32_t value) noexcept {
    bc.instructions[idx].operand3 = value;
  }
};

// to_bytecode: ct_bytecode<N, PoolN, LitN, VarN> を実行時 bytecode へ変換する
template <std::size_t N, std::size_t PoolN, std::size_t LitN, std::size_t VarN>
bytecode to_bytecode(ct_bytecode<N, PoolN, LitN, VarN> const& ct) {
  bytecode bc;
  bc.instructions.assign(ct.instructions.begin(), ct.instructions.begin() + ct.instr_count);
  /** join 区切りは下のループで literals へ追加される。事前に上限まで reserve しないと
   *  追加時の再確保で既存 join 区切りの string_view が dangling になる。 */
  std::size_t join_literal_count = 0;
  for (std::size_t i = 0; i < ct.var_ref_count; ++i) {
    for (std::uint8_t j = 0; j < ct.var_refs[i].section_op_count; ++j) {
      if (ct.var_refs[i].section_ops[j].kind == section_filter_op_kind::join &&
          !ct.var_refs[i].section_ops[j].str_arg1.empty())
        ++join_literal_count;
    }
  }
  bc.literals.reserve(ct.literal_count + join_literal_count);
  for (std::size_t i = 0; i < ct.literal_count; ++i)
    bc.literals.emplace_back(ct.string_pool.data() + ct.lit_entries[i].offset, ct.lit_entries[i].size);
  bc.var_refs.reserve(ct.var_ref_count);
  for (std::size_t i = 0; i < ct.var_ref_count; ++i) {
    bc_var_ref ref;
    ref.key.assign(ct.var_refs[i].key.data, ct.var_refs[i].key.size);
    ref.field_index = ct.var_refs[i].field_index;
    ref.has_dot = ct.var_refs[i].has_dot;
    ref.is_explicit_root = ct.var_refs[i].is_explicit_root;
    ref.special = ref.is_explicit_root ? special_var_kind::none : classify_special_var(ref.key);
    ref.is_loop_parent = !ref.is_explicit_root && ref.key.starts_with("loop.parent.");
    ref.compare_rhs_root = ct.var_refs[i].compare_rhs_root;
    /** 比較演算子の RHS 種別を確定する（VM compile_if と同一分類）:
     *  int_literal / float_literal / string_literal / variable（→ this / loop.* メタも
     *  実行時 VM の型付き RHS 分岐に落ちるよう classify_special_var で分類する） */
    if (ct.var_refs[i].has_compare_rhs) {
      ref.compare_rhs_kind = compare_operand_kind::int_literal;
      ref.int_filters.push_back({int_filter::eq, ct.var_refs[i].compare_rhs});
    }
    if (ct.var_refs[i].has_compare_rhs_float) {
      ref.compare_rhs_kind = compare_operand_kind::float_literal;
      ref.compare_rhs_float = ct.var_refs[i].compare_rhs_float;
    }
    if (ct.var_refs[i].has_compare_rhs_str) {
      ref.compare_rhs_text.assign(ct.var_refs[i].compare_rhs_str.data, ct.var_refs[i].compare_rhs_str.size);
      if (ct.var_refs[i].compare_rhs_int_kind == 1) {
        ref.compare_rhs_kind = compare_operand_kind::int64_literal;
      } else if (ct.var_refs[i].compare_rhs_int_kind == 2) {
        ref.compare_rhs_kind = compare_operand_kind::uint64_literal;
      } else if (ct.var_refs[i].has_compare_rhs_str_escapes && ct.var_refs[i].compare_rhs_is_var == false) {
        /** VM compile（parse_string_literal）と同一の固定長エスケープ展開 */
        ref.compare_rhs_text = unescape_string_literal(ref.compare_rhs_text);
      }
      if (ct.var_refs[i].compare_rhs_int_kind != 0) {
        /** 64bit 整数リテラル: 文字列/変数分類は行わない。事前パース値をキャッシュする */
        std::string_view const t{ref.compare_rhs_text};
        if (ref.compare_rhs_kind == compare_operand_kind::int64_literal) {
          long long v = 0;
          if (parse_int_strict(t, v)) ref.compare_rhs_int64 = v;
        } else {
          unsigned long long v = 0;
          if (parse_u64_strict(t, v)) ref.compare_rhs_uint64 = v;
        }
      } else if (ct.var_refs[i].compare_rhs_is_var) {
        ref.compare_rhs_has_dot = (ref.compare_rhs_text.find('.') != std::string::npos);
        auto const sp = classify_special_var(ref.compare_rhs_text);
        bool const meta_known = (sp != special_var_kind::none &&
                                 sp != special_var_kind::loop_unknown &&
                                 sp != special_var_kind::lp_unknown);
        if (!ref.compare_rhs_root && sp == special_var_kind::this_) {
          ref.compare_rhs_kind = compare_operand_kind::this_;
        } else if (!ref.compare_rhs_root && meta_known && sp != special_var_kind::loop_key && sp != special_var_kind::lp_key) {
          ref.compare_rhs_kind = ref.compare_rhs_text.starts_with("loop.parent.")
                                     ? compare_operand_kind::parent_loop_special
                                     : compare_operand_kind::loop_special;
          ref.compare_rhs_special = sp;
        } else {
          ref.compare_rhs_kind = compare_operand_kind::variable;
          ref.compare_rhs_field_index = UINT32_MAX;  /**< 変数 RHS は実行時走査（CT はルート型しか知らない） */
          if (sp == special_var_kind::none && ref.compare_rhs_text.size() > 5 &&
              std::string_view{ref.compare_rhs_text}.ends_with(".size")) {
            ref.compare_rhs_is_size = true;
          }
        }
      } else {
        ref.compare_rhs_kind = compare_operand_kind::string_literal;
      }
    }
    ref.section_op_count = ct.var_refs[i].section_op_count;
    for (std::uint8_t j = 0; j < ref.section_op_count; ++j) {
      ref.section_ops[j] = ct.var_refs[i].section_ops[j];
      /** join 区切りは literals に登録して参照を領域内に留める（bc_compile / bytecode_io と同一契約。
       *  未登録だと CT 起源の bytecode を io で書き出したとき区切りが消失する）。
       *  固定長エスケープ（\n \t \0 等）はここで解釈する */
      if (ref.section_ops[j].kind == section_filter_op_kind::join && !ref.section_ops[j].str_arg1.empty()) {
        std::string sep{ref.section_ops[j].str_arg1};
        if (sep.find('\\') != std::string::npos) {
          sep = unescape_string_literal(sep);
        }
        std::size_t lit = 0;
        while (lit < bc.literals.size() && std::string_view{bc.literals[lit]} != std::string_view{sep}) ++lit;
        if (lit == bc.literals.size()) bc.literals.emplace_back(sep);
        ref.section_ops[j].str_arg1     = bc.literals[lit];
        ref.section_ops[j].str_arg1_idx = static_cast<std::uint32_t>(lit);
      }
    }
    ref.root_fallback = ct.var_refs[i].root_fallback;
    ref.is_size_ref = ct.var_refs[i].is_size_ref;
    bc.var_refs.push_back(std::move(ref));
  }
  // バッファ事前確保用に全リテラルの合計サイズを計算
  for (auto const& lit : bc.literals)
    bc.literal_total_size += lit.size();
  // 命令ストリームからフィルタチェーンを再構築する（CT パスは var_refs にフィルタを保持しない）
  for (std::size_t i = 0; i < bc.instructions.size(); ++i) {
    if (bc.instructions[i].op == bc_opcode::resolve_filtered) {
      auto var_idx = bc.instructions[i].operand2;
      auto& ref = bc.var_refs[var_idx];
      std::size_t j = i + 1;
      while (j < bc.instructions.size()) {
        auto op = bc.instructions[j].op;
        auto const& fi = bc.instructions[j];
        if (op == bc_opcode::filter_string) {
          auto kind = static_cast<string_filter>(fi.operand2);
          int arg1 = static_cast<int>(fi.operand);
          int arg2 = (kind == string_filter::substr) ? static_cast<int>(fi.operand3) : 0;
          string_filter_entry e{kind, arg1, arg2};
          if (fi.operand3 != UINT32_MAX && fi.operand3 < bc.literals.size()) {
            e.str_arg1     = bc.literals[fi.operand3];
            e.str_arg1_idx = fi.operand3;
            if ((kind == string_filter::replace || kind == string_filter::pluralize) && fi.operand3 + 1 < bc.literals.size()) {
              e.str_arg2     = bc.literals[fi.operand3 + 1];
              e.str_arg2_idx = fi.operand3 + 1;
            }
          }
          ref.filters.push_back(e);
          ++j;
        } else if (op == bc_opcode::filter_int) {
          auto kind = static_cast<int_filter>(fi.operand2);
          ref.int_filters.push_back({kind, static_cast<int>(fi.operand)});
          ++j;
        } else if (op == bc_opcode::filter_float) {
          auto kind = static_cast<float_filter>(fi.operand2);
          ref.float_filters.push_back({kind, static_cast<int>(fi.operand)});
          ++j;
        } else {
          break;
        }
      }
      // filter_flags を計算（ホットパスのループ排除用）
      std::uint8_t flags = 0;
      for (auto const& f : ref.filters) {
        if (f.filter == string_filter::to_json) flags |= 1;
        else if (f.filter == string_filter::format) flags |= 2;
      }
      ref.filter_flags = flags;
      /** 命令ストリームの順 = テンプレート記述順。混在チェーンの適用順を保存する */
      for (std::size_t k = i + 1; k < j; ++k) {
        auto const op2 = bc.instructions[k].op;
        if (op2 == bc_opcode::filter_string) ref.filter_order.push_back(0);
        else if (op2 == bc_opcode::filter_int) ref.filter_order.push_back(1);
        else if (op2 == bc_opcode::filter_float) ref.filter_order.push_back(2);
      }
    }
  }
  bc.recompute_section_simple_flags_recursive();
  bc.error = ct.error;
  return bc;
}

/** @brief 型 V に dotted パス（loop.foo 等）が実在するかをコンパイル時に判定する
 *  @details 未知 loop.* を実在フィールドとして root フォールバックするかの判定に使う
 *           （VM compile_ctx_resolve_path_fixed と同一の解決規則）。 */
template <class V>
consteval bool ct_root_path_exists(std::string_view path) {
  if constexpr (ct_glz_reflectable<V>) {
    constexpr auto count = glz::reflect<V>::size;
    auto const     dot   = constexpr_find(path, '.');
    auto const     seg   = path.substr(0, dot);
    int            idx   = -1;
    [&]<std::size_t... I>(std::index_sequence<I...>) {
      (([&] {
         if (std::string_view{glz::reflect<V>::keys[I]} == seg) { idx = static_cast<int>(I); }
       }()), ...);
    }(std::make_index_sequence<count>{});
    if (idx < 0) return false;
    if (dot == std::string_view::npos) return true;
    return [&]<std::size_t... I>(std::index_sequence<I...>) {
      bool found = false;
      (([&] {
         if (static_cast<std::size_t>(idx) != I || found) return;
         using FT = glz_field_t<V, I>;
         if constexpr (ct_glz_reflectable<FT>) {
           found = ct_root_path_exists<FT>(path.substr(dot + 1));
         }
       }()), ...);
      return found;
    }(std::make_index_sequence<count>{});
  } else {
    return false;
  }
}

template <class T, std::size_t N>
constexpr ct_parsed_template<N> resolve_field_indices(ct_parsed_template<N> tmpl) {
  tmpl.field_indices.fill(-1);
  if constexpr (ct_glz_reflectable<T>) {
    constexpr auto count = glz::reflect<T>::size;

    for (std::size_t i = 0; i < tmpl.size; ++i) {
      auto& idx = tmpl.field_indices[i];
      auto kind = tmpl.kinds[i];
      if (kind != ct_chunk_kind::placeholder && kind != ct_chunk_kind::section &&
          kind != ct_chunk_kind::inverted && kind != ct_chunk_kind::if_else) {
        continue;
      }

      /** if_else チャンクの比較演算子解析（enum 文字列→int 解決） */
      if (kind == ct_chunk_kind::if_else) {
        auto expr = tmpl.texts[i];
        auto const cmp = find_compare_operator(expr);
        if (cmp.pos != std::string_view::npos) {
          auto lhs = trim_sv(expr.substr(0, cmp.pos));
          auto rhs = trim_sv(expr.substr(cmp.pos + cmp.token.size()));
          do {
            if (lhs.empty() || rhs.empty()) break;

            /** LHS フィールドインデックスを検索 */
            int lhs_idx = -1;
            [&]<std::size_t... I>(std::index_sequence<I...>) {
              (([&] {
                 if (std::string_view{glz::reflect<T>::keys[I]} == lhs) {
                   lhs_idx = static_cast<int>(I);
                 }
               }()),
               ...);
            }(std::make_index_sequence<count>{});

            /** LHS がルート型に実在しなくても比較チャンクに落とす:
             *  ループ要素 / special（loop.* 等）は実行時 VM が解決する（field_index = -1 は走査） */

            /** RHS が文字列リテラルの場合: enum 解決を試みる（special 左辺は enum 解決スキップ） */
            auto str_lit = parse_string_literal(rhs);
            bool resolved = false;
            if (str_lit && lhs_idx >= 0) {
              [&]<std::size_t... I>(std::index_sequence<I...>) {
                (([&] {
                   if (static_cast<std::size_t>(lhs_idx) != I) return;
                   using FT = glz_field_t<T, I>;
                   if constexpr (std::is_enum_v<FT>) {
  #ifndef INJAMM_NO_ENUM_REGISTRY
                     if (auto ev = enum_name_to_underlying<FT>(std::string_view{str_lit->data(), str_lit->size()})) {
                       using U = std::underlying_type_t<FT>;
                       bool fits_int = false;
                       if constexpr (std::is_unsigned_v<U>) {
                         fits_int = static_cast<unsigned long long>(*ev) <=
                                    static_cast<unsigned long long>(std::numeric_limits<int>::max());
                       } else {
                         auto const sv_i = static_cast<long long>(*ev);
                         fits_int = sv_i >= static_cast<long long>(std::numeric_limits<int>::min()) &&
                                    sv_i <= static_cast<long long>(std::numeric_limits<int>::max());
                       }
                       if (fits_int) {
                         tmpl.texts[i]            = lhs;
                         tmpl.flags[i]            = static_cast<std::uint8_t>(cmp.op);
                         tmpl.int_filters[i][0]   = int_filter_entry{int_filter::eq, static_cast<int>(*ev)};
                         tmpl.int_filter_count[i] = 1;
                         idx                      = lhs_idx;
                         resolved                 = true;
                       }
                     }
  #endif
                   }
                 }()),
                 ...);
              }(std::make_index_sequence<count>{});
            }
            if (resolved) break;

            /** 文字列リテラル比較（int 範囲外 64bit enum の列挙子名比較も string_literal 経由で
             *  実行時に enum_name_to_underlying で解決する。空文字リテラルも has_value で区別） */
            if (!resolved && str_lit) {
              auto rhs_unescaped = rhs.substr(1, rhs.size() - 2);
              tmpl.texts[i] = lhs;
              tmpl.flags[i] = static_cast<std::uint8_t>(cmp.op);
              tmpl.compare_rhs_strs[i] = rhs_unescaped;
              tmpl.compare_rhs_has_value[i] = 1;
              tmpl.compare_rhs_str_escapes[i] = (constexpr_find(rhs_unescaped, '\\') != std::string_view::npos) ? 1 : 0;
              idx = lhs_idx;
              break;
            }

            /** 数値比較: RHS を整数リテラルとして解釈し int_filters に格納 */
            if (!resolved && (cmp.op == bc_opcode::emit_if_gt || cmp.op == bc_opcode::emit_if_gte ||
                              cmp.op == bc_opcode::emit_if_lt || cmp.op == bc_opcode::emit_if_lte ||
                              cmp.op == bc_opcode::emit_if_eq || cmp.op == bc_opcode::emit_if_ne)) {
              if (auto int_val = parse_int_literal(rhs)) {
                tmpl.texts[i] = lhs;
                tmpl.flags[i] = static_cast<std::uint8_t>(cmp.op);
                tmpl.int_filters[i][0] = int_filter_entry{int_filter::eq, *int_val};
                tmpl.int_filter_count[i] = 1;
                tmpl.compare_rhs_has_value[i] = 1;
                idx = lhs_idx;
                break;
              }
            }

            /** 64bit 整数リテラル（int 範囲外）。double へ丸めずテキストで保持する */
            if (!resolved && (cmp.op == bc_opcode::emit_if_gt || cmp.op == bc_opcode::emit_if_gte ||
                              cmp.op == bc_opcode::emit_if_lt || cmp.op == bc_opcode::emit_if_lte ||
                              cmp.op == bc_opcode::emit_if_eq || cmp.op == bc_opcode::emit_if_ne)) {
              std::uint8_t int_kind = 0;
              if (long long i64 = 0; parse_int_strict(rhs, i64)) {
                int_kind = 1;
              } else if (unsigned long long u64 = 0; parse_u64_strict(rhs, u64)) {
                int_kind = 2;
              }
              if (int_kind != 0) {
                tmpl.texts[i] = lhs;
                tmpl.flags[i] = static_cast<std::uint8_t>(cmp.op);
                tmpl.compare_rhs_strs[i] = rhs;
                tmpl.compare_rhs_has_value[i] = 1;
                tmpl.compare_rhs_int_kinds[i] = int_kind;
                idx = lhs_idx;
                break;
              }
            }

            /** 数値比較: RHS を浮動小数リテラルとして解釈（{{#if price == 19.99}}。整数は上で吸収済み） */
            if (!resolved && (cmp.op == bc_opcode::emit_if_gt || cmp.op == bc_opcode::emit_if_gte ||
                              cmp.op == bc_opcode::emit_if_lt || cmp.op == bc_opcode::emit_if_lte ||
                              cmp.op == bc_opcode::emit_if_eq || cmp.op == bc_opcode::emit_if_ne)) {
              if (double flt_val = 0.0; parse_float_strict(rhs, flt_val)) {
                tmpl.texts[i] = lhs;
                tmpl.flags[i] = static_cast<std::uint8_t>(cmp.op);
                tmpl.compare_rhs_floats[i] = flt_val;
                tmpl.compare_rhs_is_floats[i] = 1;
                tmpl.compare_rhs_has_value[i] = 1;
                idx = lhs_idx;
                break;
              }
            }

            /** 変数 RHS（数値/文字列リテラルでない）: 実行時解決に委ねる。
             *  VM handle_emit_if_cmp の変数 RHS と同一規則（this / loop.* / loop.parent.* /
             *  非ルート変数も実行時に解決される）。to_bytecode が classify_special_var で
             *  this_ / loop_special / parent_loop_special 種別へ分類する。 */
            if (!str_lit) {
              tmpl.texts[i]             = lhs;
              tmpl.flags[i]             = static_cast<std::uint8_t>(cmp.op);
              tmpl.compare_rhs_strs[i]  = rhs;
              tmpl.compare_rhs_is_vars[i] = true;
              tmpl.compare_rhs_has_value[i] = 1;
              idx = lhs_idx;
              break;
            }
            break;
          } while (false);
        }
      }

      /** 通常のフィールドインデックス解決 */
      auto key = tmpl.texts[i];
      auto const key_special = classify_special_var(key);
      /** 未知の loop.* / loop.parent.* は実在フィールドとして value → root の順で解決する
       *  （VM resolve_ref_indices / handle_emit_var と同一規則）。既知メタデータは実行時解決。 */
      bool const unknown_loop_key = (key_special == special_var_kind::loop_unknown ||
                                     key_special == special_var_kind::lp_unknown);
      if (key.empty() || (key.starts_with("loop.") && !unknown_loop_key) || key == "root" ||
          constexpr_find(key, '.') != std::string_view::npos) {
        /** X.size 形（コンテナサイズ参照）: base_key をルート型で解決し、セクション内なら
         *  ルート型フォールバックを設定する（VM resolve_ref_indices のルート型チェーン解決と
         *  同一規則。未設定だとループ内 NTTP で {{root_field.size}} が unknown_key になる） */
        if (key.ends_with(".size") && key.size() > 5) {
          auto base_key = key.substr(0, key.size() - 5);
          /** root.X.size は root 強制の .size（X から root. を剥がす） */
          bool root_forced = false;
          if (base_key.starts_with("root.") && base_key.size() > 5) {
            base_key = base_key.substr(5);
            root_forced = true;
          }
          /** 既知 loop メタ（loop.size / loop.parent.size）はメタ参照のまま対象外 */
          auto const key_sp = classify_special_var(key);
          if ((key_sp == special_var_kind::none || key_sp == special_var_kind::loop_unknown ||
               key_sp == special_var_kind::lp_unknown) &&
              !base_key.starts_with("loop.")) {
            /** .size 専用オペランドへ正規化（VM add_resolved_var_ref と同一規則） */
            tmpl.is_size_refs[i] = 1;
            /** 単一セグメントの base はルート型から field_index を解決（dotted base は実行時走査） */
            if (constexpr_find(base_key, '.') == std::string_view::npos) {
              int base_idx = -1;
              [&]<std::size_t... I>(std::index_sequence<I...>) {
                (([&] {
                   if (std::string_view{glz::reflect<T>::keys[I]} == base_key) { base_idx = static_cast<int>(I); }
                 }()), ...);
              }(std::make_index_sequence<count>{});
              if (base_idx >= 0) idx = base_idx;
            }
            bool inside_section = false;
            for (std::size_t j = 0; j < tmpl.size; ++j) {
              if (tmpl.kinds[j] != ct_chunk_kind::section) {
                continue;
              }
              if (tmpl.body_starts[j] <= i && i < tmpl.body_ends[j]) {
                inside_section = true;
                break;
              }
            }
            /** dotted base / ルート型に実在する base はセクション内で値 → ルートの順に解決する。
             *  root. 明示は root のみ（値側走査を skip するため proven） */
            if (root_forced) {
              tmpl.root_fallbacks[i] = root_fb_proven;
            } else if (inside_section) {
              tmpl.root_fallbacks[i] = root_fb_unproven;
            }
          }
        }
        /** 未知 loop.* / loop.parent.* がルート型に実在するパスなら root フォールバック */
        else if (unknown_loop_key) {
          bool inside_section = false;
          for (std::size_t j = 0; j < tmpl.size; ++j) {
            if (tmpl.kinds[j] != ct_chunk_kind::section) {
              continue;
            }
            if (tmpl.body_starts[j] <= i && i < tmpl.body_ends[j]) {
              inside_section = true;
              break;
            }
          }
          if (inside_section && ct_root_path_exists<T>(key)) {
            tmpl.root_fallbacks[i] = root_fb_unproven;
          }
        }
        continue;
      }
      if (key.starts_with("@") || key.starts_with("&")) {
        continue;
      }
      auto const special = classify_special_var(key);
      /** 未知の loop.* / loop.parent.* は実在フィールドとして value → root の順で解決する
       *  （VM resolve_ref_indices / handle_emit_var と同一規則）。既知メタデータは実行時解決。 */
      if (special != special_var_kind::none && special != special_var_kind::loop_unknown &&
          special != special_var_kind::lp_unknown) {
        continue;
      }
      [&]<std::size_t... I>(std::index_sequence<I...>) {
        (([&] {
          if (std::string_view{glz::reflect<T>::keys[I]} == key) { idx = static_cast<int>(I); }
        }()), ...);
      }(std::make_index_sequence<count>{});
      /** セクション本体の内側で root にのみ存在するキーはルート型フォールバック（未実証: 要素走査後にルート走査） */
      if (idx >= 0) {
        bool inside_section = false;
        for (std::size_t j = 0; j < tmpl.size; ++j) {
          if (tmpl.kinds[j] != ct_chunk_kind::section) {
            continue;
          }
          if (tmpl.body_starts[j] <= i && i < tmpl.body_ends[j]) {
            inside_section = true;
            break;
          }
        }
        if (inside_section) {
          tmpl.root_fallbacks[i] = root_fb_unproven;
        }
      }
    }
  }
  for (std::size_t i = 0; i < tmpl.size; ++i) {
    if (tmpl.kinds[i] != ct_chunk_kind::placeholder && tmpl.kinds[i] != ct_chunk_kind::if_else) continue;
    optimize_filter_chain_arrays(tmpl.filters[i].data(), tmpl.filter_count[i], tmpl.int_filters[i].data(),
                                 tmpl.int_filter_count[i], tmpl.float_filters[i].data(), tmpl.float_filter_count[i],
                                 tmpl.filter_order[i].data(), tmpl.filter_order_count[i]);
  }
  return tmpl;
}

template <std::size_t N, typename Builder>
consteval void compile_chunk_range(Builder& b, ct_parsed_template<N> const& chunks,
                                   std::size_t start, std::size_t end);

template <class T, ct_bytecode_capacity Cap, std::size_t N>
consteval ct_bytecode<Cap.instr_count, Cap.pool_size, Cap.literal_count, Cap.var_ref_count> ct_chunks_to_bytecode(ct_parsed_template<N> const& chunks) {
  ct_bytecode<Cap.instr_count, Cap.pool_size, Cap.literal_count, Cap.var_ref_count> bc;
  ct_bytecode_builder<ct_bytecode<Cap.instr_count, Cap.pool_size, Cap.literal_count, Cap.var_ref_count>> b{bc};
  compile_chunk_range(b, chunks, 0, chunks.size);
  b.emit(bc_opcode::halt);
  /** パース時のエラー（未知フィルタ等）をバイトコードのエラーとして伝播させる */
  if (bc.error.ec == error_code::none) bc.error = chunks.parse_error;
  return bc;
}

template <std::size_t N, typename Builder>
consteval void compile_chunk_range(Builder& b, ct_parsed_template<N> const& chunks,
                                   std::size_t start, std::size_t end) {
   /** 文字列フィルタ 1 件を発行する（種別 switch は従来どおり。文字列引数は literals へ登録） */
   auto emit_ct_string_filter = [&](string_filter_entry const& sf) {
       switch (sf.filter) {
        case string_filter::upper:
        case string_filter::lower:
        case string_filter::capitalize:
        case string_filter::title:
        case string_filter::left:
        case string_filter::right:
        case string_filter::center:
        case string_filter::truncate:
        case string_filter::indent:
        case string_filter::repeat:
          b.emit(bc_opcode::filter_string, static_cast<std::uint32_t>(sf.arg1), static_cast<std::uint32_t>(sf.filter), UINT32_MAX);
          break;
        case string_filter::substr:
          b.emit(bc_opcode::filter_string, static_cast<std::uint32_t>(sf.arg1), static_cast<std::uint32_t>(string_filter::substr), static_cast<std::uint32_t>(sf.arg2));
          break;
        case string_filter::trim:
        case string_filter::ltrim:
        case string_filter::rtrim: {
          // Python 準拠 strip 系: 文字集合引数（省略時は空白セット）をリテラル化
          auto t_idx = sf.str_arg1.empty() ? UINT32_MAX : b.add_literal({sf.str_arg1.data(), sf.str_arg1.size()});
          b.emit(bc_opcode::filter_string, 0, static_cast<std::uint32_t>(sf.filter), t_idx);
          break;
        }
       case string_filter::replace: {
         auto old_idx = b.add_literal({sf.str_arg1.data(), sf.str_arg1.size()});
         auto new_idx = b.add_literal({sf.str_arg2.data(), sf.str_arg2.size()});
         b.emit(bc_opcode::filter_string, 0, static_cast<std::uint32_t>(string_filter::replace), old_idx);
         (void)new_idx;
         break;
       }
       case string_filter::default_value: {
         auto def_idx = b.add_literal({sf.str_arg1.data(), sf.str_arg1.size()});
         b.emit(bc_opcode::filter_string, 0, static_cast<std::uint32_t>(string_filter::default_value), def_idx);
         break;
       }
       case string_filter::to_json:
         b.emit(bc_opcode::filter_string, 0, static_cast<std::uint32_t>(string_filter::to_json), UINT32_MAX);
         break;
       case string_filter::safe:
         b.emit(bc_opcode::filter_string, 0, static_cast<std::uint32_t>(string_filter::safe), UINT32_MAX);
         break;
       case string_filter::pad: {
         auto pad_idx = sf.str_arg1.empty() ? UINT32_MAX : b.add_literal({sf.str_arg1.data(), sf.str_arg1.size()});
         b.emit(bc_opcode::filter_string, static_cast<std::uint32_t>(sf.arg1), static_cast<std::uint32_t>(string_filter::pad), pad_idx);
         break;
       }
       case string_filter::pluralize: {
         auto s_idx = b.add_literal({sf.str_arg1.data(), sf.str_arg1.size()});
         auto p_idx = b.add_literal({sf.str_arg2.data(), sf.str_arg2.size()});
         b.emit(bc_opcode::filter_string, 0, static_cast<std::uint32_t>(string_filter::pluralize), s_idx);
         (void)p_idx;
         break;
       }
        case string_filter::format: {
          auto fmt_idx = b.add_literal({sf.str_arg1.data(), sf.str_arg1.size()});
          b.emit(bc_opcode::filter_string, 0, static_cast<std::uint32_t>(string_filter::format), fmt_idx);
          break;
        }
        case string_filter::urlencode:
          b.emit(bc_opcode::filter_string, 0, static_cast<std::uint32_t>(string_filter::urlencode), UINT32_MAX);
          break;
        case string_filter::trim_left: {
          auto t_idx = sf.str_arg1.empty() ? UINT32_MAX : b.add_literal({sf.str_arg1.data(), sf.str_arg1.size()});
          b.emit(bc_opcode::filter_string, static_cast<std::uint32_t>(sf.arg1), static_cast<std::uint32_t>(string_filter::trim_left), t_idx);
          break;
        }
        case string_filter::numify_precision:
          b.emit(bc_opcode::filter_string, static_cast<std::uint32_t>(sf.arg1), static_cast<std::uint32_t>(string_filter::numify_precision), UINT32_MAX);
          break;
        }
   };
   auto emit_filter_chain = [&](std::size_t idx) {
     /** 混在チェーンはテンプレート記述順で発行する（filter_order が空なら従来のグループ順） */
     if (chunks.filter_order_count[idx] != 0) {
       std::uint8_t si = 0, ii = 0, fi = 0;
       for (std::uint8_t t = 0; t < chunks.filter_order_count[idx]; ++t) {
         switch (chunks.filter_order[idx][t]) {
           case 0: {
             auto const& sf = chunks.filters[idx][si++];
             emit_ct_string_filter(sf);
             break;
           }
           case 1: {
             auto const& intf = chunks.int_filters[idx][ii++];
             b.emit(bc_opcode::filter_int, static_cast<std::uint32_t>(intf.arg), static_cast<std::uint32_t>(intf.filter), 0);
             break;
           }
           case 2: {
             auto const& ff = chunks.float_filters[idx][fi++];
             b.emit(bc_opcode::filter_float, static_cast<std::uint32_t>(ff.arg), static_cast<std::uint32_t>(ff.filter), 0);
             break;
           }
           default: break;
         }
       }
       return;
     }
     for (std::uint8_t f = 0; f < chunks.filter_count[idx]; ++f) {
       auto const& sf = chunks.filters[idx][f];
       emit_ct_string_filter(sf);
     }
     for (std::uint8_t f = 0; f < chunks.int_filter_count[idx]; ++f) {
       auto const& intf = chunks.int_filters[idx][f];
       b.emit(bc_opcode::filter_int, static_cast<std::uint32_t>(intf.arg), static_cast<std::uint32_t>(intf.filter), 0);
     }
     for (std::uint8_t f = 0; f < chunks.float_filter_count[idx]; ++f) {
       auto const& ff = chunks.float_filters[idx][f];
       b.emit(bc_opcode::filter_float, static_cast<std::uint32_t>(ff.arg), static_cast<std::uint32_t>(ff.filter), 0);
     }
   };

   /** root.X はルート値の X（全経路でプレフィックスを除去し root 強制にする） */
   auto strip_root = [](std::string_view k) -> std::string_view {
     return (k.starts_with("root.") && k.size() > 5) ? k.substr(5) : k;
   };

   for (std::size_t i = start; i < end; ++i) {
     switch (chunks.kinds[i]) {
     case ct_chunk_kind::literal: {
      auto lit_idx = b.add_literal({chunks.texts[i].data(), chunks.texts[i].size()});
      b.emit(bc_opcode::emit_literal, lit_idx);
      break;
    }
      case ct_chunk_kind::placeholder: {
        auto sv = chunks.texts[i];
        bool raw = (chunks.flags[i] != 0);
        bool has_filters = (chunks.filter_count[i] > 0 || chunks.int_filter_count[i] > 0
                            || chunks.float_filter_count[i] > 0);

        // safe フィルタ検出: 生出力を強制
        bool has_safe = false;
        for (std::uint8_t f = 0; f < chunks.filter_count[i]; ++f) {
          if (chunks.filters[i][f].filter == string_filter::safe) { has_safe = true; break; }
        }
        bool use_raw = raw || has_safe;

        // {{this}} / {{.}} / {{{this}}} / {{{.}}} → emit_this（operand=0: escaped, operand=1: raw）
        if ((sv == "this" || sv == ".") && !has_filters) {
          b.emit(bc_opcode::emit_this, use_raw ? 1u : 0u);
          break;
        }

        // {{root}} → emit_at_root
        if (sv == "root") {
          b.emit(bc_opcode::emit_at_root);
          break;
        }

        // root.field → resolve_filtered または emit_at_root_field
        if (sv.starts_with("root.")) {
         /** root.X.size は .size 専用オペランド（root 強制）として base キーへ正規化する */
         auto const rest_for_size = sv.substr(5);
         if (rest_for_size.size() > 5 && rest_for_size.ends_with(".size") &&
             chunks.is_size_refs[i]) {
           auto base_key = rest_for_size.substr(0, rest_for_size.size() - 5);
           auto vridx = b.add_var_ref({base_key.data(), base_key.size()},
                                       static_cast<std::uint32_t>(chunks.field_indices[i]),
                                       root_fb_proven, /*explicit_root=*/true);
           b.bc.var_refs[vridx].is_size_ref = true;
           if (!has_filters) {
             b.emit(bc_opcode::emit_var_size, vridx);
           } else {
             auto filter_count = static_cast<std::uint32_t>(chunks.filter_count[i] + chunks.int_filter_count[i] + chunks.float_filter_count[i]);
             b.emit(bc_opcode::resolve_filtered, filter_count, vridx);
             emit_filter_chain(i);
             b.emit(use_raw ? bc_opcode::emit_filtered_raw : bc_opcode::emit_filtered);
           }
           break;
         }
         auto rest = sv.substr(5);
         auto vridx = b.add_var_ref({rest.data(), rest.size()},
                                     static_cast<std::uint32_t>(chunks.field_indices[i]),
                                     root_fb_proven, /*explicit_root=*/true);
         if (has_filters) {
           auto filter_count = static_cast<std::uint32_t>(chunks.filter_count[i] + chunks.int_filter_count[i] + chunks.float_filter_count[i]);
           b.emit(bc_opcode::resolve_filtered, filter_count, vridx);
           emit_filter_chain(i);
           b.emit(use_raw ? bc_opcode::emit_filtered_raw : bc_opcode::emit_filtered);
          } else {
            b.emit(use_raw ? bc_opcode::emit_at_root_field_raw : bc_opcode::emit_at_root_field, vridx);
          }
         break;
        }

        // {{field.size}} → emit_var_size（loop.size / loop.parent.size はメタデータとして分類）
        if (sv.ends_with(".size") && sv != "loop.size" && sv != "loop.parent.size" && !has_filters) {
          auto base_key = sv.substr(0, sv.size() - 5);
          auto vridx = b.add_var_ref({base_key.data(), base_key.size()},
                                      static_cast<std::uint32_t>(chunks.field_indices[i]),
                                      chunks.root_fallbacks[i]);
          b.bc.var_refs[vridx].is_size_ref = true;
          b.emit(bc_opcode::emit_var_size, vridx);
          break;
        }

        // 定数畳み込み: 文字列リテラルキー → コンパイル時に評価してリテラル出力。
        // 混在チェーンも記述順（filter_order）で適用する（実行時と同一順）
        if (auto str_val = parse_string_literal(sv)) {
          std::string result = std::move(*str_val);
          bool fold_ok = true;
          bool raw_eff = use_raw;
          std::uint8_t si2 = 0, ii2 = 0, fi2 = 0;
          auto fold_step = [&](std::uint8_t tag) -> bool {
            switch (tag) {
              case 0: {
                auto const& sf = chunks.filters[i][si2++];
                if (sf.filter == string_filter::safe) { raw_eff = true; return true; }
                if (sf.filter == string_filter::to_json || sf.filter == string_filter::format) return false;
                return apply_string_filter(result, sf).has_value();
              }
              case 1: return apply_int_filter(result, chunks.int_filters[i][ii2++]).has_value();
              case 2: return apply_float_filter(result, chunks.float_filters[i][fi2++]).has_value();
              default: return false;
            }
          };
          if (chunks.filter_order_count[i] != 0) {
            for (std::uint8_t t = 0; t < chunks.filter_order_count[i] && fold_ok; ++t) {
              if (!fold_step(chunks.filter_order[i][t])) fold_ok = false;
            }
          } else {
            for (std::uint8_t f = 0; f < chunks.filter_count[i] && fold_ok; ++f) {
              if (!fold_step(0)) fold_ok = false;
            }
            for (std::uint8_t f = 0; f < chunks.int_filter_count[i] && fold_ok; ++f) {
              if (!fold_step(1)) fold_ok = false;
            }
            for (std::uint8_t f = 0; f < chunks.float_filter_count[i] && fold_ok; ++f) {
              if (!fold_step(2)) fold_ok = false;
            }
          }
          if (fold_ok) {
            if (!raw_eff) {
              std::string escaped;
              html_escape_scalar(escaped, result);
              result = std::move(escaped);
            }
            auto lit_idx = b.add_literal({result.data(), result.size()});
            b.emit(bc_opcode::emit_literal, lit_idx);
            break;
          }
        }

        /** .size チャンク（フィルタ付き）は base キー + is_size_ref で作る（do_resolve_filtered と対） */
        auto const ref_key_raw = (chunks.is_size_refs[i] && sv.size() > 5 && sv.ends_with(".size"))
                                 ? sv.substr(0, sv.size() - 5)
                                 : sv;
        auto const ref_key = strip_root(ref_key_raw);
        bool const ref_root = ref_key_raw.starts_with("root.");
        auto vridx = b.add_var_ref({ref_key.data(), ref_key.size()},
                                    static_cast<std::uint32_t>(chunks.field_indices[i]),
                                    ref_root ? root_fb_proven : chunks.root_fallbacks[i], ref_root);
        if (chunks.is_size_refs[i]) {
          b.bc.var_refs[vridx].is_size_ref = true;
        }

        if (has_filters) {
          auto filter_count = static_cast<std::uint32_t>(chunks.filter_count[i] + chunks.int_filter_count[i] + chunks.float_filter_count[i]);
          b.emit(bc_opcode::resolve_filtered, filter_count, vridx);
          emit_filter_chain(i);
          b.emit(use_raw ? bc_opcode::emit_filtered_raw : bc_opcode::emit_filtered);
          break;
        }

        // 融合: 直前の emit_literal + フィルタなし変数 → emit_litvar に統合
        if (b.bc.instr_count > 0) {
          auto& prev = b.bc.instructions[b.bc.instr_count - 1];
          if (prev.op == bc_opcode::emit_literal) {
            prev.op = use_raw ? bc_opcode::emit_litvar_raw : bc_opcode::emit_litvar;
            prev.operand2 = vridx;
            break;
          }
        }

        b.emit(use_raw ? bc_opcode::emit_var_raw : bc_opcode::emit_var, vridx);
        break;
      }
    case ct_chunk_kind::section: {
      /** .size セクション（{{#items.size}}）は base キー + is_size_ref で作る（do_section と対） */
      auto const sec_key_raw = (chunks.is_size_refs[i] && chunks.texts[i].size() > 5 && chunks.texts[i].ends_with(".size"))
                               ? std::string_view{chunks.texts[i]}.substr(0, chunks.texts[i].size() - 5)
                               : std::string_view{chunks.texts[i].data(), chunks.texts[i].size()};
      auto const sec_key = strip_root(sec_key_raw);
      bool const sec_root = sec_key_raw.starts_with("root.");
      auto vridx = b.add_var_ref({sec_key.data(), sec_key.size()},
                                  static_cast<std::uint32_t>(chunks.field_indices[i]),
                                  sec_root ? root_fb_proven : root_fb_none, sec_root);
      if (chunks.is_size_refs[i]) {
        b.bc.var_refs[vridx].is_size_ref = true;
      }
      b.bc.var_refs[vridx].section_op_count = chunks.section_op_count[i];
      for (std::uint8_t j = 0; j < chunks.section_op_count[i]; ++j)
        b.bc.var_refs[vridx].section_ops[j] = chunks.section_ops[i][j];
      auto sec_instr = b.current_offset();
      b.emit(bc_opcode::emit_section, 0, vridx);
      compile_chunk_range(b, chunks, chunks.body_starts[i], chunks.body_ends[i]);
      if (chunks.else_starts[i] != 0) {
        auto tramp_instr = b.current_offset();
        b.emit(bc_opcode::emit_else, 0);
        b.patch_operand3(sec_instr, static_cast<std::uint32_t>(b.current_offset()));
        compile_chunk_range(b, chunks, chunks.else_starts[i], chunks.else_ends[i]);
        b.emit(bc_opcode::emit_end, static_cast<std::uint32_t>(sec_instr));
        b.patch_jump(sec_instr, static_cast<std::uint32_t>(b.current_offset()));
        b.patch_jump(tramp_instr, static_cast<std::uint32_t>(b.current_offset()));
      } else {
        b.emit(bc_opcode::emit_end, static_cast<std::uint32_t>(sec_instr));
        b.patch_jump(sec_instr, static_cast<std::uint32_t>(b.current_offset()));
      }
      std::size_t skip_to = chunks.else_starts[i] != 0 ? chunks.else_ends[i] : chunks.body_ends[i];
      i = skip_to - 1;
      break;
    }
    case ct_chunk_kind::inverted: {
      /** .size 逆セクション（{{^items.size}}）も base キー + is_size_ref で作る */
      auto const inv_key_raw = (chunks.is_size_refs[i] && chunks.texts[i].size() > 5 && chunks.texts[i].ends_with(".size"))
                               ? std::string_view{chunks.texts[i]}.substr(0, chunks.texts[i].size() - 5)
                               : std::string_view{chunks.texts[i].data(), chunks.texts[i].size()};
      auto const inv_key = strip_root(inv_key_raw);
      bool const inv_root = inv_key_raw.starts_with("root.");
      auto vridx = b.add_var_ref({inv_key.data(), inv_key.size()},
                                  static_cast<std::uint32_t>(chunks.field_indices[i]),
                                  inv_root ? root_fb_proven : root_fb_none, inv_root);
      if (chunks.is_size_refs[i]) {
        b.bc.var_refs[vridx].is_size_ref = true;
      }
      auto inv_instr = b.current_offset();
      b.emit(bc_opcode::emit_inverted, 0, vridx);
      compile_chunk_range(b, chunks, chunks.body_starts[i], chunks.body_ends[i]);
      if (chunks.else_starts[i] != 0) {
        auto tramp_instr = b.current_offset();
        b.emit(bc_opcode::emit_else, 0);
        b.patch_operand3(inv_instr, static_cast<std::uint32_t>(b.current_offset()));
        compile_chunk_range(b, chunks, chunks.else_starts[i], chunks.else_ends[i]);
        b.emit(bc_opcode::emit_end, static_cast<std::uint32_t>(inv_instr));
        b.patch_jump(inv_instr, static_cast<std::uint32_t>(b.current_offset()));
        b.patch_jump(tramp_instr, static_cast<std::uint32_t>(b.current_offset()));
      } else {
        b.emit(bc_opcode::emit_end, static_cast<std::uint32_t>(inv_instr));
        b.patch_jump(inv_instr, static_cast<std::uint32_t>(b.current_offset()));
      }
      std::size_t skip_to = chunks.else_starts[i] != 0 ? chunks.else_ends[i] : chunks.body_ends[i];
      i = skip_to - 1;
      break;
    }
    case ct_chunk_kind::at_var: {
      auto ak = static_cast<at_var_kind>(chunks.flags[i]);
      switch (ak) {
      case at_var_kind::index: b.emit(bc_opcode::emit_at_index); break;
      case at_var_kind::index1: b.emit(bc_opcode::emit_at_index1); break;
      case at_var_kind::size: b.emit(bc_opcode::emit_at_size); break;
      case at_var_kind::first: b.emit(bc_opcode::emit_at_first); break;
      case at_var_kind::last:  b.emit(bc_opcode::emit_at_last); break;
      case at_var_kind::key:   b.emit(bc_opcode::emit_at_key); break;
      case at_var_kind::even:
      case at_var_kind::odd: {
        /** {{loop.is_even}} / {{loop.is_odd}} 変数出力: 既存 emit_if 系命令への脱糖
         *  （execute_impl のホットパスに新オペコード・新ハンドラを追加しないため） */
        auto kv = (ak == at_var_kind::even) ? std::string_view{"loop.is_even"} : std::string_view{"loop.is_odd"};
        auto vridx = b.add_var_ref({kv.data(), kv.size()}, UINT32_MAX);
        auto t_idx = b.add_literal({"true", 4});
        auto f_idx = b.add_literal({"false", 5});
        auto if_instr = b.current_offset();
        b.emit(bc_opcode::emit_if, 0, vridx);
        b.emit(bc_opcode::emit_literal, t_idx);
        auto else_instr = b.current_offset();
        b.emit(bc_opcode::emit_else, 0);
        b.emit(bc_opcode::emit_literal, f_idx);
        auto endif_addr = b.current_offset();
        b.emit(bc_opcode::emit_endif);
        b.patch_jump(if_instr, static_cast<std::uint32_t>(else_instr + 1));
        b.patch_jump(else_instr, static_cast<std::uint32_t>(endif_addr + 1));
        break;
      }
      }
      break;
    }
    case ct_chunk_kind::if_else: {
      auto sv = chunks.texts[i];

      /** 論理式（&& / ||）は VM compile_if と同じ emit_if_and/or へ脱糖する。
       *  オペランドも root. / .size の正規化を通す（旧実装は式全体を 1 キーとして
       *  解決しようとし、root.flag && root.n が常に偽になっていた）。 */
      auto add_logic_ref = [&](std::string_view raw) -> std::uint32_t {
        raw = trim_sv(raw);
        bool const explicit_root = raw.starts_with("root.") && raw.size() > 5;
        auto key = explicit_root ? raw.substr(5) : raw;
        bool is_size = false;
        auto const sp = classify_special_var(key);
        if ((sp == special_var_kind::none || sp == special_var_kind::loop_unknown ||
             sp == special_var_kind::lp_unknown) &&
            key.size() > 5 && key.ends_with(".size")) {
          key = key.substr(0, key.size() - 5);
          is_size = true;
        }
        auto vridx = b.add_var_ref({key.data(), key.size()}, UINT32_MAX,
                                   explicit_root ? root_fb_proven : root_fb_unproven,
                                   explicit_root);
        if (is_size) b.bc.var_refs[vridx].is_size_ref = true;
        return vridx;
      };
      auto const expr_trimmed = trim_sv(sv);
      bool has_logic = false;
      bc_opcode logic_op = bc_opcode::emit_if_and;
      std::uint32_t logic_lhs = 0, logic_rhs = 0;
      if (auto p = find_unquoted(expr_trimmed, "||"); p != std::string_view::npos) {
        auto l = trim_sv(expr_trimmed.substr(0, p));
        auto r = trim_sv(expr_trimmed.substr(p + 2));
        if (!l.empty() && !r.empty()) {
          logic_lhs = add_logic_ref(l);
          logic_rhs = add_logic_ref(r);
          logic_op  = bc_opcode::emit_if_or;
          has_logic = true;
        }
      } else if (auto p = find_unquoted(expr_trimmed, "&&"); p != std::string_view::npos) {
        auto l = trim_sv(expr_trimmed.substr(0, p));
        auto r = trim_sv(expr_trimmed.substr(p + 2));
        if (!l.empty() && !r.empty()) {
          logic_lhs = add_logic_ref(l);
          logic_rhs = add_logic_ref(r);
          logic_op  = bc_opcode::emit_if_and;
          has_logic = true;
        }
      }

      /** 定数条件の最適化: リテラル整数はコンパイル時に真偽判定し、到達不可能な分岐のバイトコード生成を省略 */
      if (!has_logic && chunks.flags[i] == 0 && chunks.filter_count[i] == 0 &&
          chunks.int_filter_count[i] == 0 && chunks.float_filter_count[i] == 0) {
        auto check_expr = sv;
        bool negate = false;
        if (check_expr.starts_with("!")) {
          negate = true;
          check_expr = trim_sv(check_expr.substr(1));
        }
        if (auto int_val = parse_int_literal(check_expr)) {
          bool cond = negate ? (*int_val == 0) : (*int_val != 0);
          if (cond) {
            compile_chunk_range(b, chunks, chunks.body_starts[i], chunks.body_ends[i]);
          } else {
            compile_chunk_range(b, chunks, chunks.else_starts[i], chunks.else_ends[i]);
          }
          std::size_t skip_to = chunks.else_ends[i] != 0 ? chunks.else_ends[i] : chunks.body_ends[i];
          i = skip_to - 1;
          break;
        }
      }

      bool has_else = (chunks.else_starts[i] != 0 || chunks.else_ends[i] != 0);
      auto field_idx = static_cast<std::uint32_t>(chunks.field_indices[i]);
      bool negated = (chunks.flags[i] & 0x80) != 0;

      auto if_instr = b.current_offset();

      auto effective_flags = chunks.flags[i] & ~static_cast<std::uint8_t>(0x80);
      /** if/比較の LHS も .size チャンクなら base キー + is_size_ref で作る。root.X は X に正規化 */
      auto const lhs_key_raw = (chunks.is_size_refs[i] && sv.size() > 5 && sv.ends_with(".size"))
                               ? std::string_view{sv}.substr(0, sv.size() - 5)
                               : sv;
      auto const lhs_key = strip_root(lhs_key_raw);
      bool const lhs_root = lhs_key_raw.starts_with("root.");
      std::uint8_t const lhs_root_fb = lhs_root ? root_fb_proven : chunks.root_fallbacks[i];
      auto mark_lhs_size = [&](std::uint32_t vridx) {
        if (chunks.is_size_refs[i]) {
          b.bc.var_refs[vridx].is_size_ref = true;
        }
        b.bc.var_refs[vridx].is_explicit_root = lhs_root;
      };
      /** int_filters は enum 文字列比較の RHS としても使われるため、比較演算子なしの
       *  フィルタ条件（{{#if x | eq(25)}}）だけをフィルタチェーンとして扱う。 */
      bool const has_filters = (chunks.filter_order_count[i] > 0 || chunks.filter_count[i] > 0 ||
                                chunks.float_filter_count[i] > 0 ||
                                (chunks.int_filter_count[i] > 0 && effective_flags == 0 &&
                                 !chunks.compare_rhs_has_value[i]));
      if (has_logic) {
        b.emit(logic_op, 0, logic_lhs, logic_rhs);
      } else if (has_filters) {
        /** if 条件にフィルタがある場合は、VM (compile_if) と同じく
         *  resolve_filtered → filter_* → emit_if_filtered で判定する。 */
        auto vridx = b.add_var_ref({lhs_key.data(), lhs_key.size()}, field_idx, lhs_root_fb);
        mark_lhs_size(vridx);
        auto const filter_count = static_cast<std::uint32_t>(chunks.filter_count[i] + chunks.int_filter_count[i] +
                                                             chunks.float_filter_count[i]);
        b.emit(bc_opcode::resolve_filtered, filter_count, vridx);
        emit_filter_chain(i);
        if_instr = b.current_offset();
        b.emit(bc_opcode::emit_if_filtered, 0, vridx);
      } else if (effective_flags != 0 && chunks.int_filter_count[i] > 0) {
        /** 比較演算子が解決済み（enum 文字列→int 変換済み / 整数リテラル）: emit_if_cmp を発行 */
        auto cmp_op = static_cast<bc_opcode>(effective_flags);
        auto vridx  = b.add_var_ref_cmp({lhs_key.data(), lhs_key.size()}, field_idx,
                                        chunks.int_filters[i][0].arg,
                                        lhs_root_fb);
        mark_lhs_size(vridx);
        b.emit(cmp_op, 0, vridx);
      } else if (effective_flags != 0 && chunks.compare_rhs_is_floats[i]) {
        /** 浮動小数リテラル比較: emit_if_cmp（compare_operand_kind::float_literal） */
        auto cmp_op = static_cast<bc_opcode>(effective_flags);
        auto vridx = b.add_var_ref_cmp_float({lhs_key.data(), lhs_key.size()}, field_idx,
                                             chunks.compare_rhs_floats[i],
                                             lhs_root_fb);
        mark_lhs_size(vridx);
        b.emit(cmp_op, 0, vridx);
      } else if (effective_flags != 0 && chunks.compare_rhs_has_value[i]) {
        /** 文字列比較 / 変数比較: emit_if_cmp（runtime で compare_rhs_kind により解決）。
         *  has_value フラグで空文字リテラル（{{#if s == ""}}）と「RHS なし」を区別する */
        auto cmp_op = static_cast<bc_opcode>(effective_flags);
        /** root. 除去は変数参照 RHS のみ（文字列リテラルの "root.X" は保持する） */
        auto const raw_rhs = chunks.compare_rhs_strs[i];
        auto const rhs_str = chunks.compare_rhs_is_vars[i] ? strip_root(raw_rhs) : raw_rhs;
        auto vridx = b.add_var_ref_cmp_str({lhs_key.data(), lhs_key.size()}, field_idx,
                                           {rhs_str.data(), rhs_str.size()},
                                           lhs_root_fb,
                                           chunks.compare_rhs_is_vars[i],
                                           chunks.compare_rhs_str_escapes[i]);
        if (chunks.compare_rhs_is_vars[i]) {
          b.bc.var_refs[vridx].compare_rhs_root = raw_rhs.starts_with("root.") && raw_rhs.size() > 5;
        }
        b.bc.var_refs[vridx].compare_rhs_int_kind = chunks.compare_rhs_int_kinds[i];
        mark_lhs_size(vridx);
        b.emit(cmp_op, 0, vridx);
      } else if (negated) {
        /** 否定: emit_if_not */
        auto vridx = b.add_var_ref({lhs_key.data(), lhs_key.size()}, field_idx, lhs_root_fb);
        mark_lhs_size(vridx);
        b.emit(bc_opcode::emit_if_not, 0, vridx);
      } else {
        /** 通常の真偽判定 */
        auto vridx = b.add_var_ref({lhs_key.data(), lhs_key.size()}, field_idx, lhs_root_fb);
        mark_lhs_size(vridx);
        b.emit(bc_opcode::emit_if, 0, vridx);
      }

      if (has_filters && negated) {
        /** フィルタ付き否定 ({{#if !x | filter}}): emit_if_filtered は偽のときにジャンプするため、
         *  条件が真なら元の else 側を、偽なら元の then 側を実行するよう分岐本体を入れ替える。 */
        compile_chunk_range(b, chunks, chunks.else_starts[i], chunks.else_ends[i]);
        auto else_instr = b.current_offset();
        b.emit(bc_opcode::emit_else, 0);
        compile_chunk_range(b, chunks, chunks.body_starts[i], chunks.body_ends[i]);
        auto endif_addr = b.current_offset();
        b.emit(bc_opcode::emit_endif);
        b.patch_jump(else_instr, static_cast<std::uint32_t>(endif_addr + 1));
        b.patch_jump(if_instr, static_cast<std::uint32_t>(else_instr + 1));
      } else {
        compile_chunk_range(b, chunks, chunks.body_starts[i], chunks.body_ends[i]);

        if (has_else) {
          auto else_instr = b.current_offset();
          b.emit(bc_opcode::emit_else, 0);
          compile_chunk_range(b, chunks, chunks.else_starts[i], chunks.else_ends[i]);
          auto endif_addr = b.current_offset();
          b.emit(bc_opcode::emit_endif);
          b.patch_jump(else_instr, static_cast<std::uint32_t>(endif_addr + 1));
          b.patch_jump(if_instr, static_cast<std::uint32_t>(else_instr + 1));
        } else {
          auto endif_addr = b.current_offset();
          b.emit(bc_opcode::emit_endif);
          b.patch_jump(if_instr, static_cast<std::uint32_t>(endif_addr + 1));
        }
      }
      std::size_t skip_to = chunks.else_ends[i] != 0 ? chunks.else_ends[i] : chunks.body_ends[i];
      i = skip_to - 1;
      break;
    }
     case ct_chunk_kind::ct_break:
       b.emit(bc_opcode::emit_break);
       break;
     case ct_chunk_kind::ct_continue:
       b.emit(bc_opcode::emit_continue);
       break;
      case ct_chunk_kind::partial_ref: {
        auto pidx = chunks.else_starts[i];
        if (pidx >= chunks.partial_total) {
          b.bc.error = error_ctx{0, error_code::unknown_key, chunks.texts[i]};
          break;
        }
        b.emit(bc_opcode::call_partial, static_cast<std::uint32_t>(pidx));
        break;
      }
     default: break;
    }
  }
}

/** @brief 計測専用の軽量 bytecode 状態（dry-run で命令列・var_ref・文字列プールを実体化しない）
 *  @details 計測は actual compile と同じ `compile_chunk_range` を回す。
 *           参照されるのは直前命令の opcode のみなので `instructions_proxy` は単一要素で受け、
 *           過去命令への operand3 書き込みは `patch_operand3` 経由で no-op にする。
 *           var_ref もフラグ書き込みを吸収する単一ダミーで足りる。 */
struct ct_measure_state {
  struct instructions_proxy {
    bc_instruction last{};
    /** 直前命令（`instr_count - 1`）の参照用。過去インデックスには使用しない。 */
    constexpr bc_instruction& operator[](std::size_t) noexcept { return last; }
  };
  struct dummy_section_ops {
    bc_var_ref::section_op dummy{};
    constexpr bc_var_ref::section_op& operator[](std::size_t) noexcept { return dummy; }
  };
  struct measure_var_ref {
    bool         is_size_ref = false;
    bool         is_explicit_root = false;
    bool         compare_rhs_root = false;
    std::uint8_t compare_rhs_int_kind = 0;
    std::uint8_t section_op_count = 0;
    dummy_section_ops section_ops{};
  };
  struct var_refs_proxy {
    measure_var_ref dummy{};
    constexpr measure_var_ref& operator[](std::size_t) noexcept { return dummy; }
  };
  instructions_proxy instructions{};
  var_refs_proxy     var_refs{};
  std::size_t        instr_count{};
  std::size_t        var_ref_count{};
  std::size_t        literal_count{};
  std::size_t        string_pool_size{};
  error_ctx          error{};
};

struct ct_measure_builder {
  ct_measure_state& bc;

  constexpr std::uint32_t add_literal(string_ref lit) {
    bc.string_pool_size += lit.size;
    return static_cast<std::uint32_t>(bc.literal_count++);
  }
  constexpr std::uint32_t add_var_ref(string_ref, std::uint32_t, std::uint8_t = root_fb_none, bool = false) {
    return static_cast<std::uint32_t>(bc.var_ref_count++);
  }
  constexpr std::uint32_t add_var_ref_cmp(string_ref, std::uint32_t, int, std::uint8_t = root_fb_none) {
    return static_cast<std::uint32_t>(bc.var_ref_count++);
  }
  constexpr std::uint32_t add_var_ref_cmp_float(string_ref, std::uint32_t, double, std::uint8_t = root_fb_none) {
    return static_cast<std::uint32_t>(bc.var_ref_count++);
  }
  constexpr std::uint32_t add_var_ref_cmp_str(string_ref, std::uint32_t, string_ref, std::uint8_t = root_fb_none,
                                               bool = false, bool = false) {
    return static_cast<std::uint32_t>(bc.var_ref_count++);
  }
  constexpr void emit(bc_opcode op, std::uint32_t = 0, std::uint32_t = 0, std::uint32_t = 0) {
    bc.instructions.last.op = op;
    ++bc.instr_count;
  }
  constexpr std::size_t current_offset() const noexcept { return bc.instr_count; }
  constexpr void        patch_jump(std::size_t, std::uint32_t) noexcept {}
  constexpr void        patch_operand3(std::size_t, std::uint32_t) noexcept {}
};

/** @brief 実際のコンパイルを軽量カウンタで dry-run し、必要な命令・var_ref・プール・リテラル容量を計測する */
template <std::size_t N>
consteval ct_bytecode_capacity ct_measure_bytecode(ct_parsed_template<N> const& chunks) {
  ct_measure_state                   bc;
  ct_measure_builder                 b{bc};
  compile_chunk_range(b, chunks, 0, chunks.size);
  b.emit(bc_opcode::halt);
  return {bc.instr_count, bc.var_ref_count, bc.string_pool_size, bc.literal_count};
}

} // namespace injamm::detail
