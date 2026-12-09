// Port of harfrust-0.16.1/src/buffer.rs (the non-inline half).
//
// What shaping needs from the buffer: filling it with Unicode text, clearing
// and resetting it, growing the arrays under the same accounting, guessing the
// segment properties, reversing a run and the in-place glyph output mode that
// every GSUB lookup writes through.

#include "buffer.hpp"

#include <algorithm>
#include <iterator>

#include "unicode/mod.hpp"

namespace harfrust {

namespace {

/// Port of `ClusterLevel` plus its three predicates.
enum class ClusterLevel : uint8_t {
    MonotoneGraphemes = 0,
    MonotoneCharacters = 1,
    Characters = 2,
    Graphemes = 3,
};

constexpr ClusterLevel cluster_level_from(uint8_t level) {
    switch (level) {
        case 0: return ClusterLevel::MonotoneGraphemes;
        case 1: return ClusterLevel::MonotoneCharacters;
        case 2: return ClusterLevel::Characters;
        case 3: return ClusterLevel::Graphemes;
        default: return ClusterLevel::MonotoneGraphemes;
    }
}

constexpr bool is_monotone(ClusterLevel l) {
    return l == ClusterLevel::MonotoneGraphemes || l == ClusterLevel::MonotoneCharacters;
}

/// Port of `ClusterLevel::is_graphemes`.
constexpr bool is_graphemes(ClusterLevel l) {
    return l == ClusterLevel::MonotoneGraphemes || l == ClusterLevel::Graphemes;
}

} // namespace

void Buffer::clear() {
    content_type_.reset();
    direction_ = Direction::Invalid;
    script_.reset();
    language_.reset();

    successful_ = true;
    have_output_ = false;
    have_positions_ = false;
    have_separate_output_ = false;

    idx_ = 0;
    out_len_ = 0;

    info_.clear();
    pos_.clear();
    out_info_.clear();
    len_ = 0;

    for (auto& row : context_) {
        for (auto& c : row) c = 0;
    }
    context_len_[0] = 0;
    context_len_[1] = 0;

    serial_ = 0;
    max_len_ = MAX_LEN_DEFAULT;
    max_ops_ = MAX_OPS_DEFAULT;
}

void Buffer::reset() {
    clear();
    flags_ = 0;
    cluster_level_ = 0;
    invisible_.reset();
    not_found_.reset();
    not_found_variation_selector_.reset();
}

bool Buffer::set_length(size_t len) {
    if (!ensure(len)) return false;
    if (len > len_) {
        for (size_t i = len_; i < len; ++i) info_[i] = GlyphInfo{};
        if (have_positions_) {
            for (size_t i = len_; i < len; ++i) pos_[i] = GlyphPosition{};
        }
    }
    len_ = len;
    return true;
}

bool Buffer::ensure(size_t size) {
    if (size <= info_.size()) return true;
    return enlarge(size);
}

bool Buffer::enlarge(size_t size) {
    if (size > max_len_) {
        successful_ = false;
        return false;
    }

    info_.resize(size, GlyphInfo{});
    pos_.resize(size, GlyphPosition{});
    // While the output lives in its own vector, it must track the input arrays
    // exactly: Rust's separate output *is* `pos`, so it grows with `ensure`.
    if (have_separate_output_) out_info_.resize(size, GlyphInfo{});
    return true;
}

void Buffer::push(uint32_t codepoint, uint32_t cluster) {
    content_type_ = ContentType::Unicode;
    if (!ensure(len_ + 1)) return;
    GlyphInfo& slot = info_[len_];
    slot = GlyphInfo{};
    slot.glyph_id = codepoint;
    slot.cluster = cluster;
    ++len_;
}

void Buffer::push_str(std::string_view text) {
    // Rust reserves exactly one slot per `char`, so count them first: a later
    // `ensure` then sees the same allocation size upstream would.
    size_t chars = 0;
    for (size_t i = 0; i < text.size();) {
        const uint8_t b = static_cast<uint8_t>(text[i]);
        if (b < 0x80) {
            i += 1;
        } else if ((b & 0xE0) == 0xC0) {
            i += 2;
        } else if ((b & 0xF0) == 0xE0) {
            i += 3;
        } else {
            i += 4;
        }
        ++chars;
    }
    if (!ensure(len_ + chars)) return;
    content_type_ = ContentType::Unicode;

    // `push_str` clusters by the UTF-8 byte offset of each character. Invalid
    // UTF-8 cannot reach here: the Rust API takes `&str`.
    size_t i = 0;
    while (i < text.size()) {
        const uint8_t b = static_cast<uint8_t>(text[i]);
        uint32_t cp = 0;
        size_t width = 1;
        if (b < 0x80) {
            cp = b;
        } else if ((b & 0xE0) == 0xC0 && i + 1 < text.size()) {
            cp = ((b & 0x1Fu) << 6) | (static_cast<uint8_t>(text[i + 1]) & 0x3Fu);
            width = 2;
        } else if ((b & 0xF0) == 0xE0 && i + 2 < text.size()) {
            cp = ((b & 0x0Fu) << 12) | ((static_cast<uint8_t>(text[i + 1]) & 0x3Fu) << 6) |
                 (static_cast<uint8_t>(text[i + 2]) & 0x3Fu);
            width = 3;
        } else if ((b & 0xF8) == 0xF0 && i + 3 < text.size()) {
            cp = ((b & 0x07u) << 18) | ((static_cast<uint8_t>(text[i + 1]) & 0x3Fu) << 12) |
                 ((static_cast<uint8_t>(text[i + 2]) & 0x3Fu) << 6) |
                 (static_cast<uint8_t>(text[i + 3]) & 0x3Fu);
            width = 4;
        } else {
            // Not reachable through the Rust API, but stay defined rather than
            // reading past the end.
            cp = 0xFFFD;
        }

        GlyphInfo& slot = info_[len_];
        slot = GlyphInfo{};
        slot.glyph_id = cp;
        slot.cluster = static_cast<uint32_t>(i);
        ++len_;
        i += width;
    }
}

void Buffer::push_latin1(std::span<const uint8_t> bytes, uint32_t cluster_offset) {
    const size_t start = len_;
    const size_t end = start + bytes.size();
    if (end < start) return;  // `saturating_add` overflowed: nothing to do
    if (!ensure(end)) return;
    content_type_ = ContentType::Unicode;
    for (size_t i = 0; i < bytes.size(); ++i) {
        GlyphInfo& slot = info_[start + i];
        slot = GlyphInfo{};
        slot.glyph_id = bytes[i];
        slot.cluster = cluster_offset + static_cast<uint32_t>(i);
    }
    len_ = end;
}

void Buffer::push_utf16(std::span<const uint16_t> units, uint32_t cluster_offset) {
    if (units.empty()) return;

    bool has_surrogate = false;
    for (uint16_t u : units) {
        if (u >= 0xD800 && u <= 0xDFFF) {
            has_surrogate = true;
            break;
        }
    }
    if (!has_surrogate) {
        const size_t start = len_;
        const size_t end = start + units.size();
        if (end < start) return;
        if (!ensure(end)) return;
        content_type_ = ContentType::Unicode;
        for (size_t i = 0; i < units.size(); ++i) {
            GlyphInfo& slot = info_[start + i];
            slot = GlyphInfo{};
            slot.glyph_id = units[i];
            slot.cluster = cluster_offset + static_cast<uint32_t>(i);
        }
        len_ = end;
        return;
    }

    const size_t end = len_ + units.size();
    if (end < len_) return;
    if (!ensure(end)) return;
    content_type_ = ContentType::Unicode;

    // `char::decode_utf16`: a high surrogate followed by a low one forms one
    // character; a lone surrogate becomes U+FFFD and consumes one unit.
    uint32_t cluster = cluster_offset;
    size_t i = 0;
    while (i < units.size() && len_ < end) {
        const uint16_t unit = units[i];
        uint32_t cp;
        size_t consumed;
        size_t utf16_len;
        if (unit >= 0xD800 && unit <= 0xDBFF && i + 1 < units.size() && units[i + 1] >= 0xDC00 &&
            units[i + 1] <= 0xDFFF) {
            cp = 0x10000 + ((static_cast<uint32_t>(unit - 0xD800) << 10) |
                            static_cast<uint32_t>(units[i + 1] - 0xDC00));
            consumed = 2;
            utf16_len = 2;
        } else if (unit >= 0xD800 && unit <= 0xDFFF) {
            cp = 0xFFFD;
            consumed = 1;
            utf16_len = 1;
        } else {
            cp = unit;
            consumed = 1;
            utf16_len = 1;
        }

        GlyphInfo& slot = info_[len_];
        slot = GlyphInfo{};
        slot.glyph_id = cp;
        slot.cluster = cluster;
        ++len_;
        cluster += static_cast<uint32_t>(utf16_len);
        i += consumed;
    }
}

void Buffer::push_codepoints(std::span<const uint32_t> codepoints) {
    const size_t start = len_;
    const size_t end = start + codepoints.size();
    if (end < start) return;
    if (!ensure(end)) return;
    content_type_ = ContentType::Unicode;
    for (size_t i = 0; i < codepoints.size(); ++i) {
        GlyphInfo& slot = info_[start + i];
        slot = GlyphInfo{};
        slot.glyph_id = codepoints[i];
        slot.cluster = static_cast<uint32_t>(i);
    }
    len_ = end;
}

void Buffer::guess_segment_properties() {
    if (!script_.has_value()) {
        for (size_t i = 0; i < len_; ++i) {
            const Script s = unicode::script(as_codepoint(info_[i]));
            if (s == Script::COMMON || s == Script::INHERITED || s == Script::UNKNOWN) {
                continue;
            }
            script_ = s;
            break;
        }
    }

    if (direction_ == Direction::Invalid) {
        if (script_.has_value()) {
            if (auto d = direction_from_script(*script_)) direction_ = *d;
        }
        if (direction_ == Direction::Invalid) direction_ = Direction::LeftToRight;
    }

    // TODO upstream: language must be set.
}

void Buffer::reverse() {
    if (is_empty()) return;
    reverse_range(0, len_);
}

void Buffer::reverse_range(size_t start, size_t end) {
    if (end - start < 2) return;
    if (end > info_.size()) end = info_.size();
    if (start >= end) return;

    std::reverse(info_.begin() + static_cast<ptrdiff_t>(start),
                 info_.begin() + static_cast<ptrdiff_t>(end));
    if (have_positions_) {
        std::reverse(pos_.begin() + static_cast<ptrdiff_t>(start),
                     pos_.begin() + static_cast<ptrdiff_t>(end));
    }
}

// ---------------------------------------------------------------------------
// In-place output mode
// ---------------------------------------------------------------------------

std::vector<GlyphInfo>& Buffer::out_info_mut() {
    return have_separate_output_ ? out_info_ : info_;
}

const std::vector<GlyphInfo>& Buffer::out_info() const {
    return have_separate_output_ ? out_info_ : info_;
}

std::optional<GlyphInfo> Buffer::prev() const {
    if (out_len_ == 0) return std::nullopt;
    const auto& out = out_info();
    if (out_len_ - 1 >= out.size()) return std::nullopt;
    return out[out_len_ - 1];
}

const GlyphInfo* Buffer::cur(size_t i) const {
    const size_t at = idx_ + i;
    return at < info_.size() ? &info_[at] : nullptr;
}

size_t Buffer::backtrack_len() const { return have_output_ ? out_len_ : idx_; }

size_t Buffer::lookahead_len() const { return len_ - idx_; }

void Buffer::spend_ops(size_t count) {
    const int64_t c = count > static_cast<size_t>(INT32_MAX) ? INT32_MAX
                                                            : static_cast<int64_t>(count);
    const int64_t remaining = static_cast<int64_t>(max_ops_) - c;
    max_ops_ = static_cast<int32_t>(std::max<int64_t>(remaining, INT32_MIN));
    successful_ = successful_ && max_ops_ >= 0;
}

bool Buffer::charge_ops(size_t count) {
    const int32_t c = count > static_cast<size_t>(INT32_MAX) ? INT32_MAX
                                                            : static_cast<int32_t>(count);
    const int64_t remaining = static_cast<int64_t>(max_ops_) - c;
    max_ops_ = static_cast<int32_t>(std::max<int64_t>(remaining, INT32_MIN));
    if (max_ops_ < 0) {
        successful_ = false;
        return false;
    }
    return true;
}

void Buffer::enter() {
    serial_ = 0;

    if (const auto scaled = len_ * MAX_LEN_FACTOR; scaled / MAX_LEN_FACTOR == len_) {
        max_len_ = std::max(scaled, MAX_LEN_MIN);
    }

    const uint64_t ops = static_cast<uint64_t>(len_) * static_cast<uint64_t>(MAX_OPS_FACTOR);
    const uint64_t clamped = std::clamp<uint64_t>(ops, static_cast<uint64_t>(MAX_OPS_MIN),
                                                  static_cast<uint64_t>(MAX_OPS_DEFAULT));
    max_ops_ = static_cast<int32_t>(clamped);
}

void Buffer::leave() {
    max_len_ = MAX_LEN_DEFAULT;
    max_ops_ = MAX_OPS_DEFAULT;
    serial_ = 0;
}

bool Buffer::make_room_for(size_t num_in, size_t num_out) {
    if (!ensure(out_len_ + num_out)) return false;

    if (!have_separate_output_ && out_len_ + num_out > idx_ + num_in) {
        // The output would overwrite input not yet consumed: split the arrays.
        //
        // Rust reuses `pos` for this, and `ensure` keeps `pos` exactly as long
        // as `info`, so the separate buffer is always big enough. Here
        // `out_info_` is its own vector, and `ensure` only grows it when the
        // *input* grows - so a caller that writes past the output's current
        // length without growing the input would index out of bounds. Size it
        // to the output bound as well.
        have_separate_output_ = true;
        out_info_.resize(std::max(info_.size(), out_len_ + num_out), GlyphInfo{});
        // Copy the already-written prefix across.
        for (size_t i = 0; i < out_len_; ++i) out_info_[i] = info_[i];
    } else if (have_separate_output_ && out_len_ + num_out > out_info_.size()) {
        // Already separate: the output bound still has to be honoured, because
        // `ensure` grew `info_` rather than `out_info_`.
        out_info_.resize(out_len_ + num_out, GlyphInfo{});
    }

    return true;
}

void Buffer::clear_output() {
    have_output_ = true;
    have_positions_ = false;

    idx_ = 0;
    out_len_ = 0;
    have_separate_output_ = false;
}

void Buffer::clear_positions() {
    have_output_ = false;
    have_positions_ = true;

    out_len_ = 0;
    have_separate_output_ = false;

    // Only the live items: the vector keeps the largest size the buffer has had
    // since `clear`, which can be more than `len`.
    for (size_t i = 0; i < len_ && i < pos_.size(); ++i) pos_[i] = GlyphPosition{};
}

bool Buffer::sync() {
    if (!successful_) {
        have_output_ = false;
        out_len_ = 0;
        idx_ = 0;
        return false;
    }

    next_glyphs(len_ - idx_);

    if (have_separate_output_) {
        // The written output is authoritative, and only its first `out_len_`
        // entries are real: the vector tracks the input's capacity, which can
        // be longer. Rust swaps `info` and `pos` wholesale and then trims to
        // `out_len`, so the same trim happens here.
        out_info_.resize(out_len_, GlyphInfo{});
        info_ = std::move(out_info_);
        out_info_.clear();
        have_separate_output_ = false;
        // `pos` must stay as long as `info` for the invariants `ensure` keeps.
        if (pos_.size() < info_.size()) pos_.resize(info_.size(), GlyphPosition{});
    }

    len_ = out_len_;

    have_output_ = false;
    out_len_ = 0;
    idx_ = 0;
    return true;
}

void Buffer::replace_glyphs(size_t num_in, size_t num_out,
                            std::span<const uint32_t> glyph_data) {
    if (!make_room_for(num_in, num_out)) return;

    merge_clusters(idx_, idx_ + num_in);

    const std::optional<GlyphInfo> orig_info =
        idx_ < info_.size() ? std::optional<GlyphInfo>(info_[idx_]) : std::nullopt;

    if (!orig_info || out_len_ + num_out > out_info_mut().size() ||
        glyph_data.size() < num_out) {
        index_failed();
        return;
    }

    auto& out = out_info_mut();
    for (size_t i = 0; i < num_out; ++i) {
        out[out_len_ + i] = *orig_info;
        out[out_len_ + i].glyph_id = glyph_data[i];
    }

    idx_ += num_in;
    out_len_ += num_out;
}

void Buffer::replace_glyph(uint32_t glyph_index) {
    if (have_separate_output_ || out_len_ != idx_) {
        if (!make_room_for(1, 1)) return;
        if (idx_ < info_.size()) {
            out_info_mut()[out_len_] = info_[idx_];
        } else {
            index_failed();
        }
    }

    if (out_len_ < out_info_mut().size()) {
        out_info_mut()[out_len_].glyph_id = glyph_index;
    } else {
        index_failed();
    }

    ++idx_;
    ++out_len_;
}

void Buffer::output_glyph(uint32_t glyph_index) {
    if (!make_room_for(0, 1)) return;

    if (idx_ == len_ && out_len_ == 0) return;

    if (idx_ < len_) {
        if (idx_ < info_.size()) {
            out_info_mut()[out_len_] = info_[idx_];
        } else {
            index_failed();
        }
    } else {
        if (out_len_ == 0) {
            index_failed();
            return;
        }
        const auto prev_info = out_info_mut()[out_len_ - 1];
        out_info_mut()[out_len_] = prev_info;
    }

    if (out_len_ < out_info_mut().size()) {
        out_info_mut()[out_len_].glyph_id = glyph_index;
    } else {
        index_failed();
    }

    ++out_len_;
}

void Buffer::output_info(const GlyphInfo& glyph_info) {
    if (!make_room_for(0, 1)) return;
    if (out_len_ >= out_info_mut().size()) {
        index_failed();
        return;
    }
    out_info_mut()[out_len_] = glyph_info;
    ++out_len_;
}

void Buffer::copy_glyph() {
    if (!make_room_for(0, 1)) return;
    if (idx_ >= info_.size() || out_len_ >= out_info_mut().size()) {
        index_failed();
        return;
    }
    out_info_mut()[out_len_] = info_[idx_];
    ++out_len_;
}

void Buffer::next_glyph() {
    if (have_output_) {
        if (have_separate_output_ || out_len_ != idx_) {
            if (!ensure(out_len_ + 1)) return;
            if (idx_ >= info_.size() || out_len_ >= out_info_mut().size()) {
                index_failed();
                return;
            }
            out_info_mut()[out_len_] = info_[idx_];
        }
        ++out_len_;
    }
    ++idx_;
}

void Buffer::next_glyphs(size_t n) {
    if (have_output_) {
        if (have_separate_output_ || out_len_ != idx_) {
            if (!ensure(out_len_ + n)) return;
            auto& out = out_info_mut();
            if (idx_ + n > info_.size() || out_len_ + n > out.size()) {
                index_failed();
                return;
            }
            for (size_t i = 0; i < n; ++i) out[out_len_ + i] = info_[idx_ + i];
        }
        out_len_ += n;
    }
    idx_ += n;
}

void Buffer::delete_glyph() {
    // Port of `merge_deleted_cluster` followed by `skip_glyph`.
    if (idx_ < info_.size()) {
        const uint32_t cluster = info_[idx_].cluster;
        const ot::Mask mask = info_[idx_].mask;
        const std::optional<uint32_t> next_cluster =
            idx_ + 1 < info_.size() ? std::optional<uint32_t>(info_[idx_ + 1].cluster)
                                    : std::nullopt;
        const std::optional<uint32_t> prev_cluster =
            out_len_ == 0 ? std::nullopt
                          : std::optional<uint32_t>(out_info()[out_len_ - 1].cluster);

        const bool survives = (idx_ + 1 < len_ && next_cluster == std::optional<uint32_t>(cluster)) ||
                              prev_cluster == std::optional<uint32_t>(cluster);
        if (!survives) {
            if (prev_cluster.has_value()) {
                const uint32_t old_cluster = *prev_cluster;
                if (cluster < old_cluster && max_ops_ >= 0) {
                    size_t i = out_len_;
                    while (i != 0) {
                        GlyphInfo& info = out_info_mut()[i - 1];
                        if (info.cluster != old_cluster) break;
                        set_cluster(info, cluster, mask);
                        --i;
                    }
                    max_ops_ -= static_cast<int32_t>(out_len_ - i);
                    if (max_ops_ < 0) successful_ = false;
                }
            } else if (idx_ + 1 < len_) {
                merge_clusters(idx_, idx_ + 2);
            }
        }
    }
    skip_glyph();
}

void Buffer::set_cluster(GlyphInfo& info, uint32_t cluster, ot::Mask mask) {
    if (info.cluster != cluster) {
        info.mask = (info.mask & ~GlyphFlags::DEFINED_BITS) | (mask & GlyphFlags::DEFINED_BITS);
    }
    info.cluster = cluster;
}

void Buffer::unsafe_to_break(size_t start, size_t end) {
    set_glyph_flags(GlyphFlags::UNSAFE_TO_BREAK | GlyphFlags::UNSAFE_TO_CONCAT, start, end,
                    true, false);
}

void Buffer::unsafe_to_break_from_outbuffer(size_t start, size_t end) {
    set_glyph_flags(GlyphFlags::UNSAFE_TO_BREAK | GlyphFlags::UNSAFE_TO_CONCAT, start, end,
                    true, true);
}

void Buffer::unsafe_to_concat_from_outbuffer(size_t start, size_t end) {
    if ((flags_ & buffer_flags::PRODUCE_UNSAFE_TO_CONCAT) == 0) return;
    set_glyph_flags(GlyphFlags::UNSAFE_TO_CONCAT, start, end, false, true);
}

void Buffer::unsafe_to_concat(size_t start, size_t end) {
    if ((flags_ & buffer_flags::PRODUCE_UNSAFE_TO_CONCAT) == 0) return;
    set_glyph_flags(GlyphFlags::UNSAFE_TO_CONCAT, start, end, false, false);
}

void Buffer::safe_to_insert_tatweel(size_t start, size_t end) {
    // Without the flag a tatweel is not safe, so upstream falls back to marking
    // the range unsafe-to-break instead.
    if ((flags_ & buffer_flags::PRODUCE_SAFE_TO_INSERT_TATWEEL) == 0) {
        set_glyph_flags(GlyphFlags::UNSAFE_TO_BREAK | GlyphFlags::UNSAFE_TO_CONCAT, start,
                        end, true, false);
        return;
    }
    set_glyph_flags(GlyphFlags::SAFE_TO_INSERT_TATWEEL, start, end, true, false);
}

void Buffer::set_glyph_flags(uint32_t flags, std::optional<size_t> start,
                             std::optional<size_t> end, bool interior,
                             bool from_out_buffer) {
    // If the range is not specified, ie. whole buffer, allow it. But if range
    // *is* specified, reject if range is too large.
    if (start.has_value() && end.has_value()) {
        if (*end - *start > 255) return;
    }

    const size_t s = start.value_or(0);
    const size_t e = std::min(end.value_or(len_), len_);

    if (interior && !from_out_buffer && e - s < 2) return;

    // Port of `_set_glyph_flags_impl`.
    if (!from_out_buffer || !have_output_) {
        if (!interior) {
            for (size_t i = s; i < e && i < info_.size(); ++i) info_[i].mask |= flags;
        } else {
            const uint32_t cluster = infos_find_min_cluster(info_, s, e, std::nullopt);
            infos_set_glyph_flags(false, s, e, cluster, flags);
        }
    } else {
        if (!interior) {
            auto& out = out_info_mut();
            for (size_t i = s; i < out_len_ && i < out.size(); ++i) out[i].mask |= flags;
            for (size_t i = idx_; i < e && i < info_.size(); ++i) info_[i].mask |= flags;
        } else {
            uint32_t cluster = infos_find_min_cluster(info_, idx_, e, std::nullopt);
            cluster = infos_find_min_cluster(out_info(), s, out_len_, cluster);
            infos_set_glyph_flags(true, s, out_len_, cluster, flags);
            infos_set_glyph_flags(false, idx_, e, cluster, flags);
        }
    }
}

void Buffer::merge_clusters(size_t start, size_t end) {
    if (end - start < 2) return;
    if (!is_monotone(cluster_level_from(cluster_level_))) {
        unsafe_to_break(start, end);
        return;
    }
    merge_clusters_impl(start, end);
}

void Buffer::merge_out_clusters(size_t start, size_t end) {
    if (end - start < 2) return;
    if (!is_monotone(cluster_level_from(cluster_level_))) return;
    merge_out_clusters_impl(start, end);
}

uint32_t Buffer::infos_find_min_cluster(const std::vector<GlyphInfo>& infos, size_t start,
                                      size_t end,
                                      std::optional<uint32_t> cluster) const {
    uint32_t min_cluster = cluster.value_or(UINT32_MAX);

    if (start == end) return min_cluster;
    if (start >= infos.size()) return min_cluster;
    const size_t clamped_end = std::min(end, infos.size());
    if (clamped_end <= start) return min_cluster;

    if (!is_monotone(cluster_level_from(cluster_level_))) {
        for (size_t i = start; i < clamped_end; ++i) {
            min_cluster = std::min(min_cluster, infos[i].cluster);
        }
    }

    const uint32_t first = infos[start].cluster;
    const uint32_t last = infos[clamped_end - 1].cluster;
    return std::min(min_cluster, std::min(first, last));
}

void Buffer::infos_set_glyph_flags(bool out_info, size_t start, size_t end,
                                   uint32_t cluster, uint32_t mask) {
    if (start == end) return;

    // Charged as in HarfBuzz's hb_buffer_t::_infos_set_glyph_flags().
    max_ops_ -= static_cast<int32_t>(end - start);
    if (max_ops_ < 0) successful_ = false;

    // Port of `set_cluster_flags`.
    std::vector<GlyphInfo>& infos = out_info ? out_info_mut() : info_;
    if (start >= infos.size() || end > infos.size()) {
        index_failed();
        return;
    }

    const uint32_t cluster_first = infos[start].cluster;
    const uint32_t cluster_last = infos[end - 1].cluster;

    if (!is_monotone(cluster_level_from(cluster_level_)) ||
        (cluster != cluster_first && cluster != cluster_last)) {
        for (size_t i = start; i < end; ++i) {
            if (infos[i].cluster != cluster) infos[i].mask |= mask;
        }
        return;
    }

    // Monotone clusters.
    if (cluster == cluster_first) {
        size_t i = end;
        while (start < i) {
            GlyphInfo& info = infos[i - 1];
            if (info.cluster == cluster_first) break;
            if (cluster != info.cluster) info.mask |= mask;
            --i;
        }
    } else {
        size_t i = start;
        while (i < end) {
            GlyphInfo& info = infos[i];
            if (info.cluster == cluster_last) break;
            if (cluster != info.cluster) info.mask |= mask;
            ++i;
        }
    }
}

void Buffer::merge_grapheme_clusters(size_t start, size_t end) {
    // `merge_clusters`, unless the level is MONOTONE_CHARACTERS, where a
    // cluster is one character and marks do not join it.
    if (cluster_level_ == 1 /* MONOTONE_CHARACTERS */) return;
    merge_clusters(start, end);
}

void Buffer::merge_out_grapheme_clusters(size_t start, size_t end) {
    if (end - start < 2) return;
    if (!is_graphemes(cluster_level_from(cluster_level_))) {
        unsafe_to_break_from_outbuffer(start, end);
        return;
    }
    merge_out_clusters_impl(start, end);
}

void Buffer::merge_clusters_impl(size_t start, size_t end) {    max_ops_ -= static_cast<int32_t>(end - start);
    if (max_ops_ < 0) {
        successful_ = false;
        return;
    }

    // Port of `try_merge_clusters`.
    const size_t charged_start = start;
    const size_t charged_end = end;

    if (start >= end || end > info_.size()) {
        index_failed();
        return;
    }

    uint32_t cluster = UINT32_MAX;
    for (size_t i = start; i < end; ++i) cluster = std::min(cluster, info_[i].cluster);

    // Extend end
    if (cluster != info_[end - 1].cluster) {
        while (end < len_ && info_[end - 1].cluster == info_[end].cluster) ++end;
    }

    // Extend start
    if (cluster != info_[start].cluster) {
        while (idx_ < start && info_[start - 1].cluster == info_[start].cluster) --start;
    }

    // If we hit the start of the buffer, continue in the out-buffer.
    const uint32_t start_cluster = info_[start].cluster;
    size_t i = out_len_;
    if (idx_ == start && start_cluster != cluster) {
        while (i != 0) {
            GlyphInfo& info = out_info_mut()[i - 1];
            if (info.cluster != start_cluster) break;
            set_cluster(info, cluster, 0);
            --i;
        }
    }

    max_ops_ -= static_cast<int32_t>((charged_start - start) + (end - charged_end) +
                                     (out_len_ - i));
    if (max_ops_ < 0) successful_ = false;

    for (size_t k = start; k < end; ++k) set_cluster(info_[k], cluster, 0);
}

void Buffer::merge_out_clusters_impl(size_t start, size_t end) {
    max_ops_ -= static_cast<int32_t>(end - start);
    if (max_ops_ < 0) {
        successful_ = false;
        return;
    }

    // Port of `try_merge_out_clusters`.
    auto& out = out_info_mut();
    if (start >= end || end > out_len_ || out_len_ > out.size()) {
        index_failed();
        return;
    }

    uint32_t cluster = UINT32_MAX;
    for (size_t i = start; i < end; ++i) cluster = std::min(cluster, out[i].cluster);

    size_t extended = 0;

    // Extend start
    if (cluster != out[start].cluster) {
        while (start != 0 && out[start - 1].cluster == out[start].cluster) {
            --start;
            ++extended;
        }
    }

    // Extend end
    if (cluster != out[end - 1].cluster) {
        while (end < out_len_ && out[end - 1].cluster == out[end].cluster) {
            ++end;
            ++extended;
        }
    }

    // If we hit the end of the out-buffer, continue in the buffer.
    const uint32_t end_cluster = out[end - 1].cluster;
    if (end == out_len_ && end_cluster != cluster) {
        size_t i = idx_;
        while (i < len_ && i < info_.size()) {
            GlyphInfo& info = info_[i];
            if (info.cluster != end_cluster) break;
            set_cluster(info, cluster, 0);
            ++i;
        }
        extended += i - idx_;
    }

    max_ops_ -= static_cast<int32_t>(extended);
    if (max_ops_ < 0) successful_ = false;

    for (size_t k = start; k < end; ++k) set_cluster(out[k], cluster, 0);
}

void Buffer::set_masks(ot::Mask value, ot::Mask mask, uint32_t cluster_start,
                       uint32_t cluster_end) {
    if (mask == 0 || max_ops_ < 0) return;

    const ot::Mask not_mask = ~mask;
    value &= mask;

    max_ops_ -= static_cast<int32_t>(len_);
    if (max_ops_ < 0) {
        successful_ = false;
        return;
    }

    if (cluster_start == 0 && cluster_end == UINT32_MAX) {
        for (size_t i = 0; i < len_ && i < info_.size(); ++i) {
            info_[i].mask = (info_[i].mask & not_mask) | value;
        }
        return;
    }

    for (size_t i = 0; i < len_ && i < info_.size(); ++i) {
        if (cluster_start <= info_[i].cluster && info_[i].cluster < cluster_end) {
            info_[i].mask = (info_[i].mask & not_mask) | value;
        }
    }
}

bool Buffer::shift_forward(size_t count) {
    if (!have_output_) return false;
    if (!ensure(len_ + count)) return false;

    max_ops_ -= int32_t(len_ - idx_);
    if (max_ops_ < 0) {
        successful_ = false;
        return false;
    }

    // The destination starts past the source, so the copy runs descending to
    // keep memmove semantics on the overlap.
    const size_t moved = len_ - idx_;
    if (idx_ + moved + count > info_.size()) {
        index_failed();
        return false;
    }
    for (size_t k = moved; k-- > 0;) {
        info_[idx_ + count + k] = info_[idx_ + k];
    }
    for (size_t k = moved; k < count; ++k) info_[idx_ + k] = GlyphInfo{};

    len_ += count;
    idx_ += count;
    return true;
}

bool Buffer::move_to(size_t i) {
    if (!have_output_) {
        idx_ = i;
        return true;
    }

    if (!successful_) return false;

    if (out_len_ < i) {
        const size_t count = i - out_len_;
        if (!make_room_for(count, count)) return false;

        max_ops_ -= static_cast<int32_t>(count);
        if (max_ops_ < 0) {
            successful_ = false;
            return false;
        }

        auto& out = out_info_mut();
        if (idx_ + count > info_.size() || out_len_ + count > out.size()) {
            index_failed();
            return false;
        }
        for (size_t k = 0; k < count; ++k) out[out_len_ + k] = info_[idx_ + k];

        idx_ += count;
        out_len_ += count;
    } else if (out_len_ > i) {
        // Rewinding: the output is longer than the target, so the still-unread
        // input has to make room for the difference first.
        const size_t count = out_len_ - i;

        if (idx_ < count && !shift_forward(count - idx_)) return false;

        max_ops_ -= int32_t(count);
        if (max_ops_ < 0) {
            successful_ = false;
            return false;
        }

        idx_ -= count;
        out_len_ -= count;
        // The rewound output becomes input again.
        if (have_separate_output_) {
            for (size_t k = 0; k < count; ++k) info_[idx_ + k] = out_info_[out_len_ + k];
        }
    }

    return true;
}

uint8_t Buffer::next_serial() {
    serial_ = serial_ + 1;
    if (serial_ == 0) serial_ = 1;
    return static_cast<uint8_t>(serial_);
}

uint8_t Buffer::allocate_lig_id() {
    uint8_t lig_id = static_cast<uint8_t>(next_serial() & 0x07);
    if (lig_id == 0) lig_id = allocate_lig_id();
    return lig_id;
}

GlyphInfo* Buffer::prev_mut() {
    if (out_len_ == 0) return nullptr;
    auto& out = out_info_mut();
    if (out_len_ - 1 >= out.size()) return nullptr;
    return &out[out_len_ - 1];
}

} // namespace harfrust
