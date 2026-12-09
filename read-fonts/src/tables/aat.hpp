// Port of read-fonts-0.47.0/src/tables/aat.rs, the parts every AAT table shares:
// the `Lookup` value tables and the state tables.
//
// `Lookup` maps a glyph id to a value in six formats (0, 2, 4, 6, 8, 10). The
// state machines in `morx`, `kerx` and `kern` all run over `StateTable` /
// `ExtendedStateTable`; their differences (legacy byte fields vs extended
// `Lookup` offsets) are the two `StateTableParts` shapes below.

#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "font_data.hpp"
#include "types.hpp"

namespace read_fonts::tables::aat {

/// Port of `LookupValue`: the value type a `Lookup` yields. The port only needs
/// the two the AAT tables use.
enum class LookupValueKind { U16, U32 };

/// The sink `collect_glyphs` writes into.
///
/// `read-fonts` cannot name `harfrust`'s `U32Set` (the dependency points the
/// other way), so the reader takes the one operation it needs. `harfrust` passes
/// a thin wrapper over `U32Set`.
class U32Collector {
public:
    virtual ~U32Collector() = default;
    virtual void insert(uint32_t value) = 0;
};

[[nodiscard]] constexpr size_t lookup_value_size(LookupValueKind kind) {
    return kind == LookupValueKind::U16 ? 2 : 4;
}

/// Port of `Lookup`: a glyph-indexed value table.
///
/// The port reads the value at an index rather than exposing the parsed subtables,
/// because every caller only ever asks for one glyph's value.
class Lookup {
public:
    /// Port of `Lookup::read`.
    static std::optional<Lookup> read(const FontData& data, size_t offset) {
        const auto format = data.read_u16(offset);
        if (!format.has_value()) return std::nullopt;
        Lookup lookup;
        lookup.data_ = data;
        lookup.base_ = offset;
        lookup.format_ = *format;
        return lookup;
    }

    [[nodiscard]] uint16_t format() const { return format_; }

    /// Port of `Lookup::value`, for a 16-bit value.
    std::optional<uint16_t> value_u16(uint16_t index) const {
        const auto v = read_value(index, LookupValueKind::U16);
        return v.has_value() ? std::optional<uint16_t>(uint16_t(*v)) : std::nullopt;
    }

    /// Port of `Lookup::value`, for a 32-bit value.
    std::optional<uint32_t> value_u32(uint16_t index) const {
        return read_value(index, LookupValueKind::U32);
    }

