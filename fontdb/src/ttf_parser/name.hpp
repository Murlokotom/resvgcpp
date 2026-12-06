// Port of fontdb-0.24.0/src/ttf_parser/name.rs

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "language.hpp"
#include "parser.hpp"

namespace fontdb::ttf_parser {

/// Port of `ttf_parser::name::name_id`.
namespace name_id {
inline constexpr uint16_t FAMILY = 1;
inline constexpr uint16_t POST_SCRIPT_NAME = 6;
inline constexpr uint16_t TYPOGRAPHIC_FAMILY = 16;
} // namespace name_id

/// Port of `ttf_parser::name::PlatformId`.
enum class PlatformId { Unicode, Macintosh, Iso, Windows, Custom };

/// Port of `ttf_parser::name::Name`.
struct Name {
    PlatformId platform_id = PlatformId::Unicode;
    uint16_t encoding_id = 0;
    uint16_t language_id = 0;
    uint16_t name_id = 0;
    std::span<const uint8_t> name;
};

/// Port of `Name::is_unicode`.
bool name_is_unicode(const Name& n);

/// Port of `Name::language`.
Language name_language(const Name& n);

/// Port of `ttf_parser::name::Table` (only the parsed record list + storage).
class Names {
public:
    Names() = default;
    Names(std::span<const uint8_t> records, std::span<const uint8_t> storage)
        : records_(records), storage_(storage) {}

    /// Port of `Names::get`.
    std::optional<Name> get(uint16_t index) const;

    /// Port of `Names::len`.
    uint16_t len() const { return uint16_t(records_.size() / 12); }

private:
    std::span<const uint8_t> records_;
    std::span<const uint8_t> storage_;
};

/// Port of `ttf_parser::name::Table::parse`.
std::optional<Names> parse_name_table(std::span<const uint8_t> data);

} // namespace fontdb::ttf_parser
