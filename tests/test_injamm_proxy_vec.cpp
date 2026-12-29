#include "injamm.hpp"
#include <catch2/catch_test_macros.hpp>
#include <glaze/glaze.hpp>
#include <vector>

/** @brief vector セクション要素がプロキシ参照（value_type へ暗黙変換）を返すコンテナ */
struct ProxyIntRef {
  std::vector<int> const* data = nullptr;
  std::size_t             idx  = 0;
                          operator int() const { return (*data)[idx]; }
};

struct ProxyIntVec {
  using value_type = int;
  std::vector<int> data{1, 2, 3};
  std::size_t      size() const noexcept { return data.size(); }
  bool             empty() const noexcept { return data.empty(); }
  ProxyIntRef      operator[](std::size_t i) const noexcept { return {&data, i}; }
  auto             begin() const noexcept { return data.begin(); }
  auto             end() const noexcept { return data.end(); }
};

struct ProxyRoot {
  ProxyIntVec nums;
};

template <>
struct glz::meta<ProxyRoot> {
  static constexpr auto value = glz::object("nums", &ProxyRoot::nums);
};

/** @brief 一時オブジェクト破棄時に値を汚染し、ダングリング参照を決定的に検出する要素型 */
struct ProxyRangeItem {
  int value        = 0;
  ProxyRangeItem() = default;
  explicit ProxyRangeItem(int v) : value(v) {}
  ProxyRangeItem(ProxyRangeItem const&)            = default;
  ProxyRangeItem(ProxyRangeItem&&)                 = default;
  ProxyRangeItem& operator=(ProxyRangeItem const&) = default;
  ProxyRangeItem& operator=(ProxyRangeItem&&)      = default;
  ~ProxyRangeItem() { value = -999; }
};
template <>
struct glz::meta<ProxyRangeItem> {
  static constexpr auto value = glz::object("value", &ProxyRangeItem::value);
};

struct ProxyRangeItemRef {
  ProxyRangeItem const* ptr = nullptr;
                        operator ProxyRangeItem() const { return *ptr; }
};

/** @brief set_like に分類されるプロキシ参照レンジ（rbegin/rend なし: reverse は temp 経路） */
struct ProxyRangeSet {
  using value_type = ProxyRangeItem;
  std::vector<ProxyRangeItem> data{ProxyRangeItem{1}, ProxyRangeItem{2}, ProxyRangeItem{3}};
  std::size_t                 size() const noexcept { return data.size(); }
  bool                        empty() const noexcept { return data.empty(); }
  struct iterator {
    std::vector<ProxyRangeItem>::const_iterator it;
    ProxyRangeItemRef                           operator*() const { return ProxyRangeItemRef{&*it}; }
    iterator&                                   operator++() {
      ++it;
      return *this;
    }
    bool operator!=(iterator const& o) const { return it != o.it; }
  };
  iterator begin() const { return {data.begin()}; }
  iterator end() const { return {data.end()}; }
};

/** @brief set_like + rbegin/rend を持つプロキシ参照レンジ（reverse の rbegin 経路） */
struct ProxyRangeRevSet : ProxyRangeSet {
  struct rev_iterator {
    ProxyRangeSet const* c;
    std::size_t          idx;
    ProxyRangeItemRef    operator*() const { return ProxyRangeItemRef{&c->data[idx]}; }
    rev_iterator&        operator++() {
      if (idx == 0)
        idx = std::size_t(-1);
      else
        --idx;
      return *this;
    }
    bool operator!=(rev_iterator const& o) const { return idx != o.idx; }
  };
  rev_iterator rbegin() const { return {this, data.size() - 1}; }
  rev_iterator rend() const { return {this, std::size_t(-1)}; }
};

/** @brief forward_iterable に分類されるプロキシ参照レンジ */
struct ProxyRangeForward {
  using value_type = ProxyRangeItem;
  std::vector<ProxyRangeItem> data{ProxyRangeItem{4}, ProxyRangeItem{5}, ProxyRangeItem{6}};
  struct iterator {
    std::vector<ProxyRangeItem>::const_iterator it;
    ProxyRangeItemRef                           operator*() const { return ProxyRangeItemRef{&*it}; }
    iterator&                                   operator++() {
      ++it;
      return *this;
    }
    bool operator!=(iterator const& o) const { return it != o.it; }
  };
  iterator begin() const { return {data.begin()}; }
  iterator end() const { return {data.end()}; }
};

