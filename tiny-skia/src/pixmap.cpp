#include "pixmap.hpp"
#include <cstring>
#include <algorithm>
#include <cassert>

namespace tiny_skia {

static_assert(sizeof(PremultipliedColorU8) == 4, "PremultipliedColorU8 must be 4 bytes");

std::optional<size_t> min_row_bytes(IntSize size) {
    uint32_t w = size.width();
    if (w > static_cast<uint32_t>(std::numeric_limits<int32_t>::max() / 4)) return std::nullopt;
    size_t rb = static_cast<size_t>(w) * BYTES_PER_PIXEL;
    if (rb == 0) return std::nullopt;
    return rb;
}

static std::optional<size_t> compute_data_len(IntSize size, size_t row_bytes) {
    if (size.height() == 0) return std::nullopt;
    uint32_t h1 = size.height() - 1;
    size_t h = static_cast<size_t>(h1) * row_bytes;
    size_t w = static_cast<size_t>(size.width()) * BYTES_PER_PIXEL;
    size_t out = h + w;
    if (out < h) return std::nullopt;
    return out;
}

std::optional<size_t> data_len_for_size(IntSize size) {
    auto rb = min_row_bytes(size);
    if (!rb) return std::nullopt;
    return compute_data_len(size, *rb);
}

std::optional<Pixmap> Pixmap::new_(uint32_t width, uint32_t height) {
    auto size = IntSize::from_wh(width, height);
    if (!size) return std::nullopt;
    auto len = data_len_for_size(*size);
    if (!len) return std::nullopt;
    Pixmap p;
    p.size_ = *size;
    p.data_.assign(*len, 0);
    return p;
}

std::optional<Pixmap> Pixmap::from_vec(std::vector<uint8_t> data, IntSize size) {
    auto len = data_len_for_size(size);
    if (!len) return std::nullopt;
    if (data.size() != *len) return std::nullopt;
    Pixmap p;
    p.size_ = size;
    p.data_ = std::move(data);
    return p;
}

PixmapRef Pixmap::as_ref() const {
    return PixmapRef{data_.data(), data_.size(), size_};
}

PixmapMut Pixmap::as_mut() {
    return PixmapMut{data_.data(), data_.size(), size_};
}

void Pixmap::fill(Color color) {
    PremultipliedColorU8 c = color.premultiply().to_color_u8();
    auto* px = pixels_mut();
    size_t n = pixels_len();
    for (size_t i = 0; i < n; ++i) px[i] = c;
}

std::optional<PremultipliedColorU8> Pixmap::pixel(uint32_t x, uint32_t y) const {
    uint64_t idx = static_cast<uint64_t>(y) * width() + x;
    if (idx >= pixels_len()) return std::nullopt;
    return pixels()[static_cast<size_t>(idx)];
}

PremultipliedColorU8* Pixmap::pixels_mut() {
    return reinterpret_cast<PremultipliedColorU8*>(data_.data());
}

const PremultipliedColorU8* Pixmap::pixels() const {
    return reinterpret_cast<const PremultipliedColorU8*>(data_.data());
}

size_t Pixmap::pixels_len() const { return static_cast<size_t>(width()) * static_cast<size_t>(height()); }

std::vector<uint8_t> Pixmap::take_demultiplied() {
    auto* px = pixels_mut();
    size_t n = pixels_len();
    for (size_t i = 0; i < n; ++i) {
        ColorU8 c = px[i].demultiply();
        px[i] = PremultipliedColorU8::from_rgba_unchecked(c.red(), c.green(), c.blue(), c.alpha());
    }
    return std::move(data_);
}

std::optional<Pixmap> Pixmap::clone_rect(const IntRect& rect) const {
    return as_ref().clone_rect(rect);
}

std::optional<PixmapRef> PixmapRef::from_bytes(const uint8_t* data, size_t len, uint32_t width, uint32_t height) {
    auto size = IntSize::from_wh(width, height);
    if (!size) return std::nullopt;
    auto req = data_len_for_size(*size);
    if (!req) return std::nullopt;
    if (len < *req) return std::nullopt;
    return PixmapRef{data, len, *size};
}

Pixmap PixmapRef::to_owned() const {
    Pixmap p;
    p.size_ = size_;
    p.data_.assign(data_, data_ + len_);
    return p;
}

std::optional<PremultipliedColorU8> PixmapRef::pixel(uint32_t x, uint32_t y) const {
    uint64_t idx = static_cast<uint64_t>(y) * width() + x;
    if (idx >= pixels_len()) return std::nullopt;
    return pixels()[static_cast<size_t>(idx)];
}

const PremultipliedColorU8* PixmapRef::pixels() const {
    return reinterpret_cast<const PremultipliedColorU8*>(data_);
}

size_t PixmapRef::pixels_len() const { return static_cast<size_t>(width()) * static_cast<size_t>(height()); }

std::array<PremultipliedColorU8, 8> PixmapRef::gather(const wide::u32x8& index) const {
    const auto* px = pixels();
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

std::optional<Pixmap> PixmapRef::clone_rect(const IntRect& rect) const {
    auto self_rect = size_.to_int_rect(0, 0);
    auto r = self_rect.intersect(rect);
    if (!r) return std::nullopt;
    auto new_pm = Pixmap::new_(r->width(), r->height());
    if (!new_pm) return std::nullopt;
    auto* dst = new_pm->pixels_mut();
    const auto* src = pixels();
    for (uint32_t y = 0; y < r->height(); ++y) {
        for (uint32_t x = 0; x < r->width(); ++x) {
            uint32_t old_idx = (y + static_cast<uint32_t>(r->y())) * width() + (x + static_cast<uint32_t>(r->x()));
            uint32_t new_idx = y * r->width() + x;
            dst[new_idx] = src[old_idx];
        }
    }
    return new_pm;
}

std::optional<PixmapMut> PixmapMut::from_bytes(uint8_t* data, size_t len, uint32_t width, uint32_t height) {
    auto size = IntSize::from_wh(width, height);
    if (!size) return std::nullopt;
    auto req = data_len_for_size(*size);
    if (!req) return std::nullopt;
    if (len < *req) return std::nullopt;
    return PixmapMut{data, len, *size};
}

Pixmap PixmapMut::to_owned() const {
    Pixmap p;
    p.size_ = size_;
    p.data_.assign(data_, data_ + len_);
    return p;
}

PixmapRef PixmapMut::as_ref() const {
    return PixmapRef{data_, len_, size_};
}

void PixmapMut::fill(Color color) {
    PremultipliedColorU8 c = color.premultiply().to_color_u8();
    auto* px = pixels_mut();
    size_t n = static_cast<size_t>(width()) * static_cast<size_t>(height());
    for (size_t i = 0; i < n; ++i) px[i] = c;
}

PremultipliedColorU8* PixmapMut::pixels_mut() {
    return reinterpret_cast<PremultipliedColorU8*>(data_);
}

SubPixmapMut PixmapMut::as_subpixmap() {
    return SubPixmapMut{data_, size_, static_cast<size_t>(width())};
}

std::optional<SubPixmapMut> PixmapMut::subpixmap(const IntRect& rect) {
    auto self_rect = size_.to_int_rect(0, 0);
    auto r = self_rect.intersect(rect);
    if (!r) return std::nullopt;
    size_t row_bytes = static_cast<size_t>(width()) * BYTES_PER_PIXEL;
    size_t offset = static_cast<size_t>(r->top()) * row_bytes + static_cast<size_t>(r->left()) * BYTES_PER_PIXEL;
    return SubPixmapMut{data_ + offset, r->size(), static_cast<size_t>(width())};
}

PremultipliedColorU8* SubPixmapMut::pixels_mut() {
    return reinterpret_cast<PremultipliedColorU8*>(data);
}

PremultipliedColorU8* SubPixmapMut::slice_at_xy(size_t dx, size_t dy) {
    return pixels_mut() + offset(dx, dy);
}

PremultipliedColorU8* SubPixmapMut::slice4_at_xy(size_t dx, size_t dy) {
    return pixels_mut() + offset(dx, dy);
}

PremultipliedColorU8* SubPixmapMut::slice16_at_xy(size_t dx, size_t dy) {
    return pixels_mut() + offset(dx, dy);
}

uint8_t* SubPixmapMut::slice_mask_at_xy(size_t dx, size_t dy) {
    return data + offset(dx, dy);
}

} // namespace tiny_skia

