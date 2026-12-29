#include "injamm.hpp"
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>
#include <vector>

struct NestedIterReflect {
  using value_type = std::string;
  std::vector<std::string> elems{"a", "b"};
  std::string              label{"lbl"};
  auto                     begin() const { return elems.begin(); }
  auto                     end() const { return elems.end(); }
};
template <>
struct glz::meta<NestedIterReflect> {
  static constexpr auto value = glz::object("elems", &NestedIterReflect::elems, "label", &NestedIterReflect::label);
};

struct NestedVecReflect {
  using value_type = std::string;
  std::vector<std::string> elems{"x", "y"};
  std::string              label{"vec"};
  auto                     begin() const { return elems.begin(); }
  auto                     end() const { return elems.end(); }
  auto                     size() const { return elems.size(); }
  bool                     empty() const { return elems.empty(); }
  auto const&              operator[](std::size_t i) const { return elems[i]; }
};
template <>
struct glz::meta<NestedVecReflect> {
  static constexpr auto value = glz::object("elems", &NestedVecReflect::elems, "label", &NestedVecReflect::label);
};

struct NestedForwardRoot {
  NestedIterReflect iter;
  NestedVecReflect  vec;
  std::string       title{"T"};
};
template <>
struct glz::meta<NestedForwardRoot> {
  static constexpr auto value = glz::object("iter", &NestedForwardRoot::iter, "vec", &NestedForwardRoot::vec, "title", &NestedForwardRoot::title);
};

struct NestedOrderMeta {
  std::string code{"C1"};
};
template <>
struct glz::meta<NestedOrderMeta> {
  static constexpr auto value = glz::object("code", &NestedOrderMeta::code);
};

struct NestedOrderUser {
  std::string     name{"Alice"};
  NestedOrderMeta meta;
};
template <>
struct glz::meta<NestedOrderUser> {
  static constexpr auto value = glz::object("name", &NestedOrderUser::name, "meta", &NestedOrderUser::meta);
};

struct NestedOrder {
  NestedOrderUser user;
  int             total{42};
};
template <>
struct glz::meta<NestedOrder> {
  static constexpr auto value = glz::object("user", &NestedOrder::user, "total", &NestedOrder::total);
};

struct NestedOrdersRoot {
  std::vector<NestedOrder>       orders;
  std::vector<NestedForwardRoot> forward_orders;
};
template <>
struct glz::meta<NestedOrdersRoot> {
  static constexpr auto value = glz::object("orders", &NestedOrdersRoot::orders, "forward_orders", &NestedOrdersRoot::forward_orders);
};

namespace {

template <injamm::fixed_string Tmpl, class T>
void expect_nested_forward_iterable_parity(T const& data, std::string_view expected) {
  auto vm = injamm::engine<T>(std::string{Tmpl.data, Tmpl.size()}).render(data);
  auto ct = injamm::render<Tmpl>(data);
  REQUIRE(vm.has_value());
  REQUIRE(ct.has_value());
  CHECK(*vm == expected);
  CHECK(*ct == expected);
}

}  // namespace

TEST_CASE("nested dot path intermediate forward_iterable parity", "[injamm][ct][nested][iterable]") {
  NestedForwardRoot const root;

  expect_nested_forward_iterable_parity<"{{iter.label}}">(root, "lbl");
  expect_nested_forward_iterable_parity<"{{vec.label}}">(root, "vec");
  expect_nested_forward_iterable_parity<"{{iter.label | upper}}">(root, "LBL");
  expect_nested_forward_iterable_parity<"{{{vec.label | upper}}}">(root, "VEC");
  expect_nested_forward_iterable_parity<"{{#if iter.label}}Y{{else}}N{{/if}}">(root, "Y");
  expect_nested_forward_iterable_parity<"{{#iter.label}}Y{{else}}N{{/iter.label}}">(root, "Y");
  expect_nested_forward_iterable_parity<"{{^iter.missing}}N{{/iter.missing}}">(root, "N");
  expect_nested_forward_iterable_parity<"{{iter.elems.size}}">(root, "2");
  expect_nested_forward_iterable_parity<"{{vec.elems.0}}">(root, "x");
  expect_nested_forward_iterable_parity<"{{iter.missing}}">(root, "");
}

