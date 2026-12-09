// Port of harfrust-0.16.1/src/buffer.rs, part 2: the Buffer itself.
//
// The Rust Buffer is ~2500 lines because it carries the whole HarfBuzz buffer
// apparatus: an in-place output mode, separate output storage, per-call scratch
// flags, allocation accounting, pre/post context and a serializer.
//
// This port covers what shaping actually needs and keeps the rest out until it
// is used: `push_str`, `push`, the content-type/direction/script/language
// fields, `guess_segment_properties`, the glyph arrays and the in-place
// reversal helpers. In-place output (`have_output`) comes with `ot/apply`,
// which is the only code that uses it.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "buffer_glyph.hpp"
#include "scratch_flags.hpp"
#include "set_digest.hpp"
#include "u32_set.hpp"
#include "direction.hpp"
#include "language.hpp"
#include "ot/map.hpp"
#include "script.hpp"

namespace harfrust {

/// Port of `ContentType`.
enum class ContentType {
    /// The buffer holds Unicode codepoints.
    Unicode,
    /// The buffer holds glyphs.
    Glyphs,
};

/// Port of `BufferFlags`: the `HB_BUFFER_FLAG_*` bits the port cares about.
namespace buffer_flags {
inline constexpr uint32_t BOT = 0x0001;
inline constexpr uint32_t EOT = 0x0002;
inline constexpr uint32_t PRESERVE_DEFAULT_IGNORABLES = 0x0004;
inline constexpr uint32_t REMOVE_DEFAULT_IGNORABLES = 0x0008;
inline constexpr uint32_t DO_NOT_INSERT_DOTTED_CIRCLE = 0x0010;
inline constexpr uint32_t VERIFY = 0x0020;
inline constexpr uint32_t PRODUCE_UNSAFE_TO_CONCAT = 0x0040;
inline constexpr uint32_t PRODUCE_SAFE_TO_INSERT_TATWEEL = 0x0080;
} // namespace buffer_flags

/// Port of `Buffer`.
///
/// The Rust allocation-accounting fields (`successful`, `max_len`, `max_ops`,
/// `allocated_var_bits`) are kept because shaping reads them: a lookup that
/// exceeds the operation budget must fail the same way upstream does.
class Buffer {
public:
    /// Port of the `CONTEXT_LENGTH` constant: how much text before and after
    /// the run is kept for context-sensitive shaping.
    static constexpr size_t CONTEXT_LENGTH = 5;

    /// Port of `MAX_SYLLABLE_LENGTH`: the longest syllable a scanner may emit.
    static constexpr size_t MAX_SYLLABLE_LENGTH = 64;

    /// Port of `MAX_LEN_FACTOR`.
    static constexpr size_t MAX_LEN_FACTOR = 512;
    /// Port of `MAX_LEN_MIN`.
    static constexpr size_t MAX_LEN_MIN = 65536;
    /// Port of `MAX_LEN_DEFAULT`.
    static constexpr size_t MAX_LEN_DEFAULT = 0x3FFFFFFF;
    /// Port of `MAX_OPS_FACTOR`.
    static constexpr int32_t MAX_OPS_FACTOR = 65536;
    /// Port of `MAX_OPS_MIN`.
    static constexpr int32_t MAX_OPS_MIN = 524288;
    /// Port of `MAX_OPS_DEFAULT`.
    static constexpr int32_t MAX_OPS_DEFAULT = 0x3FFFFFFF;

    /// Port of `Buffer::new`. `Default` and `new` agree upstream, so the member
    /// initializers below are the constructor.
    Buffer() = default;

    // ---- properties -------------------------------------------------------

    /// Port of `content_type`.
    [[nodiscard]] std::optional<ContentType> content_type() const { return content_type_; }
    /// Port of `set_content_type`.
    void set_content_type(std::optional<ContentType> t) { content_type_ = t; }

    /// Port of `direction`.
    [[nodiscard]] Direction direction() const { return direction_; }
    /// Port of `set_direction`.
    void set_direction(Direction d) { direction_ = d; }

    /// Port of `script`.
    [[nodiscard]] std::optional<Script> script() const { return script_; }
    /// Port of `set_script`.
    void set_script(std::optional<Script> s) { script_ = s; }

