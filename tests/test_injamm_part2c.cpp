#include "injamm.hpp"
#include "injamm/bytecode_debug.hpp"
#include "injamm/bytecode_exec.hpp"
#include "injamm/bytecode_io.hpp"
#include "injamm/types.hpp"
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <climits>
#include <cstring>
#include <forward_list>
#include <glaze/glaze.hpp>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "test_injamm_shared.hpp"

TEST_CASE("bytecode save/load round-trip: loop variables", "[bytecode_io]") {
  auto        eng = injamm::engine<BcUsersData>("{{#users}}{{@index}}: {{name}} {{/users}}");
  BcUsersData data{{{"Alice", 20}, {"Bob", 25}}};
  auto        expected = eng.render(data);
  REQUIRE(expected.has_value());

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);

  auto loaded = injamm::load_bytecode<BcUsersData>(ss);
  REQUIRE(loaded.has_value());

  injamm::engine<BcUsersData> loaded_eng(std::move(*loaded));
  auto                        result = loaded_eng.render(data);
  REQUIRE(result.has_value());
  REQUIRE(*result == *expected);
}

/** @brief 不正なマジックで読み込んだ場合のエラーテスト */
TEST_CASE("bytecode load: invalid magic", "[bytecode_io][error]") {
  std::stringstream ss;
  ss.write("XXXX", 4);
  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bytecode load: invalid partial reference", "[bytecode_io][error]") {
  injamm::detail::bytecode       bc;
  injamm::detail::bc_instruction instr{};
  instr.op      = injamm::detail::bc_opcode::call_partial;
  instr.operand = 0;
  bc.instructions.push_back(instr);

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);

  std::vector<std::uint8_t> bytes;
  REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
  auto span_result = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>{bytes});
  REQUIRE_FALSE(span_result.has_value());
  REQUIRE(span_result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bytecode load: reachable null partial reference rejected", "[bytecode_io][error][v7]") {
  injamm::detail::bytecode bc;
  bc.instructions.push_back(injamm::detail::bc_instruction{
      injamm::detail::bc_opcode::call_partial, 0, 0, 0});
  bc.instructions.push_back(injamm::detail::bc_instruction{
      injamm::detail::bc_opcode::halt, 0, 0, 0});
  bc.partial_entries.push_back(injamm::detail::partial_entry{"p", nullptr, false});

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);

  std::vector<std::uint8_t> bytes;
  REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
  auto span_result = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>{bytes});
  REQUIRE_FALSE(span_result.has_value());
  REQUIRE(span_result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bytecode load: is_simple opcode mismatch", "[bytecode_io][error]") {
  injamm::detail::bytecode bc;
  bc.is_simple = true;
  injamm::detail::bc_instruction instr{};
  instr.op = injamm::detail::bc_opcode::emit_end;
  bc.instructions.push_back(instr);

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bytecode load: invalid compare operand kind", "[bytecode_io][error]") {
  injamm::detail::bytecode bc;
  bc.is_simple = false;
  injamm::detail::bc_var_ref ref;
  ref.key = "app_name";
  ref.compare_rhs_kind = static_cast<injamm::detail::compare_operand_kind>(255);
  bc.var_refs.push_back(ref);

  injamm::detail::bc_instruction instr{};
  instr.op = injamm::detail::bc_opcode::emit_var;
  instr.operand = 0;
  bc.instructions.push_back(instr);

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

/** @brief jump target == instruction_count（reach 配列外）を拒否する */
TEST_CASE("bytecode load: jump target at instruction count rejected", "[bytecode_io][error]") {
  injamm::detail::bytecode bc;
  injamm::detail::bc_var_ref ref;
  ref.key = "app_name";
  bc.var_refs.push_back(ref);

  injamm::detail::bc_instruction sec{};
  sec.op       = injamm::detail::bc_opcode::emit_section;
  sec.operand  = 2;  // emit_end の次（halt）
  sec.operand2 = 0;
  sec.operand3 = 3;  // n_ins と同値: 旧実装は reach[3] に書き込んで OOB
  bc.instructions.push_back(sec);

  injamm::detail::bc_instruction end{};
  end.op      = injamm::detail::bc_opcode::emit_end;
  end.operand = 2;
  bc.instructions.push_back(end);
  bc.instructions.push_back(injamm::detail::bc_instruction{injamm::detail::bc_opcode::halt, 0, 0, 0});

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

/** @brief else を持たない section の残存 else ジャンプ先を拒否する */
TEST_CASE("bytecode load: else-less section rejects else target", "[bytecode_io][error]") {
  injamm::detail::bytecode bc;
  injamm::detail::bc_var_ref ref;
  ref.key = "items";
  bc.var_refs.push_back(ref);

  injamm::detail::bc_instruction sec{};
  sec.op       = injamm::detail::bc_opcode::emit_section;
  sec.operand  = 2;  // emit_end の次（halt）
  sec.operand2 = 0;
  sec.operand3 = 1;  // emit_else が存在しないのに else ジャンプ先が残っている
  bc.instructions.push_back(sec);

  injamm::detail::bc_instruction end{};
  end.op      = injamm::detail::bc_opcode::emit_end;
  end.operand = 0;
  bc.instructions.push_back(end);
  bc.instructions.push_back(injamm::detail::bc_instruction{injamm::detail::bc_opcode::halt, 0, 0, 0});

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

/** @brief 実体のある空 partial（halt すら無い）を拒否する */
TEST_CASE("bytecode load: empty partial body rejected", "[bytecode_io][error]") {
  injamm::detail::bytecode bc;
  bc.instructions.push_back(injamm::detail::bc_instruction{injamm::detail::bc_opcode::halt, 0, 0, 0});
  bc.partial_entries.push_back(injamm::detail::partial_entry{
      "p", std::make_shared<injamm::detail::bytecode>(), false});

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

/** @brief 未コンパイル partial プレースホルダ（has_bc=0）は null のまま round-trip する */
TEST_CASE("bytecode load: uncompiled partial placeholder round-trip", "[bytecode_io][v7]") {
  injamm::detail::bytecode bc;
  bc.instructions.push_back(injamm::detail::bc_instruction{injamm::detail::bc_opcode::halt, 0, 0, 0});
  bc.partial_entries.push_back(injamm::detail::partial_entry{"p", nullptr, false});

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE(result.has_value());
  REQUIRE(result->partial_entries.size() == 1);
  REQUIRE(result->partial_entries[0].bc == nullptr);
}

/** @brief filter 命令列と var_ref メタデータの不一致を拒否する */
TEST_CASE("bytecode load: filter metadata mismatch rejected", "[bytecode_io][error]") {
  auto eng = injamm::engine<BcRootData>("{{app_name | upper}}");
  auto bc  = eng.get_bytecode();

  bool changed = false;
  for (auto& inst : bc.instructions) {
    if (inst.op == injamm::detail::bc_opcode::filter_string) {
      inst.operand2 = static_cast<std::uint32_t>(injamm::detail::string_filter::lower);  // メタデータは upper
      changed       = true;
    }
  }
  REQUIRE(changed);

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bytecode load: filter literal mismatch rejected", "[bytecode_io][error]") {
  auto eng = injamm::engine<BcRootData>("{{app_name | default(\"x\")}}");
  auto bc  = eng.get_bytecode();

  bool changed = false;
  for (auto& inst : bc.instructions) {
    if (inst.op == injamm::detail::bc_opcode::filter_string) {
      inst.operand3 = UINT32_MAX;  // メタデータは "x" を要求
      changed       = true;
    }
  }
  REQUIRE(changed);

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bytecode load: invalid string filter", "[bytecode_io][error]") {
  injamm::detail::bytecode bc;
  bc.is_simple = false;
  injamm::detail::bc_var_ref ref;
  ref.key = "app_name";
  injamm::detail::string_filter_entry fe;
  fe.filter = static_cast<injamm::detail::string_filter>(255);
  ref.filters.push_back(fe);
  bc.var_refs.push_back(ref);

  injamm::detail::bc_instruction instr{};
  instr.op = injamm::detail::bc_opcode::emit_var;
  instr.operand = 0;
  bc.instructions.push_back(instr);

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("bytecode executor: invalid partial reference", "[bytecode_exec][error]") {
  injamm::detail::bytecode       bc;
  injamm::detail::bc_instruction instr{};
  instr.op      = injamm::detail::bc_opcode::call_partial;
  instr.operand = 0;
  bc.instructions.push_back(instr);

  BcUser                                      data{"hello", 30};
  std::string                                 out;
  injamm::detail::bc_executor<BcUser, BcUser> exec(bc, data, data, nullptr, out);

  auto result = exec.execute();
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

/** @brief 未対応バージョンで読み込んだ場合のエラーテスト */
TEST_CASE("bytecode load: unsupported version", "[bytecode_io][error]") {
  auto              eng = injamm::engine<BcRootData>("hello");
  std::stringstream ss;
  constexpr char    magic[] = {'I', 'J', 'B', 'C'};
  ss.write(magic, 4);
  injamm::detail::write_u32_le(ss, 999);
  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::type_mismatch);
}

/** @brief データが途中で切れている場合のエラーテスト */
TEST_CASE("bytecode load: truncated data", "[bytecode_io][error]") {
  std::stringstream ss;
  constexpr char    magic[] = {'I', 'J', 'B', 'C'};
  ss.write(magic, 4);
  injamm::detail::write_u32_le(ss, injamm::detail::bytecode_version);
  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::no_read_input);
}

/** @brief literal_total_size を改竄したバイトコードを拒否する（巨大 reserve 対策） */
TEST_CASE("bytecode load: literal_total_size mismatch", "[bytecode_io][error]") {
  auto              eng = injamm::engine<BcRootData>("hello {{app_name}}");
  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);
  std::string data = ss.str();
  REQUIRE(data.size() > 17);
  std::uint64_t const huge = 1ull << 60;
  std::memcpy(data.data() + 9, &huge, sizeof(huge));  // magic(4)+version(4)+is_simple(1)

  SECTION("stream") {
    std::stringstream in(data);
    auto result = injamm::load_bytecode<BcRootData>(in);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(result.error().ec == injamm::error_code::syntax_error);
  }
  SECTION("span") {
    auto bytes = std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(data.data()), data.size());
    auto result = injamm::load_bytecode<BcRootData>(bytes);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(result.error().ec == injamm::error_code::syntax_error);
  }
}


/** @brief 範囲外のリテラルインデックス（UINT64_MAX センチネル以外）を拒否する。
 *  旧実装は黙って空文字列にしていたため、改竄された .bc が誤動作できた。 */
TEST_CASE("bytecode load: out-of-range filter literal index", "[bytecode_io][error]") {
  auto bad = make_filter_litidx_fixture(3, UINT64_MAX);
  auto bad2 = make_filter_litidx_fixture(UINT64_MAX, 3);

  SECTION("stream") {
    for (auto const* data : {&bad, &bad2}) {
      std::stringstream in(*data);
      auto result = injamm::load_bytecode<BcRootData>(in);
      REQUIRE_FALSE(result.has_value());
      REQUIRE(result.error().ec == injamm::error_code::syntax_error);
    }
  }
  SECTION("span") {
    for (auto const* data : {&bad, &bad2}) {
      auto bytes = std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(data->data()), data->size());
      auto result = injamm::load_bytecode<BcRootData>(bytes);
      REQUIRE_FALSE(result.has_value());
      REQUIRE(result.error().ec == injamm::error_code::syntax_error);
    }
  }
}

/** @brief UINT64_MAX は「文字列なし」の正規値として受理される（join("") 等が壊れないこと） */
TEST_CASE("bytecode load: UINT64_MAX literal sentinel accepted", "[bytecode_io]") {
  auto data = make_filter_litidx_fixture(UINT64_MAX, UINT64_MAX);
  std::stringstream in(data);
  auto result = injamm::load_bytecode<BcRootData>(in);
  REQUIRE(result.has_value());
}

// ---- v7 バージョン統一テスト ----

/** @brief v7 ラウンドトリップ: writer は 7 を出力し、stream/span の両経路で保存→読込→描画が一致する */
TEST_CASE("bytecode v7 round-trip stream and span", "[bytecode_io][v7]") {
  auto        eng = injamm::engine<BcUsersData>("{{#users}}{{name}}{{#if age > 20}}(old){{/if}} {{/users}}END");
  BcUsersData data{{{"Alice", 20}, {"Bob", 25}}};
  auto        expected = eng.render(data);
  REQUIRE(expected.has_value());

  std::vector<std::uint8_t> buf;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), buf) == injamm::error_code::none);
  REQUIRE(buf.size() > 8);
  std::uint32_t version = 0;
  std::memcpy(&version, buf.data() + 4, 4);
  REQUIRE(version == 7);  // writer は常に 7 を出力する

  auto render_of = [&](injamm::expected<injamm::detail::bytecode> loaded) {
    REQUIRE(loaded.has_value());
    injamm::engine<BcUsersData> e2(std::move(*loaded));
    auto                        r = e2.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == *expected);
  };

  SECTION("span") {
    render_of(injamm::load_bytecode<BcUsersData>(std::span<const std::uint8_t>(buf)));
  }
  SECTION("stream") {
    std::stringstream in(std::string(reinterpret_cast<char const*>(buf.data()), buf.size()));
    render_of(injamm::load_bytecode<BcUsersData>(in));
  }
}

