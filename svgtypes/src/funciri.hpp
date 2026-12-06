// Port of svgtypes/src/funciri.rs

#pragma once

#include "error.hpp"
#include <string_view>

namespace svgtypes {

struct IRI {
    std::string_view value;
    static Result<IRI> from_str(std::string_view text);
    bool operator==(const IRI&) const = default;
};

struct FuncIRI {
    std::string_view value;
    static Result<FuncIRI> from_str(std::string_view text);
    bool operator==(const FuncIRI&) const = default;
};

} // namespace svgtypes
