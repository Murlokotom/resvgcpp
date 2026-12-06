// Port of read-fonts-0.47.0/generated/font.rs
//
// The table directory (and TTC header) are the fixed-size headers every SFNT
// file starts with. Rust keeps the raw bytes in a `TableDataRef` and reads the
// header fields through pointer casts; the port keeps the `FontData` and reads
// the same offsets, which gives identical validation: `read` only checks the
// minimum size, and every later field access is a bounds-checked read.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "font_data.hpp"
#include "types.hpp"
#include "version.hpp"

namespace read_fonts {

/// Port of `TableRecord`.
struct TableRecord {
    /// Table identifier.
    types::Tag tag;
    /// Checksum for the table.
    uint32_t checksum = 0;
    /// Offset from the beginning of the font data.
    uint32_t offset = 0;
    /// Length of the table.
    uint32_t length = 0;

    /// Port of `TableRecord::RAW_BYTE_LEN`.
    static constexpr size_t RAW_BYTE_LEN = 16;
};

/// Port of `TableDirectory`.
class TableDirectory {
public:
    /// Port of `TableDirectory::MIN_SIZE`.
    static constexpr size_t MIN_SIZE = 12;

    /// Port of `TableDirectory::read`: only the minimum size is required, and
    /// the record array is decoded lazily (unreadable means empty).
    static std::optional<TableDirectory> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        TableDirectory dir;
        dir.data_ = data;
        return dir;
    }

    /// 0x00010000 or 0x4F54544F
    uint32_t sfnt_version() const { return *data_.read_u32(0); }
    /// Number of tables.
    uint16_t num_tables() const { return *data_.read_u16(4); }
    uint16_t search_range() const { return *data_.read_u16(6); }
    uint16_t entry_selector() const { return *data_.read_u16(8); }
    uint16_t range_shift() const { return *data_.read_u16(10); }

    /// Port of `TableDirectory::table_records`: an out-of-bounds or
    /// unaligned range reads as an empty array in Rust, which is what a
    /// truncated directory behaves like here.
    const std::vector<TableRecord>& table_records() const {
        if (!records_read_) {
            records_read_ = true;
            const size_t start = 12;
            const size_t end = start + size_t(num_tables()) * TableRecord::RAW_BYTE_LEN;
            if (end <= data_.len() && (end - start) % TableRecord::RAW_BYTE_LEN == 0) {
                const auto bytes = data_.bytes();
                const size_t count = (end - start) / TableRecord::RAW_BYTE_LEN;
                records_.reserve(count);
                for (size_t i = 0; i < count; ++i) {
                    const size_t at = start + i * TableRecord::RAW_BYTE_LEN;
                    records_.push_back(TableRecord{
                        types::Tag{be_u32(bytes, at).value_or(0)},
                        be_u32(bytes, at + 4).value_or(0),
                        be_u32(bytes, at + 8).value_or(0),
                        be_u32(bytes, at + 12).value_or(0),
                    });
                }
            }
        }
        return records_;
    }

    /// Port of `TableDirectory::is_sorted`.
    bool is_sorted() const {
        uint32_t last_tag = 0;
        for (const auto& rec : table_records()) {
            if (rec.tag.value <= last_tag) return false;
            last_tag = rec.tag.value;
        }
        return true;
    }

    /// Port of `offset_data()`.
    const FontData& offset_data() const { return data_; }

private:
    FontData data_;
    mutable std::vector<TableRecord> records_;
    mutable bool records_read_ = false;
};

/// Port of `TTCHeader`.
class TTCHeader {
public:
    /// Port of `TTCHeader::MIN_SIZE`.
    static constexpr size_t MIN_SIZE = 12;

    static std::optional<TTCHeader> read(const FontData& data) {
        if (data.len() < MIN_SIZE) return std::nullopt;
        TTCHeader header;
        header.data_ = data;
        return header;
    }

    /// Font Collection ID string: "ttcf"
    types::Tag ttc_tag() const { return types::Tag{*data_.read_u32(0)}; }
    /// Major/minor version of the TTC Header
    font_types::MajorMinor version() const {
        return font_types::MajorMinor{*data_.read_u16(4), *data_.read_u16(6)};
    }
    /// Number of fonts in TTC
    uint32_t num_fonts() const { return *data_.read_u32(8); }

    const FontData& offset_data() const { return data_; }

private:
    FontData data_;
};

