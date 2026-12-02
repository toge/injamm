#pragma once

#include "ct_chunk.hpp"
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
  /** @brief 比較演算子の RHS 整数値（emit_if_eq/ne 等で使用） */
  int compare_rhs = 0;
  /** @brief compare_rhs が有効かどうか */
  bool has_compare_rhs = false;
  /** @brief 文字列比較用 RHS（非空 = 文字列比較） */
  string_ref compare_rhs_str{};
  /** @brief セクションフィルタパイプライン */
  bc_var_ref::section_op section_ops[bc_var_ref::max_section_ops]{};
  std::uint8_t section_op_count = 0;
  /** @brief ルート型フォールバックのモード（root_fb_*） */
  std::uint8_t root_fallback = root_fb_none;
};

struct ct_lit_entry {
  std::size_t offset = 0;
  std::size_t size = 0;
};

template <std::size_t N>
struct ct_bytecode {
  std::array<bc_instruction, N> instructions{};
  std::array<ct_lit_entry, N> lit_entries{};
  std::array<ct_var_ref, N> var_refs{};
  std::size_t instr_count{};
  std::size_t literal_count{};
  std::size_t var_ref_count{};
  std::array<char, N * 4> string_pool{};
  std::size_t string_pool_size{};
  error_ctx error{};
};

template <std::size_t N>
struct ct_bytecode_builder {
  ct_bytecode<N>& bc;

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

  constexpr std::uint32_t add_var_ref(string_ref key, std::uint32_t field_index, std::uint8_t root_fb = root_fb_none) {
    auto idx = static_cast<std::uint32_t>(bc.var_ref_count);
    bc.var_refs[bc.var_ref_count] = {key, field_index};
    bc.var_refs[bc.var_ref_count].root_fallback = root_fb;
    ++bc.var_ref_count;
    return idx;
  }

  /** @brief 比較 RHS 整数値を保持する var_ref を追加する（emit_if_cmp 用） */
  constexpr std::uint32_t add_var_ref_cmp(string_ref key, std::uint32_t field_index, int compare_rhs,
                                          std::uint8_t root_fb = root_fb_none) {
    auto idx = static_cast<std::uint32_t>(bc.var_ref_count);
    bc.var_refs[bc.var_ref_count] = {key, field_index, compare_rhs, /*has_compare_rhs=*/true};
    bc.var_refs[bc.var_ref_count].root_fallback = root_fb;
    ++bc.var_ref_count;
    return idx;
  }

  /** @brief 文字列比較 RHS を保持する var_ref を追加する（emit_if_cmp 用） */
  constexpr std::uint32_t add_var_ref_cmp_str(string_ref key, std::uint32_t field_index, string_ref compare_rhs_str,
                                              std::uint8_t root_fb = root_fb_none) {
    auto idx = static_cast<std::uint32_t>(bc.var_ref_count);
    bc.var_refs[bc.var_ref_count] = {key, field_index, 0, false, compare_rhs_str};
    bc.var_refs[bc.var_ref_count].root_fallback = root_fb;
    ++bc.var_ref_count;
    return idx;
  }

  constexpr void emit(bc_opcode op, std::uint32_t operand = 0, std::uint32_t operand2 = 0, std::uint32_t operand3 = 0) {
    bc.instructions[bc.instr_count] = {op, operand, operand2, operand3};
    ++bc.instr_count;
  }

  constexpr std::size_t current_offset() const noexcept { return bc.instr_count; }

  constexpr void patch_jump(std::size_t idx, std::uint32_t target) noexcept {
    bc.instructions[idx].operand = target;
  }
};

