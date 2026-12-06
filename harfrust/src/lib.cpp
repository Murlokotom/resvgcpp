// HarfBuzz-backed analogue of `harfrust`.
#include "lib.hpp"

#include <hb-ot.h>
#include <hb.h>

#include <cstring>

namespace harfrust {

namespace {

hb_direction_t to_hb(Direction dir) {
    switch (dir) {
        case Direction::LeftToRight: return HB_DIRECTION_LTR;
        case Direction::RightToLeft: return HB_DIRECTION_RTL;
        case Direction::TopToBottom: return HB_DIRECTION_TTB;
        case Direction::BottomToTop: return HB_DIRECTION_BTT;
        case Direction::Invalid: break;
    }
    return HB_DIRECTION_INVALID;
}

/// Port of `harfrust::Tag`'s byte order (a big-endian fourcc).
///
/// `hb_tag_from_string` reads the *bytes in memory*, so on a little-endian host
/// it turns the stored `0x6B65726E` ("kern") into `0x6E72656B` ("nrek") and the
/// feature is silently ignored. `hb_tag_t` uses the same big-endian convention
/// as `harfrust`, so the value is passed through unchanged.
hb_feature_t to_hb_feature(const Feature& f) {
    static_assert(sizeof(Tag) == 4);
    hb_feature_t out{};
    out.tag = static_cast<hb_tag_t>(f.tag);
    out.value = f.value;
    out.start = f.start == Feature::GLOBAL_START ? HB_FEATURE_GLOBAL_START : f.start;
    out.end = f.end == Feature::GLOBAL_END ? HB_FEATURE_GLOBAL_END : f.end;
    return out;
}

} // namespace

// ---------------------------------------------------------------- ShaperFont

ShaperFont::ShaperFont(const Font& font) {
    if (!font.data) return;
    // `hb_blob_create` with READONLY does not copy; the bytes outlive the font.
    blob_ = hb_blob_create(reinterpret_cast<const char*>(font.data->data()),
                           static_cast<unsigned>(font.data->size()), HB_MEMORY_MODE_READONLY,
                           nullptr, nullptr);
    face_ = hb_face_create(static_cast<hb_blob_t*>(blob_), font.index);
    font_ = hb_font_create(static_cast<hb_face_t*>(face_));

    // `harfrust` shapes in font units: `Scale::default()` is `mult == 1 << 16`,
    // which `hb_font_set_scale(upem, upem)` reproduces exactly
    // (`mult_from_scale(upem, upem) == (upem << 16) / upem == 1 << 16`).
    const unsigned upem = hb_face_get_upem(static_cast<hb_face_t*>(face_));
    hb_font_set_scale(static_cast<hb_font_t*>(font_), static_cast<int>(upem),
                      static_cast<int>(upem));
    // `harfrust` has no hinting and no ppem; leaving the ppem unset keeps
    // HarfBuzz in the same unhinted, unscaled mode.
    hb_font_set_ppem(static_cast<hb_font_t*>(font_), 0, 0);
}

ShaperFont::~ShaperFont() {
    if (font_) hb_font_destroy(static_cast<hb_font_t*>(font_));
    if (face_) hb_face_destroy(static_cast<hb_face_t*>(face_));
    if (blob_) hb_blob_destroy(static_cast<hb_blob_t*>(blob_));
}

ShaperFont::ShaperFont(ShaperFont&& other) noexcept
    : blob_(other.blob_), face_(other.face_), font_(other.font_) {
    other.blob_ = nullptr;
    other.face_ = nullptr;
    other.font_ = nullptr;
}

ShaperFont& ShaperFont::operator=(ShaperFont&& other) noexcept {
    if (this == &other) return *this;
    if (font_) hb_font_destroy(static_cast<hb_font_t*>(font_));
    if (face_) hb_face_destroy(static_cast<hb_face_t*>(face_));
    if (blob_) hb_blob_destroy(static_cast<hb_blob_t*>(blob_));
    blob_ = other.blob_;
    face_ = other.face_;
    font_ = other.font_;
    other.blob_ = nullptr;
    other.face_ = nullptr;
    other.font_ = nullptr;
    return *this;
}

// ---------------------------------------------------------------- Buffer

Buffer::Buffer() { buffer_ = hb_buffer_create(); }

Buffer::~Buffer() {
    if (buffer_) hb_buffer_destroy(static_cast<hb_buffer_t*>(buffer_));
}

void Buffer::push_str(std::string_view text) {
    // `harfrust::Buffer::push_str` appends text and reports byte-offset clusters.
    // `hb_buffer_add_utf8` does exactly that: it stores one glyph per codepoint
    // with the codepoint's byte offset as its cluster, and `item_offset` keeps
    // the clusters of an appended run monotone.
    auto* buf = static_cast<hb_buffer_t*>(buffer_);
    const unsigned prev_len = hb_buffer_get_length(buf);
    // The item offset must be the next cluster value, i.e. the byte length of
    // everything pushed so far.
    hb_buffer_add_utf8(buf, text.data(), static_cast<int>(text.size()),
                       static_cast<unsigned>(pushed_bytes_), static_cast<int>(text.size()));
    pushed_bytes_ += text.size();
    (void)prev_len;
}

void Buffer::set_direction(Direction dir) {
    hb_buffer_set_direction(static_cast<hb_buffer_t*>(buffer_), to_hb(dir));
}

void Buffer::guess_segment_properties() {
    hb_buffer_guess_segment_properties(static_cast<hb_buffer_t*>(buffer_));
}

uint32_t Buffer::script() const {
    return hb_buffer_get_script(static_cast<hb_buffer_t*>(buffer_));
}

std::string Buffer::language() const {
    const hb_language_t lang = hb_buffer_get_language(static_cast<hb_buffer_t*>(buffer_));
    if (lang == HB_LANGUAGE_INVALID) return {};
    const char* s = hb_language_to_string(lang);
    return s ? std::string(s) : std::string();
}

size_t Buffer::len() const {
    return hb_buffer_get_length(static_cast<hb_buffer_t*>(buffer_));
}

std::vector<GlyphInfo> Buffer::glyph_infos() const {
    unsigned count = 0;
    const hb_glyph_info_t* infos =
        hb_buffer_get_glyph_infos(static_cast<hb_buffer_t*>(buffer_), &count);
    std::vector<GlyphInfo> out;
    out.reserve(count);
    for (unsigned i = 0; i < count; ++i) {
        out.push_back(GlyphInfo{infos[i].codepoint, infos[i].cluster});
    }
    return out;
}

std::vector<GlyphPosition> Buffer::glyph_positions() const {
    unsigned count = 0;
    const hb_glyph_position_t* positions =
        hb_buffer_get_glyph_positions(static_cast<hb_buffer_t*>(buffer_), &count);
    std::vector<GlyphPosition> out;
    out.reserve(count);
    for (unsigned i = 0; i < count; ++i) {
        out.push_back(GlyphPosition{positions[i].x_advance, positions[i].y_advance,
                                    positions[i].x_offset, positions[i].y_offset});
    }
    return out;
}

// ---------------------------------------------------------------- plans

ShapePlanKey ShapePlanKey::new_(const Font& font, uint32_t script, Direction direction) {
    (void)font;
    ShapePlanKey key;
    key.script = script;
    key.direction = direction;
    return key;
}

bool ShapePlanKey::matches(const ShapePlan& plan) const {
    if (script != plan.script || direction != plan.direction || language != plan.language) {
        return false;
    }
    if (features.size() != plan.user_features.size()) return false;
    for (size_t i = 0; i < features.size(); ++i) {
        const auto& a = features[i];
        const auto& b = plan.user_features[i];
        if (a.tag != b.tag || a.value != b.value) return false;
        const bool a_global = a.start == Feature::GLOBAL_START && a.end == Feature::GLOBAL_END;
        const bool b_global = b.start == Feature::GLOBAL_START && b.end == Feature::GLOBAL_END;
        if (a_global != b_global) return false;
    }
    return true;
}

// ---------------------------------------------------------------- shape

ShapeError shape(const ShaperFont& font, Buffer& buffer, const ShapeOptions& options) {
    auto* buf = static_cast<hb_buffer_t*>(buffer.hb_buffer());
    auto* hbfont = static_cast<hb_font_t*>(font.hb_font());
    if (hb_buffer_get_content_type(buf) == HB_BUFFER_CONTENT_TYPE_GLYPHS) {
        return ShapeError::AlreadyShaped;
    }
    if (hb_buffer_get_direction(buf) == HB_DIRECTION_INVALID) {
        return ShapeError::DirectionUnset;
    }

    std::vector<hb_feature_t> features;
    if (options.features) {
        features.reserve(options.features->size());
        for (const auto& f : *options.features) features.push_back(to_hb_feature(f));
    }

    hb_shape(hbfont, buf, features.empty() ? nullptr : features.data(),
             static_cast<unsigned>(features.size()));
    return ShapeError::None;
}

} // namespace harfrust
