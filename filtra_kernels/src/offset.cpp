// Port of filtra_kernels/src/offset.rs

#include "offset.hpp"

#include <limits>

namespace filtra_kernels {

void offset(const Source& src, const Target& dst, const std::array<int64_t, 2>& offset_) {
    const auto [dx, dy] = offset_;
    const auto saturating_sub = [](int64_t a, int64_t b) {
        if (b > 0 && a < std::numeric_limits<int64_t>::min() + b) {
            return std::numeric_limits<int64_t>::min();
        }
        if (b < 0 && a > std::numeric_limits<int64_t>::max() + b) {
            return std::numeric_limits<int64_t>::max();
        }
        return a - b;
    };

    const int64_t x = saturating_sub(static_cast<int64_t>(dst.rect().x0), dx);

    Target target = dst;
    RowsMut rows = target.rows_mut();

    while (auto row = rows.next()) {
        src.copy_row(saturating_sub(static_cast<int64_t>(row->y), dy), x, row->bytes);
    }
}

} // namespace filtra_kernels
