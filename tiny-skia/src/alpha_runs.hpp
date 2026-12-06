// Port of tiny-skia/src/alpha_runs.rs

#pragma once

#include <cstdint>
#include <optional>
#include <vector>
#include <cassert>
#include "color.hpp"
#include "lib.hpp"

namespace tiny_skia {

using AlphaRun = std::optional<uint16_t>;

struct AlphaRuns {
    std::vector<AlphaRun> runs;
    std::vector<uint8_t> alpha;

    static AlphaRuns new_(LengthU32 width);
    static uint8_t catch_overflow(uint16_t alpha);
    bool is_empty() const;
    void reset(LengthU32 width);
    size_t add(uint32_t x, AlphaU8 start_alpha, size_t middle_count, AlphaU8 stop_alpha, uint8_t max_value, size_t offset_x);
    static void break_run(AlphaRun* runs, uint8_t* alpha, size_t x, size_t count, size_t runs_len, size_t alpha_len);
    static void break_at(uint8_t* alpha, AlphaRun* runs, int32_t x, size_t len);
};

} // namespace tiny_skia
