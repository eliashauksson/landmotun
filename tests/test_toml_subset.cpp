#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "io/toml_subset.hpp"

using Catch::Matchers::ContainsSubstring;
using lm::ConfigError;
namespace toml = lm::toml;

namespace {

// Every feature of the subset. Every value here must also be what Python's
// tomllib reads.
constexpr std::string_view valid_text = R"TOML(# comment before anything

root_int = 7
root-dash_2 = true

[ map ]   # comment after a header
	tabbed	=	1	# tabs everywhere
nospace=2
  indented = 3#comment with no space
1234 = 4

[numbers]
zero = 0
neg_zero = -0
plus = +42
grouped = 1_000_000
int_max = 9223372036854775807
int_min = -9223372036854775808
half = 0.5
neg_half = -0.5
frac_zero = 1.05
exp_zero = 1e05
exp_plus = 1E+5
exp_minus = 25e-3
tenth = 0.1
grouped_float = 1_000.000_1e1_0
neg_zero_float = -0.0
yes = true
no = false

[strings]
plain = "hello # not a comment"   # a comment
empty = ""
escapes = "a\b\t\n\f\r\"\\z"
unicode = "\u00e9 \u20AC \U0001F600 \u0041 \u0000."
raw_utf8 = "Þórsmörk	tab"

[empty_table])TOML";

template <typename T>
T get(const toml::Table& table, std::string_view key) {
    CAPTURE(table.name, key);
    const toml::Value* v = table.find(key);
    REQUIRE(v != nullptr);
    REQUIRE(std::holds_alternative<T>(v->data));
    return std::get<T>(v->data);
}

const toml::Table& table_of(const toml::Document& doc, std::string_view name) {
    CAPTURE(name);
    const toml::Table* t = doc.find(name);
    REQUIRE(t != nullptr);
    return *t;
}

void check_valid_document(const toml::Document& doc) {
    CHECK(get<std::int64_t>(doc.root, "root_int") == 7);
    CHECK(get<bool>(doc.root, "root-dash_2"));
    CHECK(doc.root.line == 0);
    REQUIRE(doc.tables.size() == 4);

    const auto& map = table_of(doc, "map");
    CHECK(map.line == 6);
    CHECK(get<std::int64_t>(map, "tabbed") == 1);
    CHECK(get<std::int64_t>(map, "nospace") == 2);
    CHECK(get<std::int64_t>(map, "indented") == 3);
    CHECK(get<std::int64_t>(map, "1234") == 4);
    CHECK(map.find("indented")->line == 9);

    const auto& n = table_of(doc, "numbers");
    CHECK(get<std::int64_t>(n, "zero") == 0);
    CHECK(get<std::int64_t>(n, "neg_zero") == 0);
    CHECK(get<std::int64_t>(n, "plus") == 42);
    CHECK(get<std::int64_t>(n, "grouped") == 1000000);
    CHECK(get<std::int64_t>(n, "int_max") == std::numeric_limits<std::int64_t>::max());
    CHECK(get<std::int64_t>(n, "int_min") == std::numeric_limits<std::int64_t>::min());
    CHECK(get<double>(n, "half") == 0.5);
    CHECK(get<double>(n, "neg_half") == -0.5);
    CHECK(get<double>(n, "frac_zero") == 1.05);
    CHECK(get<double>(n, "exp_zero") == 100000.0);
    CHECK(get<double>(n, "exp_plus") == 100000.0);
    CHECK(get<double>(n, "exp_minus") == 0.025);
    CHECK(get<double>(n, "tenth") == 0.1);
    CHECK(get<double>(n, "grouped_float") == 1000.0001e10);
    CHECK(get<double>(n, "neg_zero_float") == 0.0);
    CHECK(std::signbit(get<double>(n, "neg_zero_float")));
    CHECK(get<bool>(n, "yes"));
    CHECK_FALSE(get<bool>(n, "no"));

    const auto& s = table_of(doc, "strings");
    CHECK(get<std::string>(s, "plain") == "hello # not a comment");
    CHECK(get<std::string>(s, "empty").empty());
    CHECK(get<std::string>(s, "escapes") == "a\b\t\n\f\r\"\\z");
    // 2-, 3-, 4- and 1-byte UTF-8, then an embedded NUL.
    const std::string unicode =
        std::string("\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80 A ") + '\0' + '.';
    CHECK(get<std::string>(s, "unicode") == unicode);
    CHECK(get<std::string>(s, "raw_utf8") == "Þórsmörk\ttab");

    const auto& e = table_of(doc, "empty_table");
    CHECK(e.entries.empty());
    CHECK(e.line == 38);  // the last line, which has no line end
}

