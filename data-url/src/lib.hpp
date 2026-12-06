// Port of data-url/src/lib.rs (data-url 0.3.2)

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "forgiving_base64.hpp"
#include "mime.hpp"

namespace data_url {

enum class DataUrlErrorKind { NotADataUrl, NoComma };

struct DataUrlError {
    DataUrlErrorKind kind = DataUrlErrorKind::NotADataUrl;
};

// Port of `FragmentIdentifier` (a borrowed &str in Rust; a view here).
struct FragmentIdentifier {
    std::string_view value;

    // Port of `to_percent_encoded`.
    std::string to_percent_encoded() const;
};

// `DataUrl<'a>` borrows the input string; the C++ port stores a view, so the
// input must outlive the DataUrl (same lifetime contract as Rust).
struct DataUrl {
    mime::Mime mime_type;
    bool base64 = false;
    std::string_view encoded_body_plus_fragment;

    // Port of `DataUrl::process`.
    static std::optional<DataUrl> process(std::string_view input, DataUrlError* error = nullptr);

    const mime::Mime& mime_type_get() const { return mime_type; }

    // Port of `decode_to_vec`: returns (body, fragment-if-any). `nullopt` is the
    // Rust `Err(InvalidBase64)`.
    std::optional<std::pair<std::vector<uint8_t>, std::optional<FragmentIdentifier>>>
    decode_to_vec() const;
};

} // namespace data_url