struct ProxyRangeRoot {
  ProxyRangeSet     set;
  ProxyRangeRevSet  revset;
  ProxyRangeForward range;
};
template <>
struct glz::meta<ProxyRangeRoot> {
  static constexpr auto value = glz::object("set", &ProxyRangeRoot::set, "revset", &ProxyRangeRoot::revset, "range", &ProxyRangeRoot::range);
};

TEST_CASE("set_like section proxy reference element safety", "[injamm][section][proxy]") {
  ProxyRangeRoot d;
  auto           r1 = injamm::engine<ProxyRangeRoot>("{{#set}}{{value}},{{/set}}").render(d);
  REQUIRE(r1.has_value());
  CHECK(*r1 == "1,2,3,");
  auto r2 = injamm::engine<ProxyRangeRoot>("{{#set | reverse}}{{value}},{{/set}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "3,2,1,");
  auto r3 = injamm::engine<ProxyRangeRoot>("{{#set | join(\"|\")}}{{value}}{{/set}}").render(d);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "1|2|3");
  auto r4 = injamm::engine<ProxyRangeRoot>("{{#revset | reverse}}{{value}},{{/revset}}").render(d);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "3,2,1,");
  auto r5 = injamm::engine<ProxyRangeRoot>("{{#set}}{{loop.index}}:{{value}};{{/set}}").render(d);
  REQUIRE(r5.has_value());
  CHECK(*r5 == "0:1;1:2;2:3;");
}

TEST_CASE("forward_iterable section proxy reference element safety", "[injamm][section][proxy]") {
  ProxyRangeRoot d;
  auto           r1 = injamm::engine<ProxyRangeRoot>("{{#range}}{{value}},{{/range}}").render(d);
  REQUIRE(r1.has_value());
  CHECK(*r1 == "4,5,6,");
  auto r2 = injamm::engine<ProxyRangeRoot>("{{#range | reverse}}{{value}},{{/range}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "6,5,4,");
  auto r3 = injamm::engine<ProxyRangeRoot>("{{#range | join(\"|\")}}{{value}}{{/range}}").render(d);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "4|5|6");
  auto r4 = injamm::engine<ProxyRangeRoot>("{{#range | take(2)}}{{value}},{{/range}}").render(d);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "4,5,");
  auto r5 = injamm::engine<ProxyRangeRoot>("{{#range}}{{loop.index}}:{{value}};{{/range}}").render(d);
  REQUIRE(r5.has_value());
  CHECK(*r5 == "0:4;1:5;2:6;");
}

TEST_CASE("vector section proxy reference element safety", "[injamm][section][proxy]") {
  ProxyRoot d;
  auto      r1 = injamm::engine<ProxyRoot>("{{#nums}}{{this}}{{/nums}}").render(d);
  REQUIRE(r1.has_value());
  CHECK(*r1 == "123");
  auto r2 = injamm::engine<ProxyRoot>("{{#nums | join(\",\")}}{{this}}{{/nums}}").render(d);
  REQUIRE(r2.has_value());
  CHECK(*r2 == "1,2,3");
  auto r3 = injamm::engine<ProxyRoot>("{{#nums | reverse}}{{this}}{{/nums}}").render(d);
  REQUIRE(r3.has_value());
  CHECK(*r3 == "321");
  auto r4 = injamm::engine<ProxyRoot>("{{#nums}}{{loop.index}}:{{this}};{{/nums}}").render(d);
  REQUIRE(r4.has_value());
  CHECK(*r4 == "0:1;1:2;2:3;");
  auto r5 = injamm::engine<ProxyRoot>("{{#nums | take(0)}}{{this}}{{/nums}}X").render(d);
  REQUIRE(r5.has_value());
  CHECK(*r5 == "X");
}
