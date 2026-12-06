// Port of svgtypes/src/transform_origin.rs

#pragma once

#include "length.hpp"
#include <string>
#include <string_view>
#include <variant>

namespace svgtypes {

struct TransformOrigin {
    Length x_offset;
    Length y_offset;
    Length z_offset;

    static TransformOrigin new_(Length x, Length y, Length z) { return {x,y,z}; }
    bool operator==(const TransformOrigin&) const = default;
};

enum class TransformOriginError {
    MissingParameters,
    InvalidParameters,
    ZIndexIsPercentage,
};

inline std::string to_string(TransformOriginError e) {
    switch (e) {
        case TransformOriginError::MissingParameters: return "transform origin doesn't have enough parameters";
        case TransformOriginError::InvalidParameters: return "transform origin has invalid parameters";
        case TransformOriginError::ZIndexIsPercentage: return "z-index cannot be a percentage";
    }
    return "a transform origin parsing error";
}

std::variant<TransformOrigin, TransformOriginError> transform_origin_from_str(std::string_view text);

} // namespace svgtypes
