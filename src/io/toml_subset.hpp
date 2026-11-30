#pragma once

// Self-written reader for a strict subset of TOML 1.0.
//
// RULE: every text parse() accepts is valid TOML 1.0, and Python's tomllib
// reads the same values from it. The reverse does not hold: much valid TOML is
// rejected, with an error that names the unsupported feature.
//
// Supported, one per line:
//   - blank lines and comments (#)
//   - [table]            bare name, spaces or tabs allowed inside the brackets
//   - key = value        bare key (A-Z a-z 0-9 _ -)
// A comment may follow a table header or a value. Whitespace is space or tab.
// Lines end with LF or CRLF; the last line may lack a line end.
//
// Values:
//   - bool:    true, false
//   - integer: decimal with optional sign, no leading zeros, '_' only between
//              digits, must fit in int64
//   - float:   integer part, then ".digits" and/or an exponent. No leading
//              zeros in the integer part. Rejected if too large for a double,
//              or if not zero but so small that it would round to zero.
//              Subnormals are accepted.
//   - string:  "basic" only, with the escapes \b \t \n \f \r \" \\ \uXXXX
//              \UXXXXXXXX
//
// Not supported: arrays, inline tables, arrays of tables, dotted or quoted
// keys and table names, literal and multi-line strings, dates and times, inf,
// nan, and hexadecimal, octal and binary integers.
//
// The whole text must be valid UTF-8 without a byte order mark, and without
// control characters other than tab and the line ends.

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace lm {

// Any problem with a config file: syntax, schema or reading it.
// what() is "source:line: message", or "source: message" when line() is 0.
class ConfigError : public std::runtime_error {
public:
    ConfigError(std::string_view source, int line, std::string_view message);

    const std::string& source() const { return source_; }  // usually the file path
    int line() const { return line_; }  // 1-based; 0 when no line applies
    // The problem alone; what() also has the source and line.
    const std::string& message() const { return message_; }

private:
    std::string source_;
    int line_;
    std::string message_;
};

namespace toml {

struct Value {
    std::variant<bool, std::int64_t, double, std::string> data;
    int line = 0;
};

struct Entry {
    std::string key;
    Value value;
};

struct Table {
    std::string name;            // empty for the root table
    int line = 0;                // header line; 0 for the root table
    std::vector<Entry> entries;  // in file order, keys unique

    // nullptr if the key is not set.
    const Value* find(std::string_view key) const;
};

struct Document {
    Table root;                 // keys before the first [table]
    std::vector<Table> tables;  // in file order, names unique

    // nullptr if there is no such table. Never returns the root table.
    const Table* find(std::string_view name) const;
};

// source names the text in error messages. Throws ConfigError at the first
// problem. The checks on the whole text (encoding, control characters) run
// before any line is parsed.
Document parse(std::string_view text, std::string_view source);

}  // namespace toml

}  // namespace lm
