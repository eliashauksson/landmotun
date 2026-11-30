#include "io/toml_subset.hpp"

#include <charconv>
#include <cmath>
#include <cstddef>
#include <system_error>
#include <utility>

namespace lm {

namespace {

std::string format_error(std::string_view source, int line, std::string_view message) {
    std::string out(source);
    if (line > 0) {
        out += ':';
        out += std::to_string(line);
    }
    out += ": ";
    out += message;
    return out;
}

// Locale-independent character classes (std::isdigit and friends are not).
bool is_digit(char c) { return c >= '0' && c <= '9'; }

bool is_bare_key_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || is_digit(c) || c == '_' || c == '-';
}

bool is_space(char c) { return c == ' ' || c == '\t'; }

// --- Whole-text checks ------------------------------------------------------

// Length of the well-formed UTF-8 sequence starting at text[pos] (a byte of
// 0x80 or above), or 0 if there is none. The ranges are the table of
// well-formed byte sequences in the Unicode standard: they exclude overlong
// forms, surrogates (U+D800..U+DFFF) and values above U+10FFFF.
std::size_t utf8_sequence_length(std::string_view text, std::size_t pos) {
    const auto byte = [&](std::size_t k) -> unsigned {
        return pos + k < text.size() ? static_cast<unsigned char>(text[pos + k]) : 0u;
    };
    const auto in = [](unsigned b, unsigned lo, unsigned hi) { return b >= lo && b <= hi; };

    const unsigned lead = byte(0);
    std::size_t length = 0;
    unsigned lo = 0x80;  // allowed range of the second byte
    unsigned hi = 0xBF;
    if (in(lead, 0xC2, 0xDF)) {
        length = 2;
    } else if (in(lead, 0xE0, 0xEF)) {
        length = 3;
        if (lead == 0xE0) {
            lo = 0xA0;  // below: overlong
        } else if (lead == 0xED) {
            hi = 0x9F;  // above: surrogates
        }
    } else if (in(lead, 0xF0, 0xF4)) {
        length = 4;
        if (lead == 0xF0) {
            lo = 0x90;  // below: overlong
        } else if (lead == 0xF4) {
            hi = 0x8F;  // above: beyond U+10FFFF
        }
    } else {
        return 0;  // continuation byte, 0xC0, 0xC1 or 0xF5..0xFF
    }

    if (!in(byte(1), lo, hi)) {
        return 0;
    }
    for (std::size_t k = 2; k < length; ++k) {
        if (!in(byte(k), 0x80, 0xBF)) {
            return 0;
        }
    }
    return length;
}

void check_text(std::string_view text, std::string_view source) {
    if (text.starts_with("\xEF\xBB\xBF")) {
        throw ConfigError(source, 1, "a byte order mark is not supported");
    }
    int line = 1;
    std::size_t pos = 0;
    while (pos < text.size()) {
        const auto b = static_cast<unsigned char>(text[pos]);
        if (b >= 0x80) {
            const std::size_t length = utf8_sequence_length(text, pos);
            if (length == 0) {
                throw ConfigError(source, line, "invalid UTF-8");
            }
            pos += length;
            continue;
        }
        if (b == '\n') {
            ++line;
        } else if (b == '\r') {
            if (pos + 1 >= text.size() || text[pos + 1] != '\n') {
                throw ConfigError(source, line, "carriage return without a following line feed");
            }
        } else if ((b < 0x20 && b != '\t') || b == 0x7F) {
            throw ConfigError(source, line,
                              "control character (code " + std::to_string(b) + ") is not allowed");
        }
        ++pos;
    }
}

// --- Numbers ----------------------------------------------------------------

// Consumes digit ( '_'? digit )* starting at s[pos], which must be a digit.
// Returns false if an underscore is not between two digits.
bool scan_digits(std::string_view s, std::size_t& pos) {
    ++pos;
    while (pos < s.size()) {
        if (is_digit(s[pos])) {
            ++pos;
        } else if (s[pos] == '_') {
            if (pos + 1 >= s.size() || !is_digit(s[pos + 1])) {
                return false;
            }
            pos += 2;
        } else {
            break;
        }
    }
    return true;
}

// YYYY-MM-DD... or HH:MM..., enough to name the feature in the error.
bool looks_like_date_or_time(std::string_view s) {
    const auto digits = [&](std::size_t from, std::size_t count) {
        if (from + count > s.size()) {
            return false;
        }
        for (std::size_t k = from; k < from + count; ++k) {
            if (!is_digit(s[k])) {
                return false;
            }
        }
        return true;
    };
    const bool date = digits(0, 4) && s.size() >= 10 && s[4] == '-' && digits(5, 2) &&
                      s[7] == '-' && digits(8, 2);
    const bool time = digits(0, 2) && s.size() >= 5 && s[2] == ':' && digits(3, 2);
    return date || time;
}

// --- One line ---------------------------------------------------------------

class LineParser {
public:
    LineParser(std::string_view text, std::string_view source, int line)
        : text_(text), source_(source), line_(line) {}

