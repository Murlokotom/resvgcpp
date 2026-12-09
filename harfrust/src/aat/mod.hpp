// Port of harfrust-0.16.1/src/aat/mod.rs (the data half).
//
// `AatData` is the font's AAT tables plus the parsed subtables; `AatCache` owns
// them and builds each lazily on first use, because a font without AAT tables
// should cost nothing.
//
// C++ deviation: Rust's `Yoke` keeps a parsed table alive by borrowing the font's
// bytes through an `Arc<Tables>`. The port's `ShaperFont` owns its `FontData`
// slices for the font's lifetime, so the caches hold values instead of a
// self-referential yoke, and `AatData` is a plain reference to them.

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "tables/ankr.hpp"
#include "tables/feat.hpp"
#include "tables/kern.hpp"
#include "tables/kerx.hpp"
#include "tables/ltag.hpp"
#include "tables/morx.hpp"
#include "tables/mort.hpp"
#include "tables/trak.hpp"

namespace harfrust::aat {
struct KernTableCache;
struct KerxTableCache;
struct MorphTableCache;
class AatCache;
} // namespace harfrust::aat

namespace harfrust::aat {

/// Port of `MAX_SUBTABLES`: a `kern`/`kerx`/`mort`/`morx` table declaring more
/// is ignored. Each applied subtable walks the whole buffer, so this bounds it.
inline constexpr uint32_t MAX_SUBTABLES = 1024;

/// Port of `is_within_subtable_limit`.
inline bool is_within_subtable_limit(const std::vector<uint32_t>& counts) {
    uint32_t total = 0;
    for (uint32_t count : counts) {
        total = uint64_t(total) + count > UINT32_MAX ? UINT32_MAX : total + count;
        if (total > MAX_SUBTABLES) return false;
    }
    return true;
}

/// Port of `CachedAatTables`: the parsed tables held for the font's lifetime.
struct AatTables {
    std::optional<read_fonts::tables::morx::Morx> morx;
    std::optional<read_fonts::tables::mort::Mort> mort;
    std::optional<read_fonts::tables::ankr::Ankr> ankr;
    std::optional<read_fonts::tables::kern::Kern> kern;
    std::optional<read_fonts::tables::kerx::Kerx> kerx;
    std::optional<read_fonts::tables::trak::Trak> trak;
    std::optional<read_fonts::tables::feat::Feat> feat;
    std::optional<read_fonts::tables::ltag::Ltag> ltag;
    uint32_t num_glyphs = 0;
};

/// Port of `EMPTY_AAT_TABLES`: what a font with no AAT data sees.
inline const AatTables EMPTY_AAT_TABLES{};

/// Port of `AatData`: a borrowed view of the tables (and, once the engine lands,
/// of its accelerators).
class AatData {
public:
    AatData() = default;
    explicit AatData(const AatTables* tables) : tables_(tables) {}

    /// Points the view at another table set; the member is re-pointed rather
    /// than reassigned so `AatData` can live inside `ShaperFont`.
    void reset(const AatTables* tables) { tables_ = tables; }

    const AatTables& tables() const { return *tables_; }

    /// Convenience accessors mirroring the `Deref` upstream has.
    const auto& morx() const { return tables_->morx; }
    const auto& mort() const { return tables_->mort; }
    const auto& ankr() const { return tables_->ankr; }
    const auto& kern() const { return tables_->kern; }
    const auto& kerx() const { return tables_->kerx; }
    const auto& trak() const { return tables_->trak; }
    const auto& feat() const { return tables_->feat; }
    const auto& ltag() const { return tables_->ltag; }
    uint32_t num_glyphs() const { return tables_->num_glyphs; }

    /// Port of `AatData::kern_cache`: the parsed subtables plus their
    /// precomputed glyph sets.
    ///
    /// Upstream builds it lazily in a `OnceCell` borrowed from the `AatCache`;
    /// the port keeps the `AatCache` pointer so the same cache is reused across
    /// plans and stays alive for the font's lifetime.
    [[nodiscard]] const KernTableCache* kern_cache() const;