TEST_CASE("nested dot path in vector section is statically unrolled", "[injamm][ct][nested][vec]") {
  NestedOrdersRoot root;
  root.orders.push_back({{"Alice", {"C1"}}, 42});
  root.orders.push_back({{"Bob", {"C2"}}, 7});

  {
    auto constexpr tmpl = injamm::fixed_string("{{#orders}}[{{user.name}}:{{user.meta.code}}:{{total}}]{{/orders}}");
    using D             = injamm::detail::nttp_render_data<tmpl, false, false, NestedOrdersRoot>;
    static_assert(injamm::detail::ct_is_hybrid_eligible(D::ct_bc));
    static_assert(injamm::detail::ct_is_unrollable_vec_section<D, NestedOrdersRoot, 0>());
    static_assert(injamm::detail::ct_can_hybrid_nttp<D, NestedOrdersRoot>());
    static_assert(!injamm::detail::ct_hybrid_needs_vm<D, NestedOrdersRoot>());
    expect_nested_forward_iterable_parity<"{{#orders}}[{{user.name}}:{{user.meta.code}}:{{total}}]{{/orders}}">(root, "[Alice:C1:42][Bob:C2:7]");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{#orders}}{{user.name}}/{{user.meta.code}}/{{total}};{{/orders}}");
    using D             = injamm::detail::nttp_render_data<tmpl, false, false, NestedOrdersRoot>;
    static_assert(injamm::detail::ct_is_unrollable_vec_section<D, NestedOrdersRoot, 0>());
    expect_nested_forward_iterable_parity<"{{#orders}}{{user.name}}/{{user.meta.code}}/{{total}};{{/orders}}">(root, "Alice/C1/42;Bob/C2/7;");
  }
  {
    auto constexpr tmpl = injamm::fixed_string("{{#orders}}{{{user.name}}}|{{{user.meta.code}}}|{{total}}{{/orders}}");
    using D             = injamm::detail::nttp_render_data<tmpl, false, false, NestedOrdersRoot>;
    static_assert(injamm::detail::ct_is_unrollable_vec_section<D, NestedOrdersRoot, 0>());
    expect_nested_forward_iterable_parity<"{{#orders}}{{{user.name}}}|{{{user.meta.code}}}|{{total}}{{/orders}}">(root, "Alice|C1|42Bob|C2|7");
  }
}

TEST_CASE("vector section nested path falls back to VM for forward_iterable intermediate", "[injamm][ct][nested][vec]") {
  NestedOrdersRoot root;
  root.forward_orders.emplace_back();
  auto constexpr tmpl = injamm::fixed_string("{{#forward_orders}}{{iter.label}}{{/forward_orders}}");
  using D             = injamm::detail::nttp_render_data<tmpl, false, false, NestedOrdersRoot>;
  static_assert(injamm::detail::ct_is_hybrid_eligible(D::ct_bc));
  static_assert(!injamm::detail::ct_is_unrollable_vec_section<D, NestedOrdersRoot, 0>());
  static_assert(!injamm::detail::ct_can_hybrid_nttp<D, NestedOrdersRoot>());
  expect_nested_forward_iterable_parity<"{{#forward_orders}}{{iter.label}}{{/forward_orders}}">(root, "lbl");
}

TEST_CASE("nested dot path root forward_iterable guard parity", "[injamm][ct][nested][iterable]") {
  NestedIterReflect const iter;
  NestedVecReflect const  vec;
  expect_nested_forward_iterable_parity<"{{label}}">(iter, "");
  expect_nested_forward_iterable_parity<"{{elems}}">(iter, "");
  expect_nested_forward_iterable_parity<"{{label}}">(vec, "");
  expect_nested_forward_iterable_parity<"{{elems}}">(vec, "");
}
