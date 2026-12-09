// Port of filtra/src/plan/buffers.rs (declarations in buffers.hpp).

#include "buffers.hpp"

#include <algorithm>
#include <cassert>
#include <limits>

namespace filtra::plan {

namespace {

struct Pool {
    /// The largest number of pixels each buffer holds.
    std::vector<uint64_t> sizes;
    std::vector<size_t> free;

    /// A free buffer for `rect`, preferring the smallest one that is large enough.
    size_t allocate(const IntRect& rect) {
        const uint64_t size = static_cast<uint64_t>(rect.width()) * static_cast<uint64_t>(rect.height());

        std::optional<size_t> fitting;
        for (size_t index = 0; index < free.size(); index += 1) {
            const size_t buffer = free[index];

            if (sizes[buffer] >= size && (!fitting.has_value() || sizes[buffer] < sizes[free[*fitting]])) {
                fitting = index;
            }
        }

        std::optional<size_t> chosen = fitting;
        if (!chosen.has_value() && !free.empty()) {
            chosen = 0;
        }

        size_t buffer;
        if (chosen.has_value()) {
            // `Vec::swap_remove`
            buffer = free[*chosen];
            free[*chosen] = free.back();
            free.pop_back();
        } else {
            sizes.push_back(0);
            buffer = sizes.size() - 1;
        }

        sizes[buffer] = std::max(sizes[buffer], size);

        return buffer;
    }

    void extend(const std::optional<size_t>& buffer) {
        if (buffer.has_value()) {
            free.push_back(*buffer);
        }
    }
};

} // namespace

Buffers assign_buffers(const std::vector<Step>& steps, const std::vector<IntRect>& rects,
                       ImageId output) {
    // The reads of all steps, each step's ending at its entry in `ends`.
    std::vector<ImageId> reads;
    std::vector<size_t> ends;
    ends.reserve(steps.size());
    std::vector<std::optional<size_t>> last_reads(rects.size(), std::nullopt);
    std::vector<bool> written(rects.size(), false);

    for (size_t index = 0; index < steps.size(); index += 1) {
        const Step& step = steps[index];
        const size_t start = reads.size();
        for (const ImageId read : step.reads()) reads.push_back(read);
        ends.push_back(reads.size());

        for (size_t i = start; i < reads.size(); i += 1) {
            last_reads[reads[i].value] = index;
        }

        const ImageId dst = step.writes();
        assert(!written[dst.value] && "an image is written twice");
        written[dst.value] = true;
    }

    last_reads[output.value] = std::numeric_limits<size_t>::max();

    Pool pool;
    std::vector<std::optional<size_t>> assigned(rects.size(), std::nullopt);
    size_t start = 0;

    for (size_t index = 0; index < steps.size(); index += 1) {
        const Step& step = steps[index];
        const ImageId dst = step.writes();
        const size_t end = ends[index];
        const size_t reads_start = start;
        start = end;

        for (size_t i = reads_start; i < end; i += 1) {
            const ImageId read = reads[i];
            (void)read;  // read only by the assert, which NDEBUG drops
            assert((assigned[read.value].has_value() || !written[read.value]) &&
                   "an image is read before it is written");
        }

        assigned[dst.value] = pool.allocate(rects[dst.value]);

        // A step may read an image more than once, so clearing its last read keeps its buffer from
        // being freed twice.
        for (size_t i = reads_start; i < end; i += 1) {
            const ImageId read = reads[i];

            if (last_reads[read.value] == std::optional<size_t>(index)) {
                pool.extend(assigned[read.value]);
                last_reads[read.value] = std::nullopt;
            }
        }

        if (!last_reads[dst.value].has_value()) {
            pool.extend(assigned[dst.value]);
        }
    }

    return Buffers{pool.sizes.size(), std::move(assigned)};
}

} // namespace filtra::plan
