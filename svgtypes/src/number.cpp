// Port of svgtypes/src/number.rs

#include "number.hpp"
#include <cstdlib>
#include <cerrno>
#include <cmath>
#include <string>

namespace svgtypes {

Result<Number> Number::from_str(std::string_view text) {
    Stream s(text);
    auto n = s.parse_number();
    if (n.is_err()) return n.unwrap_err();
    s.skip_spaces();
    if (!s.at_end()) return Error::UnexpectedData(s.calc_char_pos());
    return Number{n.unwrap()};
}

Result<double> Stream::parse_number() {
    // Strip off leading whitespaces.
    skip_spaces();

    size_t start = pos();

    if (at_end()) {
        return Error::InvalidNumber(calc_char_pos_at(start));
    }

    // parse_number_impl
    auto impl = [&]() -> Result<double> {
        size_t s0 = pos();
        auto cb = curr_byte();
        if (cb.is_err()) return Error::InvalidNumber(0);
        uint8_t c = cb.unwrap();

        // Consume sign.
        if (ByteExt::is_sign(c)) {
            advance(1);
            auto c2 = curr_byte();
            if (c2.is_err()) return Error::InvalidNumber(0);
            c = c2.unwrap();
        }

        // Consume integer.
        if (ByteExt::is_digit(c)) {
            skip_digits();
        } else if (c == '.') {
            // ok
        } else {
            return Error::InvalidNumber(0);
        }

        // Consume fraction.
        if (!at_end() && curr_byte_unchecked() == '.') {
            advance(1);
            skip_digits();
        }

        if (!at_end()) {
            uint8_t ec = curr_byte_unchecked();
            if (ec == 'e' || ec == 'E') {
                auto nb = next_byte();
                if (nb.is_err()) return Error::InvalidNumber(0);
                uint8_t c2 = nb.unwrap();
                // Check for `em`/`ex`.
                if (c2 != 'm' && c2 != 'x') {
                    advance(1);
                    auto ec2 = curr_byte();
                    if (ec2.is_err()) return Error::InvalidNumber(0);
                    uint8_t e2 = ec2.unwrap();
                    if (e2 == '+' || e2 == '-') {
                        advance(1);
                        skip_digits();
                    } else if (ByteExt::is_digit(e2)) {
                        skip_digits();
                    } else {
                        return Error::InvalidNumber(0);
                    }
                }
            }
        }

        auto s = slice_back(s0);
        std::string tmp(s);
        char* endptr = nullptr;
        errno = 0;
        double n = std::strtod(tmp.c_str(), &endptr);
        if (endptr != tmp.c_str() + tmp.size()) return Error::InvalidNumber(0);
        if (!std::isfinite(n) || errno == ERANGE) return Error::InvalidNumber(0);
        return n;
    };

    auto r = impl();
    if (r.is_err()) return Error::InvalidNumber(calc_char_pos_at(start));
    return r.unwrap();
}

Result<double> Stream::parse_list_number() {
    if (at_end()) return Error::UnexpectedEndOfStream();
    auto n = parse_number();
    if (n.is_err()) return n.unwrap_err();
    skip_spaces();
    parse_list_separator();
    return n.unwrap();
}

std::optional<Result<double>> NumberListParser::next() {
    if (s.at_end()) return std::nullopt;
    auto v = s.parse_list_number();
    if (v.is_err()) s.jump_to_end();
    return v;
}

} // namespace svgtypes