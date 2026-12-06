#include "mask.hpp"
#include "color.hpp"
#include "pixmap.hpp"
#include "scan/path.hpp"
#include "scan/path_aa.hpp"
#include "blitter.hpp"
#include "geom.hpp"
#include "scalar.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace tiny_skia {

std::optional<Mask> Mask::new_(uint32_t width, uint32_t height) {
    auto size = IntSize::from_wh(width, height);
    if (!size) return std::nullopt;
    Mask m;
    m.size_ = *size;
    m.data_.assign(static_cast<size_t>(width) * static_cast<size_t>(height), 0);
    return m;
}

Mask Mask::from_pixmap(const PixmapRef& pixmap, MaskType mask_type) {
    size_t data_len = static_cast<size_t>(pixmap.width()) * static_cast<size_t>(pixmap.height());
    Mask mask;
    mask.data_.assign(data_len, 0);
    mask.size_ = pixmap.size();

    const auto* pixels = pixmap.pixels();
    switch (mask_type) {
        case MaskType::Alpha:
            for (size_t i = 0; i < data_len; ++i) mask.data_[i] = pixels[i].alpha();
            break;
        case MaskType::Luminance:
            for (size_t i = 0; i < data_len; ++i) {
                const auto& p = pixels[i];
                float r = static_cast<float>(p.red()) / 255.0f;
                float g = static_cast<float>(p.green()) / 255.0f;
                float b = static_cast<float>(p.blue()) / 255.0f;
                float a = static_cast<float>(p.alpha()) / 255.0f;
                if (p.alpha() != 0) { r /= a; g /= a; b /= a; }
                float luma = r * 0.2126f + g * 0.7152f + b * 0.0722f;
                float v = (luma * a) * 255.0f;
                v = std::clamp(v, 0.0f, 255.0f);
                mask.data_[i] = static_cast<uint8_t>(std::ceil(v));
            }
            break;
    }
    return mask;
}

std::optional<Mask> Mask::from_vec(std::vector<uint8_t> data, IntSize size) {
    size_t data_len = static_cast<size_t>(size.width()) * static_cast<size_t>(size.height());
    if (data.size() != data_len) return std::nullopt;
    Mask m;
    m.data_ = std::move(data);
    m.size_ = size;
    return m;
}

SubMaskRef Mask::as_submask() const {
    return SubMaskRef{data_.data(), size_, size_.width()};
}

std::optional<SubMaskRef> Mask::submask(const IntRect& rect) const {
    auto self_rect = size_.to_int_rect(0, 0);
    auto r = self_rect.intersect(rect);
    if (!r) return std::nullopt;
    size_t row_bytes = static_cast<size_t>(width());
    size_t offset = static_cast<size_t>(r->top()) * row_bytes + static_cast<size_t>(r->left());
    return SubMaskRef{data_.data() + offset, r->size(), size_.width()};
}

namespace {

struct MaskBlitter final : Blitter {
    uint8_t* data = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;

    MaskBlitter(uint8_t* d, uint32_t w, uint32_t h) : data(d), width(w), height(h) {}

    void blit_h(uint32_t x, uint32_t y, LengthU32 len) override {
        if (y >= height) return;
        uint32_t w = len.get();
        if (x >= width) return;
        w = std::min(w, width - x);
        std::memset(data + static_cast<size_t>(y) * width + x, 0xFF, w);
    }

    void blit_anti_h(uint32_t x, uint32_t y, AlphaU8* antialias, AlphaRun* runs) override {
        if (y >= height || !antialias || !runs) return;
        uint32_t rx = x;
        size_t i = 0;
        while (i < static_cast<size_t>(width) + 1) {
            auto run = runs[i];
            if (!run) break;
            uint16_t count = *run;
            if (count == 0) break;
            uint8_t alpha = antialias[i];
            for (uint16_t k = 0; k < count && rx < width; ++k, ++rx) {
                uint8_t* p = data + static_cast<size_t>(y) * width + rx;
                // accumulate like mask coverage: max or add? Rust mask blitter uses pipeline; simple max is reasonable for now.
                *p = std::max(*p, alpha);
            }
            i += count;
        }
    }

    void blit_v(uint32_t x, uint32_t y, LengthU32 h, AlphaU8 alpha) override {
        if (x >= width) return;
        uint32_t hh = h.get();
        for (uint32_t dy = 0; dy < hh && (y + dy) < height; ++dy) {
            uint8_t* p = data + static_cast<size_t>(y + dy) * width + x;
            *p = std::max(*p, alpha);
        }
    }

    void blit_rect(const ScreenIntRect& rect) override {
        uint32_t x = rect.x();
        uint32_t y = rect.y();
        uint32_t w = rect.width();
        uint32_t h = rect.height();
        for (uint32_t dy = 0; dy < h && (y + dy) < height; ++dy) {
            uint32_t xx = std::min(x, width);
            uint32_t ww = std::min(w, width - xx);
            if (ww) std::memset(data + static_cast<size_t>(y + dy) * width + xx, 0xFF, ww);
        }
    }
};

} // namespace

void Mask::fill_path(const Path& path, FillRule fill_rule, bool anti_alias, Transform transform) {
    if (width() == 0 || height() == 0) return;

    if (transform.is_identity()) {
        auto path_bounds = path.bounds();
        if (tiny_skia_path::scalar::is_nearly_zero(path_bounds.width()) ||
            tiny_skia_path::scalar::is_nearly_zero(path_bounds.height())) {
            return;
        }
        auto clip = ScreenIntRect::from_xywh_safe(0, 0, *LengthU32::new_(width()), *LengthU32::new_(height()));
        MaskBlitter blitter(data_.data(), width(), height());
        if (anti_alias) {
            scan::path_aa::fill_path(path, fill_rule, clip, &blitter);
        } else {
            scan::path::fill_path(path, fill_rule, clip, &blitter);
        }
    } else {
        Path p = path;
        auto transformed = p.transform(transform);
        if (!transformed) return;
        fill_path(*transformed, fill_rule, anti_alias, Transform::identity());
    }
}

void Mask::intersect_path(const Path& path, FillRule fill_rule, bool anti_alias, Transform transform) {
    auto submask = Mask::new_(width(), height());
    if (!submask) return;
    submask->fill_path(path, fill_rule, anti_alias, transform);
    for (size_t i = 0; i < data_.size(); ++i) {
        data_[i] = premultiply_u8(data_[i], submask->data_[i]);
    }
}

void Mask::invert() {
    for (auto& a : data_) a = static_cast<uint8_t>(255 - a);
}

void Mask::clear() {
    std::fill(data_.begin(), data_.end(), uint8_t(0));
}

} // namespace tiny_skia