// to_bytecode: ct_bytecode<N> を実行時 bytecode へ変換する
template <std::size_t N>
bytecode to_bytecode(ct_bytecode<N> const& ct) {
  bytecode bc;
  bc.instructions.assign(ct.instructions.begin(), ct.instructions.begin() + ct.instr_count);
  bc.literals.reserve(ct.literal_count);
  for (std::size_t i = 0; i < ct.literal_count; ++i)
    bc.literals.emplace_back(ct.string_pool.data() + ct.lit_entries[i].offset, ct.lit_entries[i].size);
  bc.var_refs.reserve(ct.var_ref_count);
  for (std::size_t i = 0; i < ct.var_ref_count; ++i) {
    bc_var_ref ref;
    ref.key.assign(ct.var_refs[i].key.data, ct.var_refs[i].key.size);
    ref.field_index = ct.var_refs[i].field_index;
    ref.has_dot = (ref.key.find('.') != std::string::npos);
    ref.special = classify_special_var(ref.key);
    ref.is_loop_parent = ref.key.starts_with("loop.parent.");
    /** 比較演算子の RHS 整数値が設定されている場合は int_filters に追加（emit_if_cmp 用） */
    if (ct.var_refs[i].has_compare_rhs) {
      ref.compare_rhs_kind = compare_operand_kind::int_literal;
      ref.int_filters.push_back({int_filter::eq, ct.var_refs[i].compare_rhs});
    }
    /** 文字列比較 RHS（string_literal） */
    if (ct.var_refs[i].compare_rhs_str.size > 0) {
      ref.compare_rhs_kind = compare_operand_kind::string_literal;
      ref.compare_rhs_text.assign(ct.var_refs[i].compare_rhs_str.data, ct.var_refs[i].compare_rhs_str.size);
    }
    ref.section_op_count = ct.var_refs[i].section_op_count;
    for (std::uint8_t j = 0; j < ref.section_op_count; ++j)
      ref.section_ops[j] = ct.var_refs[i].section_ops[j];
    ref.root_fallback = ct.var_refs[i].root_fallback;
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
            e.str_arg1 = bc.literals[fi.operand3];
            if ((kind == string_filter::replace || kind == string_filter::pluralize) && fi.operand3 + 1 < bc.literals.size())
              e.str_arg2 = bc.literals[fi.operand3 + 1];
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
    }
  }
  bc.error = ct.error;
  return bc;
}

template <class T, std::size_t N>
constexpr ct_parsed_template<N> resolve_field_indices(ct_parsed_template<N> tmpl) {
  tmpl.field_indices.fill(-1);
  if constexpr (ct_glz_reflectable<T>) {
    constexpr auto count = glz::reflect<T>::size;

    /** 比較演算子トークン（長さの多い順に並べて誤マッチを避ける） */
    struct compare_entry { std::string_view token; bc_opcode op; };
    constexpr auto compare_tokens = std::array{
      compare_entry{"==", bc_opcode::emit_if_eq},
      compare_entry{"!=", bc_opcode::emit_if_ne},
      compare_entry{">=", bc_opcode::emit_if_gte},
      compare_entry{"<=", bc_opcode::emit_if_lte},
      compare_entry{">",  bc_opcode::emit_if_gt},
      compare_entry{"<",  bc_opcode::emit_if_lt},
    };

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
        for (auto const& cmp : compare_tokens) {
          auto op_pos = constexpr_find(expr, cmp.token);
          if (op_pos == std::string_view::npos) continue;
          auto lhs = trim_sv(expr.substr(0, op_pos));
          auto rhs = trim_sv(expr.substr(op_pos + cmp.token.size()));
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

          if (lhs_idx < 0) break;

          /** RHS が文字列リテラルの場合: enum 解決を試みる */
          auto str_lit = parse_string_literal(rhs);
          bool resolved = false;
#ifndef INJAMM_NO_ENUM_REGISTRY
          if (str_lit) {
            [&]<std::size_t... I>(std::index_sequence<I...>) {
              (([&] {
                 if (static_cast<std::size_t>(lhs_idx) != I) return;
                 using FT = std::remove_cvref_t<decltype(glz::get<I>(glz::to_tie(std::declval<T const&>())))>;
                 if constexpr (std::is_enum_v<FT>) {
                   if (auto ev = enum_name_to_int<FT>(std::string_view{str_lit->data(), str_lit->size()})) {
                     tmpl.texts[i]    = lhs;
                     tmpl.flags[i]    = static_cast<std::uint8_t>(cmp.op);
                     tmpl.int_filters[i][0] = int_filter_entry{int_filter::eq, static_cast<int>(*ev)};
                     tmpl.int_filter_count[i] = 1;
                     idx = lhs_idx;
                     resolved = true;
                   }
                 }
               }()),
               ...);
            }(std::make_index_sequence<count>{});
          }
#endif
          if (resolved) break;

          /** 非 enum で == / != の場合: 文字列比較として扱う */
          if (!resolved && (cmp.op == bc_opcode::emit_if_eq || cmp.op == bc_opcode::emit_if_ne) && str_lit) {
            auto rhs_unescaped = rhs.substr(1, rhs.size() - 2);
            tmpl.texts[i] = lhs;
            tmpl.flags[i] = static_cast<std::uint8_t>(cmp.op);
            tmpl.compare_rhs_strs[i] = rhs_unescaped;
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
              idx = lhs_idx;
              break;
            }
          }
          break;
        }
      }

      /** 通常のフィールドインデックス解決 */
      auto key = tmpl.texts[i];
      if (key.empty() || key.starts_with("loop.") || key == "root" || constexpr_find(key, '.') != std::string_view::npos) {
        continue;
      }
      if (key.starts_with("@") || key.starts_with("&")) {
        continue;
      }
      if (classify_special_var(key) != special_var_kind::none) {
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
  return tmpl;
}

