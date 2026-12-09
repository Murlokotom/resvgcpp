// Port of harfrust-0.16.1/src/aat/mod.rs, the constructor: parse each table and
// apply the filters upstream applies (the `morx` blocklist and the shared
// subtable-count limit).

#include "aat/mod.hpp"

#include "aat/kern.hpp"
#include "aat/kerx.hpp"
#include "aat/morx.hpp"

#include <algorithm>

namespace harfrust::aat {

namespace {

/// Port of the chain subtable counts for a `morx`, which the limit test consumes.
std::vector<uint32_t> chain_subtable_counts(const std::vector<read_fonts::tables::morx::Chain>& chains) {
    std::vector<uint32_t> out;
    out.reserve(chains.size());
    for (const auto& chain : chains) out.push_back(uint32_t(chain.subtables.size()));
    return out;
}

/// The same for `mort`, whose chain type is its own.
std::vector<uint32_t> chain_subtable_counts(const std::vector<read_fonts::tables::mort::Chain>& chains) {
    std::vector<uint32_t> out;
    out.reserve(chains.size());
    for (const auto& chain : chains) out.push_back(uint32_t(chain.subtables.size()));
    return out;
}

} // namespace

AatCache::AatCache(const read_fonts::FontData& morx_data,
                   const read_fonts::FontData& mort_data,
                   const read_fonts::FontData& kern_data,
                   const read_fonts::FontData& kerx_data,
                   const read_fonts::FontData& trak_data,
                   const read_fonts::FontData& ankr_data,
                   const read_fonts::FontData& feat_data,
                   const read_fonts::FontData& ltag_data, uint32_t num_glyphs,
                   uint32_t gsub_len, uint32_t gdef_len) {
    tables_.num_glyphs = num_glyphs;

    // `morx` is dropped when it is the known-broken one or declares too many
    // subtables.
    if (auto morx = read_fonts::tables::morx::Morx::read(morx_data); morx.has_value()) {
        const uint32_t morx_len = uint32_t(morx_data.len());
        const auto chains = morx->chains();
        if (!is_morx_blocklisted(morx_len, gsub_len, gdef_len) &&
            is_within_subtable_limit(chain_subtable_counts(chains))) {
            tables_.morx = morx;
        }
    }

    if (auto mort = read_fonts::tables::mort::Mort::read(mort_data); mort.has_value()) {
        if (is_within_subtable_limit(chain_subtable_counts(mort->chains()))) {
            tables_.mort = mort;
        }
    }

    if (auto kern = read_fonts::tables::kern::Kern::read(kern_data); kern.has_value()) {
        uint32_t n_tables = 0;
        if (kern->encoding() == read_fonts::tables::kern::Encoding::Aat) {
            n_tables = kern_data.read_u32(4).value_or(0);
        } else {
            n_tables = kern_data.read_u16(2).value_or(0);
        }
        if (is_within_subtable_limit({n_tables})) tables_.kern = kern;
    }

    if (auto kerx = read_fonts::tables::kerx::Kerx::read(kerx_data); kerx.has_value()) {
        if (is_within_subtable_limit({kerx->n_tables()})) tables_.kerx = kerx;
    }

    tables_.ankr = read_fonts::tables::ankr::Ankr::read(ankr_data);
    tables_.trak = read_fonts::tables::trak::Trak::read(trak_data);
    tables_.feat = read_fonts::tables::feat::Feat::read(feat_data);
    tables_.ltag = read_fonts::tables::ltag::Ltag::read(ltag_data);
}

AatCache::~AatCache() = default;

const KernTableCache* AatData::kern_cache() const {
    return cache_ != nullptr ? cache_->kern_cache() : nullptr;
}

const KerxTableCache* AatData::kerx_cache() const {
    return cache_ != nullptr ? cache_->kerx_cache() : nullptr;
}

const MorphTableCache* AatData::morx_cache() const {
    return cache_ != nullptr ? cache_->morx_cache() : nullptr;
}

const MorphTableCache* AatData::mort_cache() const {
    return cache_ != nullptr ? cache_->mort_cache() : nullptr;
}

AatData AatCache::data() const {
    AatData out(&tables_);
    out.set_cache(this);
    return out;
}

const KernTableCache* AatCache::kern_cache() const {
    if (kern_cache_ != nullptr) return kern_cache_.get();
    if (!tables_.kern.has_value()) return nullptr;
    kern_cache_ = std::make_unique<KernTableCache>(
        KernTableCache::new_(*tables_.kern, tables_.num_glyphs));
    return kern_cache_.get();
}

const KerxTableCache* AatCache::kerx_cache() const {
    if (kerx_cache_ != nullptr) return kerx_cache_.get();
    if (!tables_.kerx.has_value()) return nullptr;
    kerx_cache_ = std::make_unique<KerxTableCache>(
        KerxTableCache::new_(*tables_.kerx, tables_.num_glyphs));
    return kerx_cache_.get();
}

const MorphTableCache* AatCache::morx_cache() const {
    if (morx_cache_ != nullptr) return morx_cache_.get();
    if (!tables_.morx.has_value()) return nullptr;
    morx_cache_ = std::make_unique<MorphTableCache>(
        MorphTableCache::new_morx(*tables_.morx, tables_.num_glyphs));
    return morx_cache_.get();
}

const MorphTableCache* AatCache::mort_cache() const {
    if (mort_cache_ != nullptr) return mort_cache_.get();
    if (!tables_.mort.has_value()) return nullptr;
    mort_cache_ = std::make_unique<MorphTableCache>(
        MorphTableCache::new_mort(*tables_.mort, tables_.num_glyphs));
    return mort_cache_.get();
}

} // namespace harfrust::aat
