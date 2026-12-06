#pragma once

#include "lib.hpp"

namespace roxmltree {

std::optional<Document> parse_impl(std::string_view text, const ParsingOptions& opt, Error* err);

} // namespace roxmltree