/** @brief v6 以下のバイトコードは即拒否される（v7-only。旧 .bc はテンプレートから再生成する） */
TEST_CASE("bytecode v6 and older rejected", "[bytecode_io][v7][error]") {
  auto              eng = injamm::engine<BcRootData>("hello");
  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);
  std::string data = ss.str();

  auto expect_reject = [&](std::uint32_t version) {
    std::string tam = data;
    std::memcpy(tam.data() + 4, &version, 4);
    SECTION("stream") {
      std::stringstream in(tam);
      auto              result = injamm::load_bytecode<BcRootData>(in);
      REQUIRE_FALSE(result.has_value());
      REQUIRE(result.error().ec == injamm::error_code::type_mismatch);
    }
    SECTION("span") {
      auto bytes = std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(tam.data()), tam.size());
      auto result = injamm::load_bytecode<BcRootData>(bytes);
      REQUIRE_FALSE(result.has_value());
      REQUIRE(result.error().ec == injamm::error_code::type_mismatch);
    }
  };
  expect_reject(1);
  expect_reject(6);
  expect_reject(8);
}

/** @brief emit_if が自分自身（後方）へジャンプする命令グラフは無限ループになるため拒否する */
TEST_CASE("bytecode v7 backward jump rejected", "[bytecode_io][v7][error]") {
  std::stringstream ss;
  constexpr char    magic[] = {'I', 'J', 'B', 'C'};
  ss.write(magic, 4);
  injamm::detail::write_u32_le(ss, 7);
  ss.put(0);                            // is_simple
  injamm::detail::write_u64_le(ss, 0);  // literal_total_size
  injamm::detail::write_u64_le(ss, 3);  // instruction count
  ss.put(static_cast<char>(injamm::detail::bc_opcode::emit_var));
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u32_le(ss, 0);
  ss.put(static_cast<char>(injamm::detail::bc_opcode::emit_if));
  injamm::detail::write_u32_le(ss, 1);  // operand: 自分自身（pc=1）へジャンプ → 無限ループ
  injamm::detail::write_u32_le(ss, 0);  // operand2: var index 0
  injamm::detail::write_u32_le(ss, 0);
  ss.put(static_cast<char>(injamm::detail::bc_opcode::halt));
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u32_le(ss, 0);
  injamm::detail::write_u64_le(ss, 0);  // literal count
  injamm::detail::write_u64_le(ss, 1);  // var_ref count
  injamm::detail::write_string(ss, "app_name");
  ss.put(0);  // has_dot
  ss.put(0);  // is_loop_parent
  ss.put(0);  // compare_rhs_kind
  injamm::detail::write_string(ss, "");
  ss.put(0);  // compare_rhs_has_dot
  ss.put(0);  // compare_rhs_root
  injamm::detail::write_u64_le(ss, 0);  // compare_rhs_float
  ss.put(0);  // filter_flags
  ss.put(0);  // is_size_ref
  ss.put(0);  // binding_first
  ss.put(0);  // is_explicit_root
  ss.put(0);  // section_op_count
  injamm::detail::write_u64_le(ss, 0);  // string filters
  injamm::detail::write_u64_le(ss, 0);  // int filters
  injamm::detail::write_u64_le(ss, 0);  // float filters
  injamm::detail::write_u64_le(ss, 0);  // filter order count
  ss.put(0);                            // root_fallback
  injamm::detail::write_u64_le(ss, 0);  // partial count
  auto data = ss.str();

  SECTION("span") {
    auto bytes = std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(data.data()), data.size());
    auto result = injamm::load_bytecode<BcRootData>(bytes);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(result.error().ec == injamm::error_code::syntax_error);
  }
  SECTION("stream") {
    std::stringstream in(data);
    auto        result = injamm::load_bytecode<BcRootData>(in);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(result.error().ec == injamm::error_code::syntax_error);
  }
}

