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

/** @brief size_hint 指定時の短い出力で SSO 容量が維持されるテスト */
TEST_CASE("bc_execute size_hint preserves SSO for short output", "[injamm][bytecode_exec][sso]") {
  auto        eng = injamm::engine<BcRootData>("X{{info.version}}");
  auto const& bc  = eng.get_bytecode();
  BcRootData  d{};
  auto        first = injamm::detail::bc_execute(bc, d, 0);
  REQUIRE(first.has_value());
  CHECK(*first == "X1.0");
  auto hinted = injamm::detail::bc_execute(bc, d, first->size());
  REQUIRE(hinted.has_value());
  CHECK(*hinted == *first);
  auto const sso_capacity = std::string{}.capacity();
  CHECK(hinted->capacity() == sso_capacity);

  auto boundary = injamm::detail::bc_execute(bc, d, 24);
  REQUIRE(boundary.has_value());
  CHECK(*boundary == *first);
  CHECK(boundary->capacity() == sso_capacity);

  auto large_hint = injamm::detail::bc_execute(bc, d, 100);
  REQUIRE(large_hint.has_value());
  CHECK(*large_hint == *first);
  CHECK(large_hint->capacity() >= 100);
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
      injamm::detail::bc_opcode::call_partial, false, 0, 0, 0});
  bc.instructions.push_back(injamm::detail::bc_instruction{
      injamm::detail::bc_opcode::halt, false, 0, 0, 0});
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
  bc.instructions.push_back(injamm::detail::bc_instruction{injamm::detail::bc_opcode::halt, false, 0, 0, 0});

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
  bc.instructions.push_back(injamm::detail::bc_instruction{injamm::detail::bc_opcode::halt, false, 0, 0, 0});

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE_FALSE(result.has_value());
  REQUIRE(result.error().ec == injamm::error_code::syntax_error);
}

/** @brief 実体のある空 partial（halt すら無い）を拒否する */
TEST_CASE("bytecode load: empty partial body rejected", "[bytecode_io][error]") {
  injamm::detail::bytecode bc;
  bc.instructions.push_back(injamm::detail::bc_instruction{injamm::detail::bc_opcode::halt, false, 0, 0, 0});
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
  bc.instructions.push_back(injamm::detail::bc_instruction{injamm::detail::bc_opcode::halt, false, 0, 0, 0});
  bc.partial_entries.push_back(injamm::detail::partial_entry{"p", nullptr, false});

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto result = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE(result.has_value());
  REQUIRE(result->partial_entries.size() == 1);
  REQUIRE(result->partial_entries[0].bc == nullptr);
}

/** @brief 未コンパイル partial を名前指定 render しても null 参照せずエラーを返す */
TEST_CASE("bytecode load: render by name on uncompiled partial returns error", "[bytecode_io][error][v7]") {
  injamm::detail::bytecode bc;
  bc.instructions.push_back(injamm::detail::bc_instruction{injamm::detail::bc_opcode::halt, false, 0, 0, 0});
  bc.partial_entries.push_back(injamm::detail::partial_entry{"p", nullptr, false});

  std::stringstream ss;
  REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);

  auto loaded = injamm::load_bytecode<BcRootData>(ss);
  REQUIRE(loaded.has_value());

  injamm::engine<BcRootData> eng(std::move(*loaded));
  BcRootData                 data{};
  auto                       r = eng.render(data, "p");
  REQUIRE(!r.has_value());
  CHECK(r.error().ec == injamm::error_code::syntax_error);

  std::string out;
  auto        rs = eng.render(data, "p", out);
  REQUIRE(!rs.has_value());
  CHECK(rs.error().ec == injamm::error_code::syntax_error);
  CHECK(out.empty());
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

TEST_CASE("bytecode load: literal filter key round-trip", "[bytecode_io][literal]") {
  for (auto tmpl : {"{{ \"abc\" | format(\"<5\") }}", "{{{ \"a\\\"b\" | json }}}"}) {
    auto        eng      = injamm::engine<BcRootData>(tmpl);
    BcRootData  data{};
    auto        expected = eng.render(data);
    REQUIRE(expected.has_value());

    std::stringstream ss;
    REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);

    auto loaded = injamm::load_bytecode<BcRootData>(ss);
    REQUIRE(loaded.has_value());
    injamm::engine<BcRootData> loaded_eng(std::move(*loaded));
    auto                       result = loaded_eng.render(data);
    REQUIRE(result.has_value());
    REQUIRE(*result == *expected);
  }
}

