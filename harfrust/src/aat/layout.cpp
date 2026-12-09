// Port of harfrust-0.16.1/src/aat/layout.rs, the functions the constants file
// cannot hold.

#include "aat/layout.hpp"

#include "buffer.hpp"

namespace harfrust::aat::layout {

void remove_deleted_glyphs(Buffer& buffer) {
    if ((buffer.scratch_flags() & HB_BUFFER_SCRATCH_FLAG_AAT_HAS_DELETED) == 0) return;
    // Port of `delete_glyphs_inplace(is_deleted_glyph)`: compact the live glyphs
    // and their positions, keeping the buffer's cluster order.
    size_t out = 0;
    const size_t n = std::min(buffer.len(), buffer.glyph_infos().size());
    auto& infos = buffer.glyph_infos_mut();
    auto& positions = buffer.glyph_positions_mut();
    for (size_t i = 0; i < n; ++i) {
        if (infos[i].aat_deleted()) continue;
        if (out != i) {
            infos[out] = infos[i];
            if (out < positions.size() && i < positions.size()) positions[out] = positions[i];
        }
        ++out;
    }
    buffer.set_len_raw(out);
    if (positions.size() > out) positions.resize(out);
}

} // namespace harfrust::aat::layout