    /// Port of `Lookup::collect_glyphs`: every glyph the lookup covers.
    ///
    /// Used by the AAT preprocessing to answer "can this machine see this
    /// glyph" without a per-glyph probe, so the enum must cover exactly the
    /// indices `value()` would resolve.
    void collect_glyphs(U32Collector& sink,
                        const std::function<bool(uint32_t)>& filter) const {
        switch (format_) {
            case 0: {
                // A dense array; its length is the remaining bytes.
                if (base_ + 2 > data_.len()) return;
                const size_t n = (data_.len() - base_ - 2) / 2;
                for (size_t i = 0; i < n; ++i) {
                    if (filter(uint32_t(i))) sink.insert(uint32_t(i));
                }
                break;
            }
            case 2: {
                const auto n_units = data_.read_u16(base_ + 4);
                if (!n_units.has_value()) return;
                for (size_t i = 0; i < *n_units; ++i) {
                    const auto last = data_.read_u16(base_ + 12 + i * 6);
                    const auto first = data_.read_u16(base_ + 14 + i * 6);
                    const auto value = data_.read_u16(base_ + 16 + i * 6);
                    if (!last.has_value() || !first.has_value() || !value.has_value()) return;
                    if (!filter(*value)) continue;
                    for (uint32_t g = *first; g <= *last; ++g) sink.insert(g);
                }
                break;
            }
            case 4: {
                const auto n_units = data_.read_u16(base_ + 4);
                if (!n_units.has_value()) return;
                for (size_t i = 0; i < *n_units; ++i) {
                    const auto last = data_.read_u16(base_ + 12 + i * 6);
                    const auto first = data_.read_u16(base_ + 14 + i * 6);
                    const auto offset = data_.read_u16(base_ + 16 + i * 6);
                    if (!last.has_value() || !first.has_value() || !offset.has_value()) return;
                    // The value for each covered glyph is read from the offset
                    // array, so the filter sees each one.
                    for (uint32_t g = *first; g <= *last; ++g) {
                        const auto v = read_value(uint16_t(g), LookupValueKind::U16);
                        if (v.has_value() && filter(*v)) sink.insert(g);
                    }
                }
                break;
            }
            case 6: {
                const auto n_units = data_.read_u16(base_ + 4);
                if (!n_units.has_value()) return;
                const size_t entry = 2 + 2;
                for (size_t i = 0; i < *n_units; ++i) {
                    const auto glyph = data_.read_u16(base_ + 12 + i * entry);
                    const auto value = data_.read_u16(base_ + 12 + i * entry + 2);
                    if (!glyph.has_value() || !value.has_value()) return;
                    if (filter(*value)) sink.insert(*glyph);
                }
                break;
            }
            case 8: {
                const auto first = data_.read_u16(base_ + 2);
                const auto count = data_.read_u16(base_ + 4);
                if (!first.has_value() || !count.has_value()) return;
                for (uint32_t i = 0; i < *count; ++i) {
                    if (filter(uint32_t(*first) + i)) sink.insert(uint32_t(*first) + i);
                }
                break;
            }
            case 10: {
                const auto first = data_.read_u16(base_ + 4);
                const auto count = data_.read_u16(base_ + 6);
                if (!first.has_value() || !count.has_value()) return;
                for (uint32_t i = 0; i < *count; ++i) {
                    if (filter(uint32_t(*first) + i)) sink.insert(uint32_t(*first) + i);
                }
                break;
            }
            default: return;
        }
    }

private:
    /// The shared body of `Lookup::{0,2,4,6,8,10}::value`.
    ///
    /// Record offsets, which is where a hand-written reader goes wrong:
    ///  * format 0  values start at 2, one per glyph;
    ///  * format 2  a **12-byte** header, then `n_units` records of
    ///              `(last, first, value)` - six bytes each, starting at +12;
    ///  * format 4  the same 12-byte header and six-byte records, but the record
    ///              holds an offset to a value array indexed from `first`;
    ///  * format 6  the same 12-byte header, then `(glyph, value)` records
    ///              starting at +12;
    ///  * format 8  `(first_glyph, glyph_count)` then the values;
    ///  * format 10 `(unit_size, first_glyph, glyph_count)` then the values.
    std::optional<uint32_t> read_value(uint16_t index, LookupValueKind kind) const {
        const size_t size = lookup_value_size(kind);
        const auto read_at = [&](size_t at) -> std::optional<uint32_t> {
            if (kind == LookupValueKind::U16) {
                const auto v = data_.read_u16(at);
                return v.has_value() ? std::optional<uint32_t>(*v) : std::nullopt;
            }
            return data_.read_u32(at);
        };

        switch (format_) {
            case 0: {
                // An array indexed by glyph id.
                return read_at(base_ + 2 + size_t(index) * size);
            }
            case 2: {
                const auto n_units = data_.read_u16(base_ + 4);
                if (!n_units.has_value()) return std::nullopt;
                size_t lo = 0;
                size_t hi = *n_units;
                size_t found = 0;
                bool exact = false;
                while (lo < hi) {
                    const size_t mid = lo + (hi - lo) / 2;
                    const auto first = segment_first(mid);
                    if (!first.has_value()) return std::nullopt;
                    if (*first < index) {
                        lo = mid + 1;
                    } else if (*first > index) {
                        hi = mid;
                    } else {
                        found = mid;
                        exact = true;
                        break;
                    }
                }
                if (!exact) {
                    if (lo == 0) return std::nullopt;
                    found = lo - 1;
                }
                const auto last = segment_last(found);
                const auto first = segment_first(found);
                if (!last.has_value() || !first.has_value()) return std::nullopt;
                if (index < *first || index > *last) return std::nullopt;
                return read_at(base_ + 12 + found * 6 + 4);
            }
            case 4: {
                const auto n_units = data_.read_u16(base_ + 4);
                if (!n_units.has_value()) return std::nullopt;
                size_t lo = 0;
                size_t hi = *n_units;
                size_t found = 0;
                bool exact = false;
                while (lo < hi) {
                    const size_t mid = lo + (hi - lo) / 2;
                    const auto first = segment_first(mid);
                    if (!first.has_value()) return std::nullopt;
                    if (*first < index) {
                        lo = mid + 1;
                    } else if (*first > index) {
                        hi = mid;
                    } else {
                        found = mid;
                        exact = true;
                        break;
                    }
                }
                if (!exact) {
                    if (lo == 0) return std::nullopt;
                    found = lo - 1;
                }
                const auto last = segment_last(found);
                const auto first = segment_first(found);
                const auto offset = data_.read_u16(base_ + 12 + found * 6 + 4);
                if (!last.has_value() || !first.has_value() || !offset.has_value()) {
                    return std::nullopt;
                }
                if (index < *first || index > *last) return std::nullopt;
                return read_at(base_ + *offset + size_t(index - *first) * size);
            }
            case 6: {
                // Sorted (glyph, value) records.
                const auto n_units = data_.read_u16(base_ + 4);
                if (!n_units.has_value()) return std::nullopt;
                const size_t entry = 2 + size;
                size_t lo = 0;
                size_t hi = *n_units;
                while (lo < hi) {
                    const size_t mid = lo + (hi - lo) / 2;
                    const auto glyph = data_.read_u16(base_ + 12 + mid * entry);
                    if (!glyph.has_value()) return std::nullopt;
                    if (*glyph < index) {
                        lo = mid + 1;
                    } else if (*glyph > index) {
                        hi = mid;
                    } else {
                        return read_at(base_ + 12 + mid * entry + 2);
                    }
                }
                return std::nullopt;
            }
            case 8: {
                // A contiguous run: first glyph, count, then the values.
                const auto first = data_.read_u16(base_ + 2);
                const auto count = data_.read_u16(base_ + 4);
                if (!first.has_value() || !count.has_value()) return std::nullopt;
                if (index < *first || index >= uint16_t(*first + *count)) return std::nullopt;
                return read_at(base_ + 6 + size_t(index - *first) * size);
            }
            case 10: {
                // A run: unit size, first glyph, count, then the values.
                const auto first = data_.read_u16(base_ + 4);
                const auto count = data_.read_u16(base_ + 6);
                if (!first.has_value() || !count.has_value()) return std::nullopt;
                if (index < *first || index >= uint16_t(*first + *count)) return std::nullopt;
                return read_at(base_ + 8 + size_t(index - *first) * size);
            }
            default:
                return std::nullopt;
        }
    }

