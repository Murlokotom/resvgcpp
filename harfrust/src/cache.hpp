// Port of harfrust-0.16.1/src/cache.rs
//
// A fixed-size direct-mapped cache packed into one integer per slot: the tag is
// the key's high bits, the value the low `VALUE_BITS`. Upstream makes the slots
// atomic so one cache serves several threads; the port is single-threaded, so a
// plain array is the same algorithm without the atomics.
//
// C++ deviation: Rust's `Cache` is const-generic over four constants and picks
// the slot type from `STORAGE_BITS`. The port has one instantiation - the only
// one the crate builds, `MappingCache = Cache<16, 8, 256, 16>` - because a
// template parameter pack for "which integer type" buys nothing here.

#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace harfrust {

/// Port of `Cache<16, 8, 256, 16>` and its `CacheCore` body in one type.
///
/// `KEY_BITS = 16`, `VALUE_BITS = 8`, `CACHE_SIZE = 256`, slots are `uint16_t`.
class MappingCache {
public:
    static constexpr size_t KEY_BITS = 16;
    static constexpr size_t VALUE_BITS = 8;
    static constexpr size_t CACHE_SIZE = 256;
    static constexpr uint32_t MAX_VALUE = (uint32_t(1) << VALUE_BITS) - 1;
    static constexpr size_t CACHE_BITS = 8;  // log2(CACHE_SIZE)

    MappingCache() { values_.fill(0); }

    /// Port of `CacheCore::get`: `nullopt` on a miss or a stale tag.
    [[nodiscard]] std::optional<uint32_t> get(uint32_t key) const {
        const size_t index = size_t(key) & (CACHE_SIZE - 1);
        const uint16_t stored = values_[index];
        const uint32_t tag = stored >> VALUE_BITS;
        const uint32_t expected_tag = key >> CACHE_BITS;
        if (stored == 0 || tag != expected_tag) return std::nullopt;
        return stored & MAX_VALUE;
    }

    /// Port of `CacheCore::set`: silently ignores a key or value that would not
    /// fit its fields, rather than truncating it into a wrong answer.
    void set(uint32_t key, uint32_t value) {
        if ((key >> KEY_BITS) != 0 || (value >> VALUE_BITS) != 0) return;
        set_unchecked(key, value);
    }

    /// Port of `CacheCore::set_unchecked`.
    void set_unchecked(uint32_t key, uint32_t value) {
        const size_t index = size_t(key) & (CACHE_SIZE - 1);
        const uint32_t packed = ((key >> CACHE_BITS) << VALUE_BITS) | value;
        values_[index] = uint16_t(packed);
    }

private:
    std::array<uint16_t, CACHE_SIZE> values_;
};

} // namespace harfrust