    // Parses the line into doc. Keys go into the last table, or the root table
    // before the first header.
    void parse_into(toml::Document& doc) {
        skip_space();
        if (at_end() || peek() == '#') {
            return;
        }
        if (peek() == '[') {
            parse_header(doc);
        } else {
            parse_key_value(doc.tables.empty() ? doc.root : doc.tables.back());
        }
    }

private:
    [[noreturn]] void fail(const std::string& message) const {
        throw ConfigError(source_, line_, message);
    }

    bool at_end() const { return pos_ >= text_.size(); }
    // '\0' at the end of the line; check_text rules out a real NUL.
    char peek() const { return at_end() ? '\0' : text_[pos_]; }
    bool starts_with(std::string_view prefix) const {
        return text_.substr(pos_).starts_with(prefix);
    }

    void skip_space() {
        while (is_space(peek())) {
            ++pos_;
        }
    }

    // Only whitespace and a comment may remain.
    void expect_line_end(const char* after) {
        skip_space();
        if (!at_end() && peek() != '#') {
            fail(std::string("unexpected text after ") + after);
        }
    }

    std::string read_bare_word() {
        const std::size_t start = pos_;
        while (is_bare_key_char(peek())) {
            ++pos_;
        }
        return std::string(text_.substr(start, pos_ - start));
    }

    void parse_header(toml::Document& doc) {
        ++pos_;  // '['
        if (peek() == '[') {
            fail("arrays of tables ([[...]]) are not supported");
        }
        skip_space();
        if (peek() == '"' || peek() == '\'') {
            fail("quoted table names are not supported");
        }
        const std::string name = read_bare_word();
        if (name.empty()) {
            fail("expected a table name after '['");
        }
        skip_space();
        if (peek() == '.') {
            fail("dotted table names are not supported");
        }
        if (peek() != ']') {
            fail("expected ']' after table name '" + name + "'");
        }
        ++pos_;
        expect_line_end("table header");

        if (const toml::Table* earlier = doc.find(name)) {
            fail("duplicate table [" + name + "] (first defined on line " +
                 std::to_string(earlier->line) + ")");
        }
        if (const toml::Value* key = doc.root.find(name)) {
            fail("table [" + name + "] has the same name as the key on line " +
                 std::to_string(key->line));
        }
        doc.tables.push_back(toml::Table{name, line_, {}});
    }

    void parse_key_value(toml::Table& table) {
        if (peek() == '"' || peek() == '\'') {
            fail("quoted keys are not supported");
        }
        const std::string key = read_bare_word();
        if (key.empty()) {
            fail("expected a key or a table header");
        }
        skip_space();
        if (peek() == '.') {
            fail("dotted keys are not supported");
        }
        if (peek() != '=') {
            fail("expected '=' after key '" + key + "'");
        }
        ++pos_;
        skip_space();
        if (at_end() || peek() == '#') {
            fail("missing value for key '" + key + "'");
        }
        toml::Value value = parse_value();
        expect_line_end("value");

        if (const toml::Value* earlier = table.find(key)) {
            fail("duplicate key '" + key + "' (first set on line " +
                 std::to_string(earlier->line) + ")");
        }
        table.entries.push_back(toml::Entry{key, std::move(value)});
    }