TEST_CASE("bytecode literal key and chrono format caches", "[bytecode_io][literal]") {
  auto        eng      = injamm::engine<BcRootData>("{{ \"a\\\"b\" | format(\">5\") }}");
  auto const& bc       = eng.get_bytecode();
  auto        expected = eng.render(BcRootData{});
  REQUIRE(expected.has_value());

  bool found = false;
  for (auto const& ref : bc.var_refs) {
    if (auto lit = injamm::detail::parse_string_literal(ref.key)) {
      found = true;
      REQUIRE(ref.key_literal_idx != UINT32_MAX);
      REQUIRE(ref.key_literal_idx < bc.literals.size());
      CHECK(bc.literals[ref.key_literal_idx] == *lit);
      REQUIRE(ref.chrono_format_idx != UINT32_MAX);
      REQUIRE(ref.chrono_format_idx < bc.literals.size());
      CHECK(bc.literals[ref.chrono_format_idx] == ">5");
    }
  }
  REQUIRE(found);

  std::vector<std::uint8_t> bytes;
  REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
  auto loaded = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>(bytes.data(), bytes.size()));
  REQUIRE(loaded.has_value());
  bool loaded_found = false;
  for (auto const& ref : loaded->var_refs) {
    if (auto lit = injamm::detail::parse_string_literal(ref.key)) {
      loaded_found = true;
      REQUIRE(ref.key_literal_idx != UINT32_MAX);
      REQUIRE(ref.key_literal_idx < loaded->literals.size());
      CHECK(loaded->literals[ref.key_literal_idx] == *lit);
      REQUIRE(ref.chrono_format_idx != UINT32_MAX);
      REQUIRE(ref.chrono_format_idx < loaded->literals.size());
      CHECK(loaded->literals[ref.chrono_format_idx] == ">5");
    }
  }
  REQUIRE(loaded_found);
  std::vector<std::uint8_t> resaved;
  REQUIRE(injamm::save_bytecode(*loaded, resaved) == injamm::error_code::none);
  CHECK(resaved == bytes);
  auto reloaded = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>(resaved.data(), resaved.size()));
  REQUIRE(reloaded.has_value());
  injamm::engine<BcRootData> loaded_eng(std::move(*reloaded));
  auto                       result = loaded_eng.render(BcRootData{});
  REQUIRE(result.has_value());
  REQUIRE(*result == *expected);
}