/// Port of `TTC_HEADER_TAG` (`ttcf`).
inline constexpr types::Tag TTC_HEADER_TAG = types::Tag::new_tag("ttcf");
/// Port of the three accepted SFNT versions.
inline constexpr uint32_t TT_SFNT_VERSION = 0x00010000;
inline constexpr uint32_t CFF_SFNT_VERSION = 0x4F54544F;   // 'OTTO'
inline constexpr uint32_t TRUE_SFNT_VERSION = 0x74727565;  // 'true'

class FontRef;

/// Port of `CollectionRef`: a font collection (`.ttc`) and its font offsets.
class CollectionRef {
public:
    /// Port of `CollectionRef::new`. `nullopt` covers every `ReadError` the
    /// Rust constructor can return (not a `ttcf` file, truncated directory
    /// list); callers treat that as "not a collection".
    static std::optional<CollectionRef> new_(const FontData& data);

    /// Port of `CollectionRef::len`.
    uint32_t len() const { return uint32_t(offsets_.size()); }
    /// Port of `CollectionRef::is_empty`.
    bool is_empty() const { return offsets_.empty(); }

    /// Port of `CollectionRef::get`.
    std::optional<FontRef> get(uint32_t index) const;

    /// Port of `CollectionRef::iter` (materialized, since Rust's is lazy).
    std::vector<std::optional<FontRef>> iter() const;

    const FontData& data() const { return data_; }

private:
    FontData data_;
    std::vector<uint32_t> offsets_;
};

/// Port of `FontRef`: an in-memory font (a single SFNT or one TTC member).
///
/// `table_data` reproduces the Rust lookup exactly: binary search when the
/// directory is strictly sorted by tag, a linear scan otherwise, and any
/// table whose bytes do not fit in the file reads as missing.
class FontRef {
public:
    FontRef() = default;

    /// Port of `FontRef::new` (`new` is a keyword, hence `new_`).
    static std::optional<FontRef> new_(const FontData& data);

    /// Port of `FontRef::from_index`: a single font only accepts index 0.
    static std::optional<FontRef> from_index(const FontData& data, uint32_t index);

    /// Port of `FontRef::data`.
    const FontData& data() const { return data_; }

    /// Port of `FontRef::ttc_index`.
    std::optional<uint32_t> ttc_index() const {
        if (!in_ttc_) return std::nullopt;
        return ttc_index_;
    }

    /// Port of `FontRef::table_directory`.
    const TableDirectory& table_directory() const { return table_directory_; }

    /// Port of `TableProvider::data_for_tag` / `FontRef::table_data`.
    std::optional<FontData> table_data(types::Tag tag) const;

    /// Port of `TableProvider` for one table: `D::read(bytes)`. A missing or
    /// unparsable table is `nullopt`, matching `TableIsMissing`/parse errors.
    template <typename D>
    std::optional<D> table() const {
        auto bytes = table_data(D::TAG);
        if (!bytes) return std::nullopt;
        return D::read(*bytes);
    }

    /// Port of `FontRef::with_table_directory`.
    static std::optional<FontRef> with_table_directory(const FontData& data,
                                                       const TableDirectory& directory,
                                                       std::optional<uint32_t> ttc_index);

private:
    FontData data_;
    TableDirectory table_directory_;
    uint32_t ttc_index_ = 0;
    bool in_ttc_ = false;
    bool table_directory_sorted_ = false;
};

/// Port of `FileRef`: either a single font or a collection.
class FileRef {
public:
    enum class Kind { Font, Collection };

    /// Port of `FileRef::new` (`new` is a keyword, hence `new__`; the double
    /// underscore keeps the name distinct from `FontRef::new_` for readers).
    static FileRef new__(const FontData& data);

    Kind kind() const { return kind_; }
    bool is_font() const { return kind_ == Kind::Font && font_.has_value(); }
    bool is_collection() const { return kind_ == Kind::Collection; }

    /// Port of `FileRef::Font(font)` payload access.
    std::optional<FontRef> font() const { return font_; }
    /// Port of `FileRef::Collection(collection)` payload access.
    const CollectionRef& collection() const { return collection_; }

    /// Port of `FileRef::fonts`.
    std::vector<std::optional<FontRef>> fonts() const {
        if (is_font()) return {font_};
        if (kind_ == Kind::Collection) return collection_.iter();
        return {};
    }

private:
    Kind kind_ = Kind::Font;
    std::optional<FontRef> font_;
    CollectionRef collection_;
};

} // namespace read_fonts
