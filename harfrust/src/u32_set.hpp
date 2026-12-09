// Port of `read-fonts::collections::int_set::U32Set`, reduced to what AAT uses.
//
// Upstream `IntSet` is ~7,400 lines of page-based sparse bit sets with an
// invertible membership predicate. The AAT engine only ever asks five things of
// it: build a set from sorted glyph ids, `insert`, `contains`, `intersects_set`,
// and `iter_ranges` (the last for the heap-size accounting and the digest). So
// the port is a sorted range list, which gives the same answers and the same
// ranges for every operation AAT performs.
//
// C++ deviation: this is not a general `IntSet` replacement - it has no domain
// parameter, no inverted membership and no bit-level encoding. It is documented
// here rather than in `MODULES.md` because nothing outside AAT uses it.

#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace harfrust {

/// An inclusive `[first, last]` range of u32 values.
using U32Range = std::pair<uint32_t, uint32_t>;

/// Port of `U32Set`: an ordered set of u32 values, stored as merged ranges.
class U32Set {
public:
    U32Set() = default;
    /// Port of `U32Set::from_sorted_iter`.
    static U32Set from_sorted(std::vector<uint32_t> values) {
        U32Set set;
        set.ranges_.reserve(values.size());
        for (uint32_t v : values) set.insert(v);
        return set;
    }

    /// Port of `U32Set::insert`: returns whether the value was new, which the
    /// AAT reachability walks use to decide what to enqueue.
    bool insert(uint32_t value) {
        // Find the first range whose end is >= value.
        size_t lo = 0;
        size_t hi = ranges_.size();
        while (lo < hi) {
            const size_t mid = lo + (hi - lo) / 2;
            if (ranges_[mid].second < value) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }

        // Already present?
        if (lo < ranges_.size() && ranges_[lo].first <= value && value <= ranges_[lo].second) {
            return false;
        }
        const bool joins_prev = lo > 0 && ranges_[lo - 1].second != UINT32_MAX &&
                                ranges_[lo - 1].second + 1 == value;
        const bool joins_next = lo < ranges_.size() && value != UINT32_MAX &&
                                value + 1 == ranges_[lo].first;

        if (joins_prev && joins_next) {
            ranges_[lo - 1].second = ranges_[lo].second;
            ranges_.erase(ranges_.begin() + std::ptrdiff_t(lo));
        } else if (joins_prev) {
            ranges_[lo - 1].second = value;
        } else if (joins_next) {
            ranges_[lo].first = value;
        } else {
            ranges_.insert(ranges_.begin() + std::ptrdiff_t(lo), U32Range{value, value});
        }
        return true;
    }

    /// Port of `U32Set::contains`.
    [[nodiscard]] bool contains(uint32_t value) const {
        size_t lo = 0;
        size_t hi = ranges_.size();
        while (lo < hi) {
            const size_t mid = lo + (hi - lo) / 2;
            const auto& r = ranges_[mid];
            if (value < r.first) {
                hi = mid;
            } else if (value > r.second) {
                lo = mid + 1;
            } else {
                return true;
            }
        }
        return false;
    }

    /// Port of `U32Set::intersects_set`.
    [[nodiscard]] bool intersects_set(const U32Set& other) const {
        size_t i = 0;
        size_t j = 0;
        while (i < ranges_.size() && j < other.ranges_.size()) {
            const auto& a = ranges_[i];
            const auto& b = other.ranges_[j];
            if (a.second < b.first) {
                ++i;
            } else if (b.second < a.first) {
                ++j;
            } else {
                return true;
            }
        }
        return false;
    }

    /// Port of `U32Set::iter_ranges`.
    [[nodiscard]] const std::vector<U32Range>& iter_ranges() const { return ranges_; }

    /// Port of `U32Set::insert_range`, inclusive on both ends.
    void insert_range(uint32_t first, uint32_t last) {
        if (first > last) return;
        size_t lo = 0;
        size_t hi = ranges_.size();
        while (lo < hi) {
            const size_t mid = lo + (hi - lo) / 2;
            if (ranges_[mid].second < first) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        // Merge every range that overlaps or touches `[first, last]`.
        size_t end = lo;
        while (end < ranges_.size() && ranges_[end].first <= last + (last != UINT32_MAX ? 1 : 0)) {
            if (ranges_[end].first < first) first = ranges_[end].first;
            if (ranges_[end].second > last) last = ranges_[end].second;
            ++end;
        }
        U32Range merged{first, last};
        ranges_.erase(ranges_.begin() + std::ptrdiff_t(lo),
                      ranges_.begin() + std::ptrdiff_t(end));
        ranges_.insert(ranges_.begin() + std::ptrdiff_t(lo), merged);
    }

    [[nodiscard]] bool is_empty() const { return ranges_.empty(); }

    /// Port of `U32Set::len`: the number of members.
    [[nodiscard]] size_t len() const {
        size_t total = 0;
        for (const auto& r : ranges_) total += size_t(r.second) - r.first + 1;
        return total;
    }

private:
    std::vector<U32Range> ranges_;
};

} // namespace harfrust