    /// Port of `language`.
    [[nodiscard]] const Language* language() const {
        return language_.has_value() ? &*language_ : nullptr;
    }
    /// Port of `set_language`.
    void set_language(std::optional<Language> l) { language_ = std::move(l); }

    /// Port of `flags`.
    [[nodiscard]] uint32_t flags() const { return flags_; }
    /// Port of `set_flags`.
    void set_flags(uint32_t f) { flags_ = f; }

    /// Port of `invisible_glyph` / `set_invisible_glyph`.
    [[nodiscard]] std::optional<uint32_t> invisible_glyph() const { return invisible_; }
    void set_invisible_glyph(std::optional<uint32_t> g) { invisible_ = g; }
    /// Port of `not_found_glyph` / `set_not_found_glyph`: the glyph for a
    /// character the font lacks; 0 (`.notdef`) when unset.
    [[nodiscard]] uint32_t not_found_glyph() const { return not_found_.value_or(0); }
    void set_not_found_glyph(std::optional<uint32_t> g) { not_found_ = g; }
    /// Port of `not_found_variation_selector_glyph` pair.
    [[nodiscard]] std::optional<uint32_t> not_found_variation_selector_glyph() const {
        return not_found_variation_selector_;
    }
    void set_not_found_variation_selector_glyph(std::optional<uint32_t> g) {
        not_found_variation_selector_ = g;
    }

    /// Port of `allocation_successful`.
    [[nodiscard]] bool allocation_successful() const { return successful_; }
    /// Port of `have_positions`.
    [[nodiscard]] bool have_positions() const { return have_positions_; }
    /// Port of `set_have_positions`.
    void set_have_positions(bool v) { have_positions_ = v; }

    /// Port of `serial`: the run's unique id, used by the plan cache.
    [[nodiscard]] uint32_t serial() const { return serial_; }
    /// Port of `set_serial`.
    void set_serial(uint32_t s) { serial_ = s; }

    /// Port of `HB_BUFFER_SCRATCH_FLAG_HAS_DEFAULT_IGNORABLES`.
    static constexpr uint32_t SCRATCH_FLAG_HAS_DEFAULT_IGNORABLES =
        scratch_flags::HAS_DEFAULT_IGNORABLES;
    /// Port of `HB_BUFFER_SCRATCH_FLAG_HAS_GPOS_ATTACHMENT`: set once any GPOS
    /// lookup attaches a glyph, which `position_finish_offsets` checks.
    static constexpr uint32_t SCRATCH_FLAG_HAS_GPOS_ATTACHMENT =
        scratch_flags::HAS_GPOS_ATTACHMENT;
    /// Port of `HB_BUFFER_SCRATCH_FLAG_HAS_SPACE_FALLBACK`.
    static constexpr uint32_t SCRATCH_FLAG_HAS_SPACE_FALLBACK =
        scratch_flags::HAS_SPACE_FALLBACK;
    /// Port of `HB_BUFFER_SCRATCH_FLAG_HAS_CGJ`.
    static constexpr uint32_t SCRATCH_FLAG_HAS_CGJ = scratch_flags::HAS_CGJ;
    /// Port of `HB_BUFFER_SCRATCH_FLAG_HAS_VARIATION_SELECTOR_FALLBACK`.
    static constexpr uint32_t SCRATCH_FLAG_HAS_VARIATION_SELECTOR_FALLBACK =
        scratch_flags::HAS_VARIATION_SELECTOR_FALLBACK;
    /// Port of `HB_BUFFER_SCRATCH_FLAG_HAS_CONTINUATIONS`.
    static constexpr uint32_t SCRATCH_FLAG_HAS_CONTINUATIONS = scratch_flags::HAS_CONTINUATIONS;
    /// Port of `HB_BUFFER_SCRATCH_FLAG_HAS_FRACTION_SLASH`.
    static constexpr uint32_t SCRATCH_FLAG_HAS_FRACTION_SLASH = scratch_flags::HAS_FRACTION_SLASH;
    /// Port of `HB_BUFFER_SCRATCH_FLAG_HAS_BROKEN_SYLLABLE`.
    static constexpr uint32_t SCRATCH_FLAG_HAS_BROKEN_SYLLABLE =
        scratch_flags::HAS_BROKEN_SYLLABLE;
    /// Port of `HB_BUFFER_SCRATCH_FLAG_ARABIC_HAS_STCH`.
    static constexpr uint32_t SCRATCH_FLAG_ARABIC_HAS_STCH = scratch_flags::ARABIC_HAS_STCH;