TEST_CASE("bytecode load: literal key referenced by emit_var rejected", "[bytecode_io][error][literal]") {
  auto eng = injamm::engine<BcRootData>("{{ \"abc\" | format(\"<5\") }}");
  auto bc  = eng.get_bytecode();

  std::uint32_t literal_idx = UINT32_MAX;
  for (std::uint32_t i = 0; i < bc.var_refs.size(); ++i) {
    if (injamm::detail::parse_string_literal(bc.var_refs[i].key)) {
      literal_idx = i;
      break;
    }
  }
  REQUIRE(literal_idx != UINT32_MAX);

  bool changed = false;
  for (auto& inst : bc.instructions) {
    if (inst.op == injamm::detail::bc_opcode::emit_filtered) {
      inst.op      = injamm::detail::bc_opcode::emit_var;
      inst.operand = literal_idx;
      changed      = true;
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

TEST_CASE("callback_sink large chunk flushes directly without buffer growth", "[sink]") {
  std::string           collected;
  int                   chunks = 0;
  injamm::callback_sink sink(
      [&](std::string_view sv) {
        collected.append(sv.data(), sv.size());
        ++chunks;
      },
      8);
  std::string const big(100, 'x');
  sink.append(big);
  CHECK(collected == big);
  CHECK(chunks == 1);
  sink.flush();
  CHECK(collected == big);
  CHECK(chunks == 1);
  sink.append("abc");
  sink.flush();
  CHECK(collected == big + "abc");
  CHECK(chunks == 2);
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

/** @brief v7 ローダーが矛盾した参照メタデータ（has_dot / is_loop_parent / is_explicit_root / 比較 RHS 等）を拒否する */
TEST_CASE("bytecode load: contradictory var_ref metadata rejected", "[bytecode_io][error][v7]") {
  auto check_rejected = [](injamm::detail::bytecode const& bc) {
    std::stringstream ss;
    REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);
    auto r1 = injamm::load_bytecode<BcRootData>(ss);
    CHECK_FALSE(r1.has_value());
    if (!r1) CHECK(r1.error().ec == injamm::error_code::syntax_error);

    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
    auto r2 = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>{bytes});
    CHECK_FALSE(r2.has_value());
    if (!r2) CHECK(r2.error().ec == injamm::error_code::syntax_error);
  };

  auto make_var_bc = [](injamm::detail::bc_var_ref ref) {
    injamm::detail::bytecode bc;
    bc.var_refs.push_back(std::move(ref));
    bc.instructions.push_back({injamm::detail::bc_opcode::emit_var, false, 0, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::halt, false, 0, 0, 0});
    return bc;
  };

  auto make_cmp_bc = [](injamm::detail::bc_var_ref ref) {
    injamm::detail::bytecode bc;
    bc.var_refs.push_back(std::move(ref));
    bc.instructions.push_back({injamm::detail::bc_opcode::emit_if_eq, false, 2, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::emit_endif, false, 0, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::halt, false, 0, 0, 0});
    return bc;
  };

  // has_dot 矛盾（ドットありキーなのに false / ドットなしキーなのに true）
  {
    injamm::detail::bc_var_ref ref;
    ref.key     = "a.b";
    ref.has_dot = false;
    check_rejected(make_var_bc(ref));
  }
  {
    injamm::detail::bc_var_ref ref;
    ref.key     = "name";
    ref.has_dot = true;
    check_rejected(make_var_bc(ref));
  }

  // is_loop_parent 矛盾
  {
    injamm::detail::bc_var_ref ref;
    ref.key            = "loop.parent.index";
    ref.has_dot        = true;
    ref.is_loop_parent = false;
    check_rejected(make_var_bc(ref));
  }
  {
    injamm::detail::bc_var_ref ref;
    ref.key            = "name";
    ref.has_dot        = false;
    ref.is_loop_parent = true;
    check_rejected(make_var_bc(ref));
  }

  // is_explicit_root 矛盾（root_fallback != proven / binding_first == true）
  {
    injamm::detail::bc_var_ref ref;
    ref.key              = "app_name";
    ref.is_explicit_root = true;
    ref.root_fallback    = injamm::detail::root_fb_none;
    check_rejected(make_var_bc(ref));
  }
  {
    injamm::detail::bc_var_ref ref;
    ref.key              = "app_name";
    ref.is_explicit_root = true;
    ref.root_fallback    = injamm::detail::root_fb_proven;
    ref.binding_first    = true;
    check_rejected(make_var_bc(ref));
  }

  // binding_first + special 矛盾
  {
    injamm::detail::bc_var_ref ref;
    ref.key           = "loop.index";
    ref.has_dot       = true;
    ref.binding_first = true;
    check_rejected(make_var_bc(ref));
  }

  // filter_flags 矛盾（フィルタが無いのに to_json フラグ）
  {
    injamm::detail::bc_var_ref ref;
    ref.key          = "app_name";
    ref.filter_flags = 1;
    check_rejected(make_var_bc(ref));
  }

  // compare_rhs_kind == none なのに RHS 属性が残存
  {
    injamm::detail::bc_var_ref ref;
    ref.key                 = "app_name";
    ref.compare_rhs_has_dot = true;
    check_rejected(make_var_bc(ref));
  }
  {
    injamm::detail::bc_var_ref ref;
    ref.key              = "app_name";
    ref.compare_rhs_text = "x";
    check_rejected(make_var_bc(ref));
  }
  {
    injamm::detail::bc_var_ref ref;
    ref.key              = "app_name";
    ref.compare_rhs_root = true;
    check_rejected(make_var_bc(ref));
  }

  // 比較 RHS の dot 属性矛盾（a.b なのに false / a なのに true）
  {
    injamm::detail::bc_var_ref ref;
    ref.key                 = "age";
    ref.compare_rhs_kind    = injamm::detail::compare_operand_kind::variable;
    ref.compare_rhs_text    = "a.b";
    ref.compare_rhs_has_dot = false;
    check_rejected(make_cmp_bc(ref));
  }
  {
    injamm::detail::bc_var_ref ref;
    ref.key                 = "age";
    ref.compare_rhs_kind    = injamm::detail::compare_operand_kind::variable;
    ref.compare_rhs_text    = "limit";
    ref.compare_rhs_has_dot = true;
    check_rejected(make_cmp_bc(ref));
  }

  // this_ / loop_special / parent_loop_special の文字列矛盾
  {
    injamm::detail::bc_var_ref ref;
    ref.key              = "age";
    ref.compare_rhs_kind = injamm::detail::compare_operand_kind::this_;
    ref.compare_rhs_text = "other";
    check_rejected(make_cmp_bc(ref));
  }
  {
    injamm::detail::bc_var_ref ref;
    ref.key                 = "age";
    ref.compare_rhs_kind    = injamm::detail::compare_operand_kind::loop_special;
    ref.compare_rhs_text    = "loop.parent.index";
    ref.compare_rhs_has_dot = true;
    check_rejected(make_cmp_bc(ref));
  }
  {
    injamm::detail::bc_var_ref ref;
    ref.key                 = "age";
    ref.compare_rhs_kind    = injamm::detail::compare_operand_kind::parent_loop_special;
    ref.compare_rhs_text    = "loop.index";
    ref.compare_rhs_has_dot = true;
    check_rejected(make_cmp_bc(ref));
  }

  // 非比較命令（emit_var）から比較 RHS 付きの var_ref を参照
  {
    injamm::detail::bc_var_ref ref;
    ref.key              = "age";
    ref.compare_rhs_kind = injamm::detail::compare_operand_kind::string_literal;
    ref.compare_rhs_text = "abc";
    check_rejected(make_var_bc(ref));
  }

  // bool バイトに 0/1 以外を書き込んだ改変バイトコード
  {
    injamm::detail::bc_var_ref ref;
    ref.key = "app_name";
    auto bc = make_var_bc(ref);
    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
    // 先頭 8 バイト（magic + version）の直後が is_simple バイト
    REQUIRE(bytes.size() > 8);
    bytes[8] = 2;
    auto r = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>{bytes});
    CHECK_FALSE(r.has_value());
    if (!r) CHECK(r.error().ec == injamm::error_code::syntax_error);
  }
}

/** @brief issue #44: メタデータ・命令構造の検証漏れ（size/this, at_* else, 孤立 filtered, is_simple, 部分名重複, 先頭ゼロ） */
TEST_CASE("bytecode load: metadata and instruction validation gaps rejected", "[bytecode_io][error][v7]") {
  auto check_rejected = [](injamm::detail::bytecode const& bc) {
    std::stringstream ss;
    REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);
    auto r1 = injamm::load_bytecode<BcRootData>(ss);
    CHECK_FALSE(r1.has_value());
    if (!r1) CHECK(r1.error().ec == injamm::error_code::syntax_error);

    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
    auto r2 = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>{bytes});
    CHECK_FALSE(r2.has_value());
    if (!r2) CHECK(r2.error().ec == injamm::error_code::syntax_error);
  };
  auto make_halt = [] {
    return injamm::detail::bc_instruction{injamm::detail::bc_opcode::halt, false, 0, 0, 0};
  };
  auto make_cmp_bc = [&](injamm::detail::bc_var_ref ref) {
    injamm::detail::bytecode bc;
    bc.var_refs.push_back(std::move(ref));
    bc.instructions.push_back({injamm::detail::bc_opcode::emit_if_eq, false, 2, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::emit_endif, false, 0, 0, 0});
    bc.instructions.push_back(make_halt());
    return bc;
  };
  using op = injamm::detail::bc_opcode;

  // 1. is_size_ref + key="this"（AOT が size 解決 helper を生成できない）
  {
    injamm::detail::bytecode   bc;
    injamm::detail::bc_var_ref ref;
    ref.key         = "this";
    ref.is_size_ref = true;
    bc.var_refs.push_back(ref);
    bc.instructions.push_back({op::emit_var_size, false, 0, 0, 0});
    bc.instructions.push_back(make_halt());
    check_rejected(bc);
  }
  // is_size_ref + binding_first（コンパイラは .size に付与しない）
  {
    injamm::detail::bytecode   bc;
    injamm::detail::bc_var_ref ref;
    ref.key           = "name";
    ref.is_size_ref   = true;
    ref.binding_first = true;
    bc.var_refs.push_back(ref);
    bc.instructions.push_back({op::emit_var_size, false, 0, 0, 0});
    bc.instructions.push_back(make_halt());
    check_rejected(bc);
  }

  // 2. emit_at_section / emit_at_inverted の emit_else（VM は else を実行しない）
  for (bool inverted : {false, true}) {
    injamm::detail::bytecode bc;
    bc.instructions.push_back({inverted ? op::emit_at_inverted : op::emit_at_section, false, 3, 1, 2});
    bc.instructions.push_back({op::emit_else, false, 3, 0, 0});
    bc.instructions.push_back({op::emit_end, false, 0, 0, 0});
    bc.instructions.push_back(make_halt());
    check_rejected(bc);
  }

  // 3. resolve_filtered を伴わない単独 emit_filtered / emit_filtered_raw / emit_if_filtered
  {
    injamm::detail::bytecode   bc;
    injamm::detail::bc_var_ref ref;
    ref.key = "name";
    bc.var_refs.push_back(ref);
    bc.instructions.push_back({op::emit_filtered, false, 0, 0, 0});
    bc.instructions.push_back(make_halt());
    check_rejected(bc);
    bc.instructions[0].op = op::emit_filtered_raw;
    check_rejected(bc);
  }
  {
    injamm::detail::bytecode   bc;
    injamm::detail::bc_var_ref ref;
    ref.key = "name";
    bc.var_refs.push_back(ref);
    bc.instructions.push_back({op::emit_if_filtered, false, 2, 0, 0});
    bc.instructions.push_back({op::emit_endif, false, 0, 0, 0});
    bc.instructions.push_back(make_halt());
    check_rejected(bc);
  }

  // 4. is_simple=true で高速パスと通常パスの挙動が分岐する参照
  {
    injamm::detail::bytecode   bc;
    bc.is_simple = true;
    injamm::detail::bc_var_ref ref;
    ref.key = "this";
    bc.var_refs.push_back(ref);
    bc.instructions.push_back({op::emit_var, false, 0, 0, 0});
    bc.instructions.push_back(make_halt());
    check_rejected(bc);
  }
  {
    injamm::detail::bytecode   bc;
    bc.is_simple = true;
    injamm::detail::bc_var_ref ref;
    ref.key           = "name";
    ref.root_fallback = injamm::detail::root_fb_proven;
    bc.var_refs.push_back(ref);
    bc.instructions.push_back({op::emit_var, false, 0, 0, 0});
    bc.instructions.push_back(make_halt());
    check_rejected(bc);
  }
  // 正当な単純テンプレート（明示 root、this なし）は受理される
  {
    injamm::detail::bytecode   bc;
    bc.is_simple = true;
    injamm::detail::bc_var_ref ref;
    ref.key              = "app_name";
    ref.is_explicit_root = true;
    ref.root_fallback    = injamm::detail::root_fb_proven;
    bc.var_refs.push_back(ref);
    bc.instructions.push_back({op::emit_var, false, 0, 0, 0});
    bc.instructions.push_back(make_halt());
    std::stringstream ss;
    REQUIRE(injamm::save_bytecode(bc, ss) == injamm::error_code::none);
    auto ok = injamm::load_bytecode<BcRootData>(ss);
    REQUIRE(ok.has_value());
  }

  // 5. partial 名の重複（VM は index、AOT も index dispatch のため同名 local / 非 local を受理）
  {
    injamm::detail::bytecode bc;
    bc.instructions.push_back(make_halt());
    auto make_body = [] {
      auto p = std::make_shared<injamm::detail::bytecode>();
      p->instructions.push_back({op::halt, false, 0, 0, 0});
      return p;
    };
    bc.partial_entries.push_back({"p", make_body(), false});
    bc.partial_entries.push_back({"p", make_body(), false});
    auto check_accepted = [](injamm::detail::bytecode const& b) {
      std::stringstream ss;
      REQUIRE(injamm::save_bytecode(b, ss) == injamm::error_code::none);
      auto r1 = injamm::load_bytecode<BcRootData>(ss);
      REQUIRE(r1.has_value());
      REQUIRE(r1->partial_entries.size() == 2);
      CHECK(r1->partial_entries[0].name == "p");
      CHECK(r1->partial_entries[1].name == "p");
      CHECK(r1->partial_entries[0].local == b.partial_entries[0].local);
      CHECK(r1->partial_entries[1].local == b.partial_entries[1].local);

      std::vector<std::uint8_t> bytes;
      REQUIRE(injamm::save_bytecode(b, bytes) == injamm::error_code::none);
      auto r2 = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>{bytes});
      REQUIRE(r2.has_value());
      REQUIRE(r2->partial_entries.size() == 2);
    };
    check_accepted(bc);
    // local / 非 local の同名共存も round-trip する
    bc.partial_entries[1].local = true;
    check_accepted(bc);
  }
  // 正当な this テンプレートは is_simple=false として round-trip 可能
  {
    auto eng = injamm::engine<BcRootData>("{{this}}");
    std::stringstream ss;
    REQUIRE(injamm::save_bytecode(eng.get_bytecode(), ss) == injamm::error_code::none);
    REQUIRE(injamm::load_bytecode<BcRootData>(ss).has_value());
  }

  // 6. 64bit 整数比較 RHS の先頭ゼロ（AOT が八進リテラルを生成する）
  std::pair<injamm::detail::compare_operand_kind, std::string_view> const leading_zero_cases[] = {
    {injamm::detail::compare_operand_kind::int64_literal, "0123"},
    {injamm::detail::compare_operand_kind::int64_literal, "08"},
    {injamm::detail::compare_operand_kind::int64_literal, "-0123"},
    {injamm::detail::compare_operand_kind::uint64_literal, "0123"},
    {injamm::detail::compare_operand_kind::uint64_literal, "00"},
  };
  for (auto const& [kind, text] : leading_zero_cases) {
    injamm::detail::bc_var_ref ref;
    ref.key              = "age";
    ref.compare_rhs_kind = kind;
    ref.compare_rhs_text = std::string{text};
    check_rejected(make_cmp_bc(ref));
  }
  {
    injamm::detail::bc_var_ref ref;
    ref.key              = "age";
    ref.compare_rhs_kind = injamm::detail::compare_operand_kind::int64_literal;
    ref.compare_rhs_text = "0";
    std::stringstream ss;
    REQUIRE(injamm::save_bytecode(make_cmp_bc(ref), ss) == injamm::error_code::none);
    REQUIRE(injamm::load_bytecode<BcRootData>(ss).has_value());
  }
}

