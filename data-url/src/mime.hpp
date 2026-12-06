// Port of data-url/src/mime.rs (data-url 0.3.2)

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace data_url::mime {

struct Mime {
    std::string type_;
    std::string subtype;
    // (name, value)
    std::vector<std::pair<std::string, std::string>> parameters;

    static Mime new_(std::string_view type_, std::string_view subtype) {
        Mime m;
        m.type_ = std::string(type_);
        m.subtype = std::string(subtype);
        return m;
    }

    bool matches(std::string_view type_, std::string_view subtype) const {
        return type_ == this->type_ && subtype == this->subtype;
    }

    // Returns the first parameter whose name compares equal to `name`.
    std::optional<std::string_view> get_parameter(std::string_view name) const {
        for (const auto& [n, v] : parameters) {
            if (n == name) return std::string_view(v);
        }
        return std::nullopt;
    }

    bool operator==(const Mime&) const = default;
};

struct MimeParsingError {};

// Parses a MIME type, yielding an empty error value when the input is invalid.
std::optional<Mime> mime_from_str(std::string_view s);

// Port of `impl fmt::Display for Mime` (serialization).
std::string to_string(const Mime& mime);

} // namespace data_url::mime