/** @brief 対応しない block 構造（endif 単独 / else 単独）は拒否する */
TEST_CASE("bytecode v7 unmatched block structure rejected", "[bytecode_io][v7][error]") {
  auto build = [](injamm::detail::bc_opcode op) {
    std::stringstream ss;
    constexpr char    magic[] = {'I', 'J', 'B', 'C'};
    ss.write(magic, 4);
    injamm::detail::write_u32_le(ss, 7);
    ss.put(0);                            // is_simple
    injamm::detail::write_u64_le(ss, 0);  // literal_total_size
    injamm::detail::write_u64_le(ss, 1);  // instruction count
    ss.put(static_cast<char>(op));
    injamm::detail::write_u32_le(ss, 0);
    injamm::detail::write_u32_le(ss, 0);
    injamm::detail::write_u32_le(ss, 0);
    injamm::detail::write_u64_le(ss, 0);  // literal count
    injamm::detail::write_u64_le(ss, 0);  // var_ref count
    injamm::detail::write_u64_le(ss, 0);  // partial count
    return ss.str();
  };

  auto expect_reject = [](std::string const& data) {
    auto bytes = std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(data.data()), data.size());
    auto result = injamm::load_bytecode<BcRootData>(bytes);
    REQUIRE_FALSE(result.has_value());
    REQUIRE(result.error().ec == injamm::error_code::syntax_error);
  };
  expect_reject(build(injamm::detail::bc_opcode::emit_endif));  // if 無しの endif
  expect_reject(build(injamm::detail::bc_opcode::emit_else));   // if 無しの else
}

