// Port of read-fonts-0.47.0/src/tables/morx.rs (+ generated_morx.rs).
//
// The Apple `morx` table: chains, each with feature records and subtables. A
// subtable is a state machine (rearrangement/contextual/ligature/insertion) or a
// bare non-contextual substitution lookup.
//
// Layout rule that decides everything: **every offset inside a subtable body is
// relative to the body start**, where the body is what follows the 12-byte
// subtable header. The extended state header's three offsets are body-relative,
// and the format-specific offsets (`lookups` for contextual, the three arrays
// for ligature, `glyphs` for insertion) follow the 16-byte state header at body
// offset 16.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "font_data.hpp"
#include "tables/aat.hpp"
#include "types.hpp"

namespace read_fonts::tables::morx {

/// Port of `Feature`: one feature selection record in a chain.
struct Feature {
    uint16_t feature_type = 0;
    uint16_t feature_settings = 0;
    uint32_t enable_flags = 0;
    uint32_t disable_flags = 0;
};

/// Port of `ContextualEntryData`: the two lookup indices an entry selects.
struct ContextualEntryData {
    uint16_t mark_index = 0;
    uint16_t current_index = 0;
};

/// Port of `InsertionEntryData`: the two insert positions an entry selects.
struct InsertionEntryData {
    uint16_t current_insert_index = 0;
    uint16_t marked_insert_index = 0;
};

/// Port of `ContextualSubtable`: a state machine plus the lookups it selects.
struct ContextualSubtable {
    aat::ExtendedStateTable state_table;
    /// Port of `lookup_offsets`: u32 offsets into `lookup_data`.
    std::vector<uint32_t> lookup_offsets;
    /// Port of `lookup_data`: the bytes the offsets are relative to.
    FontData lookup_data;

    /// Port of `ContextualSubtable::lookup`.
    std::optional<aat::Lookup> lookup(size_t index) const {
        if (index >= lookup_offsets.size()) return std::nullopt;
        return aat::Lookup::read(lookup_data, lookup_offsets[index]);
    }
};

/// Port of `LigatureSubtable`: the ligature state machine and its three arrays.
struct LigatureSubtable {
    aat::ExtendedStateTable state_table;
    /// Port of `ligature_actions`: u32 action words.
    std::vector<uint32_t> ligature_actions;
    /// Port of `components`: u16 per-glyph component indices.
    std::vector<uint16_t> components;
    /// Port of `ligatures`: output glyph ids.
    std::vector<uint16_t> ligatures;
};

/// Port of `InsertionSubtable`: the insertion machine and its glyph array.
struct InsertionSubtable {
    aat::ExtendedStateTable state_table;
    /// Port of `glyphs`: the glyphs to insert.
    std::vector<uint16_t> glyphs;
};

/// Port of `SubtableKind`: one parsed subtable body.
struct SubtableKind {
    /// Port of `Rearrangement`: an extended state table and nothing else.
    std::optional<aat::ExtendedStateTable> rearrangement;
    std::optional<ContextualSubtable> contextual;
    std::optional<LigatureSubtable> ligature;
    /// Port of `NonContextual`: a bare lookup table.
    std::optional<aat::Lookup> non_contextual;
    std::optional<InsertionSubtable> insertion;
};

/// Port of `Subtable`: the header plus the body its coverage names.
struct Subtable {
    /// Port of `Subtable::HEADER_LEN`: length, coverage, sub_feature_flags.
    static constexpr size_t HEADER_LEN = 12;

    uint32_t length = 0;
    uint32_t coverage = 0;
    uint32_t sub_feature_flags = 0;
    /// Port of `Subtable::data()`: the body after the header.
    FontData body;
    /// Port of `Subtable::kind()`: `nullopt` if the body is unreadable.
    std::optional<SubtableKind> kind;

    /// The format, from the coverage field's low byte.
    [[nodiscard]] uint8_t format() const { return uint8_t(coverage & 0xFF); }
    /// Port of `is_logical`: process glyphs in logical order.
    [[nodiscard]] bool is_logical() const { return (coverage & 0x10000000u) != 0; }
    /// Port of `is_all_directions`.
    [[nodiscard]] bool is_all_directions() const { return (coverage & 0x20000000u) != 0; }
    /// Port of `is_backwards`: process glyphs in descending order.
    [[nodiscard]] bool is_backwards() const { return (coverage & 0x40000000u) != 0; }
    /// Port of `is_vertical`.
    [[nodiscard]] bool is_vertical() const { return (coverage & 0x80000000u) != 0; }
    /// Port of `Subtable::data()`.
    [[nodiscard]] const FontData& data() const { return body; }
};

/// Port of `Chain`: features plus the subtables they select.
struct Chain {
    uint32_t default_flags = 0;
    uint32_t chain_length = 0;
    uint32_t n_feature_entries = 0;
    uint32_t n_subtables = 0;
    std::vector<Feature> features;
    std::vector<Subtable> subtables;
};

/// Port of `Morx`.
class Morx {
public:
    /// Port of `Morx::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("morx");
    /// Port of `Morx::MIN_SIZE`: version, unused, n_chains.
    static constexpr size_t MIN_SIZE = 8;

    static std::optional<Morx> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Morx morx;
        morx.data_ = data;
        return morx;
    }

    uint16_t version() const { return data_.read_u16(0).value_or(0); }
    uint32_t n_chains() const { return data_.read_u32(4).value_or(0); }