    /// Port of `digest`: a Bloom filter of the glyphs the buffer holds, which
    /// lookups use to skip work. `shape()` fills it in before GSUB.
    SetDigest digest;

    /// Port of `glyph_set`: the glyphs the buffer holds, for the AAT
    /// "can this subtable touch this buffer" test.
    U32Set glyph_set;

    /// Port of `update_glyph_set`.
    void update_glyph_set() {
        glyph_set = U32Set();
        for (size_t i = 0; i < len_ && i < info_.size(); ++i) glyph_set.insert(info_[i].glyph_id);
    }

    /// Port of `update_digest`.
    void update_digest() {
        digest = SetDigest();
        for (size_t i = 0; i < len_ && i < info_.size(); ++i) digest.add(info_[i].glyph_id);
    }

    /// Port of `scratch_flags`.
    [[nodiscard]] uint32_t scratch_flags() const { return scratch_flags_; }
    /// Port of the `&mut buffer.scratch_flags` that `init_unicode_props` takes:
    /// a reference to the field, so the callee can raise flags.
    [[nodiscard]] uint32_t& scratch_flags_ref() { return scratch_flags_; }
    void set_scratch_flags(uint32_t v) { scratch_flags_ = v; }
    void or_scratch_flags(uint32_t v) { scratch_flags_ |= v; }

    // ---- contents ---------------------------------------------------------

    /// Port of `len`.
    [[nodiscard]] size_t len() const { return len_; }
    /// Port of `is_empty`.
    [[nodiscard]] bool is_empty() const { return len_ == 0; }

    /// Port of `clear`: empties the buffer but keeps the allocated arrays and
    /// the configuration (flags, cluster level, fallback glyphs).
    void clear();

    /// Port of `reset`: `clear` plus the configuration.
    void reset();

    /// Port of `set_length`.
    bool set_length(size_t len);
    /// Port of `buffer.len = n`, a plain field assignment. `set_length` is the
    /// public HarfBuzz entry and zeroes the new tail; a pass that has just
    /// written those slots needs the raw form, or it erases its own output.
    void set_len_raw(size_t len) { len_ = len; }

    /// Port of `reserve`.
    bool reserve(size_t size) { return ensure(size); }

    /// Port of `push`: appends one codepoint with an explicit cluster.
    void push(uint32_t codepoint, uint32_t cluster);

    /// Port of `push_str`: appends UTF-8, clustering each character by its byte
    /// offset, which is what makes `usvg`'s byte-offset clusters line up.
    void push_str(std::string_view text);

    /// Port of `push_latin1`: one codepoint per byte, clusters from
    /// `cluster_offset`.
    void push_latin1(std::span<const uint8_t> bytes, uint32_t cluster_offset = 0);

    /// Port of `push_utf16`: one codepoint per UTF-16 unit, clusters from
    /// `cluster_offset`; unpaired surrogates become U+FFFD as Rust's
    /// `decode_utf16` does.
    void push_utf16(std::span<const uint16_t> units, uint32_t cluster_offset = 0);

    /// Port of `push_codepoints`: one codepoint per entry, cluster = index.
    void push_codepoints(std::span<const uint32_t> codepoints);

    /// Port of `guess_segment_properties`: fills in the script from the first
    /// non-Common/Inherited/Unknown codepoint, then the direction from the
    /// script, defaulting to left-to-right.
    void guess_segment_properties();

    // ---- glyph arrays -----------------------------------------------------