/** @brief root_fallback が値域外（0..2 以外）の var_ref は拒否する */
TEST_CASE("bytecode v7 invalid root_fallback rejected", "[bytecode_io][v7][error]") {
  injamm::detail::bytecode bc;
  injamm::detail::bc_var_ref ref;
  ref.key          = "app_name";
  ref.root_fallback = 3;  // 値域外（0..2）
  bc.var_refs.push_back(ref);
  injamm::detail::bc_instruction instr{};
  instr.op      = injamm::detail::bc_opcode::emit_var;
  instr.operand = 0;
  bc.instructions.push_back(instr);

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

/** @brief v7 ファイル末尾に未消費バイトがある場合は拒否する */
TEST_CASE("bytecode v7 trailing bytes rejected", "[bytecode_io][v7][error]") {
  auto              eng = injamm::engine<BcRootData>("hello");
  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);
  std::string data = ss.str();
  data.push_back('\0');

  auto bytes = std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(data.data()), data.size());
  auto result = injamm::load_bytecode<BcRootData>(bytes);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

TEST_CASE("partial_nested_engine_render_named", "[injamm][partial][engine]") {
  BcPartialUser user{"Bob", 25};
  // {{#partialdef row}} が {{#partialdef table}} の内側で定義されている。
  auto eng  = injamm::engine<BcPartialUser>{"{{#partialdef table}}{{#partialdef row}}<tr><td>{{name}}</td></tr>{{/partialdef}}{{#partial row}}{{/partialdef}}"
                                            "BODY:{{#partial table}}"};
  auto full = eng.render(user);
  REQUIRE(full.has_value());
  CHECK(*full == "BODY:<tr><td>Bob</td></tr>");

  auto table = eng.render(user, "table");
  REQUIRE(table.has_value());
  CHECK(*table == "<tr><td>Bob</td></tr>");

  // engine でもネスト partial が render_partial でアクセス可能
  auto row = eng.render(user, "row");
  REQUIRE(row.has_value());
  CHECK(*row == "<tr><td>Bob</td></tr>");
}

