#include "injamm.hpp"
#include "injamm/types.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string_view>
#include <vector>

/** 単一パス前方レンジの回帰検証用（begin() は 1 回しか呼べない・sentinel 型 end） */
struct SinglePassRange {
  using value_type = int;
  std::vector<int> values{1, 2, 3};
  mutable int      begin_calls   = 0;
  mutable int      advance_calls = 0;
  struct sentinel {
    std::vector<int>::const_iterator end{};
  };
  struct iterator {
    std::vector<int>::const_iterator it{};
    int*                             advance_calls = nullptr;
    int const&                       operator*() const { return *it; }
    iterator&                        operator++() {
      ++it;
      if (advance_calls)
        ++(*advance_calls);
      return *this;
    }
    bool operator!=(sentinel const& s) const { return it != s.end; }
  };
  iterator begin() const {
    ++begin_calls;
    return iterator{values.begin(), &advance_calls};
  }
  sentinel end() const { return sentinel{values.end()}; }
};
struct SinglePassRangeData {
  SinglePassRange sp;
};
struct SinglePassSizedRange {
  using value_type = int;
  std::vector<int> values{1, 2, 3};
  mutable int      begin_calls   = 0;
  mutable int      advance_calls = 0;
  struct sentinel {
    std::vector<int>::const_iterator end{};
  };
  struct iterator {
    std::vector<int>::const_iterator it{};
    int*                             advance_calls = nullptr;
    int const&                       operator*() const { return *it; }
    iterator&                        operator++() {
      ++it;
      if (advance_calls)
        ++(*advance_calls);
      return *this;
    }
    bool operator!=(sentinel const& s) const { return it != s.end; }
  };
  iterator begin() const {
    ++begin_calls;
    return iterator{values.begin(), &advance_calls};
  }
  sentinel    end() const { return sentinel{values.end()}; }
  std::size_t size() const noexcept { return values.size(); }
};
struct SinglePassSizedRangeData {
  SinglePassSizedRange sp;
};
struct SinglePassOuterData {
  std::vector<SinglePassRangeData> rows;
};
struct SinglePassRootCmpElem {
  int              x = 3;
  std::vector<int> local_only{1, 2, 3};
};
struct SinglePassRootCmpData {
  std::vector<SinglePassRootCmpElem> rows;
};
namespace injamm::detail {
template <>
inline constexpr bool is_single_pass_range_v<SinglePassRange> = true;
template <>
inline constexpr bool is_single_pass_range_v<SinglePassSizedRange> = true;
}  // namespace injamm::detail