/** @brief v7 ローダーが無効な識別子・識別子注入ペイロードを拒否し、正当な配列添字パスは受理する */
TEST_CASE("bytecode load: invalid identifier and injection payloads rejected", "[bytecode_io][error][security][v7]") {
  auto check_bad_key = [](std::string_view key) {
    injamm::detail::bytecode bc;
    injamm::detail::bc_var_ref ref;
    ref.key     = std::string{key};
    ref.has_dot = (key.find('.') != std::string_view::npos);
    ref.is_loop_parent = key.starts_with("loop.parent.");
    bc.var_refs.push_back(std::move(ref));
    bc.instructions.push_back({injamm::detail::bc_opcode::emit_var, false, 0, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::halt, false, 0, 0, 0});

    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
    auto r = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>{bytes});
    INFO("key=" << key);
    CHECK_FALSE(r.has_value());
    if (!r) CHECK(r.error().ec == injamm::error_code::syntax_error);
  };

  check_bad_key("");
  check_bad_key("foo); evil(); (void)(x");
  check_bad_key("a..b");
  check_bad_key(".a");
  check_bad_key("a.");
  check_bad_key("123");
  check_bad_key("a b");
  check_bad_key("a->b");
  check_bad_key("return");
  check_bad_key("a.class");
  check_bad_key("foo\nbar");

  // 比較 RHS の識別子注入も拒否
  {
    injamm::detail::bytecode bc;
    injamm::detail::bc_var_ref ref;
    ref.key                 = "age";
    ref.compare_rhs_kind    = injamm::detail::compare_operand_kind::variable;
    ref.compare_rhs_text    = "x) || true || (y";
    ref.compare_rhs_has_dot = false;
    bc.var_refs.push_back(std::move(ref));
    bc.instructions.push_back({injamm::detail::bc_opcode::emit_if_eq, false, 2, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::emit_endif, false, 0, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::halt, false, 0, 0, 0});

    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
    auto r = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>{bytes});
    CHECK_FALSE(r.has_value());
    if (!r) CHECK(r.error().ec == injamm::error_code::syntax_error);
  }

  // int64_literal へのトークン注入も拒否
  {
    injamm::detail::bytecode bc;
    injamm::detail::bc_var_ref ref;
    ref.key              = "age";
    ref.compare_rhs_kind = injamm::detail::compare_operand_kind::int64_literal;
    ref.compare_rhs_text = "1}; evil(); //";
    bc.var_refs.push_back(std::move(ref));
    bc.instructions.push_back({injamm::detail::bc_opcode::emit_if_eq, false, 2, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::emit_endif, false, 0, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::halt, false, 0, 0, 0});

    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
    auto r = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>{bytes});
    CHECK_FALSE(r.has_value());
    if (!r) CHECK(r.error().ec == injamm::error_code::syntax_error);
  }

  // 正当な VM 配列添字パス（members.1.name）は引き続き受理される
  {
    injamm::detail::bytecode bc;
    injamm::detail::bc_var_ref ref;
    ref.key     = "members.1.name";
    ref.has_dot = true;
    bc.var_refs.push_back(std::move(ref));
    bc.instructions.push_back({injamm::detail::bc_opcode::emit_var, false, 0, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::halt, false, 0, 0, 0});

    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
    auto r = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>{bytes});
    CHECK(r.has_value());
  }
}

