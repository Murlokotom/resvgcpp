// Port of read-fonts-0.47.0/src/tables/mort.rs (+ generated_mort.rs).
//
// The older Apple `mort` table: the same five subtable kinds as `morx`, built on
// the *legacy* state table instead of the extended one.
//
// Differences from `morx` that decide whether the port works:
//
//  * the subtable header is `length(u16) + coverage(u16) + sub_feature_flags(u32)`
//    and `length` includes the header, where `morx` uses a u32 length;
//  * the chain header is `default_flags(u32) + chain_length(u32) + two u16
//    counts`, where `morx` has four u32;
//  * the coverage bits are 16-bit and use different positions:
//    vertical 0x8000, backwards 0x4000, all-directions 0x2000, logical 0x1000
//    (`morx` shifts the same meanings up by 16);
//  * contextual and insertion entries carry a four-byte payload, so the entry
//    record is 8 bytes, not 4;
//  * **contextual substitutions are signed *word* offsets** into the subtable,
//    not lookup indices;
//  * ligature actions, components and ligatures are addressed by *absolute* byte
//    or word offsets rather than three arrays read to the end.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "font_data.hpp"
#include "tables/aat.hpp"
#include "tables/morx.hpp"
#include "types.hpp"

namespace read_fonts::tables::mort {

/// Port of `ContextualEntryData`: two signed word offsets.
struct ContextualEntryData {
    int16_t mark_offset = 0;
    int16_t current_offset = 0;
};

/// Port of `InsertionEntryData`: two table indices.
struct InsertionEntryData {
    uint16_t current_insert_index = 0;
    uint16_t marked_insert_index = 0;
};

/// Port of `ContextualSubtable`: a legacy machine plus the subtable bytes its
/// signed word offsets index into.
struct ContextualSubtable {
    aat::StateTable state_table;
    /// The subtable body; `substitution()` reads from its start.
    FontData data;

    /// Port of `ContextualSubtable::substitution`: a signed word offset plus the
    /// glyph id gives a word index into the subtable.
    std::optional<uint16_t> substitution(int16_t offset, uint16_t glyph) const {
        const int32_t word = int32_t(offset) + int32_t(glyph);
        if (word < 0) return std::nullopt;
        const size_t byte = size_t(word) * 2;
        return data.read_u16(byte);
    }
};

/// Port of `LigatureSubtable`: a legacy machine and the body its absolute offsets
/// index into.
struct LigatureSubtable {
    aat::StateTable state_table;
    FontData data;

    /// Port of `ligature_action`: a `u32` action word at an absolute byte offset.
    std::optional<uint32_t> ligature_action(size_t offset) const { return data.read_u32(offset); }

    /// Port of `component`: a `u16` at an absolute *word* offset.
    std::optional<uint16_t> component(int32_t offset) const {
        if (offset < 0) return std::nullopt;
        return data.read_u16(size_t(offset) * 2);
    }

    /// Port of `ligature`: a glyph id at an absolute byte offset.
    std::optional<uint16_t> ligature(size_t offset) const { return data.read_u16(offset); }
};

/// Port of `InsertionSubtable`: a legacy machine and its glyph array.
struct InsertionSubtable {
    aat::StateTable state_table;
    std::vector<uint16_t> glyphs;
};

/// Port of `SubtableKind`: one parsed `mort` subtable body.
struct SubtableKind {
    std::optional<aat::StateTable> rearrangement;
    std::optional<ContextualSubtable> contextual;
    std::optional<LigatureSubtable> ligature;
    /// Port of `NonContextual`: a bare lookup table.
    std::optional<aat::Lookup> non_contextual;
    std::optional<InsertionSubtable> insertion;
};

/// Port of `Subtable`: the header plus the body its coverage names.
struct Subtable {
    /// Port of `Subtable::HEADER_LEN`: length(u16), coverage(u16), flags(u32).
    static constexpr size_t HEADER_LEN = 8;

    uint16_t length = 0;
    uint16_t coverage = 0;
    uint32_t sub_feature_flags = 0;
    /// Port of `Subtable::data()`: the body after the header.
    FontData body;
    /// Port of `Subtable::kind()`: `nullopt` if the body is unreadable.
    std::optional<SubtableKind> kind;

    /// Port of `Subtable::is_logical`: coverage bit 12.
    [[nodiscard]] bool is_logical() const { return (coverage & 0x1000) != 0; }
    /// Port of `Subtable::is_all_directions`: coverage bit 13.
    [[nodiscard]] bool is_all_directions() const { return (coverage & 0x2000) != 0; }
    /// Port of `Subtable::is_backwards`: coverage bit 14.
    [[nodiscard]] bool is_backwards() const { return (coverage & 0x4000) != 0; }
    /// Port of `Subtable::is_vertical`: coverage bit 15.
    [[nodiscard]] bool is_vertical() const { return (coverage & 0x8000) != 0; }
    /// Port of `Subtable::data()`.
    [[nodiscard]] const FontData& data() const { return body; }
};

/// Port of `Chain`.
struct Chain {
    uint32_t default_flags = 0;
    uint32_t chain_length = 0;
    uint16_t n_feature_entries = 0;
    uint16_t n_subtables = 0;
    std::vector<morx::Feature> features;
    std::vector<Subtable> subtables;
};

/// Port of `Mort`.
class Mort {
public:
    /// Port of `Mort::TAG`.
    static constexpr types::Tag TAG = types::Tag::new_tag("mort");
    /// Port of `Mort::MIN_SIZE`: version, unused, n_chains.
    static constexpr size_t MIN_SIZE = 8;
    /// Port of `Chain::MIN_SIZE`: `default_flags` + `chain_length` + two u16.
    static constexpr size_t CHAIN_HEADER_LEN = 12;

