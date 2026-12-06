#include "alpha_runs.hpp"
#include <algorithm>

namespace tiny_skia {

AlphaRuns AlphaRuns::new_(LengthU32 width) {
    AlphaRuns ar;
    ar.runs.assign(static_cast<size_t>(width.get()) + 1, std::nullopt);
    ar.alpha.assign(static_cast<size_t>(width.get()) + 1, 0);
    ar.reset(width);
    return ar;
}

uint8_t AlphaRuns::catch_overflow(uint16_t alpha) {
    assert(alpha <= 256);
    return static_cast<uint8_t>(alpha - (alpha >> 8));
}

bool AlphaRuns::is_empty() const {
    assert(runs[0].has_value());
    if (runs[0]) {
        uint16_t run = *runs[0];
        return alpha[0] == 0 && !runs[static_cast<size_t>(run)].has_value();
    }
    return true;
}

void AlphaRuns::reset(LengthU32 width) {
    uint16_t run = static_cast<uint16_t>(width.get());
    runs[0] = run;
    runs[width.get()] = std::nullopt;
    alpha[0] = 0;
}

size_t AlphaRuns::add(uint32_t x_u32, AlphaU8 start_alpha, size_t middle_count, AlphaU8 stop_alpha, uint8_t max_value, size_t offset_x) {
    size_t x = static_cast<size_t>(x_u32);
    size_t runs_offset = offset_x;
    size_t alpha_offset = offset_x;
    size_t last_alpha_offset = offset_x;
    x -= offset_x;

    if (start_alpha != 0) {
        break_run(runs.data() + runs_offset, alpha.data() + alpha_offset, x, 1, runs.size() - runs_offset, alpha.size() - alpha_offset);
        uint16_t tmp = static_cast<uint16_t>(alpha[alpha_offset + x]) + static_cast<uint16_t>(start_alpha);
        assert(tmp <= 256);
        alpha[alpha_offset + x] = static_cast<uint8_t>(tmp - (tmp >> 8));
        runs_offset += x + 1;
        alpha_offset += x + 1;
        x = 0;
    }

    if (middle_count != 0) {
        break_run(runs.data() + runs_offset, alpha.data() + alpha_offset, x, middle_count, runs.size() - runs_offset, alpha.size() - alpha_offset);
        alpha_offset += x;
        runs_offset += x;
        x = 0;
        while (true) {
            uint8_t a = catch_overflow(static_cast<uint16_t>(alpha[alpha_offset]) + static_cast<uint16_t>(max_value));
            alpha[alpha_offset] = a;
            size_t n = static_cast<size_t>(*runs[runs_offset]);
            assert(n <= middle_count);
            alpha_offset += n;
            runs_offset += n;
            middle_count -= n;
            if (middle_count == 0) break;
        }
        last_alpha_offset = alpha_offset;
    }

    if (stop_alpha != 0) {
        break_run(runs.data() + runs_offset, alpha.data() + alpha_offset, x, 1, runs.size() - runs_offset, alpha.size() - alpha_offset);
        alpha_offset += x;
        alpha[alpha_offset] += stop_alpha;
        last_alpha_offset = alpha_offset;
    }

    return last_alpha_offset;
}

void AlphaRuns::break_run(AlphaRun* runs, uint8_t* alpha, size_t x, size_t count, size_t /*runs_len*/, size_t /*alpha_len*/) {
    assert(count > 0);
    size_t orig_x = x;
    size_t runs_offset = 0;
    size_t alpha_offset = 0;

    while (x > 0) {
        size_t n = static_cast<size_t>(*runs[runs_offset]);
        assert(n > 0);
        if (x < n) {
            alpha[alpha_offset + x] = alpha[alpha_offset];
            runs[runs_offset + 0] = static_cast<uint16_t>(x);
            runs[runs_offset + x] = static_cast<uint16_t>(n - x);
            break;
        }
        runs_offset += n;
        alpha_offset += n;
        x -= n;
    }

    runs_offset = orig_x;
    alpha_offset = orig_x;
    x = count;

    while (true) {
        size_t n = static_cast<size_t>(*runs[runs_offset]);
        assert(n > 0);
        if (x < n) {
            alpha[alpha_offset + x] = alpha[alpha_offset];
            runs[runs_offset + 0] = static_cast<uint16_t>(x);
            runs[runs_offset + x] = static_cast<uint16_t>(n - x);
            break;
        }
        x -= n;
        if (x == 0) break;
        runs_offset += n;
        alpha_offset += n;
    }
}

void AlphaRuns::break_at(uint8_t* alpha, AlphaRun* runs, int32_t x, size_t /*len*/) {
    size_t alpha_i = 0;
    size_t run_i = 0;
    while (x > 0) {
        uint16_t n = *runs[run_i];
        size_t n_usize = static_cast<size_t>(n);
        int32_t n_i32 = static_cast<int32_t>(n);
        if (x < n_i32) {
            alpha[alpha_i + static_cast<size_t>(x)] = alpha[alpha_i];
            runs[0] = static_cast<uint16_t>(x);
            runs[static_cast<size_t>(x)] = static_cast<uint16_t>(n_i32 - x);
            break;
        }
        run_i += n_usize;
        alpha_i += n_usize;
        x -= n_i32;
    }
}

} // namespace tiny_skia