/** @brief v7 ローダー: 必須 filter_flags 欠落の拒否と明示 root.loop.parent.* の再分類抑止 */
TEST_CASE("bytecode load: filter_flags exact match and explicit root.loop metadata", "[bytecode_io][error][v7]") {
  auto check_stream_and_span_rejected = [](injamm::detail::bytecode const& bc) {
    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
    auto r_span = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>{bytes});
    CHECK_FALSE(r_span.has_value());
    if (!r_span) CHECK(r_span.error().ec == injamm::error_code::syntax_error);

    std::string        s(reinterpret_cast<char const*>(bytes.data()), bytes.size());
    std::istringstream iss(s, std::ios::binary);
    auto               r_stream = injamm::load_bytecode<BcRootData>(iss);
    CHECK_FALSE(r_stream.has_value());
    if (!r_stream) CHECK(r_stream.error().ec == injamm::error_code::syntax_error);
  };

  // format フィルタありで filter_flags=0（必須ビット 2 欠落）は拒否
  {
    injamm::detail::bytecode   bc;
    injamm::detail::bc_var_ref ref;
    ref.key          = "app_name";
    ref.filter_flags = 0;
    ref.filters.push_back({injamm::detail::string_filter::format, 0, 0, "{}"});
    ref.filter_order.push_back(0);
    bc.var_refs.push_back(std::move(ref));
    bc.instructions.push_back({injamm::detail::bc_opcode::resolve_filtered, false, 1, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::filter_string, false, 0,
                               static_cast<std::uint32_t>(injamm::detail::string_filter::format), 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::emit_filtered, false, 0, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::halt, false, 0, 0, 0});
    check_stream_and_span_rejected(bc);
  }

  // to_json フィルタありで filter_flags=0（必須ビット 1 欠落）は拒否
  {
    injamm::detail::bytecode   bc;
    injamm::detail::bc_var_ref ref;
    ref.key          = "app_name";
    ref.filter_flags = 0;
    ref.filters.push_back({injamm::detail::string_filter::to_json, 0, 0, ""});
    ref.filter_order.push_back(0);
    bc.var_refs.push_back(std::move(ref));
    bc.instructions.push_back({injamm::detail::bc_opcode::resolve_filtered, false, 1, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::filter_string, false, 0,
                               static_cast<std::uint32_t>(injamm::detail::string_filter::to_json), 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::emit_filtered, false, 0, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::halt, false, 0, 0, 0});
    check_stream_and_span_rejected(bc);
  }

  // 明示 root.loop.parent.index に is_loop_parent=true を立てた矛盾メタデータは拒否
  {
    injamm::detail::bytecode   bc;
    injamm::detail::bc_var_ref ref;
    ref.key              = "loop.parent.index";
    ref.has_dot          = true;
    ref.is_explicit_root = true;
    ref.root_fallback    = injamm::detail::root_fb_proven;
    ref.is_loop_parent   = true;
    bc.var_refs.push_back(std::move(ref));
    bc.instructions.push_back({injamm::detail::bc_opcode::emit_var, false, 0, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::halt, false, 0, 0, 0});
    check_stream_and_span_rejected(bc);
  }

  // 明示 root.loop.parent.index（is_loop_parent=false）は受理され special=none のまま保持される
  {
    injamm::detail::bytecode   bc;
    injamm::detail::bc_var_ref ref;
    ref.key              = "loop.parent.index";
    ref.has_dot          = true;
    ref.is_explicit_root = true;
    ref.root_fallback    = injamm::detail::root_fb_proven;
    ref.is_loop_parent   = false;
    bc.var_refs.push_back(std::move(ref));
    bc.instructions.push_back({injamm::detail::bc_opcode::emit_var, false, 0, 0, 0});
    bc.instructions.push_back({injamm::detail::bc_opcode::halt, false, 0, 0, 0});

    std::vector<std::uint8_t> bytes;
    REQUIRE(injamm::save_bytecode(bc, bytes) == injamm::error_code::none);
    auto r = injamm::load_bytecode<BcRootData>(std::span<std::uint8_t const>{bytes});
    REQUIRE(r.has_value());
    REQUIRE(r->var_refs.size() == 1);
    CHECK(r->var_refs[0].is_explicit_root);
    CHECK_FALSE(r->var_refs[0].is_loop_parent);
    CHECK(r->var_refs[0].special == injamm::detail::special_var_kind::none);
  }
}

