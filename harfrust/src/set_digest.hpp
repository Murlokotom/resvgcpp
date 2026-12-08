// Port of harfrust-0.16.1/src/set_digest.rs
//
// A Bloom-filter-ish summary of a glyph set: three 64-bit masks keyed on three
// different bit fields of the glyph id. `may_have` can be wrong in the "yes"
// direction only (a false positive costs one wasted coverage lookup), and
// `may_intersect` answers whether two sets could share a glyph. HarfBuzz uses
// this to skip lookups that cannot possibly apply to the current run.

#pragma once

#include <array>
#include <cstdint>

namespace harfrust {

/// Port of `SetDigest`.
class SetDigest {
public:
    /// Port of `HB_SET_DIGEST_SHIFTS`.
    static constexpr std::array<uint32_t, 3> SHIFTS = {4, 0, 6};
    static constexpr size_t N = SHIFTS.size();
    static constexpr uint32_t MASK_BITS = 64;
    static constexpr uint32_t MB1 = MASK_BITS - 1;

    /// Port of `SetDigest::new`.
    SetDigest() = default;

    /// Port of `SetDigest::full`: every bit set, so `may_have` always answers
    /// yes and `may_intersect` always answers maybe.
    static SetDigest full() {
        SetDigest d;
        d.masks_ = {UINT64_MAX, UINT64_MAX, UINT64_MAX};
        return d;
    }

    /// Port of `clear`.
    void clear() { masks_ = {0, 0, 0}; }

    /// Port of `union`.
    void union_with(const SetDigest& other) {
        for (size_t i = 0; i < N; ++i) masks_[i] |= other.masks_[i];
    }

    /// Port of `add`.
    void add(uint32_t g) {
        for (size_t i = 0; i < N; ++i) {
            const uint32_t bit = (g >> SHIFTS[i]) & MB1;
            masks_[i] |= uint64_t(1) << bit;
        }
    }

    /// Port of `add_range`: sets a whole range in one go. Returns whether the
    /// digest changed, which is what the planner uses to know it still has work.
    bool add_range(uint32_t a_, uint32_t b_) {
        const uint64_t a = a_;
        const uint64_t b = b_;

        if (masks_[0] == UINT64_MAX && masks_[1] == UINT64_MAX && masks_[2] == UINT64_MAX) {
            return false;
        }

        bool changed = false;
        for (size_t i = 0; i < N; ++i) {
            const uint64_t shift = SHIFTS[i];
            if (((b >> shift) - (a >> shift)) >= MB1) {
                masks_[i] = UINT64_MAX;
            } else {
                const uint64_t ma = uint64_t(1) << ((a >> shift) & MB1);
                const uint64_t mb = uint64_t(1) << ((b >> shift) & MB1);
                // `mb + (mb - ma) - (mb < ma)`: the span from ma to mb inclusive.
                masks_[i] |= mb + (mb - ma) - (mb < ma ? 1 : 0);
                changed = true;
            }
        }
        return changed;
    }

    /// Port of `may_have`: possibly contains `g` (false positives allowed,
    /// false negatives never).
    [[nodiscard]] bool may_have(uint32_t g) const {
        for (size_t i = 0; i < N; ++i) {
            const uint32_t bit = (g >> SHIFTS[i]) & MB1;
            if ((masks_[i] & (uint64_t(1) << bit)) == 0) return false;
        }
        return true;
    }

    /// Port of `may_intersect`.
    [[nodiscard]] bool may_intersect(const SetDigest& other) const {
        for (size_t i = 0; i < N; ++i) {
            if ((masks_[i] & other.masks_[i]) == 0) return false;
        }
        return true;
    }

private:
    std::array<uint64_t, N> masks_{{0, 0, 0}};
};

/// Port of `RuleSetDigest`: one word of bits, used for the glyphs a rule set
/// mentions. Collisions only admit extra work.
class RuleSetDigest {
public:
    /// Port of `RuleSetDigest::full`.
    static RuleSetDigest full() {
        RuleSetDigest d;
        d.bits_ = UINT64_MAX;
        return d;
    }

    /// Port of `RuleSetDigest::add`.
    void add(uint32_t value) { bits_ |= uint64_t(1) << (value & 63); }

    /// Port of `is_full`.
    [[nodiscard]] bool is_full() const { return bits_ == UINT64_MAX; }

    /// Port of `may_have`.
    [[nodiscard]] bool may_have(uint32_t value) const {
        return (bits_ & (uint64_t(1) << (value & 63))) != 0;
    }

private:
    uint64_t bits_ = 0;
};

} // namespace harfrust