    toml::Value parse_value() {
        if (starts_with("\"\"\"") || starts_with("'''")) {
            fail("multi-line strings are not supported");
        }
        switch (peek()) {
            case '"':
                return toml::Value{parse_basic_string(), line_};
            case '\'':
                fail("literal strings ('...') are not supported; use \"...\"");
            case '[':
                fail("arrays are not supported");
            case '{':
                fail("inline tables are not supported");
            default:
                break;
        }
        // Everything else is a single word, ending at a space or a comment.
        const std::size_t start = pos_;
        while (!at_end() && !is_space(peek()) && peek() != '#') {
            ++pos_;
        }
        return parse_word(text_.substr(start, pos_ - start));
    }

    toml::Value parse_word(std::string_view word) {
        if (word == "true") {
            return toml::Value{true, line_};
        }
        if (word == "false") {
            return toml::Value{false, line_};
        }
        if (looks_like_date_or_time(word)) {
            fail("dates and times are not supported");
        }

        const std::string quoted = "'" + std::string(word) + "'";
        std::string_view body = word;
        if (!body.empty() && (body.front() == '+' || body.front() == '-')) {
            body.remove_prefix(1);
        }
        if (body == "inf" || body == "nan") {
            fail("inf and nan are not supported");
        }
        if (body.starts_with("0x") || body.starts_with("0o") || body.starts_with("0b")) {
            fail("hexadecimal, octal and binary integers are not supported");
        }
        if (body.size() >= 2 && body[0] == '.' && is_digit(body[1])) {
            fail("invalid number " + quoted + ": a digit is required before the decimal point");
        }
        if (body.empty() || !is_digit(body.front())) {
            fail("invalid value " + quoted + " (strings need double quotes)");
        }

        // Check the TOML grammar here: std::from_chars on its own would also
        // accept forms such as "1.", "01" and "00.5".
        const std::string bad_underscore =
            "invalid number " + quoted + ": '_' must be between two digits";
        std::size_t pos = 0;
        bool is_float = false;

        if (body.size() >= 2 && body[0] == '0' && (is_digit(body[1]) || body[1] == '_')) {
            fail("invalid number " + quoted + ": leading zeros are not allowed");
        }
        if (!scan_digits(body, pos)) {
            fail(bad_underscore);
        }
        if (pos < body.size() && body[pos] == '.') {
            is_float = true;
            ++pos;
            if (pos >= body.size() || !is_digit(body[pos])) {
                fail("invalid number " + quoted + ": a digit is required after the decimal point");
            }
            if (!scan_digits(body, pos)) {
                fail(bad_underscore);
            }
        }
        if (pos < body.size() && (body[pos] == 'e' || body[pos] == 'E')) {
            is_float = true;
            ++pos;
            if (pos < body.size() && (body[pos] == '+' || body[pos] == '-')) {
                ++pos;
            }
            if (pos >= body.size() || !is_digit(body[pos])) {
                fail("invalid number " + quoted + ": a digit is required in the exponent");
            }
            if (!scan_digits(body, pos)) {
                fail(bad_underscore);
            }
        }
        if (pos != body.size()) {
            fail("invalid number " + quoted);
        }

        // from_chars takes neither underscores nor a leading '+'. A leading '-'
        // stays, so that -9223372036854775808 parses.
        std::string digits;
        for (const char c : word) {
            if (c != '_') {
                digits += c;
            }
        }
        const char* first = digits.data();
        const char* const last = digits.data() + digits.size();
        if (*first == '+') {
            ++first;
        }

        if (is_float) {
            double v = 0.0;
            const auto [ptr, ec] = std::from_chars(first, last, v);
            if (ec != std::errc{} || ptr != last || !std::isfinite(v)) {
                fail("float " + quoted + " is out of range");
            }
            return toml::Value{v, line_};
        }
        std::int64_t v = 0;
        const auto [ptr, ec] = std::from_chars(first, last, v);
        if (ec != std::errc{} || ptr != last) {
            fail("integer " + quoted + " does not fit in 64 bits");
        }
        return toml::Value{v, line_};
    }

