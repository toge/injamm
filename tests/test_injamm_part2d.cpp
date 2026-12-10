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

TEST_CASE("nttp selected partial render with callback_sink", "[sink][partial]") {
  auto constexpr tmpl = injamm::fixed_string("{{#partialdef name}}{{name}}{{/partialdef}}"
                                             "{{#partialdef card}}{{#partial name}}:{{age}}/{{/partialdef}}");
  BcPartialUser user{"Bob", 25};

  auto expected = injamm::render_partial<tmpl, "card">(user);
  REQUIRE(expected);

  std::string           collected;
  injamm::callback_sink sink([&](std::string_view sv) { collected.append(sv.data(), sv.size()); }, 3);
  auto                  r = injamm::render_partial<tmpl, "card">(user, sink);
  REQUIRE(r);
  sink.flush();
  CHECK(collected == *expected);
  CHECK(*expected == "Bob:25/");
}

TEST_CASE("getSourceLocation basic and multiline", "[error_diag]") {
  auto constexpr src = std::string_view{"line 1\nline 2 abc\r\nline 3 xyz"};

  // 1行目の先頭 (offset 0)
  auto const loc1 = injamm::getSourceLocation(src, 0);
  CHECK(loc1.line == 1);
  CHECK(loc1.column == 1);
  CHECK(loc1.line_content == "line 1");

  // 2行目の途中 (offset 8: 'line 1\n' is 7 chars, offset 8 is 'i' in 'line 2')
  auto const loc2 = injamm::getSourceLocation(src, 8);
  CHECK(loc2.line == 2);
  CHECK(loc2.column == 2);
  CHECK(loc2.line_content == "line 2 abc");

  // 3行目の先頭 (offset 19: 'line 1\nline 2 abc\r\n' is 7 + 12 = 19 chars)
  auto const loc3 = injamm::getSourceLocation(src, 19);
  CHECK(loc3.line == 3);
  CHECK(loc3.column == 1);
  CHECK(loc3.line_content == "line 3 xyz");

  // 範囲外の大きなオフセット
  auto const loc_out = injamm::getSourceLocation(src, 999);
  CHECK(loc_out.line == 3);
  CHECK(loc_out.line_content == "line 3 xyz");
}

TEST_CASE("formatError and error_ctx::format", "[error_diag]") {
  auto constexpr src = std::string_view{"Hello {{name}}\nWelcome {{missing_var}} to our site\nGoodbye!"};

  injamm::error_ctx err{.position             = 23,  // 'm' of 'missing_var' (line 2, col 9)
                        .ec                   = injamm::error_code::unknown_key,
                        .custom_error_message = "Unknown key: missing_var"};

  auto const formatted = err.format(src, "template.injamm");
  auto const expected  = "template.injamm:2:9: error: Unknown key: missing_var\n"
                         "  Welcome {{missing_var}} to our site\n"
                         "          ^\n";

  CHECK(formatted == expected);

  // ファイル名なし
  auto const formatted_no_file = injamm::formatError(src, err);
  auto const expected_no_file  = "2:9: error: Unknown key: missing_var\n"
                                 "  Welcome {{missing_var}} to our site\n"
                                 "          ^\n";
  CHECK(formatted_no_file == expected_no_file);

  // エラーなし
  injamm::error_ctx no_err{};
  CHECK(no_err.format(src) == "No error");
}

TEST_CASE("formatError integration with actual engine error", "[error_diag][engine]") {
  auto constexpr tmpl = "Title: {{name}}\nUser: {{name | unknown_filter_func}}";
  auto   eng          = injamm::engine<BcUser>(tmpl);
  BcUser data{.name = "Test", .age = 20};
  auto   res = eng.render(data);
  REQUIRE_FALSE(res.has_value());

  auto const formatted = res.error().format(tmpl, "page.html");
  CHECK(formatted.find("page.html:2:") != std::string::npos);
  CHECK(formatted.find("User: {{name | unknown_filter_func}}") != std::string::npos);
  CHECK(formatted.find('^') != std::string::npos);
}