TEST_CASE("partial_nested_engine_deep", "[injamm][partial][engine]") {
  BcPartialUser user{"Alice", 30};
  auto          eng  = injamm::engine<BcPartialUser>{"{{#partialdef wrap}}<wrap>{{#partial table}}</wrap>{{/partialdef}}"
                                                     "{{#partialdef table}}<table>{{#partial row}}</table>{{/partialdef}}"
                                                     "{{#partialdef row}}<tr><td>{{name}}</td></tr>{{/partialdef}}"
                                                     "{{#partialdef unused}}NEVER{{/partialdef}}"
                                                     "{{#partial wrap}}"};
  auto          wrap = eng.render(user, "wrap");
  REQUIRE(wrap.has_value());
  CHECK(*wrap == "<wrap><table><tr><td>Alice</td></tr></table></wrap>");
  auto table = eng.render(user, "table");
  REQUIRE(table.has_value());
  CHECK(*table == "<table><tr><td>Alice</td></tr></table>");
  auto row = eng.render(user, "row");
  REQUIRE(row.has_value());
  CHECK(*row == "<tr><td>Alice</td></tr>");
}

// ============================================================
// セクションフィルタ (reverse/take) テスト用データ型
// ============================================================





// ---- section join テスト用構造体 ----

TEST_CASE("section reverse", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData>("{{#items | reverse}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out);
  CHECK(*out == "4 3 2 1 ");
}

TEST_CASE("section take", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData>("{{#items | take(3)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out);
  CHECK(*out == "1 2 3 ");

  auto out2 = injamm::engine<SectionFilterData>("{{#items | take(0)}}X{{/items}}").render(SectionFilterData{});
  REQUIRE(out2);
  CHECK(*out2 == "");

  auto out3 = injamm::engine<SectionFilterData>("{{#items | take(99)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out3);
  CHECK(*out3 == "1 2 3 4 ");
}

TEST_CASE("section reverse take chain", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | reverse | take(2)}}[{{loop.index}}:{{loop.is_first}}:{{loop.is_last}}={{this}}]{{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "[0:true:false=5][1:false:true=4]");
}

// ---- section join テスト ----
TEST_CASE("section join basic", "[section][filter]") {
  JoinStrData d;
  auto out = injamm::engine<JoinStrData>(R"({{#items | join(", ")}}{{this}}{{/items}})").render(d);
  REQUIRE(out);
  CHECK(*out == "apple, banana, cherry");
}

TEST_CASE("section join no separator", "[section][filter]") {
  JoinStrData d;
  auto out = injamm::engine<JoinStrData>(R"({{#items | join("")}}{{this}}{{/items}})").render(d);
  REQUIRE(out);
  CHECK(*out == "applebananacherry");
}

TEST_CASE("section join single element", "[section][filter]") {
  JoinSingleData d;
  auto out = injamm::engine<JoinSingleData>(R"({{#items | join(", ")}}{{this}}{{/items}})").render(d);
  REQUIRE(out);
  CHECK(*out == "only");
}

TEST_CASE("section join empty list", "[section][filter]") {
  JoinEmptyData d;
  auto out = injamm::engine<JoinEmptyData>(R"({{#items | join(", ")}}{{this}}{{/items}})").render(d);
  REQUIRE(out);
  CHECK(*out == "");
}



TEST_CASE("section join with break", "[section][filter]") {
  /** 旧実装の回帰: {{#break}} でループを抜けた際に区切り文字が余分に出力されていた
   *  （join 判定が break_flag を見る前に走るため）。a,b,c で b で break → "a, b" が正しい。 */
  JoinBreakData d;
  auto out = injamm::engine<JoinBreakData>(
                 R"({{#items | join(", ")}}{{this}}{{#if this == "b"}}{{#break}}{{/if}}{{/items}})")
                 .render(d);
  REQUIRE(out);
  CHECK(*out == "a, b");
}

TEST_CASE("section take loop.size", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData>("{{#items | take(2)}}size={{loop.size}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out);
  CHECK(*out == "size=2 size=2 ");
}

TEST_CASE("section skip", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData>("{{#items | skip(2)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out);
  CHECK(*out == "3 4 ");

  auto out2 = injamm::engine<SectionFilterData>("{{#items | skip(0)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out2);
  CHECK(*out2 == "1 2 3 4 ");

  auto out3 = injamm::engine<SectionFilterData>("{{#items | skip(99)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out3);
  CHECK(*out3 == "");
}

TEST_CASE("section take_last", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData>("{{#items | take_last(2)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out);
  CHECK(*out == "3 4 ");

  auto out2 = injamm::engine<SectionFilterData>("{{#items | take_last(0)}}X{{/items}}").render(SectionFilterData{});
  REQUIRE(out2);
  CHECK(*out2 == "");

  auto out3 = injamm::engine<SectionFilterData>("{{#items | take_last(99)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out3);
  CHECK(*out3 == "1 2 3 4 ");
}

TEST_CASE("section skip_last", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData>("{{#items | skip_last(2)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out);
  CHECK(*out == "1 2 ");

  auto out2 = injamm::engine<SectionFilterData>("{{#items | skip_last(0)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out2);
  CHECK(*out2 == "1 2 3 4 ");

  auto out3 = injamm::engine<SectionFilterData>("{{#items | skip_last(99)}}{{this}} {{/items}}").render(SectionFilterData{});
  REQUIRE(out3);
  CHECK(*out3 == "");
}

TEST_CASE("section skip take pipeline", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | skip(1) | take(2)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "2 3 ");
}

TEST_CASE("section take skip pipeline order matters", "[section][filter]") {
  auto out1 = injamm::engine<SectionFilterData5>("{{#items | take(3) | skip(1)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out1);
  CHECK(*out1 == "2 3 ");

  auto out2 = injamm::engine<SectionFilterData5>("{{#items | skip(1) | take(3)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out2);
  CHECK(*out2 == "2 3 4 ");
}

TEST_CASE("section reverse take_last", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | reverse | take_last(2)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "2 1 ");
}

TEST_CASE("section reverse skip", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | reverse | skip(2)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "3 2 1 ");
}

TEST_CASE("section reverse skip take pipeline", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | reverse | skip(1) | take(2)}}[{{loop.index}}:{{this}}]{{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "[0:4][1:3]");
}

TEST_CASE("section skip take loop.size", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | skip(1) | take(2)}}size={{loop.size}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "size=2 size=2 ");
}

TEST_CASE("section unknown filter error", "[section][filter]") {
  auto              eng = injamm::engine<SectionFilterData>("{{#items | bogus}}x{{/items}}");
  SectionFilterData data{};
  auto              result = eng.render(data);
  REQUIRE(!result.has_value());
  CHECK(result.error().ec == injamm::error_code::unknown_filter);
}

TEST_CASE("section stride", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | stride(3,1)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "1 2 3 5 ");

  auto out2 = injamm::engine<SectionFilterData5>("{{#items | stride(2,0)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out2);
  CHECK(*out2 == "1 2 3 4 5 ");

  auto out3 = injamm::engine<SectionFilterData5>("{{#items | stride(0,1)}}X{{/items}}").render(SectionFilterData5{});
  REQUIRE(out3);
  CHECK(*out3 == "");
}

TEST_CASE("section stride partial block", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | stride(2,3)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "1 2 ");
}

TEST_CASE("section stride pipeline", "[section][filter]") {
  auto out1 = injamm::engine<SectionFilterData5>("{{#items | take(4) | stride(3,1)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out1);
  CHECK(*out1 == "1 2 3 ");

  auto out2 = injamm::engine<SectionFilterData5>("{{#items | stride(3,1) | take(2)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out2);
  CHECK(*out2 == "1 2 ");
}

TEST_CASE("section reverse stride", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | reverse | stride(3,1)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "5 4 3 1 ");

  auto out2 = injamm::engine<SectionFilterData5>("{{#items | reverse | take(4) | stride(3,1)}}{{this}} {{/items}}").render(SectionFilterData5{});
  REQUIRE(out2);
  CHECK(*out2 == "5 4 3 ");
}

TEST_CASE("section stride loop", "[section][filter]") {
  auto out = injamm::engine<SectionFilterData5>("{{#items | stride(3,1)}}[{{loop.index}}:{{loop.is_first}}:{{loop.is_last}}:{{this}}]{{/items}}").render(SectionFilterData5{});
  REQUIRE(out);
  CHECK(*out == "[0:true:false:1][1:false:false:2][2:false:false:3][3:false:true:5]");
}

TEST_CASE("section stride map", "[section][filter]") {
  auto out = injamm::engine<BcMapIntData>("{{#values | stride(1,1)}}{{loop.key}}={{this}} {{/values}}").render(BcMapIntData{{{"a", 1}, {"b", 2}, {"c", 3}}});
  REQUIRE(out);
  CHECK(*out == "a=1 c=3 ");
}

// ---- コールバック sink（ストリーミング出力）テスト ----

TEST_CASE("callback_sink engine streaming matches string render", "[sink]") {
  injamm::engine<BcUsersData> eng("{{#users}}{{name}}={{age}};{{/users}}");
  BcUsersData                 data{};
  data.users = {{"alice", 30}, {"bob", 25}, {"carol", 40}};

  auto expected = eng.render(data);
  REQUIRE(expected);

  std::string           collected;
  int                   chunks = 0;
  injamm::callback_sink sink(
      [&](std::string_view sv) {
        collected.append(sv.data(), sv.size());
        ++chunks;
      },
      8);
  auto r = eng.render(data, sink);
  REQUIRE(r);
  sink.flush();

  CHECK(collected == *expected);
  CHECK(chunks > 1);
}

TEST_CASE("callback_sink flush delivers remainder", "[sink]") {
  injamm::engine<BcBoolData> eng("hello world");
  std::string                collected;
  injamm::callback_sink      sink([&](std::string_view sv) { collected.append(sv.data(), sv.size()); }, 1024);
  auto                       r = eng.render(BcBoolData{true}, sink);
  REQUIRE(r);
  sink.flush();
  CHECK(collected == "hello world");
}

TEST_CASE("nttp render with callback_sink", "[sink]") {
  auto constexpr tmpl = injamm::fixed_string("{{#users}}{{name}};{{/users}}");
  BcUsersData data{};
  data.users = {{"alice", 30}, {"bob", 25}};

  auto expected = injamm::render<tmpl>(data);
  REQUIRE(expected);

  std::string           collected;
  injamm::callback_sink sink([&](std::string_view sv) { collected.append(sv.data(), sv.size()); }, 4);
  auto                  r = injamm::render<tmpl>(data, sink);
  REQUIRE(r);
  sink.flush();
  CHECK(collected == *expected);
}

TEST_CASE("engine partial render with callback_sink", "[sink][partial]") {
  BcPartialUser         user{"Alice", 30};
  auto                  eng = injamm::engine<BcPartialUser>{"{{> header}}", {injamm::make_partial<BcPartialUser>("header", "[{{name}}]")}};
  std::string           collected;
  injamm::callback_sink sink([&](std::string_view sv) { collected.append(sv.data(), sv.size()); }, 2);
  auto                  r = eng.render(user, "header", sink);
  REQUIRE(r);
  sink.flush();
  CHECK(collected == "[Alice]");
}

TEST_CASE("custom sink satisfying output_sink concept", "[sink]") {
  struct vec_sink {
    std::vector<std::string>& parts;
    void                      append(std::string_view sv) { parts.emplace_back(sv); }
    void                      append(char const* p, std::size_t n) { parts.emplace_back(p, n); }
  };
  injamm::engine<BcBoolData> eng("abc");
  std::vector<std::string>   parts;
  vec_sink                   sink{parts};
  auto                       r = eng.render(BcBoolData{true}, sink);
  REQUIRE(r);
  CHECK(parts.size() == 1);
  CHECK(parts[0] == "abc");
}

TEST_CASE("nttp @var render with callback_sink", "[sink][atvar]") {
  auto constexpr tmpl = injamm::fixed_string("{{@var(field)}}:{{age}}");
  AtVarUser user{"Alice", 30};

  auto expected = injamm::render<tmpl, "field", "name">(user);
  REQUIRE(expected);

  std::string           collected;
  injamm::callback_sink sink([&](std::string_view sv) { collected.append(sv.data(), sv.size()); }, 4);
  auto                  r = injamm::render<tmpl, "field", "name">(user, sink);
  REQUIRE(r);
  sink.flush();
  CHECK(collected == *expected);
  CHECK(collected == "Alice:30");
}
