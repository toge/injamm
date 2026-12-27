#pragma once
/** @file codegen_live_check.hpp
 *  @brief test_codegen_live 系ドライバ共通の比較ヘルパ
 */
#include <iostream>
#include <string>

#include <injamm.hpp>
#include "codegen_case_types.hpp"

/** @brief Glaze pure reflection (C++23) は const char* メンバを自動反映しないため
 *         明示的な glz::meta を定義し、VM / NTTP / AOT 全経路で統一的に解決する。 */
template <>
struct glz::meta<CaseStringPointerData> {
  static constexpr auto value = glz::object("text_ptr", &CaseStringPointerData::text_ptr);
};

template <>
struct glz::meta<CaseJsonData> {
  static constexpr auto value = glz::object("ptr", &CaseJsonData::ptr, "null_ptr", &CaseJsonData::null_ptr,
                                            "opt_ptr", &CaseJsonData::opt_ptr, "opt_str", &CaseJsonData::opt_str,
                                            "nums", &CaseJsonData::nums);
};

template <>
struct glz::meta<CaseReflectSub> {
  static constexpr auto value = glz::object("first", &CaseReflectSub::first, "count", &CaseReflectSub::count,
                                            "enabled", &CaseReflectSub::enabled, "ratio", &CaseReflectSub::ratio,
                                            "last", &CaseReflectSub::last);
};

template <>
struct glz::meta<CaseEmptyReflect> {
  static constexpr auto value = glz::object();
};

template <>
struct glz::meta<CaseIterReflect> {
  static constexpr auto value = glz::object("elems", &CaseIterReflect::elems, "label", &CaseIterReflect::label);
};

template <>
struct glz::meta<CaseVecReflect> {
  static constexpr auto value = glz::object("elems", &CaseVecReflect::elems, "label", &CaseVecReflect::label);
};

template <>
struct glz::meta<CaseReflectSectionData> {
  static constexpr auto value = glz::object("sub", &CaseReflectSectionData::sub, "empty", &CaseReflectSectionData::empty,
                                            "iter", &CaseReflectSectionData::iter, "vec", &CaseReflectSectionData::vec);
};

inline int live_test_count = 0;
inline int live_pass_count = 0;

/** @brief VM と生成コードの出力を 2 つのデータセット（truthy/falsy 側）で比較する */
template <class Data>
inline void live_check(std::string_view name, std::string_view tmpl_str, Data const& d, Data const& d2, auto gen_func) {
  for (int variant = 0; variant < 2; ++variant) {
    ++live_test_count;
    auto const&        data = (variant == 0) ? d : d2;
    std::string const  tag  = std::string{name} + ((variant == 0) ? "" : "/falsy");
    injamm::engine<Data> eng{std::string(tmpl_str)};
    auto expected = eng.render(data);
    if (!expected) {
      std::cerr << "FAIL [" << tag << "] VM render failed: " << expected.error().custom_error_message << "\n";
      continue;
    }
    auto result = gen_func(data);
    if (!result) {
      std::cerr << "FAIL [" << tag << "] generated render failed: " << result.error().custom_error_message << "\n";
      continue;
    }
    if (*expected == *result) {
      std::cout << "PASS [" << tag << "]\n";
      ++live_pass_count;
    } else {
      std::cerr << "FAIL [" << tag << "]\n  expected: [" << *expected << "]\n  got:      [" << *result << "]\n";
    }
  }
}

/** @brief VM 出力・生成コード出力を明示期待値と比較する（VM を正としない）
 *  @details VM と生成コードが同じ誤りを出していても検出できる。同時誤り回帰用。 */
template <class Data>
inline void live_expect_check(std::string_view name, std::string_view tmpl_str, std::string_view expected_out,
                              Data const& d, Data const& d2, auto gen_func) {
  for (int variant = 0; variant < 2; ++variant) {
    ++live_test_count;
    auto const&       data = (variant == 0) ? d : d2;
    std::string const tag  = std::string{name} + ((variant == 0) ? "" : "/falsy");
    injamm::engine<Data> eng{std::string(tmpl_str)};
    auto vm_result = eng.render(data);
    if (!vm_result) {
      std::cerr << "FAIL [" << tag << "] VM render failed: " << vm_result.error().custom_error_message << "\n";
      continue;
    }
    auto result = gen_func(data);
    if (!result) {
      std::cerr << "FAIL [" << tag << "] generated render failed: " << result.error().custom_error_message << "\n";
      continue;
    }
    if (*vm_result == expected_out && *result == expected_out) {
      std::cout << "PASS [" << tag << "]\n";
      ++live_pass_count;
    } else {
      std::cerr << "FAIL [" << tag << "]\n  expected:  [" << expected_out << "]\n  vm:        ["
                << *vm_result << "]\n  generated: [" << *result << "]\n";
    }
  }
}

/** @brief 単一データセット版（明示期待値） */
template <class Data>
inline void live_expect_check(std::string_view name, std::string_view tmpl_str, std::string_view expected_out,
                              Data const& d, auto gen_func) {
  ++live_test_count;
  injamm::engine<Data> eng{std::string(tmpl_str)};
  auto vm_result = eng.render(d);
  if (!vm_result) {
    std::cerr << "FAIL [" << name << "] VM render failed: " << vm_result.error().custom_error_message << "\n";
    return;
  }
  auto result = gen_func(d);
  if (!result) {
    std::cerr << "FAIL [" << name << "] generated render failed: " << result.error().custom_error_message << "\n";
    return;
  }
  if (*vm_result == expected_out && *result == expected_out) {
    std::cout << "PASS [" << name << "]\n";
    ++live_pass_count;
  } else {
    std::cerr << "FAIL [" << name << "]\n  expected:  [" << expected_out << "]\n  vm:        ["
              << *vm_result << "]\n  generated: [" << *result << "]\n";
  }
}

/** @brief VM と生成コードが指定 error_code で失敗することを検証する */
template <class Data>
inline void live_error_check(std::string_view name, std::string_view tmpl_str, Data const& d,
                             injamm::error_code expected_ec, auto gen_func) {
  ++live_test_count;
  injamm::engine<Data> eng{std::string(tmpl_str)};
  auto vm_result = eng.render(d);
  if (vm_result || vm_result.error().ec != expected_ec) {
    std::cerr << "FAIL [" << name << "] VM error_code mismatch: expected " << static_cast<int>(expected_ec)
              << (vm_result ? " but render succeeded" : std::string(" but got ") +
                   std::to_string(static_cast<int>(vm_result.error().ec))) << "\n";
    return;
  }
  auto result = gen_func(d);
  if (result || result.error().ec != expected_ec) {
    std::cerr << "FAIL [" << name << "] generated error_code mismatch: expected " << static_cast<int>(expected_ec)
              << (result ? " but render succeeded" : std::string(" but got ") +
                   std::to_string(static_cast<int>(result.error().ec))) << "\n";
    return;
  }
  std::cout << "PASS [" << name << "]\n";
  ++live_pass_count;
}

template <class Data>
inline void live_generated_check(std::string_view name, std::string_view expected, Data const& data, auto gen_func) {
  ++live_test_count;
  auto result = gen_func(data);
  if (!result) {
    std::cerr << "FAIL [" << name << "] generated render failed: "
              << result.error().custom_error_message << "\n";
  } else if (*result == expected) {
    std::cout << "PASS [" << name << "]\n";
    ++live_pass_count;
  } else {
    std::cerr << "FAIL [" << name << "]\n  expected: [" << expected
              << "]\n  got:      [" << *result << "]\n";
  }
}