// ============================================================================
// 親スタック解決（Mustache 互換フォールバック）のテスト
// ============================================================================





















TEST_CASE("implicit parent stack resolution", "[injamm][loop][root]") {
  PsRootData data;
  data.users.push_back({"Alice", 30});
  data.users.push_back({"Bob", 25});
  data.team.members.push_back({"Carol", 20});

  SECTION("root variable in loop (VM)") {
    auto eng = injamm::engine<PsRootData>("{{#users}}{{name}} ({{title}}){{/users}}");
    auto r   = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "Alice (Members)Bob (Members)");
  }

  SECTION("root variable in loop (NTTP)") {
    auto r = injamm::render<"{{#users}}{{name}} ({{title}}){{/users}}">(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "Alice (Members)Bob (Members)");
  }

  SECTION("nested root path in loop") {
    auto eng = injamm::engine<PsRootData>("{{#users}}{{name}} {{info.version}};{{/users}}");
    auto r   = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "Alice 1.2;Bob 1.2;");
  }

  SECTION("root variable with filter in loop") {
    auto eng = injamm::engine<PsRootData>("{{#users}}{{title | upper}}{{/users}}");
    auto r   = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "MEMBERSMEMBERS");
  }

  SECTION("root variable size in loop") {
    auto eng = injamm::engine<PsRootData>("{{#users}}{{title.size}}{{/users}}");
    auto r   = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "77");
  }

  SECTION("ancestor loop variable") {
    PsGroupData gdata;
    gdata.teams.push_back({.team_name = "Devs", .members = {{"Carol", 20}}});
    auto eng = injamm::engine<PsGroupData>("{{#teams}}{{#members}}{{name}} ({{team_name}}){{/members}}{{/teams}}");
    auto r   = eng.render(gdata);
    REQUIRE(r.has_value());
    REQUIRE(*r == "Carol (Devs)");
  }

  SECTION("element field shadows root") {
    PsShadowData sdata;
    sdata.items.push_back({});
    sdata.items.push_back({});
    auto eng = injamm::engine<PsShadowData>("{{#items}}{{title}}{{/items}}");
    auto r   = eng.render(sdata);
    REQUIRE(r.has_value());
    REQUIRE(*r == "elemelem");
  }

  SECTION("explicit root takes precedence in shadowing") {
    PsShadowData sdata;
    sdata.items.push_back({});
    auto eng = injamm::engine<PsShadowData>("{{#items}}{{root.title}}{{/items}}");
    auto r   = eng.render(sdata);
    REQUIRE(r.has_value());
    REQUIRE(*r == "root");
  }

  SECTION("unknown key still errors") {
    auto eng = injamm::engine<PsRootData>("{{#users}}{{nope}}{{/users}}");
    auto r   = eng.render(data);
    REQUIRE_FALSE(r.has_value());
    REQUIRE(r.error().ec == injamm::error_code::unknown_key);
  }

  SECTION("condition on root variable") {
    auto eng = injamm::engine<PsRootData>("{{#users}}{{#if active}}{{name}}{{/if}}{{/users}}");
    auto r   = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "AliceBob");
    data.active = 0;
    auto r2 = eng.render(data);
    REQUIRE(r2.has_value());
    REQUIRE(*r2 == "");
  }

  SECTION("comparison on root variable") {
    auto eng = injamm::engine<PsRootData>("{{#users}}{{#if active == 1}}{{name}}{{/if}}{{/users}}");
    auto r   = eng.render(data);
    REQUIRE(r.has_value());
    REQUIRE(*r == "AliceBob");
  }

  SECTION("precedence chain: element > ancestor section > root") {
    PsDeepRoot ddata;
    ddata.mids.push_back({.mid_tag = "m1", .inners = {{}, {}}});
    auto eng = injamm::engine<PsDeepRoot>("{{#mids}}{{#inners}}{{padding}}|{{mid_tag}}|{{root_tag}};{{/inners}}{{/mids}}");
    auto r   = eng.render(ddata);
    REQUIRE(r.has_value());
    REQUIRE(*r == "0|m1|root;0|m1|root;");
  }
}

