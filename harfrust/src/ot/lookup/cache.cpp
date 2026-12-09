// Port of harfrust-0.16.1/src/ot/lookup/mod.rs's `LookupCache`.

#include "ot/lookup/cache.hpp"

#include "ot/lookup/lookup.hpp"

namespace harfrust::ot {

LookupCache::LookupCache() = default;
LookupCache::~LookupCache() = default;
LookupCache::LookupCache(LookupCache&&) noexcept = default;
LookupCache& LookupCache::operator=(LookupCache&&) noexcept = default;

void LookupCache::bind(const LayoutTable* table, bool is_subst) {
    if (table_ == table && is_subst_ == is_subst) return;
    table_ = table;
    is_subst_ = is_subst;
    cache_.clear();
}

const CachedLookup* LookupCache::get(uint16_t index) {
    if (table_ == nullptr) return nullptr;
    const auto it = cache_.find(index);
    if (it != cache_.end()) return it->second.get();

    Budget budget = Budget::for_table_bytes(table_->data().size());
    auto built = build_lookup(*table_, index, is_subst_, budget);
    auto& slot = cache_[index];
    if (!built.has_value()) {
        slot.reset();
        return nullptr;
    }
    slot = std::make_unique<CachedLookup>(std::move(*built));
    return slot.get();
}

} // namespace harfrust::ot