    /// Port of `glyph_infos`.
    [[nodiscard]] const std::vector<GlyphInfo>& glyph_infos() const { return info_; }
    /// Port of `glyph_infos_mut`.
    [[nodiscard]] std::vector<GlyphInfo>& glyph_infos_mut() { return info_; }
    /// Port of `info_slice_mut`: the live glyphs only, not the whole allocation.
    [[nodiscard]] std::span<GlyphInfo> info_slice_mut() {
        return std::span<GlyphInfo>(info_.data(), std::min(len_, info_.size()));
    }
    /// Port of `infos_and_positions_mut`, zipped by index.
    [[nodiscard]] std::pair<std::span<GlyphInfo>, std::span<GlyphPosition>>
    infos_and_positions_mut() {
        const size_t n = std::min({len_, info_.size(), pos_.size()});
        return {std::span<GlyphInfo>(info_.data(), n),
                std::span<GlyphPosition>(pos_.data(), n)};
    }
    /// Port of `cur_pos_mut`: the position of the glyph at the cursor, or
    /// `nullptr` when the cursor is past the live run.
    [[nodiscard]] GlyphPosition* cur_pos_mut() {
        if (idx_ >= len_ || idx_ >= pos_.size()) return nullptr;
        return &pos_[idx_];
    }

    /// Port of `glyph_positions`.
    [[nodiscard]] const std::vector<GlyphPosition>& glyph_positions() const { return pos_; }
    /// Port of `glyph_positions_mut`.
    [[nodiscard]] std::vector<GlyphPosition>& glyph_positions_mut() { return pos_; }

    /// Port of `reverse`: reverses the whole run.
    void reverse();
    /// Port of `reverse_range`.
    void reverse_range(size_t start, size_t end);

    /// Port of `GlyphInfo::as_codepoint`, used while the buffer still holds
    /// codepoints.
    [[nodiscard]] uint32_t as_codepoint(const GlyphInfo& info) const { return info.glyph_id; }

private:
    /// Port of `Buffer::ensure`: grows the arrays and reports success.
    bool ensure(size_t size);
    /// Port of `enlarge`.
    bool enlarge(size_t size);
    /// Port of `shift_forward`: moves the unread input forward so a
    /// rewind has room, returning false if the buffer cannot.
    bool shift_forward(size_t count);

    /// Port of `make_room_for`: ensures output room and splits the arrays when
    /// the output would overtake the input.
    bool make_room_for(size_t num_in, size_t num_out);

public:
    // ---- in-place output mode --------------------------------------------
    // Port of the out-buffer half of `Buffer`. Substitution walks the input and
    // writes to `info_` (shared) or `out_info_` (separate), which is what makes
    // a GSUB result longer or shorter than its input without reallocating on
    // every glyph.
    //
    // These mirror `pub(crate)` methods upstream: the shaper's lookups are the
    // only callers, but they live in a different translation unit here.

    /// Port of `out_info`: the output view, `pos_` reinterpreted when the
    /// arrays are separate, otherwise `info_` itself.
    [[nodiscard]] std::vector<GlyphInfo>& out_info_mut();
    [[nodiscard]] const std::vector<GlyphInfo>& out_info() const;
    /// Port of `prev`: the last written output glyph.
    [[nodiscard]] std::optional<GlyphInfo> prev() const;
    /// Port of `prev_mut()`.
    [[nodiscard]] GlyphInfo* prev_mut();
    /// Port of `cur(i)`: the glyph at `idx_ + i`.
    [[nodiscard]] const GlyphInfo* cur(size_t i) const;
    /// Port of `cur_mut(i)`.
    [[nodiscard]] GlyphInfo* cur_mut(size_t i) {
        const size_t at = idx_ + i;
        return at < info_.size() ? &info_[at] : nullptr;
    }
    /// Port of `backtrack_len` / `lookahead_len`.
    [[nodiscard]] size_t backtrack_len() const;
    [[nodiscard]] size_t lookahead_len() const;

    /// Port of `index_failed`.
    void index_failed() { successful_ = false; }
    /// Port of `spend_ops` / `charge_ops`.
    void spend_ops(size_t count);
    bool charge_ops(size_t count);
    /// Port of the `max_ops` field reads/writes that `ot/apply` does directly.
    [[nodiscard]] int32_t max_ops() const { return max_ops_; }
    void set_max_ops(int32_t v) { max_ops_ = v; }
    void set_successful(bool v) { successful_ = v; }
    /// Port of `enter` / `leave`.
    void enter();
    void leave();