// ---- Mustache / glaze 互換の不足項目 (kainjow/Mustache, glaze stencil 対照) ----













/**
 * @brief 変数値に含まれるタグ記法は再解釈しない (Mustache variables/braces 対応)
 * @details `{{te}}st` という値を描画しても `te` が変数として再評価されず、
 *          文字列がそのまま出力されることを確認する。
 */
TEST_CASE("mustache_variables_braces_no_reread", "[injamm][mustache]") {
  BcUser data{"{{te}}st", 30};
  auto   bc = injamm::engine<BcUser>("my {{name}}");
  auto   r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "my {{te}}st");
}

/**
 * @brief タグ内の前後空白を許容する (Mustache unescaped2_spaces 対応)
 * @details `{{  name  }}` や `{{   &      name  }}` のようにタグ名の前後に
 *          余分な空白があっても正しく描画されることを確認する。
 */
TEST_CASE("mustache_whitespace_inside_tags", "[injamm][mustache]") {
  BcUser data{"<b>", 30};
  auto   esc = injamm::engine<BcUser>("Hello {{  name  }}!");
  auto   r1  = esc.render(data);
  REQUIRE(r1.has_value());
  REQUIRE(*r1 == "Hello &lt;b&gt;!");

  auto raw = injamm::engine<BcUser>("Hello {{   &      name  }}");
  auto r2  = raw.render(data);
  REQUIRE(r2.has_value());
  REQUIRE(*r2 == "Hello <b>");
}

/**
 * @brief 5階層のドットチェーンを解決する (Mustache dotted_names/depth 対応)
 */
TEST_CASE("mustache_dotted_depth5", "[injamm][mustache]") {
  BcDepthRoot data{.a = {.b = {.c = {.d = {.e = {.name = "Phil"}}}}}};
  auto        bc = injamm::engine<BcDepthRoot>("\"{{a.b.c.d.e.name}}\" == \"Phil\"");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "\"Phil\" == \"Phil\"");
}

/**
 * @brief 存在しない末端キーを含むパスは空出力する (Mustache broken_chains1 対応)
 * @details トップレベルの未知キー (`{{nope}}`) は `unknown_key` エラーだが、
 *          ネストパスの末端欠落 (`{{a.b.x}}`) は Mustache と同様に空出力となる。
 */
TEST_CASE("mustache_broken_chain_empty", "[injamm][mustache]") {
  BcDepthRoot data{.a = {.b = {.c = {.d = {.e = {.name = "Phil"}}}}}};
  auto        bc = injamm::engine<BcDepthRoot>("\"{{a.b.x}}\" == \"\"");
  auto        r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "\"\" == \"\"");
}

/**
 * @brief ループ内の変数も HTML エスケープする (glaze container_iteration_with_html_escaping 対応)
 */
TEST_CASE("glaze_container_iteration_with_html_escaping", "[injamm][glaze]") {
  BcOuter data;
  data.items.push_back({"<script>alert('test')</script>"});
  auto bc = injamm::engine<BcOuter>("{{#items}}<p>{{inner}}</p>{{/items}}");
  auto r  = bc.render(data);
  REQUIRE(r.has_value());
  REQUIRE(*r == "<p>&lt;script&gt;alert(&#x27;test&#x27;)&lt;/script&gt;</p>");
}



