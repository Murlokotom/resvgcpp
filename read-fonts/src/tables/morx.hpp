// Port of read-fonts-0.47.0/src/tables/morx.rs (+ generated_morx.rs).
//
// The Apple `morx` table: chains of feature-selected subtables, each a state
// machine or a contextual/ligature substitution. This is the "new" AAT
// substitution engine; `mort` is the older one.
//
// Only the table structure lives here. The state machines themselves are read by
// `harfrust`'s AAT engine, which parses the subtable bodies from the bytes this
// file exposes — the same split as upstream, where the generated reader gives
// raw subtable data and `aat::morx` walks the state tables.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "font_data.hpp"
#include "types.hpp"

namespace read_fonts::tables::morx {

/// Port of `Feature`: one feature selection record in a chain.
struct Feature {
    uint16_t feature_type = 0;
    uint16_t feature_settings = 0;
    uint32_t enable_flags = 0;
    uint32_t disable_flags = 0;
};;

/// Port of `Subtable`: the structure of one subtable. The body stays raw.
struct Subtable {
    /// Port of `Subtable::HEADER_LEN`: length, coverage, sub_feature_flags.
    static constexpr size_t HEADER_LEN = 12;

    uint32_t length = 0;
    uint32_t coverage = 0;
    uint32_t sub_feature_flags = 0;
    /// The subtable body after the header, for the engine's state machines.
    FontData body;

    /// The type from the coverage field's low byte.
    [[nodiscard]] uint8_t type() const { return uint8_t(coverage & 0xFF); }
    /// True if the table is vertical.
    [[nodiscard]] bool is_vertical() const { return (coverage & 0x80000000) != 0; }
    /// True if the table is backwards (applied right-to-left).
    [[nodiscard]] bool is_backwards() const { return (coverage & 0x40000000) != 0; }
    /// True if the table has all-directions semantics.
    [[nodiscard]] bool is_all_directions() const { return (coverage & 0x20000000) != 0; }
};

/// Port of `Chain`: one chain of subtables under a set of feature flags.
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

    uint16_t version() const { return *data_.read_u16(0); }
    uint32_t n_chains() const { return *data_.read_u32(4); }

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
            if (chain.chain_length == 0 || at + chain.chain_length > data_.len()) break;

            size_t p = at + 16;
            for (uint32_t f = 0; f < chain.n_feature_entries; ++f) {
                const auto type = data_.read_u16(p);
                const auto settings = data_.read_u16(p + 2);
                const auto enable = data_.read_u32(p + 4);
                const auto disable = data_.read_u32(p + 8);
                if (!type.has_value() || !settings.has_value() || !enable.has_value() ||
                    !disable.has_value()) {
                    break;
                }
                chain.features.push_back(Feature{*type, *settings, *enable, *disable});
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
                chain.subtables.push_back(std::move(sub));
                p += chain.subtables.back().length;
            }

            at += chain.chain_length;
            out.push_back(std::move(chain));
        }
        return out;
    }

private:
    FontData data_;
};

} // namespace read_fonts::tables::morx
