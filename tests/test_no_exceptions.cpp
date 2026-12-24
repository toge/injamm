// 例外なしスモークテスト: -fno-exceptions でビルドして動作を検証する
// (Catch2 に依存しない)
#include "injamm.hpp"
#include <glaze/glaze.hpp>

#include <cstdint>
#include <cstdio>
#include <limits>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what);
    ++failures;
  }
}

} // namespace

struct smoke_user {
  std::string name;
  int age{};
};

template <>
struct glz::meta<smoke_user> {
  static constexpr auto value = glz::object("name", &smoke_user::name, "age", &smoke_user::age);
};

struct smoke_group {
  std::string title;
  std::vector<smoke_user> users;
  bool flag{};
};

template <>
struct glz::meta<smoke_group> {
  static constexpr auto value =
      glz::object("title", &smoke_group::title, "users", &smoke_group::users, "flag", &smoke_group::flag);
};

struct smoke_min {
  long long n{};
};

template <>
struct glz::meta<smoke_min> {
  static constexpr auto value = glz::object("n", &smoke_min::n);
};

struct smoke_formats {
  int         age{};
  double      value{};
  std::string text;
  char        ch{};
};

template <>
struct glz::meta<smoke_formats> {
  static constexpr auto value =
      glz::object("age", &smoke_formats::age, "value", &smoke_formats::value, "text", &smoke_formats::text, "ch", &smoke_formats::ch);
};