    /// The parsed `kern` table, or `nullptr`. Used by `apply_kern`'s presence
    /// check without pulling in the whole cache.
    [[nodiscard]] const read_fonts::tables::kern::Kern* kern_table() const {
        return tables_->kern.has_value() ? &*tables_->kern : nullptr;
    }

    /// Port of `AatData::kerx_cache`: the precomputed `kerx` subtables.
    [[nodiscard]] const KerxTableCache* kerx_cache() const;
    /// Port of `AatData::morx_cache`: the flattened `morx` chains.
    [[nodiscard]] const MorphTableCache* morx_cache() const;
    /// Port of `AatData::mort_cache`: the flattened `mort` chains.
    [[nodiscard]] const MorphTableCache* mort_cache() const;
    /// The parsed `kerx` table, or `nullptr`.
    [[nodiscard]] const read_fonts::tables::kerx::Kerx* kerx_table() const {
        return tables_->kerx.has_value() ? &*tables_->kerx : nullptr;
    }

    /// Port of the `cache` field upstream carries.
    void set_cache(const AatCache* cache) { cache_ = cache; }

private:
    const AatTables* tables_ = &EMPTY_AAT_TABLES;
    const AatCache* cache_ = nullptr;
};

/// Port of `EMPTY_AAT_DATA`.
inline const AatData EMPTY_AAT_DATA{&EMPTY_AAT_TABLES};

/// Port of `is_morx_blocklisted`: `morx`/GSUB/GDEF length triples known broken.
inline bool is_morx_blocklisted(uint32_t morx_len, uint32_t gsub_len, uint32_t gdef_len) {
    // HarfBuzz's `HB_CODEPOINT_ENCODE3`.
    const auto encode3 = [](uint32_t x, uint32_t y, uint32_t z) -> uint64_t {
        return (uint64_t(x) << 42) | (uint64_t(y) << 21) | uint64_t(z);
    };
    // AALMAGHRIBI.ttf - https://github.com/harfbuzz/harfbuzz/issues/4108
    static constexpr uint64_t BLOCKLIST[] = {0};
    (void)BLOCKLIST;
    const uint64_t key = encode3(morx_len, gsub_len, gdef_len);
    return key == encode3(19892, 2794, 340);
}

/// Port of `AatCache`: builds the tables once, on first use.
class AatCache {
public:
    /// Port of `AatCache::new`.
    AatCache(const read_fonts::FontData& morx, const read_fonts::FontData& mort,
             const read_fonts::FontData& kern, const read_fonts::FontData& kerx,
             const read_fonts::FontData& trak, const read_fonts::FontData& ankr,
             const read_fonts::FontData& feat, const read_fonts::FontData& ltag,
             uint32_t num_glyphs, uint32_t gsub_len, uint32_t gdef_len);

    /// The parsed tables, for `AatData::reset`.
    const AatTables& tables() const { return tables_; }
    /// Port of `AatData::new`.
    AatData data() const;

    /// Port of the `kern` `OnceCell`: built once, on first use.
    [[nodiscard]] const KernTableCache* kern_cache() const;
    /// Port of the `kerx` `OnceCell`.
    [[nodiscard]] const KerxTableCache* kerx_cache() const;
    /// Port of the `morx` `OnceCell`.
    [[nodiscard]] const MorphTableCache* morx_cache() const;
    /// Port of the `mort` `OnceCell`.
    [[nodiscard]] const MorphTableCache* mort_cache() const;
    /// The destructor has to be out of line for the same reason.
    ~AatCache();

private:
    AatTables tables_;
    /// Port of `AatCache::kern`: `OnceCell<KernTableCache>`.
    ///
    /// C++ deviation: `unique_ptr` rather than `optional`, because
    /// `optional<T>` needs `T` complete at this point and `KernTableCache`
    /// lives in `kern.hpp`, which includes this header transitively.
    mutable std::unique_ptr<KernTableCache> kern_cache_;
    mutable std::unique_ptr<KerxTableCache> kerx_cache_;
    mutable std::unique_ptr<MorphTableCache> morx_cache_;
    mutable std::unique_ptr<MorphTableCache> mort_cache_;
};

} // namespace harfrust::aat
