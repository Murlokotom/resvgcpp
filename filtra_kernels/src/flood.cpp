// Port of filtra_kernels/src/flood.rs

/*
Rust source (filtra_kernels/src/flood.rs):
------------------------------------------
use crate::Target;

/// `feFlood`.
pub fn flood(mut dst: Target<'_>, color: [u8; 4]) {
    for (_, row) in dst.rows_mut() {
        row.as_chunks_mut::<4>().0.fill(color);
    }
}
*/

#include "flood.hpp"

namespace filtra_kernels {

void flood(const Target& dst, const std::array<uint8_t, 4>& color) {
    Target target = dst;
    RowsMut rows = target.rows_mut();

    while (auto row = rows.next()) {
        for (size_t i = 0; i + 4 <= row->bytes.size(); i += 4) {
            row->bytes[i + 0] = color[0];
            row->bytes[i + 1] = color[1];
            row->bytes[i + 2] = color[2];
            row->bytes[i + 3] = color[3];
        }
    }
}

} // namespace filtra_kernels