TEST_CASE("single-pass range streams once", "[section][single-pass]") {
  auto render_ok = [](std::string_view tmpl, std::string_view expected, int advances) {
    SinglePassRangeData d;
    auto                r = injamm::engine<SinglePassRangeData>(tmpl).render(d);
    REQUIRE(r.has_value());
    CHECK(*r == expected);
    CHECK(d.sp.begin_calls == 1);
    CHECK(d.sp.advance_calls == advances);
  };

  render_ok("{{#sp}}{{this}}{{/sp}}", "123", 3);
  render_ok("{{#sp | take(2)}}{{this}}{{/sp}}", "12", 1);
  render_ok("{{#sp | skip(1)}}{{this}}{{/sp}}", "23", 3);
  render_ok("{{#sp | stride(1,1)}}{{this}}{{/sp}}", "13", 3);
  render_ok("{{#sp | join(\",\")}}{{this}}{{/sp}}", "1,2,3", 3);
  render_ok("{{#sp | take(2) | stride(1,1)}}{{this}}{{/sp}}", "1", 1);
  render_ok("{{#sp | take(1) | skip(1)}}{{this}}{{/sp}}", "", 0);

  SinglePassRangeData nonempty;
  auto                if_nonempty = injamm::engine<SinglePassRangeData>("{{#if sp}}T{{else}}F{{/if}}").render(nonempty);
  REQUIRE(if_nonempty.has_value());
  CHECK(*if_nonempty == "T");
  CHECK(nonempty.sp.begin_calls == 1);

  SinglePassRangeData negated;
  auto                if_not = injamm::engine<SinglePassRangeData>("{{#if !sp}}T{{else}}F{{/if}}").render(negated);
  REQUIRE(if_not.has_value());
  CHECK(*if_not == "F");
  CHECK(negated.sp.begin_calls == 1);

  SinglePassRangeData root_truthy;
  auto                if_root = injamm::engine<SinglePassRangeData>("{{#if root.sp}}T{{else}}F{{/if}}").render(root_truthy);
  REQUIRE(if_root.has_value());
  CHECK(*if_root == "T");
  CHECK(root_truthy.sp.begin_calls == 1);

  SinglePassRootCmpData root_cmp;
  root_cmp.rows.emplace_back();
  auto r_root_cmp = injamm::engine<SinglePassRootCmpData>("{{#rows}}{{#if x == root.local_only.size}}Y{{else}}N{{/if}}{{/rows}}").render(root_cmp);
  REQUIRE(r_root_cmp.has_value());
  CHECK(*r_root_cmp == "N");

  SinglePassRangeData nonempty_inv;
  auto                inv_nonempty = injamm::engine<SinglePassRangeData>("{{^sp}}EMPTY{{else}}NON{{/sp}}").render(nonempty_inv);
  REQUIRE(inv_nonempty.has_value());
  CHECK(*inv_nonempty == "NON");
  CHECK(nonempty_inv.sp.begin_calls == 1);

  SinglePassRangeData empty;
  empty.sp.values.clear();
  auto sec_empty = injamm::engine<SinglePassRangeData>("{{#sp}}{{this}}{{else}}EMPTY{{/sp}}").render(empty);
  REQUIRE(sec_empty.has_value());
  CHECK(*sec_empty == "EMPTY");
  CHECK(empty.sp.begin_calls == 1);

  std::vector<SinglePassRange> rows_with_empty(1);
  rows_with_empty[0].values.clear();
  auto r_bind_truthy = injamm::engine<std::vector<SinglePassRange>>("{{#.}}{{#if this}}T{{else}}F{{/if}}{{/.}}").render(rows_with_empty);
  REQUIRE(r_bind_truthy.has_value());
  CHECK(*r_bind_truthy == "F");

  SinglePassRangeData empty2;
  empty2.sp.values.clear();
  auto inv_empty = injamm::engine<SinglePassRangeData>("{{^sp}}EMPTY{{else}}NON{{/sp}}").render(empty2);
  REQUIRE(inv_empty.has_value());
  CHECK(*inv_empty == "EMPTY");
  CHECK(empty2.sp.begin_calls == 1);
}

TEST_CASE("single-pass range rejects reverse/take_last/skip_last and .size", "[section][single-pass]") {
  for (std::string_view tmpl : {"{{#sp | reverse}}{{this}}{{/sp}}", "{{#sp | take_last(2)}}{{this}}{{/sp}}", "{{#sp | skip_last(1)}}{{this}}{{/sp}}", "{{#sp | take(2) | reverse}}{{this}}{{/sp}}"}) {
    SinglePassRangeData d;
    auto                r = injamm::engine<SinglePassRangeData>(tmpl).render(d);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().ec == injamm::error_code::type_mismatch);
    CHECK(d.sp.begin_calls == 0);
  }
  for (std::string_view tmpl : {"{{sp.size}}", "{{#sp.size}}x{{/sp.size}}", "{{^sp.size}}x{{/sp.size}}", "{{sp.size | add(1)}}", "{{#if sp.size}}x{{/if}}", "{{#if !sp.size}}x{{/if}}",
                                "{{#if sp.size == 3}}x{{/if}}", "{{#if 3 == sp.size}}x{{/if}}"}) {
    SinglePassRangeData d;
    auto                r = injamm::engine<SinglePassRangeData>(tmpl).render(d);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().ec == injamm::error_code::type_mismatch);
    CHECK(d.sp.begin_calls == 0);
  }
  SinglePassOuterData outer;
  outer.rows.emplace_back();
  auto r_bind = injamm::engine<SinglePassOuterData>("{{#rows}}{{rows.sp.size}}{{/rows}}").render(outer);
  REQUIRE_FALSE(r_bind.has_value());
  CHECK(r_bind.error().ec == injamm::error_code::type_mismatch);
  CHECK(outer.rows[0].sp.begin_calls == 0);
}