    /// `LookupSegment2::first_glyph` / `LookupSegment4::first_glyph`: the
    /// second u16 of the six-byte record.
    std::optional<uint16_t> segment_first(size_t i) const {
        return data_.read_u16(base_ + 14 + i * 6);
    }
    /// `LookupSegment2::last_glyph` / `LookupSegment4::last_glyph`: the first.
    std::optional<uint16_t> segment_last(size_t i) const {
        return data_.read_u16(base_ + 12 + i * 6);
    }

    FontData data_;
    size_t base_ = 0;
    uint16_t format_ = 0;
};

/// Port of `StateEntry`: one cell of a state table.
struct StateEntry {
    /// Index of the next state.
    ///
    /// Signed because legacy (`kern`/`mort`) tables number the rows before the
    /// initial state negatively (Apple's pre-initial-state layout); extended
    /// tables only ever resolve to non-negative indices.
    int32_t new_state = 0;
    /// Flag values, table specific.
    uint16_t flags = 0;
    /// The payload (`mark_index`/`current_index` for contextual tables, the
    /// insert indices for insertion tables, or nothing).
    uint16_t payload_mark = 0;
    uint16_t payload_current = 0;
    /// True when the table carries a two-word payload.
    bool has_payload = false;
};

/// Port of `ExtendedStateTable`: the `morx`/`kerx` form, with 32-bit offsets.
///
/// The state array is indexed by `state * n_classes + class` and holds an entry
/// index; the entry table holds `StateEntry` records. `class()` maps a glyph to
/// its class through a `Lookup` table.
class ExtendedStateTable {
public:
    /// Port of `ExtendedStateTable::HEADER_LEN`: four u32 fields.
    static constexpr size_t HEADER_LEN = 16;

