// Port of filtra_kernels/src/tile.rs

#include "tile.hpp"

#include "flood.hpp"

#include <algorithm>
#include <cstring>

namespace filtra_kernels {

namespace {

int32_t wrap(int32_t x, int32_t start, uint32_t len) {
    const int64_t len64 = static_cast<int64_t>(len);
    int64_t offset = (static_cast<int64_t>(x) - static_cast<int64_t>(start)) % len64;
    if (offset < 0) {
        offset += len64;
    }

    return static_cast<int32_t>(static_cast<int64_t>(start) + offset);
}

void repeat(std::span<uint8_t> data, size_t filled) {
    while (filled < data.size()) {
        const size_t len = std::min(filled, data.size() - filled);
        std::memmove(data.data() + filled, data.data(), len);
        filled += len;
    }
}

} // namespace

void tile(const Source& src, const Target& dst, const IntRect& cell) {
    if (cell.is_empty()) {
        flood(dst, {0, 0, 0, 0});
        return;
    }

    const IntRect rect = dst.rect();
    const size_t period = static_cast<size_t>(cell.width()) * 4;
    const int32_t first = wrap(rect.x0, cell.x0, cell.width());

    Target target = dst;
    RowsMut rows = target.rows_mut();

    for (size_t i = 0; i < cell.height(); i += 1) {
        const auto row = rows.next();
        if (!row.has_value()) {
            break;
        }

        const int32_t source_y = wrap(row->y, cell.y0, cell.height());
        const size_t filled = std::min(period, row->bytes.size());
        const int64_t head64 =
            std::min((static_cast<int64_t>(cell.x1) - static_cast<int64_t>(first)) * 4,
                     static_cast<int64_t>(filled));
        const size_t head = static_cast<size_t>(std::max<int64_t>(head64, 0));

        src.copy_row(source_y, first, row->bytes.subspan(0, head));
        src.copy_row(source_y, cell.x0, row->bytes.subspan(head, filled - head));
        repeat(row->bytes, filled);
    }

    target.repeat_rows(cell.height());
}

} // namespace filtra_kernels
