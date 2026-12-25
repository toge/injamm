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
  std::size_t size() const noexcept { return data.size(); }
  bool        empty() const noexcept { return data.empty(); }
  ProxyIntRef operator[](std::size_t i) const noexcept { return {&data, i}; }
  auto begin() const noexcept { return data.begin(); }
  auto end() const noexcept { return data.end(); }
};

struct ProxyRoot {
  ProxyIntVec nums;
};

template <>
struct glz::meta<ProxyRoot> {
  static constexpr auto value = glz::object("nums", &ProxyRoot::nums);
};

TEST_CASE("vector section proxy reference element safety", "[injamm][section][proxy]") {
  ProxyRoot d;
  auto r1 = injamm::engine<ProxyRoot>("{{#nums}}{{this}}{{/nums}}").render(d);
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