    // At the opening quote. check_text has already rejected raw control
    // characters and invalid UTF-8, so other bytes are copied unchanged.
    std::string parse_basic_string() {
        ++pos_;  // '"'
        std::string out;
        while (true) {
            if (at_end()) {
                fail("unterminated string");
            }
            const char c = text_[pos_++];
            if (c == '"') {
                return out;
            }
            if (c != '\\') {
                out += c;
                continue;
            }
            if (at_end()) {
                fail("unterminated string");
            }
            const char escape = text_[pos_++];
            switch (escape) {
                case 'b': out += '\b'; break;
                case 't': out += '\t'; break;
                case 'n': out += '\n'; break;
                case 'f': out += '\f'; break;
                case 'r': out += '\r'; break;
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case 'u': append_unicode_escape(out, 4); break;
                case 'U': append_unicode_escape(out, 8); break;
                default: fail("invalid escape sequence in string");
            }
        }
    }

    // After "\u" or "\U": reads exactly `count` hex digits and appends the
    // character as UTF-8.
    void append_unicode_escape(std::string& out, int count) {
        std::uint32_t cp = 0;
        for (int k = 0; k < count; ++k) {
            const char c = peek();
            std::uint32_t nibble = 0;
            if (is_digit(c)) {
                nibble = static_cast<std::uint32_t>(c - '0');
            } else if (c >= 'a' && c <= 'f') {
                nibble = static_cast<std::uint32_t>(c - 'a' + 10);
            } else if (c >= 'A' && c <= 'F') {
                nibble = static_cast<std::uint32_t>(c - 'A' + 10);
            } else {
                fail("a unicode escape needs " + std::to_string(count) + " hex digits");
            }
            cp = (cp << 4) | nibble;
            ++pos_;
        }
        if ((cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) {
            fail("unicode escape is not a Unicode scalar value");
        }

        const auto put = [&out](std::uint32_t byte) { out += static_cast<char>(byte); };
        const auto tail = [&](unsigned shift) { put(0x80u | ((cp >> shift) & 0x3Fu)); };
        if (cp < 0x80) {
            put(cp);
        } else if (cp < 0x800) {
            put(0xC0u | (cp >> 6));
            tail(0);
        } else if (cp < 0x10000) {
            put(0xE0u | (cp >> 12));
            tail(6);
            tail(0);
        } else {
            put(0xF0u | (cp >> 18));
            tail(12);
            tail(6);
            tail(0);
        }
    }

    std::string_view text_;  // one line, without its line end
    std::string_view source_;
    int line_;
    std::size_t pos_ = 0;
};

}  // namespace

ConfigError::ConfigError(std::string_view source, int line, std::string_view message)
    : std::runtime_error(format_error(source, line, message)),
      source_(source),
      line_(line),
      message_(message) {}

namespace toml {

const Value* Table::find(std::string_view key) const {
    for (const Entry& e : entries) {
        if (e.key == key) {
            return &e.value;
        }
    }
    return nullptr;
}

const Table* Document::find(std::string_view name) const {
    for (const Table& t : tables) {
        if (t.name == name) {
            return &t;
        }
    }
    return nullptr;
}

Document parse(std::string_view text, std::string_view source) {
    check_text(text, source);

    Document doc;
    int line = 0;
    std::size_t start = 0;
    while (start < text.size()) {
        ++line;
        const std::size_t newline = text.find('\n', start);
        const std::size_t end = newline == std::string_view::npos ? text.size() : newline;
        std::string_view content = text.substr(start, end - start);
        if (content.ends_with('\r')) {
            content.remove_suffix(1);
        }
        LineParser(content, source, line).parse_into(doc);
        start = end + 1;
    }
    return doc;
}

}  // namespace toml

}  // namespace lm