    /// Port of `clear_output`.
    void clear_output();
    /// Port of `clear_positions`.
    void clear_positions();
    /// Port of `sync`.
    bool sync();

    /// Port of `replace_glyphs` / `replace_glyph` / `output_glyph` /
    /// `output_info` / `copy_glyph` / `skip_glyph` / `next_glyph` /
    /// `next_glyphs`.
    void replace_glyphs(size_t num_in, size_t num_out, std::span<const uint32_t> glyph_data);
    void replace_glyph(uint32_t glyph_index);
    void output_glyph(uint32_t glyph_index);
    void output_info(const GlyphInfo& glyph_info);
    void copy_glyph();
    void skip_glyph() { ++idx_; }
    void next_glyph();
    void next_glyphs(size_t n);

    /// Port of `delete_glyph` and `delete_glyphs_inplace`.
    void delete_glyph();
    /// Port of `Buffer::sort`.
    template <typename Cmp>
    void sort_impl(size_t start, size_t end, Cmp cmp) {
        for (size_t i = start + 1; i < end; ++i) {
            if (i >= info_.size()) {
                index_failed();
                return;
            }
            const GlyphInfo item = info_[i];
            size_t j = i;
            while (j > start && j - 1 < info_.size() && cmp(info_[j - 1], item)) --j;
            if (i == j) continue;
            merge_clusters(j, i + 1);
            if (i < info_.size() && j <= i) {
                const GlyphInfo moved = info_[i];
                for (size_t k = i; k > j; --k) info_[k] = info_[k - 1];
                info_[j] = moved;
            }
        }
    }

    /// Port of `allocate_unicode_vars` / `deallocate_unicode_vars`.
    ///
    /// Rust allocates the `UNICODE_PROPS_VAR` bit range and asserts it is live;
    /// the port keeps the properties as a named member, so the only work left
    /// is the assertion `assert_unicode_vars` performs. The pair is kept so
    /// `shape()` reads like the Rust.
    void allocate_unicode_vars() {}
    void deallocate_unicode_vars() {}
    /// Port of `allocate_gsubgpos_vars` / `deallocate_gsubgpos_vars` (the
    /// ligature and glyph props, also named members here).
    void allocate_gsubgpos_vars() {}
    void deallocate_gsubgpos_vars() {}
    /// Port of `assert_unicode_vars` / `assert_gsubgpos_vars`: upstream these
    /// are debug assertions; nothing to check with named members.
    void assert_unicode_vars() {}
    void assert_gsubgpos_vars() {}

    /// Port of `delete_glyphs_inplace`. A template because Rust takes a
    /// closure; the body is here so it can be inlined per call site.
    template <typename Filter>
    void delete_glyphs_inplace(Filter filter) {
        // Merge clusters and delete filtered glyphs.
        // NOTE! We can't use the out-buffer as we have positioning data.
        size_t j = 0;

        for (size_t i = 0; i < len_; ++i) {
            if (i >= info_.size()) {
                index_failed();
                break;
            }
            const GlyphInfo info = info_[i];
            if (filter(info)) {
                // Same logic as delete_glyph(), but for in-place removal.
                const uint32_t cluster = info.cluster;
                const ot::Mask mask = info.mask;
                if (i + 1 < len_ && i + 1 < info_.size() && info_[i + 1].cluster == cluster) {
                    // Cluster survives; do nothing.
                    continue;
                }

                if (j != 0) {
                    // Merge cluster backward.
                    const uint32_t old_cluster = info_[j - 1].cluster;
                    if (cluster < old_cluster && max_ops_ >= 0) {
                        for (size_t k = j; k != 0; --k) {
                            GlyphInfo& back = info_[k - 1];
                            if (back.cluster != old_cluster) break;
                            set_cluster(back, cluster, mask);
                            --max_ops_;
                        }
                        if (max_ops_ < 0) successful_ = false;
                    }
                    continue;
                }

                if (i + 1 < len_) maybe_merge_clusters(i, i + 2);

                continue;
            }

            if (j != i) {
                info_[j] = info;
                if (i < pos_.size() && j < pos_.size()) pos_[j] = pos_[i];
            }

            ++j;
        }

        len_ = j;
    }