std::string with_crlf(std::string_view text) {
    std::string out;
    for (const char c : text) {
        if (c == '\n') {
            out += '\r';
        }
        out += c;
    }
    return out;
}

ConfigError error_of(std::string_view text) {
    try {
        toml::parse(text, "t.toml");
    } catch (const ConfigError& e) {
        return e;
    }
    FAIL("parse() accepted: " << text);
    throw std::logic_error("unreachable");
}

struct BadLine {
    std::string text;
    std::string message;  // expected substring
};

// Each bad line sits on line 4, after a CRLF comment, a blank line and a
// table header, and is followed by a good line.
void check_bad_lines(const std::vector<BadLine>& cases) {
    for (const BadLine& c : cases) {
        CAPTURE(c.text);
        const ConfigError e = error_of("# c\r\n\n[t]\n" + c.text + "\nlast = 1\n");
        CHECK(e.line() == 4);
        CHECK(e.source() == "t.toml");
        CHECK_THAT(e.what(), ContainsSubstring("t.toml:4: "));
        CHECK_THAT(e.what(), ContainsSubstring(c.message));
    }
}

}  // namespace

TEST_CASE("toml: a valid file", "[toml]") {
    check_valid_document(toml::parse(valid_text, "valid"));
}

TEST_CASE("toml: CRLF line ends give the same document and line numbers", "[toml]") {
    check_valid_document(toml::parse(with_crlf(valid_text) + "\r\n", "valid"));
}

TEST_CASE("toml: empty and comment-only texts", "[toml]") {
    for (const std::string_view text : {"", "\n", "\r\n\r\n", "# only", "  \t\n# a\n"}) {
        CAPTURE(text);
        const toml::Document doc = toml::parse(text, "t.toml");
        CHECK(doc.root.entries.empty());
        CHECK(doc.tables.empty());
    }
}

TEST_CASE("toml: line structure errors", "[toml]") {
    check_bad_lines({
        {"key 1", "expected '=' after key 'key'"},
        {"key", "expected '=' after key 'key'"},
        {"wi$dth = 1", "expected '=' after key 'wi'"},
        {"$key = 1", "expected a key or a table header"},
        {"= 1", "expected a key or a table header"},
        {"þ = 1", "expected a key or a table header"},
        {"key =", "missing value for key 'key'"},
        {"key =   # nothing", "missing value for key 'key'"},
        {"key = 1 2", "unexpected text after value"},
        {"key = \"a\" b", "unexpected text after value"},
        {"key = 1, other = 2", "invalid number '1,'"},
        {"a.b = 1", "dotted keys are not supported"},
        {"a . b = 1", "dotted keys are not supported"},
        {"\"a\" = 1", "quoted keys are not supported"},
        {"'a' = 1", "quoted keys are not supported"},
    });
}

TEST_CASE("toml: table header errors", "[toml]") {
    check_bad_lines({
        {"[[x]]", "arrays of tables"},
        {"[a.b]", "dotted table names are not supported"},
        {"[\"a\"]", "quoted table names are not supported"},
        {"['a']", "quoted table names are not supported"},
        {"[]", "expected a table name"},
        {"[a", "expected ']' after table name 'a'"},
        {"[a b]", "expected ']' after table name 'a'"},
        {"[a] x", "unexpected text after table header"},
        {"[a]]", "unexpected text after table header"},
    });
}

