// Port of data-url/src/lib.rs (data-url 0.3.2)

#include "lib.hpp"

namespace data_url {

namespace {

const char* HEX_UPPER = "0123456789ABCDEF";

void percent_encode(uint8_t byte, std::string& out) {
    out.push_back('%');
    out.push_back(HEX_UPPER[(byte >> 4) & 0x0F]);
    out.push_back(HEX_UPPER[byte & 0x0F]);
}

bool is_c0_control_or_space(char ch) {
    return static_cast<uint8_t>(ch) <= ' ';
}

// Port of `str::trim_start_matches(|ch| ch <= ' ')`.
std::string_view trim_start_c0(std::string_view s) {
    size_t b = 0;
    while (b < s.size() && is_c0_control_or_space(s[b])) ++b;
    return s.substr(b);
}

// Port of `str::trim_end_matches(|ch| ch <= ' ')`.
std::string_view trim_end_c0(std::string_view s) {
    size_t e = s.size();
    while (e > 0 && is_c0_control_or_space(s[e - 1])) --e;
    return s.substr(0, e);
}

bool eq_ignore_ascii_case(uint8_t byte, char lower) {
    uint8_t b = byte;
    if (b >= 'A' && b <= 'Z') b = static_cast<uint8_t>(b - 'A' + 'a');
    return b == static_cast<uint8_t>(lower);
}

// Port of `pretend_parse_data_url`.
std::optional<std::string_view> pretend_parse_data_url(std::string_view input) {
    std::string_view left_trimmed = trim_start_c0(input);

    // Ignore ASCII tabs or newlines like the URL parser would.
    size_t consumed = 0;   // bytes inspected (including skipped tab/newline/CR)
    size_t checked = 0;    // non-tab/newline bytes checked against "data:"
    static const char prefix[] = {'d', 'a', 't', 'a', ':'};
    while (checked < 5) {
        if (consumed >= left_trimmed.size()) return std::nullopt;
        char ch = left_trimmed[consumed];
        if (ch == '\t' || ch == '\n' || ch == '\r') {
            ++consumed;
            continue;
        }
        if (checked < 4) {
            if (!eq_ignore_ascii_case(static_cast<uint8_t>(ch), prefix[checked])) return std::nullopt;
        } else {
            if (ch != ':') return std::nullopt;
        }
        ++consumed;
        ++checked;
    }

    std::string_view after_colon = left_trimmed.substr(consumed);
    return trim_end_c0(after_colon);
}

// Port of `find_comma_before_fragment`.
std::optional<std::pair<std::string_view, std::string_view>>
find_comma_before_fragment(std::string_view after_colon) {
    for (size_t i = 0; i < after_colon.size(); ++i) {
        char byte = after_colon[i];
        if (byte == ',') {
            return std::make_pair(after_colon.substr(0, i), after_colon.substr(i + 1));
        }
        if (byte == '#') break;
    }
    return std::nullopt;
}

bool ascii_ws(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

std::string_view trim_ascii_ws(std::string_view s) {
    size_t b = 0;
    size_t e = s.size();
    while (b < e && ascii_ws(s[b])) ++b;
    while (e > b && ascii_ws(s[e - 1])) --e;
    return s.substr(b, e - b);
}

// Port of `remove_base64_suffix`. Returns the MIME text without the suffix, or
// nullopt when there is no ";base64" suffix.
std::optional<std::string_view> remove_base64_suffix(std::string_view s) {
    // Build the list of non-tab/newline bytes, then search from the end.
    std::vector<size_t> indices;
    indices.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        char b = s[i];
        if (!(b == '\t' || b == '\n' || b == '\r')) indices.push_back(i);
    }

    size_t n = indices.size();
    if (n < 6) return std::nullopt;
    auto at = [&](size_t from_end) -> char { return s[indices[n - 1 - from_end]]; };

    if (at(0) != '4') return std::nullopt;
    if (at(1) != '6') return std::nullopt;
    if (!eq_ignore_ascii_case(static_cast<uint8_t>(at(2)), 'e')) return std::nullopt;
    if (!eq_ignore_ascii_case(static_cast<uint8_t>(at(3)), 's')) return std::nullopt;
    if (!eq_ignore_ascii_case(static_cast<uint8_t>(at(4)), 'a')) return std::nullopt;
    if (!eq_ignore_ascii_case(static_cast<uint8_t>(at(5)), 'b')) return std::nullopt;

    // `iter.skip_while(|&byte| byte == b' ').next()? == b';'`
    size_t k = 6;
    while (k < n && at(k) == ' ') ++k;
    if (k >= n) return std::nullopt;
    if (at(k) != ';') return std::nullopt;

    // `Some(&s[..bytes.len()])` where `bytes.len()` is the byte length of the
    // non-tab/newline prefix that the reverse iterator had consumed at that
    // point, i.e. up to and including the ';'.
    size_t cut = indices[n - 1 - k] + 1;
    return s.substr(0, cut);
}

// Port of `parse_header`.
std::pair<mime::Mime, bool> parse_header(std::string_view from_colon_to_comma) {
    std::string_view trimmed = trim_ascii_ws(from_colon_to_comma);

    auto without_base64_suffix = remove_base64_suffix(trimmed);
    bool base64 = without_base64_suffix.has_value();
    std::string_view mime_type_sv = without_base64_suffix.value_or(trimmed);

    std::string string;
    if (!mime_type_sv.empty() && mime_type_sv.front() == ';') string += "text/plain";
    bool in_query = false;
    for (char ch : mime_type_sv) {
        uint8_t byte = static_cast<uint8_t>(ch);
        if (byte == '\t' || byte == '\n' || byte == '\r') continue; // ignore like URL parser
        if (byte <= 0x1F || byte >= 0x7F) {
            percent_encode(byte, string);
        } else if (in_query && (byte == ' ' || byte == '"' || byte == '<' || byte == '>')) {
            percent_encode(byte, string);
        } else if (byte == '?') {
            in_query = true;
            string.push_back('?');
        } else {
            string.push_back(ch);
        }
    }

    auto mime = mime::mime_from_str(string);
    if (!mime) {
        mime::Mime fallback;
        fallback.type_ = "text";
        fallback.subtype = "plain";
        fallback.parameters.emplace_back("charset", "US-ASCII");
        return {fallback, base64};
    }
    return {*mime, base64};
}

int hex_digit(uint8_t b) {
    if (b >= '0' && b <= '9') return b - '0';
    if (b >= 'a' && b <= 'f') return b - 'a' + 10;
    if (b >= 'A' && b <= 'F') return b - 'A' + 10;
    return -1;
}

// Port of `decode_without_base64`: writes decoded bytes into `out` and returns
// the fragment, if any.
std::optional<FragmentIdentifier> decode_without_base64(std::string_view encoded_body_plus_fragment,
                                                       std::vector<uint8_t>& out) {
    size_t slice_start = 0;
    for (size_t i = 0; i < encoded_body_plus_fragment.size(); ++i) {
        uint8_t byte = static_cast<uint8_t>(encoded_body_plus_fragment[i]);
        if (!(byte == '%' || byte == '#' || byte == '\t' || byte == '\n' || byte == '\r')) continue;

        if (i > slice_start) {
            out.insert(out.end(),
                       reinterpret_cast<const uint8_t*>(encoded_body_plus_fragment.data() + slice_start),
                       reinterpret_cast<const uint8_t*>(encoded_body_plus_fragment.data() + i));
            slice_start = i;
        }

        if (byte == '%') {
            int h = -1, l = -1;
            if (i + 1 < encoded_body_plus_fragment.size())
                h = hex_digit(static_cast<uint8_t>(encoded_body_plus_fragment[i + 1]));
            if (i + 2 < encoded_body_plus_fragment.size())
                l = hex_digit(static_cast<uint8_t>(encoded_body_plus_fragment[i + 2]));
            if (h >= 0 && l >= 0) {
                out.push_back(static_cast<uint8_t>(h * 0x10 + l));
                slice_start = i + 3;
            }
            // else: leave slice_start unchanged; the % becomes part of the next slice
        } else if (byte == '#') {
            return FragmentIdentifier{encoded_body_plus_fragment.substr(i + 1)};
        } else {
            // Ignore '\t' | '\n' | '\r'
            slice_start = i + 1;
        }
    }
    if (slice_start < encoded_body_plus_fragment.size()) {
        out.insert(out.end(),
                   reinterpret_cast<const uint8_t*>(encoded_body_plus_fragment.data() + slice_start),
                   reinterpret_cast<const uint8_t*>(encoded_body_plus_fragment.data() +
                                                    encoded_body_plus_fragment.size()));
    }
    return std::nullopt;
}

} // namespace

std::string FragmentIdentifier::to_percent_encoded() const {
    std::string string;
    for (char ch : value) {
        uint8_t byte = static_cast<uint8_t>(ch);
        if (byte == '\t' || byte == '\n' || byte == '\r') continue;
        // fragment-percent-encode-set: C0..=space, '"', '<', '>', '`', 0x7F..=0xFF
        if (byte <= ' ' || byte == '"' || byte == '<' || byte == '>' || byte == '`' || byte >= 0x7F) {
            percent_encode(byte, string);
        } else {
            string.push_back(ch);
        }
    }
    return string;
}

std::optional<DataUrl> DataUrl::process(std::string_view input, DataUrlError* error) {
    auto after_colon = pretend_parse_data_url(input);
    if (!after_colon) {
        if (error) error->kind = DataUrlErrorKind::NotADataUrl;
        return std::nullopt;
    }
    auto pieces = find_comma_before_fragment(*after_colon);
    if (!pieces) {
        if (error) error->kind = DataUrlErrorKind::NoComma;
        return std::nullopt;
    }
    auto [mime_type, base64] = parse_header(pieces->first);

    DataUrl url;
    url.mime_type = std::move(mime_type);
    url.base64 = base64;
    url.encoded_body_plus_fragment = pieces->second;
    return url;
}

std::optional<std::pair<std::vector<uint8_t>, std::optional<FragmentIdentifier>>>
DataUrl::decode_to_vec() const {
    std::vector<uint8_t> body;
    std::optional<FragmentIdentifier> fragment;

    if (base64) {
        // decode_with_base64: `decode_without_base64` composed with
        // forgiving-base64 decode.
        forgiving_base64::Decoder decoder;
        std::vector<uint8_t> encoded;
        fragment = decode_without_base64(encoded_body_plus_fragment, encoded);
        decoder.feed(encoded, body);
        if (decoder.finish(body)) return std::nullopt;
    } else {
        fragment = decode_without_base64(encoded_body_plus_fragment, body);
    }

    return std::make_pair(std::move(body), fragment);
}

} // namespace data_url