TEST_CASE("single-pass range #if/^ consumes cursor and reuses call begin twice", "[section][single-pass]") {
  // size()/empty() を持たない単一パスレンジの真偽判定は begin() != end() を呼ぶため
  // カーソルを消費する。後続セクションで同じレンジを走査するのは未対応（README/SYNTAX の制限）。
  {
    SinglePassRangeData d;
    auto                r = injamm::engine<SinglePassRangeData>("{{#if sp}}[{{#sp}}{{this}}{{/sp}}]{{/if}}").render(d);
    REQUIRE(r.has_value());
    CHECK(*r == "[123]");
    CHECK(d.sp.begin_calls == 2);
  }
  {
    SinglePassRangeData d;
    auto                r = injamm::engine<SinglePassRangeData>("{{#if !sp}}T{{else}}F{{/if}}{{#sp}}{{this}}{{/sp}}").render(d);
    REQUIRE(r.has_value());
    CHECK(*r == "F123");
    CHECK(d.sp.begin_calls == 2);
  }
  {
    SinglePassRangeData d;
    auto                r = injamm::engine<SinglePassRangeData>("{{^sp}}E{{else}}N{{/sp}}{{#sp}}{{this}}{{/sp}}").render(d);
    REQUIRE(r.has_value());
    CHECK(*r == "N123");
    CHECK(d.sp.begin_calls == 2);
  }
  {
    SinglePassRangeData d;
    d.sp.values.clear();
    auto r = injamm::engine<SinglePassRangeData>("{{#if sp}}T{{else}}F{{/if}}{{#sp}}{{this}}{{/sp}}").render(d);
    REQUIRE(r.has_value());
    CHECK(*r == "F");
    CHECK(d.sp.begin_calls == 2);
  }
  // size() を持つ単一パスレンジは真偽判定に size() を使い begin() を消費しない
  {
    SinglePassSizedRangeData d;
    auto                     r = injamm::engine<SinglePassSizedRangeData>("{{#if sp}}T{{else}}F{{/if}}{{#sp}}{{this}}{{/sp}}").render(d);
    REQUIRE(r.has_value());
    CHECK(*r == "T123");
    CHECK(d.sp.begin_calls == 1);
  }
}

TEST_CASE("single-pass range with size() keeps single-pass protections", "[section][single-pass]") {
  SinglePassSizedRangeData d;
  auto                     r_take = injamm::engine<SinglePassSizedRangeData>("{{#sp | take(2)}}{{this}}{{/sp}}").render(d);
  REQUIRE(r_take.has_value());
  CHECK(*r_take == "12");
  CHECK(d.sp.begin_calls == 1);
  CHECK(d.sp.advance_calls == 1);

  SinglePassSizedRangeData d_size;
  auto                     r_size = injamm::engine<SinglePassSizedRangeData>("{{sp.size}}").render(d_size);
  REQUIRE(r_size.has_value());
  CHECK(*r_size == "3");
  CHECK(d_size.sp.begin_calls == 0);

  SinglePassSizedRangeData d_rev;
  auto                     r_rev = injamm::engine<SinglePassSizedRangeData>("{{#sp | reverse}}{{this}}{{/sp}}").render(d_rev);
  REQUIRE_FALSE(r_rev.has_value());
  CHECK(r_rev.error().ec == injamm::error_code::type_mismatch);
  CHECK(d_rev.sp.begin_calls == 0);

  SinglePassSizedRangeData d_if;
  auto                     r_if = injamm::engine<SinglePassSizedRangeData>("{{#if sp}}T{{else}}F{{/if}}").render(d_if);
  REQUIRE(r_if.has_value());
  CHECK(*r_if == "T");
  CHECK(d_if.sp.begin_calls == 0);

  SinglePassSizedRangeData d_loop;
  auto                     r_loop = injamm::engine<SinglePassSizedRangeData>("{{#sp}}{{loop.size}}{{#if loop.is_last}}L{{else}}N{{/if}}{{/sp}}").render(d_loop);
  REQUIRE(r_loop.has_value());
  CHECK(*r_loop == "3N3N3L");
  CHECK(d_loop.sp.begin_calls == 1);
}