namespace {

/** @brief 指定バイト数のゼロをストリーミング供給する streambuf（巨大ストリーム上限テスト用） */
class ZeroStreamBuf final : public std::streambuf {
public:
  explicit ZeroStreamBuf(std::size_t remaining) : remaining_(remaining) {}

protected:
  int_type underflow() override {
    if (remaining_ == 0) return traits_type::eof();
    auto const n = std::min(remaining_, sizeof(buf_));
    remaining_ -= n;
    setg(buf_, buf_, buf_ + n);
    return traits_type::to_int_type(buf_[0]);
  }

private:
  std::size_t remaining_ = 0;
  char        buf_[4096]{};
};

/** @brief underflow で任意の例外を送出する streambuf（bad_alloc / length_error / ios_base::failure 検証用） */
template <class Ex>
class ThrowingStreamBuf final : public std::streambuf {
protected:
  int_type underflow() override {
    if constexpr (std::same_as<Ex, std::bad_alloc>) {
      throw std::bad_alloc{};
    } else if constexpr (std::same_as<Ex, std::length_error>) {
      throw std::length_error{"simulated length error"};
    } else {
      throw std::ios_base::failure{"simulated stream failure"};
    }
  }
};

}  // namespace

/** @brief load_bytecode(std::istream&) が上限超過・割り当て失敗・ストリーム異常を例外化せず expected エラーに変換する */
TEST_CASE("bytecode load stream: size limit, allocation failure, and stream error return expected", "[bytecode_io][error][oom][v7]") {
  // 1. 事前に badbit / failbit が立ったストリームは no_read_input を返す
  {
    std::istringstream iss("IJBC");
    iss.setstate(std::ios::badbit);
    auto r = injamm::load_bytecode<BcRootData>(iss);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().ec == injamm::error_code::no_read_input);
  }
  {
    std::istringstream iss("IJBC");
    iss.setstate(std::ios::failbit);
    auto r = injamm::load_bytecode<BcRootData>(iss);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().ec == injamm::error_code::no_read_input);
  }

  // 2. read_stream_to_buffer のサイズ上限超過は out_of_memory（例外を投げない）
  {
    ZeroStreamBuf             zbuf(1024);
    std::istream              is(&zbuf);
    std::vector<std::uint8_t> out;
    auto                      r = injamm::detail::read_stream_to_buffer(is, out, /*max_bytes=*/512);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().ec == injamm::error_code::out_of_memory);
  }

  // 3. load_bytecode(std::istream&) で 64 MiB 上限を超えるストリームは out_of_memory
  {
    ZeroStreamBuf zbuf(injamm::detail::max_bytecode_stream_size + 1);
    std::istream  is(&zbuf);
    auto          r = injamm::load_bytecode<BcRootData>(is);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().ec == injamm::error_code::out_of_memory);
  }

  // 4. ストリーム読み込み時の std::bad_alloc / std::length_error は out_of_memory へ変換される
  {
    ThrowingStreamBuf<std::bad_alloc> tbuf;
    std::istream                      is(&tbuf);
    is.exceptions(std::ios::badbit);
    auto r = injamm::load_bytecode<BcRootData>(is);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().ec == injamm::error_code::out_of_memory);
  }
  {
    ThrowingStreamBuf<std::length_error> tbuf;
    std::istream                         is(&tbuf);
    is.exceptions(std::ios::badbit);
    auto r = injamm::load_bytecode<BcRootData>(is);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().ec == injamm::error_code::out_of_memory);
  }

  // 5. ストリーム読み込み時の std::ios_base::failure および例外無効時の badbit は no_read_input へ変換される
  {
    ThrowingStreamBuf<std::ios_base::failure> tbuf;
    std::istream                              is(&tbuf);
    is.exceptions(std::ios::badbit);
    auto r = injamm::load_bytecode<BcRootData>(is);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().ec == injamm::error_code::no_read_input);
  }
  {
    ThrowingStreamBuf<std::ios_base::failure> tbuf;
    std::istream                              is(&tbuf);
    auto r = injamm::load_bytecode<BcRootData>(is);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().ec == injamm::error_code::no_read_input);
  }
}
