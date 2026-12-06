// Port of tiny-skia/src/mask.rs

#pragma once

#include <cstdint>
#include <vector>
#include <optional>
#include "lib.hpp"
#include "painter.hpp"
#include "geom.hpp"

namespace tiny_skia {

struct PixmapRef;
struct SubPixmapMut;

enum class MaskType {
    Alpha,
    Luminance,
};

struct SubMaskRef {
    const uint8_t* data = nullptr;
    IntSize size;
    uint32_t real_width = 0;
};

struct Mask {
    std::vector<uint8_t> data_;
    IntSize size_;

    static std::optional<Mask> new_(uint32_t width, uint32_t height);
    static Mask from_pixmap(const PixmapRef& pixmap, MaskType mask_type);
    static std::optional<Mask> from_vec(std::vector<uint8_t> data, IntSize size);

    uint32_t width() const { return size_.width(); }
    uint32_t height() const { return size_.height(); }
    IntSize size() const { return size_; }

    const uint8_t* data() const { return data_.data(); }
    uint8_t* data_mut() { return data_.data(); }
    const std::vector<uint8_t>& data_vec() const { return data_; }
    std::vector<uint8_t> take() { return std::move(data_); }

    SubMaskRef as_submask() const;
    std::optional<SubMaskRef> submask(const IntRect& rect) const;

    void fill_path(const Path& path, FillRule fill_rule, bool anti_alias, Transform transform);
    void intersect_path(const Path& path, FillRule fill_rule, bool anti_alias, Transform transform);

    void invert();
    void clear();

    bool operator==(const Mask& other) const { return data_ == other.data_ && size_ == other.size_; }
};

} // namespace tiny_skia
