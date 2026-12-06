// Port of tiny-skia/src/pixmap.rs

#pragma once

#include <cstdint>
#include <vector>
#include <optional>
#include <cstddef>
#include "color.hpp"
#include "geom.hpp"
#include "lib.hpp"
#include "wide/mod.hpp"

namespace tiny_skia {

struct Paint;
struct Mask;
struct PixmapPaint;
enum class FillRule;

inline constexpr size_t BYTES_PER_PIXEL = 4;

struct PixmapRef;
struct PixmapMut;
struct SubPixmapMut;

struct Pixmap {
    std::vector<uint8_t> data_;
    IntSize size_;

    static std::optional<Pixmap> new_(uint32_t width, uint32_t height);
    static std::optional<Pixmap> from_vec(std::vector<uint8_t> data, IntSize size);

    PixmapRef as_ref() const;
    PixmapMut as_mut();

    uint32_t width() const { return size_.width(); }
    uint32_t height() const { return size_.height(); }
    IntSize size() const { return size_; }

    void fill(Color color);

    const uint8_t* data() const { return data_.data(); }
    uint8_t* data_mut() { return data_.data(); }
    std::vector<uint8_t> take() { return std::move(data_); }
    std::vector<uint8_t> take_demultiplied();

    std::optional<PremultipliedColorU8> pixel(uint32_t x, uint32_t y) const;
    PremultipliedColorU8* pixels_mut();
    const PremultipliedColorU8* pixels() const;
    size_t pixels_len() const;

    std::optional<Pixmap> clone_rect(const IntRect& rect) const;

    void fill_rect(const Rect& rect, const Paint& paint, Transform transform, const Mask* mask = nullptr);
    void fill_path(const Path& path, const Paint& paint, FillRule fill_rule, Transform transform, const Mask* mask = nullptr);
    void stroke_path(const Path& path, const Paint& paint, const Stroke& stroke, Transform transform, const Mask* mask = nullptr);
    void draw_pixmap(int32_t x, int32_t y, const PixmapRef& pixmap, const PixmapPaint& paint, Transform transform, const Mask* mask = nullptr);
    void apply_mask(const Mask& mask);
};

struct PixmapRef {
    const uint8_t* data_ = nullptr;
    size_t len_ = 0;
    IntSize size_;

    static std::optional<PixmapRef> from_bytes(const uint8_t* data, size_t len, uint32_t width, uint32_t height);

    Pixmap to_owned() const;
    uint32_t width() const { return size_.width(); }
    uint32_t height() const { return size_.height(); }
    IntSize size() const { return size_; }

    const uint8_t* data() const { return data_; }
    size_t data_len() const { return len_; }

    std::optional<PremultipliedColorU8> pixel(uint32_t x, uint32_t y) const;
    // `#[inline(always)]` upstream: `highp::gather` calls it once per 8-pixel
    // stage of every filtered and transformed draw.
    const PremultipliedColorU8* pixels() const { return reinterpret_cast<const PremultipliedColorU8*>(data_); }
    size_t pixels_len() const { return static_cast<size_t>(width()) * static_cast<size_t>(height()); }
    std::array<PremultipliedColorU8, 8> gather(const wide::u32x8& index) const {
        const PremultipliedColorU8* px = pixels();
        return {
            px[index.lo.v[0]],
            px[index.lo.v[1]],
            px[index.lo.v[2]],
            px[index.lo.v[3]],
            px[index.hi.v[0]],
            px[index.hi.v[1]],
            px[index.hi.v[2]],
            px[index.hi.v[3]],
        };
    }

    std::optional<Pixmap> clone_rect(const IntRect& rect) const;
};

struct PixmapMut {
    uint8_t* data_ = nullptr;
    size_t len_ = 0;
    IntSize size_;

    static std::optional<PixmapMut> from_bytes(uint8_t* data, size_t len, uint32_t width, uint32_t height);

    Pixmap to_owned() const;
    PixmapRef as_ref() const;
    uint32_t width() const { return size_.width(); }
    uint32_t height() const { return size_.height(); }
    IntSize size() const { return size_; }

    void fill(Color color);
    uint8_t* data_mut() { return data_; }
    PremultipliedColorU8* pixels_mut();

    SubPixmapMut as_subpixmap();
    std::optional<SubPixmapMut> subpixmap(const IntRect& rect);

    void fill_rect(const Rect& rect, const Paint& paint, Transform transform, const Mask* mask = nullptr);
    void fill_path(const Path& path, const Paint& paint, FillRule fill_rule, Transform transform, const Mask* mask = nullptr);
    void stroke_path(const Path& path, const Paint& paint, const Stroke& stroke, Transform transform, const Mask* mask = nullptr);
    void draw_pixmap(int32_t x, int32_t y, const PixmapRef& pixmap, const PixmapPaint& paint, Transform transform, const Mask* mask = nullptr);
    void apply_mask(const Mask& mask);
};

struct SubPixmapMut {
    uint8_t* data = nullptr;
    IntSize size;
    size_t real_width = 0;

    size_t offset(size_t dx, size_t dy) const { return real_width * dy + dx; }
    PremultipliedColorU8* pixels_mut();
    PremultipliedColorU8* slice_at_xy(size_t dx, size_t dy);
    PremultipliedColorU8* slice4_at_xy(size_t dx, size_t dy);
    PremultipliedColorU8* slice16_at_xy(size_t dx, size_t dy);
    uint8_t* slice_mask_at_xy(size_t dx, size_t dy);
};

std::optional<size_t> data_len_for_size(IntSize size);

} // namespace tiny_skia