    /// Port of `merge_clusters` / `merge_out_clusters` and the monotone-only
    /// `unsafe_to_break` fallback.
    void merge_clusters(size_t start, size_t end);
    void merge_out_clusters(size_t start, size_t end);
    /// Port of `merge_out_grapheme_clusters`.
    void merge_out_grapheme_clusters(size_t start, size_t end);
    /// Port of `next_syllable`: the end of the syllable starting at `start`,
    /// bounded by MAX_SYLLABLE_LENGTH.
    [[nodiscard]] size_t next_syllable(size_t start) const {
        if (start >= len_) return start;
        const size_t end = start + std::min(len_ - start, MAX_SYLLABLE_LENGTH);
        const size_t live_end = std::min({end, info_.size(), len_});
        if (start >= live_end) return end;
        const uint8_t syllable = info_[start].get_syllable();
        size_t i = start;
        while (i < live_end && info_[i].get_syllable() == syllable) ++i;
        return i;
    }

    /// Port of `merge_grapheme_clusters`: `merge_clusters` unless the level is
    /// `MONOTONE_CHARACTERS`.
    void merge_grapheme_clusters(size_t start, size_t end);
    /// Port of `group_end`: the end of the run starting at `start` whose
    /// adjacent glyphs all satisfy `group`.
    template <typename Group>
    size_t group_end(size_t start, Group group) const {
        start += 1;
        while (start < len_) {
            if (start >= info_.size() || start == 0) break;
            if (!group(info_[start - 1], info_[start])) break;
            start += 1;
        }
        return start;
    }
    /// Port of `reverse_groups`: reverses each group, then the whole run.
    template <typename Group>
    void reverse_groups(Group group, bool merge) {
        if (is_empty()) return;

        size_t start = 0;
        size_t i = 1;
        while (i < len_) {
            if (i >= info_.size()) {
                index_failed();
                break;
            }
            if (!group(info_[i - 1], info_[i])) {
                if (merge) merge_clusters(start, i);
                reverse_range(start, i);
                start = i;
            }
            ++i;
        }

        if (merge) merge_clusters(start, i);
        reverse_range(start, i);
        reverse();
    }
    /// Port of `reverse_graphemes`: reverses each grapheme, then the run.
    void reverse_graphemes() {
        const auto grapheme_group = [](const GlyphInfo& /*a*/, const GlyphInfo& b) {
            return b.is_continuation();
        };
        reverse_groups(grapheme_group, false);
    }

    /// Port of `cluster_level`. Only the default level is used so far; the
    /// field exists because `merge_grapheme_clusters` and `reverse_graphemes`
    /// branch on it.
    [[nodiscard]] uint8_t cluster_level() const { return cluster_level_; }
    void set_cluster_level(uint8_t level) { cluster_level_ = level; }
    /// Port of `sort`: a stable insertion sort over `info_[start..end]` using the
    /// Rust predicate (`cmp(prev, item)` means "move item before prev").
    template <typename Cmp>
    void sort(size_t start, size_t end, Cmp cmp) {
        sort_impl(start, end, cmp);
    }
    /// Port of the `out_len -= 1` normalisation does after merging a composition.
    void shrink_out_len(size_t n) { out_len_ -= n; }
    void unsafe_to_break(size_t start, size_t end);
    /// Port of `unsafe_to_break_from_outbuffer`: the range is output-buffer
    /// indices, split across the out-buffer and the remaining input.
    void unsafe_to_break_from_outbuffer(size_t start, size_t end);
    /// Port of `unsafe_to_concat_from_outbuffer`.
    void unsafe_to_concat_from_outbuffer(size_t start, size_t end);
    /// Port of `unsafe_to_concat`.
    void unsafe_to_concat(size_t start, size_t end);
    /// Port of `safe_to_insert_tatweel`.
    void safe_to_insert_tatweel(size_t start, size_t end);
    /// Port of `context[side][index]` / `context_len[side]`, used by the Arabic
    /// joining machine to join across a run boundary.
    [[nodiscard]] uint32_t context(size_t side, size_t index) const {
        return context_[side][index];
    }
    [[nodiscard]] size_t context_len(size_t side) const { return context_len_[side]; }
    /// Port of `set_glyph_flags`.
    void set_glyph_flags(uint32_t flags, std::optional<size_t> start,
                         std::optional<size_t> end, bool interior, bool from_out_buffer);
    /// Port of `_infos_find_min_cluster`.
    [[nodiscard]] uint32_t infos_find_min_cluster(const std::vector<GlyphInfo>& infos,
                                                  size_t start, size_t end,
                                                  std::optional<uint32_t> cluster) const;
    /// Port of `_infos_set_glyph_flags`.
    void infos_set_glyph_flags(bool out_info, size_t start, size_t end, uint32_t cluster,
                               uint32_t mask);
    void merge_clusters_impl(size_t start, size_t end);
    void merge_out_clusters_impl(size_t start, size_t end);
    /// `merge_clusters`, callable from the header's inline template.
    void maybe_merge_clusters(size_t start, size_t end) { merge_clusters(start, end); }

