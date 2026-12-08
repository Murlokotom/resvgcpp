// Port of harfrust-0.16.1/src/feature.rs (the parser half).

#include "feature.hpp"

#include "text_parser.hpp"

namespace harfrust {

namespace {

std::optional<Feature> parse_feature(std::string_view s) {
    if (s.empty()) return std::nullopt;

    TextParser p(s);

    // Parse prefix.
    uint32_t value = 1;
    if (const auto c = p.curr_byte()) {
        if (*c == '-') {
            value = 0;
            p.advance(1);
        } else if (*c == '+') {
            value = 1;
            p.advance(1);
        }
    }

    // Parse tag.
    p.skip_spaces();
    const auto quote = p.consume_quote();

    const auto tag = p.consume_tag();
    if (!tag) return std::nullopt;

    // Force closing quote.
    if (quote) {
        if (!p.consume_byte(*quote)) return std::nullopt;
    }

    // Parse indices.
    p.skip_spaces();

    uint32_t start = Feature::GLOBAL_START;
    uint32_t end = Feature::GLOBAL_END;

    if (p.consume_byte('[')) {
        const auto start_opt = p.consume_i32();
        // A negative value overflows to a large u32, which is what Rust does.
        start = start_opt ? static_cast<uint32_t>(*start_opt) : 0u;

        if (const auto c = p.curr_byte(); c && (*c == ':' || *c == ';')) {
            p.advance(1);
            const auto end_opt = p.consume_i32();
            end = end_opt ? static_cast<uint32_t>(*end_opt) : static_cast<uint32_t>(-1);
        } else {
            if (start_opt && start != Feature::GLOBAL_END) {
                end = start + 1;
            } else {
                end = Feature::GLOBAL_END;
            }
        }

        if (!p.consume_byte(']')) return std::nullopt;
    }

    // Parse postfix.
    const bool had_equal = p.consume_byte('=').has_value();
    std::optional<int32_t> value1 = p.consume_i32();
    if (!value1) {
        if (const auto b = p.consume_bool()) value1 = *b ? 1 : 0;
    }

    if (had_equal && !value1) return std::nullopt;

    if (value1) value = static_cast<uint32_t>(*value1);

    p.skip_spaces();

    if (!p.at_end()) return std::nullopt;

    return Feature::with_range(*tag, value, start, end);
}

} // namespace

std::optional<Feature> feature_from_str(std::string_view s) { return parse_feature(s); }

} // namespace harfrust