int main() {
  const smoke_group data{"team", {{"Alice", 30}, {"Bob", 20}}, false};

  // NTTP コンパイル時レンダリング + glaze フィールド解決 + セクション
  {
    auto r = injamm::render<"{{title}}: {{#users}}{{name}}({{age}}){{/users}}">(data);
    check(r.has_value(), "NTTP render has_value");
    if (r.has_value()) {
      check(*r == "team: Alice(30)Bob(20)", "NTTP render value");
    }
  }

  // engine VM (compile / render)
  {
    injamm::engine<smoke_group> eng{"{{title}}/{{#users}}{{name}},{{/users}}"};
    auto r = eng.render(data);
    check(r.has_value(), "engine render has_value");
    if (r.has_value()) {
      check(*r == "team/Alice,Bob,", "engine render value");
    }
  }

  // 文字列フィルタ
  {
    auto r = injamm::render<"{{#users}}{{name | upper}},{{/users}}">(data);
    check(r.has_value(), "filter render has_value");
    if (r.has_value()) {
      check(*r == "ALICE,BOB,", "filter render value");
    }
  }

  // 逆セクション (flag は false なので描画される)
  {
    auto r = injamm::render<"{{^flag}}none{{/flag}}">(data);
    check(r.has_value(), "inverted section has_value");
    if (r.has_value()) {
      check(*r == "none", "inverted section value");
    }
  }

  // HTML エスケープあり / なし ({{{var}}})
  {
    const smoke_user esc{"<b>&", 0};
    auto e = injamm::engine<smoke_user>{"{{name}}|{{{name}}}"};
    auto r = e.render(esc);
    check(r.has_value(), "escape render has_value");
    if (r.has_value()) {
      check(*r == "&lt;b&gt;&amp;|<b>&", "escape render value");
    }
  }

  // 推定容量を超える長い変数が切り詰められないこと（監査 finding 1）
  {
    const smoke_user long_name{std::string(1000, 'x'), 0};
    auto e = injamm::engine<smoke_user>{"Value: {{name}}"};
    auto r = e.render(long_name);
    check(r.has_value(), "long value has_value");
    if (r.has_value()) check(r->size() == 1007, "long value not truncated");
  }

  // 長い特殊文字混在文字列でも SIMD 境界を跨いで正しくエスケープされること
  {
    std::string src(70, 'a');
    src[0]  = '<';
    src[16] = '&';
    src[32] = '>';
    src[69] = '\'';
    std::string out;
    out.reserve(src.size() * 6);
    check(injamm::detail::html_escape_into(out, src), "long mixed escape ok");
    std::string const expected = "&lt;" + std::string(15, 'a') + "&amp;" + std::string(15, 'a') +
                                 "&gt;" + std::string(36, 'a') + "&#x27;";
    check(out == expected, "long mixed escape value");
  }

  // セクションの大量出力が切り詰められないこと
  {
    smoke_group many{"t", {}, false};
    for (int i = 0; i < 1000; ++i) many.users.push_back({"abcdefghij", i});
    auto e = injamm::engine<smoke_group>{"{{#users}}{{name}},{{/users}}"};
    auto r = e.render(many);
    check(r.has_value(), "long section has_value");
    if (r.has_value()) check(r->size() == 11000, "long section not truncated");
  }

  // 不正フォーマットは abort せず invalid_format を返す
  {
    auto r = injamm::render<"{{age | format(\"q\")}}">(smoke_user{"x", 30});
    check(!r.has_value() && r.error().ec == injamm::error_code::invalid_format,
          "invalid format returns invalid_format");
  }
  {
    auto r = injamm::render<"{{age | format(\".2c\")}}">(smoke_user{"x", 30});
    check(!r.has_value() && r.error().ec == injamm::error_code::invalid_format,
          "integer precision with c returns invalid_format");
  }
  {
    auto r = injamm::render<"{{name | format(\"05\")}}">(smoke_user{"x", 30});
    check(!r.has_value() && r.error().ec == injamm::error_code::invalid_format,
          "string zero-prefixed width returns invalid_format");
  }
  {
    auto r = injamm::render<"{{age | format(\"005d\")}}">(smoke_user{"x", 30});
    check(!r.has_value() && r.error().ec == injamm::error_code::invalid_format,
          "integer leading-zero width returns invalid_format");
  }
  {
    auto r = injamm::render<"{{age | format(\"n\")}}">(smoke_user{"x", 30});
    check(!r.has_value() && r.error().ec == injamm::error_code::invalid_format,
          "unsupported integer type n returns invalid_format");
  }
  {
    auto r = injamm::render<"{{name | format(\"L\")}}">(smoke_user{"x", 30});
    check(!r.has_value() && r.error().ec == injamm::error_code::invalid_format,
          "string L option returns invalid_format");
  }
  {
    auto r = injamm::render<"{{age | format(\"05d\")}}">(smoke_user{"x", 30});
    check(r.has_value() && *r == "00030", "valid integer format");
  }
  {
    auto r = injamm::render<"{{name | format(\".2\")}}">(smoke_user{"team", 30});
    check(r.has_value() && *r == "te", "valid string precision format");
  }
  {
    auto r = injamm::render<"{{name | format(\"s\")}}">(smoke_user{"team", 30});
    check(r.has_value() && *r == "team", "valid string s format");
  }
  {
    auto r = injamm::render<"{{age | format(\"005\")}}">(smoke_user{"x", 30});
    check(!r.has_value() && r.error().ec == injamm::error_code::invalid_format,
          "integer leading-zero zerofill width returns invalid_format");
  }
  {
    // 整数 c 指定は char 範囲外で invalid_format（abort しない）
    auto r = injamm::render<"{{age | format(\"c\")}}">(smoke_user{"x", 300});
    check(!r.has_value() && r.error().ec == injamm::error_code::invalid_format,
          "out-of-range integer c returns invalid_format");
    auto ok = injamm::render<"{{age | format(\"c\")}}">(smoke_user{"x", 65});
    check(ok.has_value() && *ok == "A", "in-range integer c format");
  }
  {
    smoke_formats data{300, 1.23, "team", 'a'};
    {
      auto r = injamm::render<"{{ch | format(\"+\")}}">(data);
      check(!r.has_value() && r.error().ec == injamm::error_code::invalid_format,
            "char sign returns invalid_format");
    }
    {
      auto r = injamm::render<"{{ch | format(\"#\")}}">(data);
      check(!r.has_value() && r.error().ec == injamm::error_code::invalid_format,
            "char alt returns invalid_format");
    }
    {
      auto r = injamm::render<"{{ch | format(\"05c\")}}">(data);
      check(!r.has_value() && r.error().ec == injamm::error_code::invalid_format,
            "char zero flag with c returns invalid_format");
    }
    {
      auto r = injamm::render<"{{ch | format(\"05\")}}">(data);
      check(!r.has_value() && r.error().ec == injamm::error_code::invalid_format,
            "char zero-prefixed width returns invalid_format");
    }
    {
      auto r = injamm::render<"{{ch | format(\"c\")}}">(data);
      check(r.has_value() && *r == "a", "char c format");
    }
    {
      auto r = injamm::render<"{{ch | format(\"d\")}}">(data);
      check(r.has_value() && *r == "97", "char d format");
    }
    {
      auto r = injamm::render<"{{value | format(\".2f\")}}">(data);
      check(r.has_value() && *r == "1.23", "valid double format");
    }
    {
      auto r = injamm::render<"{{value | format(\".000002f\")}}">(data);
      check(r.has_value() && *r == "1.23", "precision leading zeros format");
    }
    {
      auto r = injamm::render<"{{value | format(\"n\")}}">(data);
      check(!r.has_value() && r.error().ec == injamm::error_code::invalid_format,
            "invalid double type returns invalid_format");
    }
    {
      auto r = injamm::render<"{{text | format(\".000000\")}}">(data);
      check(r.has_value() && r->empty(), "string precision leading zeros format");
    }
    {
      // int の c に sign/#/0 は標準文法で不正
      auto ri = injamm::render<"{{age | format(\"+c\")}}">(smoke_formats{65, 0.0, "", 'a'});
      check(!ri.has_value() && ri.error().ec == injamm::error_code::invalid_format,
            "int c with sign returns invalid_format");
      auto ra = injamm::render<"{{age | format(\"#c\")}}">(smoke_formats{65, 0.0, "", 'a'});
      check(!ra.has_value() && ra.error().ec == injamm::error_code::invalid_format,
            "int c with alt returns invalid_format");
      auto rz = injamm::render<"{{age | format(\"05c\")}}">(smoke_formats{65, 0.0, "", 'a'});
      check(!rz.has_value() && rz.error().ec == injamm::error_code::invalid_format,
            "int c with zero flag returns invalid_format");
    }
  }

  // bin フィルタが LLONG_MIN を変換できること
  {
    auto r = injamm::render<"{{n | bin}}">(smoke_min{std::numeric_limits<long long>::min()});
    const std::string expected = "-1000000000000000000000000000000000000000000000000000000000000000";
    check(r.has_value() && *r == expected, "bin LLONG_MIN");
  }

  // span ベースのバイトコード保存 / 読み込み
  {
    injamm::engine<smoke_group> eng{"{{#users}}{{name}},{{/users}}"};
    std::vector<std::uint8_t> buf;
    auto ec = injamm::save_bytecode(eng.get_bytecode(), buf);
    check(ec == injamm::error_code::none, "save_bytecode span");
    auto loaded = injamm::load_bytecode<smoke_group>(std::span<const std::uint8_t>(buf));
    check(loaded.has_value(), "load_bytecode span");
    if (loaded.has_value()) {
      injamm::engine<smoke_group> eng2{std::move(*loaded)};
      auto r = eng2.render(data);
      check(r.has_value(), "render loaded bytecode has_value");
      if (r.has_value()) {
        check(*r == "Alice,Bob,", "render loaded bytecode value");
      }
    }
  }

  if (failures == 0) {
    std::printf("no_exceptions smoke: all checks passed\n");
    return 0;
  }
    std::printf("no_exceptions smoke: %d checks failed\n", failures);
  return 1;
}