    /// Port of `ExtendedStateTable::read`.
    static std::optional<ExtendedStateTable> read(const FontData& data) {
        if (data.len() < HEADER_LEN) return std::nullopt;
        const auto n_classes = data.read_u32(0);
        const auto class_off = data.read_u32(4);
        const auto state_off = data.read_u32(8);
        const auto entry_off = data.read_u32(12);
        if (!n_classes.has_value() || !class_off.has_value() || !state_off.has_value() ||
            !entry_off.has_value()) {
            return std::nullopt;
        }
        ExtendedStateTable out;
        out.data_ = data;
        out.n_classes_ = *n_classes;
        out.class_offset_ = *class_off;
        out.state_offset_ = *state_off;
        out.entry_offset_ = *entry_off;
        const auto class_table = Lookup::read(data, *class_off);
        if (!class_table.has_value()) return std::nullopt;
        out.class_table_ = *class_table;
        return out;
    }

    [[nodiscard]] size_t n_classes() const { return n_classes_; }
    /// Port of `ExtendedStateTable::class_table`: the glyph -> class lookup.
    [[nodiscard]] const Lookup& class_table() const { return class_table_; }
    /// Port of the `state_array` slice: u16 cells from the offset to the end.
    [[nodiscard]] FontData state_array() const { return data_; }
    /// Port of `ExtendedStateTable::header.state_array_offset()`.
    [[nodiscard]] uint32_t state_array_offset() const { return state_offset_; }

    /// Port of `ExtendedStateTable::class`: a glyph's class, with the deleted
    /// glyph handled before the lookup as upstream does.
    ///
    /// The reserved class values are `class::END_OF_TEXT = 0`,
    /// `class::OUT_OF_BOUNDS = 1` and `class::DELETED_GLYPH = 2`; a machine's
    /// real classes start at 3.
    std::optional<uint16_t> class_of(uint32_t glyph) const {
        if (glyph > 0xFFFF) return std::nullopt;
        if (glyph == 0xFFFF) return 2;  // class::DELETED_GLYPH
        return class_table_.value_u16(uint16_t(glyph));
    }

    /// Port of `ExtendedStateTable::entry`.
    std::optional<StateEntry> entry(int32_t state, uint16_t klass) const {
        size_t cls = klass;
        if (cls >= n_classes_) cls = 1;  // class::OUT_OF_BOUNDS
        if (state < 0) return std::nullopt;

        const size_t state_ix = size_t(state) * n_classes_ + cls;
        const auto entry_ix = data_.read_u16(state_offset_ + state_ix * 2);
        if (!entry_ix.has_value()) return std::nullopt;

        const size_t at = entry_offset_ + size_t(*entry_ix) * state_entry_size();
        return read_entry(at);
    }

    /// Port of `StateEntry::RAW_BYTE_LEN`: newState, flags, then the payload.
    ///
    /// `morx`/`kerx` carry two u16 payload words for the contextual and
    /// insertion types; the port always reads two when the table has room,
    /// which is what the type-dependent length amounts to.
    [[nodiscard]] size_t state_entry_size() const { return 8; }

private:
    /// Port of `StateEntry::read_with_args`.
    std::optional<StateEntry> read_entry(size_t at) const {
        const auto new_state = data_.read_u16(at);
        const auto flags = data_.read_u16(at + 2);
        if (!new_state.has_value() || !flags.has_value()) return std::nullopt;
        StateEntry out;
        out.new_state = int32_t(*new_state);
        out.flags = *flags;
        if (const auto mark = data_.read_u16(at + 4); mark.has_value()) {
            out.payload_mark = *mark;
            out.has_payload = true;
        }
        if (const auto current = data_.read_u16(at + 6); current.has_value()) {
            out.payload_current = *current;
        }
        return out;
    }

