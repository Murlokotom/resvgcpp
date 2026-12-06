// Port of imagesize-0.15.0/src/formats/exr.rs

#include "formats/exr.hpp"

#include <algorithm>

#include "util.hpp"

namespace imagesize::formats::exr {

std::optional<ImageSize> size(Reader& reader) {
    if (!reader.seek_start(4)) return std::nullopt;

    // If long names flag is set then max attribute name and type name is 255,
    // otherwise it's only 31.
    auto flags = util::read_u32(reader, util::Endian::Little);
    if (!flags) return std::nullopt;
    bool long_names = (*flags & 0x400) != 0;
    size_t max_name_size = long_names ? 255 : 31;

    // Read header attributes until we find the dataWindow attribute.
    for (;;) {
        auto attr_name = util::read_null_terminated_string(reader, max_name_size);
        if (!attr_name) return std::nullopt;
        if (attr_name->empty()) break; // End of the header

        auto attr_type = util::read_null_terminated_string(reader, max_name_size);
        if (!attr_type) return std::nullopt;

        // Skip attr_size
        auto attr_size = util::read_u32(reader, util::Endian::Little);
        if (!attr_size) return std::nullopt;

        if (*attr_name == "dataWindow" && *attr_type == "box2i") {
            auto x_min = util::read_i32(reader, util::Endian::Little);
            if (!x_min) return std::nullopt;
            auto y_min = util::read_i32(reader, util::Endian::Little);
            if (!y_min) return std::nullopt;
            auto x_max = util::read_i32(reader, util::Endian::Little);
            if (!x_max) return std::nullopt;
            auto y_max = util::read_i32(reader, util::Endian::Little);
            if (!y_max) return std::nullopt;

            int64_t x_min64 = *x_min, y_min64 = *y_min, x_max64 = *x_max, y_max64 = *y_max;
            if (x_min64 > x_max64 || y_min64 > y_max64) continue;

            size_t width = static_cast<size_t>(x_max64 - x_min64 + 1);
            size_t height = static_cast<size_t>(y_max64 - y_min64 + 1);

            return ImageSize{width, height};
        } else {
            // Skip the attribute value
            if (!reader.seek_current(static_cast<int64_t>(*attr_size))) return std::nullopt;
        }
    }

    return std::nullopt;
}

bool matches(std::span<const uint8_t> header) {
    static constexpr uint8_t kMagic[] = {0x76, 0x2f, 0x31, 0x01};
    return header.size() >= 4 && std::equal(kMagic, kMagic + 4, header.begin());
}

} // namespace imagesize::formats::exr
