// Port of svgtypes/src/funciri.rs

#include "funciri.hpp"
#include "stream.hpp"

namespace svgtypes {

Result<IRI> IRI::from_str(std::string_view text) {
    Stream s(text);
    auto link = s.parse_iri();
    if (link.is_err()) return link.unwrap_err();
    s.skip_spaces();
    if (!s.at_end()) return Error::UnexpectedData(s.calc_char_pos());
    return IRI{link.unwrap()};
}

Result<FuncIRI> FuncIRI::from_str(std::string_view text) {
    Stream s(text);
    auto link = s.parse_func_iri();
    if (link.is_err()) return link.unwrap_err();
    s.skip_spaces();
    if (!s.at_end()) return Error::UnexpectedData(s.calc_char_pos());
    return FuncIRI{link.unwrap()};
}

Result<std::string_view> Stream::parse_iri() {
    skip_spaces();
    auto cb = consume_byte('#');
    if (cb.is_err()) return cb.unwrap_err();
    auto link = consume_bytes([](const Stream&, uint8_t c){ return c != ' '; });
    if (link.empty()) return Error::InvalidValue();
    return link;
}

Result<std::string_view> Stream::parse_func_iri() {
    skip_spaces();
    auto cs = consume_string("url(");
    if (cs.is_err()) return cs.unwrap_err();
    skip_spaces();

    std::optional<uint8_t> quote;
    {
        auto b = curr_byte();
        if (b.is_ok() && (b.unwrap() == '\'' || b.unwrap() == '"')) {
            quote = b.unwrap();
        }
    }
    if (quote.has_value()) {
        advance(1);
        skip_spaces();
    }
    auto cb = consume_byte('#');
    if (cb.is_err()) return cb.unwrap_err();

    std::string_view link;
    if (quote.has_value()) {
        uint8_t q = *quote;
        link = consume_bytes([q](const Stream&, uint8_t c){ return c != q; });
        // trim_end spaces
        while (!link.empty() && (link.back() == ' ' || link.back() == '\t' || link.back() == '\n' || link.back() == '\r'))
            link.remove_suffix(1);
    } else {
        link = consume_bytes([](const Stream&, uint8_t c){ return c != ' ' && c != ')'; });
    }

    if (link.empty()) return Error::InvalidValue();
    // Non-paired quotes is an error.
    if (link.find('\'') != std::string_view::npos || link.find('"') != std::string_view::npos) {
        return Error::InvalidValue();
    }
    skip_spaces();
    if (quote.has_value()) {
        auto cq = consume_byte(*quote);
        if (cq.is_err()) return cq.unwrap_err();
        skip_spaces();
    }
    auto cp = consume_byte(')');
    if (cp.is_err()) return cp.unwrap_err();
    return link;
}

} // namespace svgtypes