    FontData data_;
    uint32_t n_classes_ = 0;
    uint32_t class_offset_ = 0;
    uint32_t state_offset_ = 0;
    uint32_t entry_offset_ = 0;
    Lookup class_table_;
};

/// Port of `StateTable`: the legacy (`kern`/`mort`) form.
///
/// The header is a state count plus three *byte offsets* into the table, and
/// the rows are laid out as `class_count` can vary per row, so an entry's
/// position is the byte offset stored in the state row.
class StateTable {
public:
    /// Port of `StateTable::HEADER_LEN`: n_classes(u16), then three u16 offsets.
    static constexpr size_t HEADER_LEN = 8;

    /// Port of `StateTable::read`.
    ///
    /// `payload_words` is the payload width in `u16` words: 0 for `kern` (whose
    /// entries are `newState` + `flags` only, upstream's `NoPayload`), 1 for
    /// `mort`'s contextual and insertion machines, whose entries carry two
    /// `i16`/`u16` payload words.
    static std::optional<StateTable> read(const FontData& data, size_t payload_words = 0) {
        if (data.len() < HEADER_LEN) return std::nullopt;
        StateTable out;
        out.data_ = data;
        out.payload_words_ = payload_words;
        out.n_classes_ = data.read_u16(0).value_or(0);
        out.class_offset_ = data.read_u16(2).value_or(0);
        out.state_offset_ = data.read_u16(4).value_or(0);
        out.entry_offset_ = data.read_u16(6).value_or(0);
        // Port of `StateTable::from_parts`: an empty class table is malformed,
        // not a machine with no classes.
        if (out.n_classes_ == 0) return std::nullopt;
        return out;
    }

    [[nodiscard]] size_t n_classes() const { return n_classes_; }
    /// Port of `StateTable::header.state_size()`: the class count.
    [[nodiscard]] uint16_t state_size() const { return n_classes_; }
    /// Port of `StateTable::header.state_array_offset()`.
    [[nodiscard]] uint16_t state_array_offset() const { return state_offset_; }
    /// Port of the `state_array` slice: bytes from the offset to the table end.
    [[nodiscard]] FontData state_array() const { return data_; }
    /// Port of `ClassSubtable::first_glyph`.
    [[nodiscard]] uint16_t class_first_glyph() const {
        return data_.read_u16(class_offset_).value_or(0);
    }
    /// Port of `ClassSubtable::n_glyphs`.
    [[nodiscard]] uint16_t class_count() const {
        return data_.read_u16(class_offset_ + 2).value_or(0);
    }
    /// Port of `ClassSubtable::class_array()[i]`.
    [[nodiscard]] std::optional<uint8_t> class_at(size_t i) const {
        if (i >= class_count()) return std::nullopt;
        return data_.read_u8(class_offset_ + 4 + i);
    }

    /// Port of `StateTable::class`.
    ///
    /// The class table is a `ClassSubtable`: `first_glyph(u16)`, `n_glyphs(u16)`
    /// and then one byte per glyph. A glyph below `first_glyph` or past the
    /// array is *out of bounds* (error), not class 0 - the caller's fallback
    /// decides what an out-of-bounds glyph means.
    std::optional<uint8_t> class_of(uint32_t glyph) const {
        if (glyph > 0xFFFF) return std::nullopt;
        if (glyph == 0xFFFF) return 2;  // class::DELETED_GLYPH

        const auto first_glyph = data_.read_u16(class_offset_);
        const auto n_glyphs = data_.read_u16(class_offset_ + 2);
        if (!first_glyph.has_value() || !n_glyphs.has_value()) return std::nullopt;
        if (glyph < *first_glyph) return std::nullopt;
        const uint32_t ix = glyph - *first_glyph;
        if (ix >= *n_glyphs) return std::nullopt;
        return data_.read_u8(class_offset_ + 4 + size_t(ix));
    }