TEST_CASE("toml: number errors", "[toml]") {
    check_bad_lines({
        {"k = 01", "leading zeros"},
        {"k = -01", "leading zeros"},
        {"k = 00.5", "leading zeros"},
        {"k = 0_1", "leading zeros"},
        {"k = 1.", "a digit is required after the decimal point"},
        {"k = 1.e5", "a digit is required after the decimal point"},
        {"k = 1._5", "a digit is required after the decimal point"},
        {"k = .5", "a digit is required before the decimal point"},
        {"k = -.5", "a digit is required before the decimal point"},
        {"k = 1__0", "'_' must be between two digits"},
        {"k = 1_", "'_' must be between two digits"},
        {"k = 1_.5", "'_' must be between two digits"},
        {"k = 1.5_", "'_' must be between two digits"},
        {"k = 1e5_", "'_' must be between two digits"},
        {"k = _1", "invalid value '_1'"},
        {"k = 1e", "a digit is required in the exponent"},
        {"k = 1e+", "a digit is required in the exponent"},
        {"k = 1e_5", "a digit is required in the exponent"},
        {"k = 1.2.3", "invalid number '1.2.3'"},
        {"k = 12abc", "invalid number '12abc'"},
        {"k = ++1", "invalid value '++1'"},
        {"k = +", "invalid value '+'"},
        {"k = 9223372036854775808", "does not fit in 64 bits"},
        {"k = -9223372036854775809", "does not fit in 64 bits"},
        {"k = 1e400", "float '1e400' is out of range"},
        {"k = -1e400", "is out of range"},
        {"k = 1e-400", "is out of range"},
        {"k = 2e-324", "is out of range"},
    });
}

TEST_CASE("toml: floats at the small end of the range", "[toml]") {
    // Subnormals are kept; a zero with any exponent is zero. Values that would
    // round to zero are errors (see "toml: number errors").
    const toml::Document doc =
        toml::parse("sub = 1e-310\nmin = 5e-324\nzero = 0.0e999\n", "t.toml");
    CHECK(get<double>(doc.root, "sub") == 1e-310);
    CHECK(get<double>(doc.root, "min") == std::numeric_limits<double>::denorm_min());
    CHECK(get<double>(doc.root, "zero") == 0.0);
}

TEST_CASE("toml: unsupported values are named", "[toml]") {
    check_bad_lines({
        {"k = inf", "inf and nan are not supported"},
        {"k = -inf", "inf and nan are not supported"},
        {"k = +nan", "inf and nan are not supported"},
        {"k = 0x1F", "hexadecimal, octal and binary"},
        {"k = 0o17", "hexadecimal, octal and binary"},
        {"k = 0b11", "hexadecimal, octal and binary"},
        {"k = [1, 2]", "arrays are not supported"},
        {"k = [", "arrays are not supported"},
        {"k = { a = 1 }", "inline tables are not supported"},
        {"k = 'text'", "literal strings ('...') are not supported"},
        {"k = \"\"\"text\"\"\"", "multi-line strings are not supported"},
        {"k = '''text'''", "multi-line strings are not supported"},
        {"k = 1979-05-27", "dates and times are not supported"},
        {"k = 1979-05-27T07:32:00Z", "dates and times are not supported"},
        {"k = 1979-05-27 07:32:00", "dates and times are not supported"},
        {"k = 07:32:00", "dates and times are not supported"},
        {"k = True", "invalid value 'True'"},
        {"k = text", "invalid value 'text' (strings need double quotes)"},
    });
}

TEST_CASE("toml: string errors", "[toml]") {
    check_bad_lines({
        {"k = \"abc", "unterminated string"},
        {"k = \"", "unterminated string"},
        {"k = \"abc\\", "unterminated string"},
        {"k = \"abc\\\"", "unterminated string"},
        {"k = \"\\q\"", "invalid escape sequence"},
        {"k = \"\\x41\"", "invalid escape sequence"},
        {"k = \"\\u12\"", "needs 4 hex digits"},
        {"k = \"\\u12G4\"", "needs 4 hex digits"},
        {"k = \"\\U0001F60\"", "needs 8 hex digits"},
        {"k = \"\\uD800\"", "not a Unicode scalar value"},
        {"k = \"\\uDFFF\"", "not a Unicode scalar value"},
        {"k = \"\\U00110000\"", "not a Unicode scalar value"},
        {"k = \"\\UFFFFFFFF\"", "not a Unicode scalar value"},
    });
}