    /// Port of `Morx::chains`.
    std::vector<Chain> chains() const {
        std::vector<Chain> out;
        size_t at = MIN_SIZE;
        const uint32_t count = n_chains();
        for (uint32_t i = 0; i < count; ++i) {
            if (at + 16 > data_.len()) break;
            Chain chain;
            chain.default_flags = data_.read_u32(at).value_or(0);
            chain.chain_length = data_.read_u32(at + 4).value_or(0);
            chain.n_feature_entries = data_.read_u32(at + 8).value_or(0);
            chain.n_subtables = data_.read_u32(at + 12).value_or(0);
            // `chain_length` includes the 16-byte chain header.
            if (chain.chain_length < 16 || at + chain.chain_length > data_.len()) break;

            size_t p = at + 16;
            for (uint32_t f = 0; f < chain.n_feature_entries; ++f) {
                if (p + 12 > at + chain.chain_length) break;
                chain.features.push_back(Feature{*data_.read_u16(p), *data_.read_u16(p + 2),
                                                 *data_.read_u32(p + 4), *data_.read_u32(p + 8)});
                p += 12;
            }
            for (uint32_t s = 0; s < chain.n_subtables; ++s) {
                if (p + Subtable::HEADER_LEN > at + chain.chain_length) break;
                Subtable sub;
                sub.length = data_.read_u32(p).value_or(0);
                sub.coverage = data_.read_u32(p + 4).value_or(0);
                sub.sub_feature_flags = data_.read_u32(p + 8).value_or(0);
                if (sub.length < Subtable::HEADER_LEN ||
                    p + sub.length > at + chain.chain_length) {
                    break;
                }
                sub.body = data_.slice(p + Subtable::HEADER_LEN, p + sub.length)
                               .value_or(FontData{});
                sub.kind = read_kind(sub.body, sub.coverage);
                chain.subtables.push_back(std::move(sub));
                p += chain.subtables.back().length;
            }

            at += chain.chain_length;
            out.push_back(std::move(chain));
        }
        return out;
    }

private:
    /// Port of `SubtableKind::read_with_args`: the format is the coverage's low
    /// byte; formats 3 and beyond do not exist.
    static std::optional<SubtableKind> read_kind(const FontData& body, uint32_t coverage) {
        const uint8_t format = uint8_t(coverage & 0xFF);
        SubtableKind kind;
        switch (format) {
            case 0: {
                const auto machine = aat::ExtendedStateTable::read(body);
                if (!machine.has_value()) return std::nullopt;
                kind.rearrangement = *machine;
                return kind;
            }
            case 1: {
                const auto machine = aat::ExtendedStateTable::read(body);
                if (!machine.has_value()) return std::nullopt;
                // The lookups offset is the first u32 after the 16-byte state
                // header, relative to the body.
                const auto offset = body.read_u32(aat::ExtendedStateTable::HEADER_LEN);
                if (!offset.has_value() || body.len() < *offset) return std::nullopt;
                ContextualSubtable sub;
                sub.state_table = *machine;
                sub.lookup_data = body.slice(*offset, body.len()).value_or(FontData{});
                const size_t n = sub.lookup_data.len() / 4;
                sub.lookup_offsets.reserve(n);
                for (size_t i = 0; i < n; ++i) {
                    sub.lookup_offsets.push_back(*sub.lookup_data.read_u32(i * 4));
                }
                kind.contextual = std::move(sub);
                return kind;
            }
            case 2: {
                const auto machine = aat::ExtendedStateTable::read(body);
                if (!machine.has_value()) return std::nullopt;
                const auto a = body.read_u32(aat::ExtendedStateTable::HEADER_LEN);
                const auto b = body.read_u32(aat::ExtendedStateTable::HEADER_LEN + 4);
                const auto c = body.read_u32(aat::ExtendedStateTable::HEADER_LEN + 8);
                if (!a.has_value() || !b.has_value() || !c.has_value()) return std::nullopt;
                LigatureSubtable sub;
                sub.state_table = *machine;
                // All three arrays run to the end of the body.
                const auto read_u32_array = [&](uint32_t offset,
                                                std::vector<uint32_t>& out) -> bool {
                    if (body.len() < offset) return false;
                    const size_t n = (body.len() - offset) / 4;
                    out.reserve(n);
                    for (size_t i = 0; i < n; ++i) out.push_back(*body.read_u32(offset + i * 4));
                    return true;
                };
                const auto read_u16_array = [&](uint32_t offset,
                                                std::vector<uint16_t>& out) -> bool {
                    if (body.len() < offset) return false;
                    const size_t n = (body.len() - offset) / 2;
                    out.reserve(n);
                    for (size_t i = 0; i < n; ++i) out.push_back(*body.read_u16(offset + i * 2));
                    return true;
                };
                if (!read_u32_array(*a, sub.ligature_actions)) return std::nullopt;
                if (!read_u16_array(*b, sub.components)) return std::nullopt;
                if (!read_u16_array(*c, sub.ligatures)) return std::nullopt;
                kind.ligature = std::move(sub);
                return kind;
            }
            case 4: {
                const auto lookup = aat::Lookup::read(body, 0);
                if (!lookup.has_value()) return std::nullopt;
                kind.non_contextual = *lookup;
                return kind;
            }
            case 5: {
                const auto machine = aat::ExtendedStateTable::read(body);
                if (!machine.has_value()) return std::nullopt;
                const auto offset = body.read_u32(aat::ExtendedStateTable::HEADER_LEN);
                if (!offset.has_value() || body.len() < *offset) return std::nullopt;
                InsertionSubtable sub;
                sub.state_table = *machine;
                const size_t n = (body.len() - *offset) / 2;
                sub.glyphs.reserve(n);
                for (size_t i = 0; i < n; ++i) sub.glyphs.push_back(*body.read_u16(*offset + i * 2));
                kind.insertion = std::move(sub);
                return kind;
            }
            default:
                return std::nullopt;
        }
    }

    FontData data_;
};

} // namespace read_fonts::tables::morx