    /// Port of the legacy `StateTable::entry`.
    ///
    /// Two things differ from the extended form, and both matter:
    ///  * the class argument is a `u8` (legacy class tables are byte-sized),
    ///  * `newState` in the entry is a byte offset into the *state array*, not
    ///    a state index, so it is converted by `(newState - stateArrayOffset) /
    ///    nClasses`.
    ///
    /// Negative states are legal: the rows before `state_array_offset` hold
    /// Apple's pre-initial states, so a negative state reads those bytes.
    std::optional<StateEntry> entry(int32_t state, uint8_t klass) const {
        size_t cls = klass;
        if (cls >= n_classes_) cls = 1;  // class::OUT_OF_BOUNDS

        int64_t entry_ix = 0;
        if (state >= 0) {
            // One byte per cell, as upstream's `state_array: &'a [u8]`.
            const auto v = data_.read_u8(state_offset_ + size_t(state) * n_classes_ + cls);
            if (!v.has_value()) return std::nullopt;
            entry_ix = *v;
        } else {
            // The row lives before the array: index from the table base.
            const int64_t cell = int64_t(state_offset_) + int64_t(state) * int64_t(n_classes_) +
                                 int64_t(cls);
            if (cell < 0 || uint64_t(cell) >= data_.len()) return std::nullopt;
            const auto bytes = data_.bytes();
            entry_ix = bytes[size_t(cell)];
        }

        // The cell already holds a *byte* offset into the entry table (upstream
        // multiplies by `RAW_BYTE_LEN` only for the extended form, where the
        // state array stores an entry index). Ending exactly at the table end
        // is legal, hence `>` rather than `>=`.
        if (entry_ix < 0 || entry_ix > int64_t(data_.len()) - int64_t(entry_offset_)) {
            return std::nullopt;
        }
        auto entry = read_entry(entry_offset_ + size_t(entry_ix));
        if (!entry.has_value()) return std::nullopt;

        // Convert the byte offset into a state index: `(newState - offset) /
        // nClasses`, matching upstream (the state array is byte-indexed, so the
        // per-state stride is `nClasses` bytes).
        const int32_t offset = int32_t(state_offset_);
        const int32_t diff = entry->new_state - offset;
        entry->new_state = diff / int32_t(n_classes_);
        return entry;
    }

    /// Port of `StateEntry::RAW_BYTE_LEN` for the legacy form:
    /// `newState` + `flags` + the payload words.
    [[nodiscard]] size_t state_entry_size() const { return 4 + payload_words_ * 2; }

    /// The payload width this table was read with, in `u16` words.
    [[nodiscard]] size_t payload_words() const { return payload_words_; }

    /// Port of `StateTable::read_value::<i16>`: an entry's kerning value, read
    /// from the subtable's own bytes at `offset`.
    std::optional<int16_t> read_value_i16(uint16_t offset) const { return data_.read_i16(offset); }

private:
    /// Port of `StateEntry::read_with_args`, the legacy shape: the on-disk
    /// `newState` is an unsigned byte offset, so it starts positive here and is
    /// rebased by the caller.
    std::optional<StateEntry> read_entry(size_t at) const {
        const auto new_state = data_.read_u16(at);
        const auto flags = data_.read_u16(at + 2);
        if (!new_state.has_value() || !flags.has_value()) return std::nullopt;
        StateEntry out;
        out.new_state = int32_t(*new_state);
        out.flags = *flags;
        if (payload_words_ > 0) {
            // Port of `StateEntry<T>`'s payload: `mort`'s contextual entry is two
            // signed word offsets, its insertion entry two table indices. Both
            // are two words, and the caller knows which it asked for.
            const auto first = data_.read_u16(at + 4);
            const auto second = data_.read_u16(at + 6);
            if (!first.has_value() || !second.has_value()) return std::nullopt;
            out.payload_mark = *first;
            out.payload_current = *second;
            out.has_payload = true;
        }
        return out;
    }

private:
    FontData data_;
    uint16_t n_classes_ = 0;
    uint16_t class_offset_ = 0;
    uint16_t state_offset_ = 0;
    uint16_t entry_offset_ = 0;
    size_t payload_words_ = 0;
};

} // namespace read_fonts::tables::aat