    static std::optional<Mort> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        Mort mort;
        mort.data_ = data;
        return mort;
    }

    uint16_t version() const { return data_.read_u16(0).value_or(0); }
    uint32_t n_chains() const { return data_.read_u32(4).value_or(0); }

    /// Port of `Mort::chains`.
    std::vector<Chain> chains() const {
        std::vector<Chain> out;
        size_t at = MIN_SIZE;
        const uint32_t count = n_chains();
        for (uint32_t i = 0; i < count; ++i) {
            if (at + CHAIN_HEADER_LEN > data_.len()) break;
            Chain chain;
            chain.default_flags = data_.read_u32(at).value_or(0);
            chain.chain_length = data_.read_u32(at + 4).value_or(0);
            chain.n_feature_entries = data_.read_u16(at + 8).value_or(0);
            chain.n_subtables = data_.read_u16(at + 10).value_or(0);
            if (chain.chain_length < CHAIN_HEADER_LEN ||
                at + chain.chain_length > data_.len()) {
                break;
            }

            size_t p = at + CHAIN_HEADER_LEN;
            for (uint16_t f = 0; f < chain.n_feature_entries; ++f) {
                if (p + 12 > at + chain.chain_length) break;
                chain.features.push_back(morx::Feature{*data_.read_u16(p),
                                                       *data_.read_u16(p + 2),
                                                       *data_.read_u32(p + 4),
                                                       *data_.read_u32(p + 8)});
                p += 12;
            }
            for (uint16_t s = 0; s < chain.n_subtables; ++s) {
                if (p + Subtable::HEADER_LEN > at + chain.chain_length) break;
                Subtable sub;
                sub.length = data_.read_u16(p).value_or(0);
                sub.coverage = data_.read_u16(p + 2).value_or(0);
                sub.sub_feature_flags = data_.read_u32(p + 4).value_or(0);
                if (sub.length < Subtable::HEADER_LEN ||
                    p + sub.length > at + chain.chain_length) {
                    break;
                }
                sub.body = data_.slice(p + Subtable::HEADER_LEN, p + sub.length)
                               .value_or(FontData{});
                sub.kind = read_kind(sub.body, sub.coverage);
                const uint16_t length = sub.length;
                chain.subtables.push_back(std::move(sub));
                p += length;
            }

            at += chain.chain_length;
            out.push_back(std::move(chain));
        }
        return out;
    }

private:
    /// Port of `SubtableKind::read_with_args`: the format is the coverage's low
    /// byte; formats 3 and beyond do not exist.
    static std::optional<SubtableKind> read_kind(const FontData& body, uint16_t coverage) {
        const uint8_t format = uint8_t(coverage & 0xFF);
        SubtableKind kind;
        switch (format) {
            case 0: {
                const auto machine = aat::StateTable::read(body, 0);
                if (!machine.has_value()) return std::nullopt;
                kind.rearrangement = *machine;
                return kind;
            }
            case 1: {
                // Contextual: a legacy machine with a two-word payload.
                const auto machine = aat::StateTable::read(body, 2);
                if (!machine.has_value()) return std::nullopt;
                ContextualSubtable sub;
                sub.state_table = *machine;
                sub.data = body;
                kind.contextual = std::move(sub);
                return kind;
            }
            case 2: {
                // Ligature: the legacy machine with no payload; the three arrays
                // are addressed by absolute offsets instead of being read here.
                const auto machine = aat::StateTable::read(body, 0);
                if (!machine.has_value()) return std::nullopt;
                LigatureSubtable sub;
                sub.state_table = *machine;
                sub.data = body;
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
                // Insertion: a two-word payload and a glyph array at the offset
                // the u16 right after the state header gives.
                const auto machine = aat::StateTable::read(body, 2);
                if (!machine.has_value()) return std::nullopt;
                const auto offset = body.read_u16(aat::StateTable::HEADER_LEN);
                if (!offset.has_value() || body.len() < *offset) return std::nullopt;
                InsertionSubtable sub;
                sub.state_table = *machine;
                const size_t n = (body.len() - *offset) / 2;
                sub.glyphs.reserve(n);
                for (size_t i = 0; i < n; ++i) {
                    sub.glyphs.push_back(*body.read_u16(*offset + i * 2));
                }
                kind.insertion = std::move(sub);
                return kind;
            }
            default:
                return std::nullopt;
        }
    }

    FontData data_;
};

} // namespace read_fonts::tables::mort
