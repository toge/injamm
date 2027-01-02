/**
 * @file test_codegen_nosimd.cpp
 * @brief `--no-simd` 生成コード用ヘルパの回帰テスト
 *
 * @details INJAMM_CODEGEN_DISABLE_SIMD 時の HTML エスケープと、
 *          LLONG_MIN 境界の整数フィルタが VM と同じ結果になることを確認する。
 */

#define INJAMM_CODEGEN_DISABLE_SIMD 1
#include <injamm/codegen_helpers.hpp>

#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace {
int failures = 0;

void check(bool ok, char const* what) {
  if (!ok) {
    std::cerr << "FAIL: " << what << "\n";
    ++failures;
  }
}

struct TestSink {
  std::string s;
  void        append(std::string_view v) { s.append(v); }
  void        append(char const* p, std::size_t n) { s.append(p, n); }
};
}  // namespace

int main() {
  // append_number: Glaze 利用時は float/double を zmij で出力する（VM と同一）
  {
    std::string out;
    append_number(out, 1.5);
    check(out == "1.5", "append_number double finite");
    out.clear();
    append_number(out, 3.25f);
    check(out == "3.25", "append_number float finite");
    out.clear();
    append_number(out, 1.5L);
    check(out == "1.5", "append_number long double finite");
#if INJAMM_CODEGEN_HAS_GLAZE
    out.clear();
    append_number(out, std::numeric_limits<double>::quiet_NaN());
    check(out == "null", "append_number double nan zmij");
    out.clear();
    append_number(out, -std::numeric_limits<double>::infinity());
    check(out == "null", "append_number double -inf zmij");
    out.clear();
    append_number(out, std::numeric_limits<float>::quiet_NaN());
    check(out == "null", "append_number float nan zmij");
    out.clear();
    append_number(out, std::numeric_limits<float>::infinity());
    check(out == "null", "append_number float inf zmij");
#endif
  }

  // bool は明示バイト長で出力する
  {
    std::string out;
    append_value(out, true);
    check(out == "true", "append_value bool true");
    out.clear();
    append_value(out, false);
    check(out == "false", "append_value bool false");
    out.clear();
    html_escape_append_value(out, true);
    check(out == "true", "html_escape_append_value bool true");
  }

  // single quote は VM (escape.hpp) と同じ &#x27; で出力する
  {
    std::string out;
    html_escape_append(out, "<a b='c'>&\"</a>");
    check(out == "&lt;a b=&#x27;c&#x27;&gt;&amp;&quot;&lt;/a&gt;", "no-simd escape");
    struct CountingSink {
      std::string s;
      int         appends = 0;
      void        append(char const* p, std::size_t n) { s.append(p, n); ++appends; }
    };
    CountingSink sink;
    html_escape_append(sink, std::string_view{"plain text"});
    check(sink.s == "plain text" && sink.appends == 1, "no-simd escape bulk append");
    CountingSink mixed;
    html_escape_append(mixed, std::string_view{"a<b&c>d\"e'f"});
    check(mixed.s == "a&lt;b&amp;c&gt;d&quot;e&#x27;f", "no-simd escape mixed");
  }

  // no-simd 時の upper / lower スカラーフォールバック（非 ASCII と境界長を含む）
  {
    std::string s = "abcdefghijklmnopqrstuvwxyz0123456789-ABCDEFGHIJKLMNOPQRSTUVWXYZ!~\x80\xC1\xE1";
    filter_to_upper(s);
    check(s == "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-ABCDEFGHIJKLMNOPQRSTUVWXYZ!~\x80\xC1\xE1", "no-simd upper");
    filter_to_lower(s);
    check(s == "abcdefghijklmnopqrstuvwxyz0123456789-abcdefghijklmnopqrstuvwxyz!~\x80\xC1\xE1", "no-simd lower");
  }

  // LLONG_MIN の mod / div / bin
  {
    std::string s = "-9223372036854775808";
    auto        r = filter_int_mod(s, -1);
    check(r.has_value() && s == "0", "mod LLONG_MIN");
  }
  {
    std::string s = "9223372036854775807";
    filter_int_add(s, 1);
    check(s == "9223372036854775807", "add LLONG_MAX saturates");
  }
  {
    std::string s = "-9223372036854775808";
    filter_int_add(s, -1);
    check(s == "-9223372036854775808", "add LLONG_MIN saturates");
  }
  {
    std::string s = "-9223372036854775808";
    filter_int_sub(s, 1);
    check(s == "-9223372036854775808", "sub LLONG_MIN saturates");
  }
  {
    std::string s = "9223372036854775807";
    filter_int_sub(s, -1);
    check(s == "9223372036854775807", "sub LLONG_MAX saturates");
  }
  {
    std::string s = "9223372036854775807";
    filter_int_mul(s, 2);
    check(s == "9223372036854775807", "mul LLONG_MAX saturates");
  }
  {
    std::string s = "-9223372036854775808";
    filter_int_mul(s, 2);
    check(s == "-9223372036854775808", "mul LLONG_MIN saturates");
  }
  {
    std::string s = "-9223372036854775808";
    filter_int_mul(s, -1);
    check(s == "9223372036854775807", "mul LLONG_MIN by -1 saturates");
  }
  {
    std::string s = "-9223372036854775808";
    auto        r = filter_int_div(s, -1);
    check(r.has_value() && s == "9223372036854775808", "div LLONG_MIN");
  }
  {
    std::string s = "42";
    auto        r = filter_int_mod(s, 0);
    check(!r && r.error().ec == injamm::error_code::division_by_zero && s == "42", "mod zero returns division_by_zero");
    std::string ns = "not-a-number";
    auto        rn = filter_int_mod(ns, 0);
    check(rn.has_value() && ns == "not-a-number", "mod zero on non-number keeps value");
  }
  {
    std::string s = "42";
    auto        r = filter_int_div(s, 0);
    check(!r && r.error().ec == injamm::error_code::division_by_zero && s == "42", "div zero returns division_by_zero");
    std::string ns = "not-a-number";
    auto        rn = filter_int_div(ns, 0);
    check(!rn && rn.error().ec == injamm::error_code::division_by_zero, "div zero on non-number also errors");
  }
  {
    std::string s = "-9223372036854775808";
    filter_int_bin(s);
    check(s == "-1000000000000000000000000000000000000000000000000000000000000000", "bin LLONG_MIN");
  }

  // neg / mod / numify / zerofill: LLONG_MIN・-0.0・長大 zerofill 幅
  {
    std::string s = "-9223372036854775808";
    filter_int_neg(s);
    check(s == "9223372036854775808", "neg LLONG_MIN");
    std::string p = "42";
    filter_int_neg(p);
    check(p == "-42", "neg positive");
    std::string z = "0";
    filter_int_neg(z);
    check(z == "-0", "neg zero");
    std::string nz = "-0.0";
    filter_int_neg(nz);
    check(nz == "0", "neg negative zero");
  }
  {
    std::string s = "123456789";
    auto        r = filter_int_mod(s, 1000);
    check(r.has_value() && s == "789", "mod value");
  }
  {
    std::string i = "1234567";
    filter_int_numify(i);
    check(i == "1,234,567", "numify integer");
    std::string n = "-1234567";
    filter_int_numify(n);
    check(n == "-1,234,567", "numify negative integer");
    std::string f = "1234567.89";
    filter_int_numify(f);
    check(f == "1,234,567.89", "numify float");
    std::string nz = "-0.0";
    filter_int_numify(nz);
    check(nz == "0", "numify negative zero");
    std::string mn = "-9223372036854775808";
    filter_int_numify(mn);
    check(mn == "-9,223,372,036,854,775,808", "numify LLONG_MIN");
  }
  {
    std::string s = "-42";
    filter_int_zerofill(s, 6);
    check(s == "-00042", "zerofill negative");
    std::string smin = "-9223372036854775808";
    filter_int_zerofill(smin, 25);
    check(smin == "-000009223372036854775808", "zerofill LLONG_MIN");
  }

  // pluralize: 小数・末尾ゴミを 1 と誤判定しない
  {
    std::string s = "1.5";
    filter_pluralize(s, "item", "items");
    check(s == "items", "pluralize decimal");
  }
  {
    std::string s = "1abc";
    filter_pluralize(s, "item", "items");
    check(s == "1abc", "pluralize trailing garbage");
  }
  {
    std::string s = "1";
    filter_pluralize(s, "item", "items");
    check(s == "item", "pluralize integer one");
  }
  {
    std::string s = "1.0";
    filter_pluralize(s, "item", "items");
    check(s == "item", "pluralize decimal one");
  }
  {
    std::string inf = "inf";
    filter_pluralize(inf, "item", "items");
    check(inf == "inf", "pluralize inf unchanged");
    std::string nan = "nan";
    filter_pluralize(nan, "item", "items");
    check(nan == "nan", "pluralize nan unchanged");
  }

  // int_filter eq: double 比較パスと整数パス
  {
    std::string s = "1.9";
    filter_int_eq(s, 1);
    check(s == "false", "eq decimal false");
  }
  {
    std::string s = "1.0";
    filter_int_eq(s, 1);
    check(s == "true", "eq decimal true");
  }
  {
    std::string s = "1e30";
    filter_int_eq(s, 1);
    check(s == "false", "eq exponent out of long long range");
  }

  // truncate 負値は VM と同様に空文字列
  {
    std::string s = "abcdef";
    filter_truncate(s, -1);
    check(s.empty(), "truncate negative clears");
    std::string s2 = "abc";
    filter_truncate(s2, -2147483648);
    check(s2.empty(), "truncate int-min clears");
  }

  // urlencode: 変換不要時短絡、非 ASCII の %XX 変換
  {
    std::string s = "AZaz09-_.~";
    filter_urlencode(s);
    check(s == "AZaz09-_.~", "urlencode unreserved unchanged");
    std::string m = "a b/\xC3\xA9";
    filter_urlencode(m);
    check(m == "a%20b%2F%C3%A9", "urlencode mixed");
    std::string e;
    filter_urlencode(e);
    check(e.empty(), "urlencode empty");
  }

  // replace: 未出現時は無変換、old_str 空は改行置換を維持
  {
    std::string s = "abcabc";
    filter_replace(s, "x", "y");
    check(s == "abcabc", "replace no match");
    filter_replace(s, "a", "XY");
    check(s == "XYbcXYbc", "replace match");
    filter_replace(s, "bc", "");
    check(s == "XYXY", "replace delete");
    std::string nl = "a\nb\n";
    filter_replace(nl, "", "X");
    check(nl == "a b ", "replace empty old newline to space");
    std::string tail = "xaa";
    filter_replace(tail, "aa", "b");
    check(tail == "xb", "replace at tail");
  }

  // indent: 改行なし・空文字列は無変換、先頭/連続/末尾改行を維持
  {
    std::string s = "abc";
    filter_indent(s, 4);
    check(s == "abc", "indent no newline unchanged");
    std::string e;
    filter_indent(e, 4);
    check(e.empty(), "indent empty unchanged");
    std::string m = "a\nb";
    filter_indent(m, 2);
    check(m == "a\n  b", "indent newline");
    std::string t = "a\n";
    filter_indent(t, 3);
    check(t == "a\n   ", "indent trailing newline");
    std::string c = "\n\nx";
    filter_indent(c, 1);
    check(c == "\n \n x", "indent consecutive newlines");
  }

  // pad: 多文字パディングの超過切り詰めと空パディングの既定空白
  {
    std::string s = "ab";
    filter_pad(s, 5, "xy");
    check(s == "abxyx", "pad multi-byte truncates");
    std::string d = "ab";
    filter_pad(d, 5, "");
    check(d == "ab   ", "pad empty defaults to space");
    std::string no = "abcde";
    filter_pad(no, 3, "x");
    check(no == "abcde", "pad shorter width no-op");
  }

  // round / precision / pad / zerofill / left / right / center の引数上限
  {
    std::string s = "1.23";
    filter_float_round(s, 2147483647);
    check(s.size() == 32 && s.starts_with("1.2") && s.find("nan") == std::string::npos, "round huge precision clamps");
    std::string s309 = "1.23";
    filter_float_round(s309, 309);
    check(s309 == s, "round(309) clamps to 30");
    std::string s31 = "1.23";
    filter_float_round(s31, 31);
    check(s31 == s, "round(31) clamps to 30");
    std::string sneg = "1.23";
    filter_float_round(sneg, -1);
    check(sneg == "1", "round negative precision");
    std::string sbig = "1e290";
    filter_float_round(sbig, 30);
    check(sbig.size() > 300 && sbig.find("inf") == std::string::npos && sbig.ends_with(std::string(30, '0')), "round large finite value keeps finite");
    std::string sneglarge = "1e290";
    filter_float_round(sneglarge, -1);
    check(sneglarge.size() == 291 && sneglarge[0] == '1' && sneglarge.find('e') == std::string::npos, "round negative precision on large finite keeps fixed output");
  }
  {
    std::string s = "1.23";
    filter_float_precision(s, 2147483647);
    check(s.size() == 32 && s.starts_with("1.2"), "precision huge arg clamps");
    std::string sneg = "1.23";
    filter_float_precision(sneg, -1);
    check(sneg == "1", "precision negative arg clamps to 0");
    std::string sbig = "1e290";
    filter_float_precision(sbig, 30);
    check(sbig.size() > 300 && sbig.ends_with(std::string(30, '0')), "precision large finite value");
  }
  {
    std::string s = "x";
    filter_pad(s, 2147483647, " ");
    check(s.size() == 100000 && s[0] == 'x' && s[99999] == ' ', "pad huge width clamps");
    std::string sb = "x";
    filter_pad(sb, 100001, " ");
    check(sb.size() == 100000, "pad boundary clamps");
    std::string sn = "x";
    filter_pad(sn, -1, " ");
    check(sn == "x", "pad negative width no-op");
  }
  {
    std::string s = "42";
    filter_int_zerofill(s, 2147483647);
    check(s.size() == 100000 && s.starts_with('0') && s.ends_with("42"), "zerofill huge width clamps");
    std::string sb = "42";
    filter_int_zerofill(sb, 100001);
    check(sb.size() == 100000, "zerofill boundary clamps");
    std::string sn = "42";
    filter_int_zerofill(sn, -1);
    check(sn == "42", "zerofill negative width no-op");
  }
  {
    std::string sl = "x";
    filter_left(sl, 2147483647);
    check(sl.size() == 100000, "left huge width clamps");
    std::string sr = "x";
    filter_right(sr, 100001);
    check(sr.size() == 100000, "right boundary clamps");
    std::string sc = "x";
    filter_center(sc, 100001);
    check(sc.size() == 100000, "center boundary clamps");
  }
  {
    std::string sr = "x";
    filter_repeat(sr, 2147483647);
    check(sr.size() == 10000, "repeat huge count clamps");
    std::string sb = "x";
    filter_repeat(sb, 10001);
    check(sb.size() == 10000, "repeat boundary clamps");
    std::string sz = "abc";
    filter_repeat(sz, 0);
    check(sz.empty(), "repeat zero clears");
  }
  {
    std::string si = "a\nb";
    filter_indent(si, 2147483647);
    check(si == "a\n" + std::string(1000, ' ') + "b", "indent huge width clamps");
    std::string sib = "a\nb";
    filter_indent(sib, 1001);
    check(sib == "a\n" + std::string(1000, ' ') + "b", "indent boundary clamps");
  }
  {
    std::string s = "1e2";
    filter_int_eq(s, 100);
    check(s == "true", "eq exponent true");
  }
  {
    std::string s = "100";
    filter_int_eq(s, 100);
    check(s == "true", "eq integer true");
  }

  {
    check(codegen_compare(injamm::detail::bc_opcode::emit_if_lt, injamm::detail::compare_operand_kind::string_literal, std::string_view{"a"}, std::string_view{"a==b"}),
          "string literal order compare");
    check(codegen_compare(injamm::detail::bc_opcode::emit_if_gte, injamm::detail::compare_operand_kind::variable, std::string_view{"b"}, std::string_view{"a"}), "string variable order compare");
    check(!codegen_compare(injamm::detail::bc_opcode::emit_if_lte, injamm::detail::compare_operand_kind::variable, std::string_view{"b"}, std::string_view{"a"}),
          "string variable order compare false");
    check(codegen_compare(injamm::detail::bc_opcode::emit_if_eq, injamm::detail::compare_operand_kind::string_literal, std::string_view{"a\"==b"}, std::string_view{"a\"==b"}),
          "string literal escaped quote compare");
    check(codegen_compare(injamm::detail::bc_opcode::emit_if_eq, injamm::detail::compare_operand_kind::string_literal, std::string_view{"a||b"}, std::string_view{"a||b"}),
          "string literal logical-or compare");
    check(codegen_compare(injamm::detail::bc_opcode::emit_if_eq, injamm::detail::compare_operand_kind::string_literal, std::string_view{"a&&b"}, std::string_view{"a&&b"}),
          "string literal logical-and compare");
    check(codegen_compare(injamm::detail::bc_opcode::emit_if_lt, injamm::detail::compare_operand_kind::string_literal, std::string_view{"a\"==b"}, std::string_view{"a\"==z"}),
          "string literal escaped quote order");
  }

  {
    char        text[]     = "ok";
    char const* const_text = text;
    char const  raw[]      = "raw";
    static_assert(codegen_c_string_pointer_v<decltype(const_text)>);
    static_assert(codegen_c_string_pointer_v<char*>);
    static_assert(!codegen_c_string_pointer_v<decltype(raw)>);
    static_assert(codegen_unsupported_string_v<decltype(raw)>);
    static_assert(!codegen_c_string_pointer_v<volatile char*>);
    static_assert(codegen_unsupported_string_v<volatile char*>);
    std::string out;
    append_value(out, const_text);
    check(out == "ok", "const char* append");
    out.clear();
    html_escape_append_value(out, const_text);
    check(out == "ok", "const char* escape");
    check(!value_empty(const_text), "const char* nonempty");
    check(value_size(const_text) == 2, "const char* size");
  }

  {
    std::string s = "aB<>&\"'z";
    std::string out;
    codegen_append_cased<true, false>(out, s);
    check(out == "AB&lt;&gt;&amp;&quot;&#x27;Z", "cased no-simd upper escape");
    out.clear();
    codegen_append_cased<false, true>(out, std::string_view{s});
    check(out == "ab<>&\"'z", "cased no-simd lower raw");
    std::string long_s(300, 'a');
    long_s[256] = '<';
    out.clear();
    codegen_append_cased<true, false>(out, long_s);
    std::string exp(256, 'A');
    exp += "&lt;";
    exp += std::string(43, 'A');
    check(out == exp, "cased no-simd long escape");
    std::optional<std::string> empty;
    out = "X";
    codegen_append_cased<true, false>(out, empty);
    check(out == "X", "cased no-simd empty optional");
    std::string dense;
    for (int i = 0; i < 128; ++i)
      dense += "aB<>&\"'";
    std::string exp_dense;
    for (int i = 0; i < 128; ++i)
      exp_dense += "AB&lt;&gt;&amp;&quot;&#x27;";
    out.clear();
    codegen_append_cased<true, false>(out, dense);
    check(out == exp_dense, "cased no-simd dense escapes");
    TestSink sink;
    sink.s = "P";
    codegen_append_cased<true, false>(sink, std::string_view{"a<>&"});
    check(sink.s == "PA&lt;&gt;&amp;", "cased no-simd custom sink");
    TestSink raw_sink;
    raw_sink.s = "P";
    codegen_append_cased<true, true>(raw_sink, std::string_view{"a<>&"});
    check(raw_sink.s == "PA<>&", "cased no-simd custom sink raw");
    out.clear();
    codegen_append_cased<true, true>(out, true);
    check(out == "TRUE", "cased no-simd bool fallback");
    char const* cstr = nullptr;
    out              = "Z";
    codegen_append_cased<true, false>(out, cstr);
    check(out == "Z", "cased no-simd null cstr");
  }

  // 出力 std::string と入力 view が同一バッファを指す場合のエイリアスガード
  {
    std::string orig = "prefix" + std::string(300, 'a') + "Z";
    std::string out  = orig;
    out.shrink_to_fit();
    std::string exp = orig + "PREFIX" + std::string(300, 'A') + "Z";
    codegen_append_cased<true, true>(out, out);
    check(out == exp, "cased self alias raw upper");

    std::string       small_orig = "aaaaaaa<bbbbbbb";
    std::string       small_out  = small_orig;
    codegen_append_cased<true, true>(small_out, small_out);
    check(small_out == small_orig + "AAAAAAA<BBBBBBB", "cased sso alias raw upper");

    std::string       heap_orig = std::string(128, 'a') + "Z";
    std::string       heap_out  = heap_orig;
    heap_out.shrink_to_fit();
    codegen_append_cased<true, true>(heap_out, heap_out);
    check(heap_out == heap_orig + std::string(128, 'A') + "Z", "cased heap alias raw <=256 upper");

    std::string const view_base = std::string(200, 'a');
    out = view_base;
    out.shrink_to_fit();
    auto alias_view = std::string_view{out}.substr(5, 128);
    codegen_append_cased<true, true>(out, alias_view);
    check(out == view_base + std::string(128, 'A'), "cased string_view alias raw <=256");

    exp = orig + "PREFIX" + std::string(300, 'A') + "Z";
    out = orig;
    out.shrink_to_fit();
    codegen_append_cased<true, false>(out, out);
    check(out == exp, "cased self alias escaped upper");

    orig      = std::string(300, 'a');
    orig[123] = '<';
    out       = orig;
    out.shrink_to_fit();
    std::string up(300, 'A');
    up[123]         = '<';
    std::string esc = up;
    esc.replace(123, 1, "&lt;");
    codegen_append_cased<true, false>(out, out);
    check(out == orig + esc, "cased self alias escaped middle escape");

    std::string base(400, 'a');
    out = base;
    out.shrink_to_fit();
    std::string_view view(out.data(), 300);
    codegen_append_cased<true, false>(out, view);
    check(out == base + std::string(300, 'A'), "cased string_view alias escaped");

    out = std::string(300, 'A');
    out.shrink_to_fit();
    orig            = out;
    char const* ptr = out.c_str();
    codegen_append_cased<false, true>(out, ptr);
    check(out == orig + std::string(300, 'a'), "cased cstr alias raw lower");

    // <=256B の SSO / ヒープ文字列・部分 view・先頭エスケープのエイリアス
    orig = "aaaaaaa<bbbbbbb";
    out  = orig;
    codegen_append_cased<true, false>(out, out);
    check(out == orig + "AAAAAAA&lt;BBBBBBB", "cased sso alias escaped");

    orig = std::string(40, 'a') + "<" + std::string(59, 'b');
    out  = orig;
    out.shrink_to_fit();
    codegen_append_cased<true, false>(out, out);
    check(out == orig + std::string(40, 'A') + "&lt;" + std::string(59, 'B'), "cased heap alias escaped");

    orig = std::string(10, 'a') + "<" + std::string(20, 'b') + std::string(69, 'c');
    out  = orig;
    out.shrink_to_fit();
    view = std::string_view(out).substr(5, 40);
    codegen_append_cased<true, false>(out, view);
    check(out == orig + std::string(5, 'A') + "&lt;" + std::string(20, 'B') + std::string(14, 'C'), "cased short string_view alias escaped");

    orig = "<" + std::string(20, 'a');
    out  = orig;
    codegen_append_cased<true, false>(out, out);
    check(out == orig + "&lt;" + std::string(20, 'A'), "cased leading escape alias");
  }

  if (failures == 0) {
    std::cout << "codegen no-simd helper: all checks passed\n";
    return 0;
  }
  std::cerr << "codegen no-simd helper: " << failures << " checks failed\n";
  return 1;
}
