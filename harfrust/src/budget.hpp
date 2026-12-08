// Port of harfrust-0.16.1/src/budget.rs
//
// A font's allowance for the work and memory spent deriving cached layout data.
// It is separate from the buffer's shaping budget: it only bounds how much a
// hostile table can make the shaper do while *building* lookups, so a lookup
// whose offsets alias one long rule is discarded at build time rather than
// walked at every glyph.
//
// Rust uses atomics because caches are shared across threads. The port builds a
// lookup per application and has no shared cache yet, so a plain counter is
// observationally identical; the type keeps the atomic shape so that a future
// shared cache does not have to change callers.

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace harfrust {

/// Port of `Exhausted`.
struct Exhausted {};

/// Port of `Budget`.
class Budget {
public:
    /// Port of `Budget::for_table_bytes`: the allowances scale with the table
    /// size, clamped to [4 MiB, 128 MiB].
    ///
    /// Calibrated upstream against every lookup in 3716 Google Fonts and the
    /// HarfBuzz performance/monster collections: the highest measured use stayed
    /// below 5% of these, including Gulzar's 3625-subtable lookup. The ceiling
    /// also bounds padding with unused data.
    static Budget for_table_bytes(size_t bytes) {
        const size_t scaled = bytes * 256;
        const size_t clamped = scaled < (size_t(4) << 20) ? (size_t(4) << 20)
                                : scaled > (size_t(128) << 20) ? (size_t(128) << 20)
                                                               : scaled;
        return Budget(clamped, clamped);
    }

    /// Port of `Budget::new`.
    constexpr Budget(size_t work, size_t bytes) : work_(work), bytes_(bytes) {}

    /// Port of `work`: charges `visits` to the work allowance.
    bool work(size_t visits) { return take(work_, visits); }

    /// Port of `alloc::<T>`: charges `count * sizeof(T)` to the byte allowance.
    template <typename T>
    bool alloc(size_t count) {
        if (count > SIZE_MAX / sizeof(T)) return false;
        return take(bytes_, count * sizeof(T));
    }

private:
    /// Port of `take`: subtract, or fail when the allowance would go negative.
    static bool take(std::atomic<size_t>& counter, size_t amount) {
        if (amount == 0) return true;
        size_t remaining = counter.load(std::memory_order_relaxed);
        while (true) {
            if (remaining < amount) return false;
            const size_t next = remaining - amount;
            size_t expected = remaining;
            if (counter.compare_exchange_weak(expected, next, std::memory_order_relaxed,
                                              std::memory_order_relaxed)) {
                return true;
            }
            remaining = expected;
        }
    }

    std::atomic<size_t> work_;
    std::atomic<size_t> bytes_;
};

} // namespace harfrust
