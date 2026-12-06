// Port of unicode-bidi-0.3.18/src/prepare.rs
//
// "3.3.3 Preparations for Implicit Processing" (UAX #9 X9/X10): level runs, the
// set of isolating run sequences, and their sos/eos classes.
#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "level.hpp"

namespace unicode_bidi {

/// Port of `LevelRun` (a byte range).
using LevelRun = std::pair<size_t, size_t>;

/// Port of `LevelRunVec`.
using LevelRunVec = std::vector<LevelRun>;

/// Port of `IsolatingRunSequence`.
struct IsolatingRunSequence {
    std::vector<LevelRun> runs;
    /// Start-of-sequence type.
    BidiClass sos = BidiClass::L;
    /// End-of-sequence type.
    BidiClass eos = BidiClass::L;

    /// Port of `iter_forwards_from`: every byte index at or after `pos` in this
    /// sequence, starting from `level_run_index`.
    ///
    /// Rust returns an iterator; the port materializes it, because every caller
    /// either consumes it fully or stops at a break, and the sequence lengths are
    /// paragraph-sized. Keeping it a vector makes the `find`/`break` control flow
    /// in `implicit.rs` transcribe directly.
    std::vector<size_t> forwards_from(size_t pos, size_t level_run_index) const;
    /// Port of `iter_backwards_from`: every byte index before `pos` in this
    /// sequence, walking backwards.
    std::vector<size_t> backwards_from(size_t pos, size_t level_run_index) const;
};

/// Port of `removed_by_x9`.
constexpr bool removed_by_x9(BidiClass c) {
    return c == BidiClass::RLE || c == BidiClass::LRE || c == BidiClass::RLO ||
           c == BidiClass::LRO || c == BidiClass::PDF || c == BidiClass::BN;
}

/// Port of `not_removed_by_x9`.
constexpr bool not_removed_by_x9(BidiClass c) { return !removed_by_x9(c); }

/// Port of `isolating_run_sequences`.
///
/// Byte-indexed, exactly like the crate: `levels` and `original_classes` have an
/// entry per byte of the paragraph.
void isolating_run_sequences(Level para_level, const std::vector<BidiClass>& original_classes,
                             const std::vector<Level>& levels, const LevelRunVec& runs,
                             bool has_isolate_controls,
                             std::vector<IsolatingRunSequence>& out);

} // namespace unicode_bidi
