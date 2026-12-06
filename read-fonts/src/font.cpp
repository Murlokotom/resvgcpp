// Port of read-fonts-0.47.0/src/lib.rs (`FileRef` / `CollectionRef` /
// `FontRef`) and the `TableDirectory::is_sorted` helper.
//
// Everything is a borrowed view of one byte buffer, exactly as in Rust: the
// only validation is what each constructor performs, and every table lookup
// slices the original data so a table that claims to run past the end is
// missing rather than truncated.
#include "font.hpp"

namespace read_fonts {

namespace {

/// Port of `FontData::read_array` for `u32` (used by the TTC offset list):
/// out of bounds or a length that is not a multiple of four reads as empty,
/// which is what `unwrap_or_default` does at every Rust call site.
std::vector<uint32_t> read_u32_array(const FontData& data, size_t start, size_t end) {
    std::vector<uint32_t> out;
    if (start > data.len() || end > data.len() || end < start) return out;
    const size_t len = end - start;
    if (len % 4 != 0) return out;
    out.reserve(len / 4);
    for (size_t i = 0; i < len; i += 4) {
        out.push_back(be_u32(data.bytes(), start + i).value_or(0));
    }
    return out;
}

} // namespace

// ---------------------------------------------------------------- CollectionRef

/// Port of `CollectionRef::new`.
std::optional<CollectionRef> CollectionRef::new_(const FontData& data) {
    const auto header = TTCHeader::read(data);
    if (!header) return std::nullopt;
    if (!(header->ttc_tag() == TTC_HEADER_TAG)) return std::nullopt;

    // `usize::try_from(num_fonts).checked_mul(4).checked_add(12)`.
    const uint64_t count = uint64_t(header->num_fonts());
    if (count * 4 + 12 > UINT64_MAX) return std::nullopt;
    const size_t legacy_end = size_t(count * 4 + 12);

    const auto version = header->version();
    std::vector<uint32_t> offsets;
    if ((version.major == 1 || version.major == 2) && version.minor >= 1) {
        // ISO/IEC 14496-22:2026 places the extended directory list after the
        // original list and, for version 2.1, the three DSIG fields.
        const size_t count_pos = legacy_end + (version.major == 2 ? 12 : 0);
        const auto ext_count = data.read_u32(count_pos);
        if (!ext_count) return std::nullopt;
        const size_t start = count_pos + 4;
        const size_t end = start + size_t(*ext_count) * 4;
        offsets = read_u32_array(data, start, end);
    } else {
        offsets = read_u32_array(data, 12, legacy_end);
    }
    CollectionRef ref;
    ref.data_ = data;
    ref.offsets_ = std::move(offsets);
    return ref;
}

/// Port of `CollectionRef::get`.
std::optional<FontRef> CollectionRef::get(uint32_t index) const {
    if (index >= offsets_.size()) return std::nullopt;
    const size_t offset = offsets_[index];
    const auto table_dir_data = data_.split_off(offset);
    if (!table_dir_data) return std::nullopt;
    const auto directory = TableDirectory::read(*table_dir_data);
    if (!directory) return std::nullopt;
    return FontRef::with_table_directory(data_, *directory, index);
}

/// Port of `CollectionRef::iter`.
std::vector<std::optional<FontRef>> CollectionRef::iter() const {
    std::vector<std::optional<FontRef>> out;
    out.reserve(offsets_.size());
    for (uint32_t i = 0; i < len(); ++i) out.push_back(get(i));
    return out;
}

// ---------------------------------------------------------------- FontRef

/// Port of `FontRef::new`.
std::optional<FontRef> FontRef::new_(const FontData& data) {
    const auto directory = TableDirectory::read(data);
    if (!directory) return std::nullopt;
    return FontRef::with_table_directory(data, *directory, std::nullopt);
}

/// Port of `FontRef::with_table_directory`.
std::optional<FontRef> FontRef::with_table_directory(const FontData& data,
                                                     const TableDirectory& directory,
                                                     std::optional<uint32_t> ttc_index) {
    const uint32_t version = directory.sfnt_version();
    if (version != TT_SFNT_VERSION && version != CFF_SFNT_VERSION &&
        version != TRUE_SFNT_VERSION) {
        return std::nullopt;
    }
    FontRef font;
    font.data_ = data;
    font.table_directory_ = directory;
    font.ttc_index_ = ttc_index.value_or(0);
    font.in_ttc_ = ttc_index.has_value();
    font.table_directory_sorted_ = directory.is_sorted();
    return font;
}

/// Port of `FontRef::table_data`.
std::optional<FontData> FontRef::table_data(types::Tag tag) const {
    const auto& records = table_directory_.table_records();
    std::optional<size_t> entry;
    if (table_directory_sorted_) {
        // `binary_search_by` over a sorted-by-tag record array.
        size_t lo = 0;
        size_t hi = records.size();
        while (lo < hi) {
            const size_t mid = (lo + hi) / 2;
            const uint32_t value = records[mid].tag.value;
            if (value < tag.value) {
                lo = mid + 1;
            } else if (value > tag.value) {
                hi = mid;
            } else {
                entry = mid;
                break;
            }
        }
    } else {
        for (size_t i = 0; i < records.size(); ++i) {
            if (records[i].tag.value == tag.value) {
                entry = i;
                break;
            }
        }
    }
    if (!entry) return std::nullopt;

    const auto& record = records[*entry];
    // `Offset32::new(record.offset()).non_null()`: offset 0 means "absent".
    if (record.offset == 0) return std::nullopt;
    const size_t start = record.offset;
    const size_t len = record.length;
    if (start > data_.len() || data_.len() - start < len) return std::nullopt;
    return data_.slice(start, start + len);
}

// ---------------------------------------------------------------- FileRef

/// Port of `FileRef::new`: a collection header wins over a plain font.
FileRef FileRef::new__(const FontData& data) {
    if (auto collection = CollectionRef::new_(data)) {
        FileRef ref;
        ref.kind_ = Kind::Collection;
        ref.collection_ = std::move(*collection);
        return ref;
    }
    FileRef ref;
    ref.kind_ = Kind::Font;
    ref.font_ = FontRef::new_(data);
    return ref;
}

/// Port of `FontRef::from_index` (which is what `FileRef` users call).
std::optional<FontRef> FontRef::from_index(const FontData& data, uint32_t index) {
    const auto file = FileRef::new__(data);
    if (file.is_font()) {
        if (index == 0) return file.font();
        return std::nullopt;
    }
    return file.collection().get(index);
}

} // namespace read_fonts