template <std::size_t N>
consteval void compile_chunk_range(ct_bytecode_builder<N>& b,
                                   ct_parsed_template<N> const& chunks,
                                   std::size_t start, std::size_t end);

template <class T, std::size_t N>
consteval ct_bytecode<N> ct_chunks_to_bytecode(ct_parsed_template<N> const& chunks) {
  ct_bytecode<N> bc;
  ct_bytecode_builder<N> b{bc};
  compile_chunk_range(b, chunks, 0, chunks.size);
  b.emit(bc_opcode::halt);
  /** パース時のエラー（未知フィルタ等）をバイトコードのエラーとして伝播させる */
  if (bc.error.ec == error_code::none) bc.error = chunks.parse_error;
  return bc;
}

template <std::size_t N>
consteval void compile_chunk_range(ct_bytecode_builder<N>& b,
                                   ct_parsed_template<N> const& chunks,
                                   std::size_t start, std::size_t end) {
   auto emit_filter_chain = [&](std::size_t idx) {
     for (std::uint8_t f = 0; f < chunks.filter_count[idx]; ++f) {
       auto const& sf = chunks.filters[idx][f];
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
        }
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

        // {{this}} / {{.}} → emit_this（コンテキストのシリアライズ）
        if (sv == "this" || sv == ".") {
          b.emit(bc_opcode::emit_this);
          break;
        }

        // {{root}} → emit_at_root
        if (sv == "root") {
          b.emit(bc_opcode::emit_at_root);
          break;
        }

        // root.field → resolve_filtered または emit_at_root_field
        if (sv.starts_with("root.")) {
         auto rest = sv.substr(5);
         auto vridx = b.add_var_ref({rest.data(), rest.size()},
                                     static_cast<std::uint32_t>(chunks.field_indices[i]));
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

        // {{field.size}} → emit_var_size（loop.parent.size は親メタデータとして分類）
        if (sv.ends_with(".size") && sv != "loop.parent.size" && !has_filters) {
          auto base_key = sv.substr(0, sv.size() - 5);
          auto vridx = b.add_var_ref({base_key.data(), base_key.size()},
                                      static_cast<std::uint32_t>(chunks.field_indices[i]),
                                      chunks.root_fallbacks[i]);
          b.emit(bc_opcode::emit_var_size, vridx);
          break;
        }

        // 定数畳み込み: 文字列リテラルキー → コンパイル時に評価してリテラル出力
        if (auto str_val = parse_string_literal(sv)) {
          std::string result = std::move(*str_val);
          bool fold_ok = true;
          bool raw_eff = use_raw;
          for (std::uint8_t f = 0; f < chunks.filter_count[i] && fold_ok; ++f) {
            auto const& sf = chunks.filters[i][f];
            if (sf.filter == string_filter::safe) { raw_eff = true; continue; }
            if (sf.filter == string_filter::to_json || sf.filter == string_filter::format)
              { fold_ok = false; break; }
            if (!apply_string_filter(result, sf)) { fold_ok = false; break; }
          }
          for (std::uint8_t f = 0; f < chunks.int_filter_count[i] && fold_ok; ++f) {
            auto r = apply_int_filter(result, chunks.int_filters[i][f]);
            if (!r) { fold_ok = false; break; }
          }
          for (std::uint8_t f = 0; f < chunks.float_filter_count[i] && fold_ok; ++f) {
            auto r = apply_float_filter(result, chunks.float_filters[i][f]);
            if (!r) { fold_ok = false; break; }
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

        auto vridx = b.add_var_ref({sv.data(), sv.size()},
                                    static_cast<std::uint32_t>(chunks.field_indices[i]),
                                    chunks.root_fallbacks[i]);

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
      auto vridx = b.add_var_ref({chunks.texts[i].data(), chunks.texts[i].size()},
                                  static_cast<std::uint32_t>(chunks.field_indices[i]));
      b.bc.var_refs[vridx].section_op_count = chunks.section_op_count[i];
      for (std::uint8_t j = 0; j < chunks.section_op_count[i]; ++j)
        b.bc.var_refs[vridx].section_ops[j] = chunks.section_ops[i][j];
      auto sec_instr = b.current_offset();
      b.emit(bc_opcode::emit_section, 0, vridx);
      compile_chunk_range(b, chunks, chunks.body_starts[i], chunks.body_ends[i]);
      if (chunks.else_starts[i] != 0) {
        auto tramp_instr = b.current_offset();
        b.emit(bc_opcode::emit_else, 0);
        b.bc.instructions[sec_instr].operand3 = static_cast<std::uint32_t>(b.current_offset());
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
      auto vridx = b.add_var_ref({chunks.texts[i].data(), chunks.texts[i].size()},
                                  static_cast<std::uint32_t>(chunks.field_indices[i]));
      auto inv_instr = b.current_offset();
      b.emit(bc_opcode::emit_inverted, 0, vridx);
      compile_chunk_range(b, chunks, chunks.body_starts[i], chunks.body_ends[i]);
      if (chunks.else_starts[i] != 0) {
        auto tramp_instr = b.current_offset();
        b.emit(bc_opcode::emit_else, 0);
        b.bc.instructions[inv_instr].operand3 = static_cast<std::uint32_t>(b.current_offset());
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
    case ct_chunk_kind::at_section: {
      bool inverted = (chunks.else_starts[i] != 0);
      auto ak = static_cast<at_var_kind>(chunks.flags[i]);
      if (ak == at_var_kind::even || ak == at_var_kind::odd) {
        /** {{#loop.is_even}} / {{^loop.is_even}} 等: eval_var_truthy 経由の既存命令列へ脱糖
         *  （execute_impl のホットパスに新オペコード・新ハンドラを追加しないため） */
        auto kv = (ak == at_var_kind::even) ? std::string_view{"loop.is_even"} : std::string_view{"loop.is_odd"};
        auto vridx = b.add_var_ref({kv.data(), kv.size()}, UINT32_MAX);
        auto if_instr = b.current_offset();
        b.emit(inverted ? bc_opcode::emit_if_not : bc_opcode::emit_if, 0, vridx);
        compile_chunk_range(b, chunks, chunks.body_starts[i], chunks.body_ends[i]);
        auto endif_addr = b.current_offset();
        b.emit(bc_opcode::emit_endif);
        b.patch_jump(if_instr, static_cast<std::uint32_t>(endif_addr + 1));
        i = chunks.body_ends[i] - 1;
        break;
      }
      auto body_op = inverted ? bc_opcode::emit_at_inverted : bc_opcode::emit_at_section;
      auto sec_instr = b.current_offset();
      // 実行時の種別エンコード: 0=index, 1=first, 2=last, 3=index1, 4=size
      std::uint32_t kind;
      switch (ak) {
        case at_var_kind::index: kind = 0; break;
        case at_var_kind::first: kind = 1; break;
        case at_var_kind::last:  kind = 2; break;
        case at_var_kind::index1: kind = 3; break;
        case at_var_kind::size:  kind = 4; break;
        default: kind = 0; break;
      }
      b.emit(body_op, 0, kind);
      compile_chunk_range(b, chunks, chunks.body_starts[i], chunks.body_ends[i]);
      b.emit(bc_opcode::emit_end, static_cast<std::uint32_t>(sec_instr));
      b.patch_jump(sec_instr, static_cast<std::uint32_t>(b.current_offset()));
      i = chunks.body_ends[i] - 1;
      break;
    }
    case ct_chunk_kind::if_else: {
      auto sv = chunks.texts[i];

      /** 定数条件の最適化: リテラル整数はコンパイル時に真偽判定し、到達不可能な分岐のバイトコード生成を省略 */
      if (chunks.flags[i] == 0 && chunks.filter_count[i] == 0 &&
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
      if (effective_flags != 0 && chunks.int_filter_count[i] > 0) {
        /** 比較演算子が解決済み（enum 文字列→int 変換済み）: emit_if_cmp を発行 */
        auto cmp_op = static_cast<bc_opcode>(effective_flags);
        auto vridx  = b.add_var_ref_cmp({sv.data(), sv.size()}, field_idx,
                                        chunks.int_filters[i][0].arg,
                                        chunks.root_fallbacks[i]);
        b.emit(cmp_op, 0, vridx);
      } else if (effective_flags != 0 && !chunks.compare_rhs_strs[i].empty()) {
        /** 文字列比較: emit_if_cmp（runtime で compare_rhs_kind == string_literal として解決） */
        auto cmp_op = static_cast<bc_opcode>(effective_flags);
        auto rhs_str = chunks.compare_rhs_strs[i];
        auto vridx = b.add_var_ref_cmp_str({sv.data(), sv.size()}, field_idx,
                                           {rhs_str.data(), rhs_str.size()},
                                           chunks.root_fallbacks[i]);
        b.emit(cmp_op, 0, vridx);
      } else if (negated) {
        /** 否定: emit_if_not */
        auto vridx = b.add_var_ref({sv.data(), sv.size()}, field_idx, chunks.root_fallbacks[i]);
        b.emit(bc_opcode::emit_if_not, 0, vridx);
      } else {
        /** 通常の真偽判定 */
        auto vridx = b.add_var_ref({sv.data(), sv.size()}, field_idx, chunks.root_fallbacks[i]);
        b.emit(bc_opcode::emit_if, 0, vridx);
      }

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

} // namespace injamm::detail
