// Port of imagesize-0.15.0/src/container/heif.rs

#include "container/heif.hpp"

#include <cstring>

#include "util.hpp"

namespace imagesize::container::heif {

namespace {

std::optional<Compression> inner_matches(const uint8_t brand[4]) {
    // Since other non-heif files may contain ftype in the header we try to use
    // brands to distinguish image files specifically.
    // List of brands from here: https://mp4ra.org/#/brands
    static const char* kHevcBrands[] = {"heic", "heix", "heis", "hevs",
                                        "heim", "hevm", "hevc", "hevx"};
    static const char* kAv1Brands[] = {"avif", "avio", "avis", "MA1A", "MA1B"};
    static const char* kJpegBrands[] = {"jpeg", "jpgs"};

    for (const char* b : kHevcBrands) {
        if (std::memcmp(brand, b, 4) == 0) return Compression::Hevc;
    }
    for (const char* b : kAv1Brands) {
        if (std::memcmp(brand, b, 4) == 0) return Compression::Av1;
    }
    for (const char* b : kJpegBrands) {
        if (std::memcmp(brand, b, 4) == 0) return Compression::Jpeg;
    }
    return std::nullopt;
}

std::optional<uint32_t> skip_to_tag(Reader& reader, const char tag[4]) {
    uint8_t tag_buf[4];

    for (;;) {
        auto size = util::read_u32(reader, util::Endian::Big);
        if (!size) return std::nullopt;
        if (!reader.read_exact(tag_buf, 4)) return std::nullopt;

        if (std::memcmp(tag_buf, tag, 4) == 0) return *size;

        if (*size >= 8) {
            if (!reader.seek_current(static_cast<int64_t>(*size) - 8)) return std::nullopt;
        } else {
            return std::nullopt;
        }
    }
}

} // namespace

std::optional<ImageSize> size(Reader& reader) {
    if (!reader.seek_start(0)) return std::nullopt;
    // Read the ftyp header size
    auto ftyp_size = util::read_u32(reader, util::Endian::Big);
    if (!ftyp_size) return std::nullopt;

    // Jump to the first actual box offset
    if (!reader.seek_start(*ftyp_size)) return std::nullopt;

    // Skip to meta tag which contains all the metadata
    if (!skip_to_tag(reader, "meta")) return std::nullopt;
    if (!util::read_u32(reader, util::Endian::Big)) return std::nullopt; // meta junk value
    if (!skip_to_tag(reader, "iprp")) return std::nullopt; // Find iprp tag

    auto ipco_size_r = skip_to_tag(reader, "ipco");
    if (!ipco_size_r) return std::nullopt;
    size_t ipco_size = *ipco_size_r;

    // Keep track of the max size of ipco tag
    size_t max_width = 0;
    size_t max_height = 0;
    bool found_ispe = false;
    uint8_t rotation = 0;

    for (;;) {
        auto tag = util::read_tag(reader);
        if (!tag) break;
        const std::string& tag_name = tag->first;
        size_t tag_size = tag->second;

        // Size of tag length + tag cannot be under 8 (4 bytes each)
        if (tag_size < 8) {
            if (tag_name == "mdat") {
                // We've likely hit the end, so continue with what we have
                break;
            }
            return std::nullopt;
        }

        // ispe tag has a junk value followed by width and height as u32
        if (tag_name == "ispe") {
            found_ispe = true;
            if (!util::read_u32(reader, util::Endian::Big)) return std::nullopt; // junk
            auto width_r = util::read_u32(reader, util::Endian::Big);
            if (!width_r) return std::nullopt;
            auto height_r = util::read_u32(reader, util::Endian::Big);
            if (!height_r) return std::nullopt;
            size_t width = *width_r;
            size_t height = *height_r;

            // Assign new largest size by area
            if (width * height > max_width * max_height) {
                max_width = width;
                max_height = height;
            }
        } else if (tag_name == "irot") {
            // irot is 9 bytes total: size, tag, 1 byte for rotation (0-3)
            auto r = util::read_u8(reader);
            if (!r) return std::nullopt;
            rotation = *r;
        } else if (tag_size >= ipco_size) {
            // If we've gone past the ipco boundary, then break
            break;
        } else {
            // If we're still inside ipco, consume all bytes for the current
            // tag, minus the bytes already read in `read_tag`.
            ipco_size -= tag_size;
            if (!reader.seek_current(static_cast<int64_t>(tag_size) - 8)) return std::nullopt;
        }
    }

    // If no ispe found, then we have no actual dimension data to use
    if (!found_ispe) return std::nullopt;

    // Rotation can only be 0-3. 1 and 3 are 90 and 270 degrees respectively
    // (anti-clockwise). If we have 90 or 270 rotation, flip width and height.
    if (rotation == 1 || rotation == 3) std::swap(max_width, max_height);

    return ImageSize{max_width, max_height};
}

std::optional<Compression> matches(std::span<const uint8_t> header, Reader& reader) {
    if (header.size() < 12 || std::memcmp(header.data() + 4, "ftyp", 4) != 0) {
        return std::nullopt;
    }

    const uint8_t* brand = header.data() + 8;

    if (auto compression = inner_matches(brand)) {
        // case 1: { heic, ... }
        return compression;
    }

    // REFS: https://github.com/nokiatech/heif/blob/be43efdf273ae9cf90e552b99f16ac43983f3d19/srcs/reader/heifreaderimpl.cpp#L738
    static const char* kBrands[] = {"mif1", "msf1", "mif2", "miaf"};

    bool is_family_brand = false;
    for (const char* b : kBrands) {
        if (std::memcmp(brand, b, 4) == 0) {
            is_family_brand = true;
            break;
        }
    }

    if (is_family_brand) {
        uint8_t buf[12];
        if (!reader.read_exact(buf, 12)) return Compression::Unknown;

        const uint8_t* brand2 = buf + 4;

        if (auto compression = inner_matches(brand2)) {
            // case 2: { msf1, version, heic,  msf1, ... }
            return compression;
        }

        bool brand2_family = false;
        for (const char* b : kBrands) {
            if (std::memcmp(brand2, b, 4) == 0) {
                brand2_family = true;
                break;
            }
        }

        if (brand2_family) {
            // case 3: { msf1, version, msf1,  heic, ... }
            const uint8_t* brand3 = buf + 8;
            if (auto compression = inner_matches(brand3)) return compression;
        }
    }

    return Compression::Unknown;
}

} // namespace imagesize::container::heif
