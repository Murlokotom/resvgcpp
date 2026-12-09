// Port of `LookupCache`: the parsed lookups of one table, built on first use and
// kept for the font's lifetime.
//
// Upstream keeps this in `OtCache` (owned by `LayoutCache`, one per font), so a
// lookup is parsed once however many runs are shaped with that font. The port
// first built it per `shape()` call, which re-parsed every lookup for every run -
// measured as a 10x slowdown on fonts with small, frequently-revisited GSUB.
//
// `CachedLookup` is held behind a `unique_ptr` so this header needs only a forward
// declaration: `lookup.hpp` reaches `buffer.hpp`, which would close a cycle with
// `shaper_font.hpp`.

#pragma once

#include <cstdint>
#include <memory>
#include <unordered_map>

namespace harfrust::ot {

class CachedLookup;
class LayoutTable;

/// Port of `LookupCache`.
class LookupCache {
public:
    LookupCache();
    ~LookupCache();
    LookupCache(LookupCache&&) noexcept;
    LookupCache& operator=(LookupCache&&) noexcept;
    LookupCache(const LookupCache&) = delete;
    LookupCache& operator=(const LookupCache&) = delete;

    /// Binds the cache to one table. Re-pointing drops the parsed lookups, which
    /// only happens when the font changes.
    void bind(const LayoutTable* table, bool is_subst);

    /// Port of `LookupCache::get`: the lookup at `index`, or null.
    [[nodiscard]] const CachedLookup* get(uint16_t index);

    /// How many lookups are parsed; the tests use it to prove reuse.
    [[nodiscard]] size_t size() const { return cache_.size(); }

private:
    const LayoutTable* table_ = nullptr;
    bool is_subst_ = false;
    std::unordered_map<uint16_t, std::unique_ptr<CachedLookup>> cache_;
};

} // namespace harfrust::ot