    /// Port of `set_masks`.
    void set_masks(ot::Mask value, ot::Mask mask, uint32_t cluster_start,
                   uint32_t cluster_end);

    /// Port of `move_to`: moves the output cursor.
    bool move_to(size_t i);

    /// Port of `set_cluster` as a static helper on this class.
    static void set_cluster(GlyphInfo& info, uint32_t cluster, ot::Mask mask);

    /// Port of `allocate_lig_id`.
    uint8_t allocate_lig_id();
    /// Port of `next_serial`.
    uint8_t next_serial();

    /// Current in-place cursor, port of `Buffer::idx`.
    [[nodiscard]] size_t idx() const { return idx_; }
    void set_idx(size_t v) { idx_ = v; }
    /// Port of `out_len`.
    [[nodiscard]] size_t out_len() const { return out_len_; }

    uint32_t flags_ = 0;
    // Port of `cluster_level`; only the default level is used so far, and the
    // shapers that need the others bring their value with them.
    uint8_t cluster_level_ = 0;
    std::optional<uint32_t> invisible_;
    std::optional<uint32_t> not_found_;
    std::optional<uint32_t> not_found_variation_selector_;

    std::optional<ContentType> content_type_;
    Direction direction_ = Direction::Invalid;
    std::optional<Script> script_;
    std::optional<Language> language_;

    /// Port of `successful`.
    bool successful_ = true;
    /// Port of `have_positions`.
    bool have_positions_ = false;
    /// Port of `have_output`: the substitution output mode is active.
    bool have_output_ = false;
    /// Port of `have_separate_output`: output lives in `pos_`, not `info_`.
    ///
    /// C++ deviation: Rust reinterprets `pos` as `GlyphInfo` with `bytemuck`.
    /// The port keeps a dedicated `out_info_` vector instead — the same bytes
    /// and the same access pattern, without the type punning.
    bool have_separate_output_ = false;
    /// The separate output storage; only meaningful while
    /// `have_separate_output_` is set.
    std::vector<GlyphInfo> out_info_;

    /// Port of `idx`: the input cursor.
    size_t idx_ = 0;
    /// Port of `out_len`: how much of the output is written.
    size_t out_len_ = 0;

    size_t len_ = 0;
    std::vector<GlyphInfo> info_;
    std::vector<GlyphPosition> pos_;

    /// Port of `max_len` / `max_ops`, lowered by `shape` and restored by it.
    size_t max_len_ = MAX_LEN_DEFAULT;
    int32_t max_ops_ = MAX_OPS_DEFAULT;

    /// Port of `serial`.
    uint32_t serial_ = 0;
    /// Port of `scratch_flags`.
    uint32_t scratch_flags_ = 0;
    /// Port of `context`: text before and after the buffer, index 0 before.
    uint32_t context_[2][CONTEXT_LENGTH] = {};
    /// Port of `context_len`.
    size_t context_len_[2] = {0, 0};
};

} // namespace harfrust