TEST_CASE("toml: duplicates and name collisions", "[toml]") {
    {
        const ConfigError e = error_of("[a]\nk = 1\n\nk = 2\n");
        CHECK(e.line() == 4);
        CHECK_THAT(e.what(), ContainsSubstring("duplicate key 'k' (first set on line 2)"));
    }
    {
        const ConfigError e = error_of("k = 1\nk = 1\n");
        CHECK(e.line() == 2);
        CHECK_THAT(e.what(), ContainsSubstring("duplicate key 'k'"));
    }
    {
        const ConfigError e = error_of("[a]\n[b]\n[ a ]\n");
        CHECK(e.line() == 3);
        CHECK_THAT(e.what(), ContainsSubstring("duplicate table [a] (first defined on line 1)"));
    }
    {
        // Invalid TOML: the root key already defines "map".
        const ConfigError e = error_of("map = 1\n# c\n[map]\n");
        CHECK(e.line() == 3);
        CHECK_THAT(e.what(), ContainsSubstring("same name as the key on line 1"));
    }
    // The same key in different tables, and a key named like a table, are fine.
    CHECK_NOTHROW(toml::parse("[a]\nk = 1\nb = 2\n[b]\nk = 1\na = 2\n", "t.toml"));
}

TEST_CASE("toml: control characters and line ends", "[toml]") {
    check_bad_lines({
        {"k = 1\rj = 2", "carriage return without a following line feed"},
        {"# a\rb", "carriage return without a following line feed"},
        {std::string("# nul ") + '\0', "control character (code 0)"},
        {"k = \"a\x01\"", "control character (code 1)"},
        {"# form feed \x0C", "control character (code 12)"},
        {"k = 1 \x7F", "control character (code 127)"},
    });
    const ConfigError e = error_of("a = 1\n\r");
    CHECK(e.line() == 2);
}

TEST_CASE("toml: byte order mark", "[toml]") {
    const ConfigError e = error_of("\xEF\xBB\xBF[a]\n");
    CHECK(e.line() == 1);
    CHECK_THAT(e.what(), ContainsSubstring("byte order mark"));
}

TEST_CASE("toml: invalid UTF-8", "[toml]") {
    // Also in comments: the whole file must be valid.
    const std::vector<std::string> bad = {
        "\x80",              // lone continuation byte
        "\xC0\xAF",          // overlong, 2 bytes
        "\xC1\xBF",          // overlong, 2 bytes
        "\xE0\x9F\xBF",      // overlong, 3 bytes
        "\xF0\x8F\xBF\xBF",  // overlong, 4 bytes
        "\xED\xA0\x80",      // surrogate U+D800
        "\xF4\x90\x80\x80",  // U+110000
        "\xF5\x80\x80\x80",  // lead byte out of range
        "\xFF",
        "\xC3",          // truncated by the line end
        "\xE2\x82",      // truncated
        "\xE2\x82 ",     // third byte not a continuation
        "\xF0\x9F\x98",  // truncated
    };
    for (std::size_t k = 0; k < bad.size(); ++k) {
        CAPTURE(k);
        const ConfigError e = error_of("a = 1\n# " + bad[k] + "\n");
        CHECK(e.line() == 2);
        CHECK_THAT(e.what(), ContainsSubstring("invalid UTF-8"));
        // Truncated at the very end of the text.
        CHECK(error_of("# " + bad[k]).line() == 1);
    }
    // The boundary values that are valid.
    for (const std::string_view good :
         {"\xC2\x80", "\xDF\xBF", "\xE0\xA0\x80", "\xED\x9F\xBF", "\xEE\x80\x80",
          "\xEF\xBF\xBF", "\xF0\x90\x80\x80", "\xF4\x8F\xBF\xBF"}) {
        CHECK_NOTHROW(toml::parse("# " + std::string(good), "t.toml"));
    }
}

TEST_CASE("toml: whole-text checks come before line parsing", "[toml]") {
    CHECK(error_of("not valid\n# \x01\n").line() == 2);
}

TEST_CASE("ConfigError: message format", "[toml]") {
    CHECK(std::string(ConfigError("a/b.toml", 12, "bad").what()) == "a/b.toml:12: bad");
    CHECK(std::string(ConfigError("a/b.toml", 0, "bad").what()) == "a/b.toml: bad");
}