TEST_CASE("partial cycle forms detected", "[injamm][partial][regression]") {
  {
    injamm::engine<BcUser> e("{{#partialdef a}}{{#partial a}}{{/partialdef}}{{> a}}");
    REQUIRE(e.get_bytecode().error.ec == injamm::error_code::syntax_error);
    REQUIRE(e.get_bytecode().error.custom_error_message == "circular partial reference");
  }
  {
    injamm::engine<BcUser> e("{{#partialdef a}}{{>a}}{{/partialdef}}{{>a}}");
    REQUIRE(e.get_bytecode().error.ec == injamm::error_code::syntax_error);
  }
  {
    injamm::engine<BcUser> e("{{#partialdef a local}}{{#partiallocal a}}{{/partialdef}}");
    REQUIRE(e.get_bytecode().error.ec == injamm::error_code::syntax_error);
  }
}

TEST_CASE("error position points at opening tag", "[injamm][error][regression]") {
  SECTION("unclosed section") {
    injamm::engine<BcUser> e("abcd{{#foo}}");
    REQUIRE(e.get_bytecode().error.ec == injamm::error_code::unexpected_end);
    REQUIRE(e.get_bytecode().error.position == 4);
  }
  SECTION("unclosed if") {
    injamm::engine<BcUser> e("abcd{{#if name}}");
    REQUIRE(e.get_bytecode().error.ec == injamm::error_code::unexpected_end);
    REQUIRE(e.get_bytecode().error.position == 4);
  }
  SECTION("after partialdef extraction") {
    std::string t = "0123456789{{#partialdef a}}ABCDEFGHIJ{{/partialdef}}0123456789{{#unknown}}";
    auto const expected_pos = t.find("{{#unknown}}");
    injamm::engine<BcUser> e(t);
    REQUIRE(e.get_bytecode().error.ec == injamm::error_code::unexpected_end);
    REQUIRE(e.get_bytecode().error.position == expected_pos);
  }
}

TEST_CASE("error position maps through preprocessing", "[injamm][error][regression]") {
  auto expected = [](std::string const& t) { return t.find("{{#foo}}"); };
  SECTION("bang comment") {
    std::string t = "{{! comment }}abcd{{#foo}}";
    injamm::engine<BcUser> e(t);
    REQUIRE(e.get_bytecode().error.ec == injamm::error_code::unexpected_end);
    REQUIRE(e.get_bytecode().error.position == expected(t));
  }
  SECTION("brace comment") {
    std::string t = "{# comment #}abcd{{#foo}}";
    injamm::engine<BcUser> e(t);
    REQUIRE(e.get_bytecode().error.position == expected(t));
  }
  SECTION("tag trim") {
    std::string t = "{{ name }}abcd{{#foo}}";
    injamm::engine<BcUser> e(t);
    REQUIRE(e.get_bytecode().error.position == expected(t));
  }
  SECTION("exists rewrite") {
    std::string t = "{{#exists name}}x{{/exists}}abcd{{#foo}}";
    injamm::engine<BcUser> e(t);
    REQUIRE(e.get_bytecode().error.position == expected(t));
  }
  SECTION("@var expansion") {
    std::string t = "{{@var(v)}}abcd{{#foo}}";
    std::unordered_map<std::string, std::string> consts{{"v", "XYZ"}};
    injamm::engine<BcUser> e(t, consts);
    REQUIRE(e.get_bytecode().error.position == expected(t));
  }
  SECTION("partial body comment") {
    std::string t = "{{#partialdef p}}{{! c }}X{{#foo}}{{/partialdef}}{{#partial p}}";
    injamm::engine<BcUser> e(t);
    REQUIRE(e.get_bytecode().error.position == t.find("{{#foo}}"));
  }
}

TEST_CASE("@var error position is absolute", "[injamm][error][regression]") {
  std::unordered_map<std::string, std::string> consts{};
  injamm::engine<BcUser> e("1234{{@var(missing)}}", consts);
  REQUIRE(e.get_bytecode().error.ec == injamm::error_code::unknown_key);
  REQUIRE(e.get_bytecode().error.position == 6);
}
