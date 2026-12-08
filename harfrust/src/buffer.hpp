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

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "buffer_glyph.hpp"
#include "direction.hpp"
#include "language.hpp"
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

    size_t len_ = 0;
    std::vector<GlyphInfo> info_;
    std::vector<GlyphPosition> pos_;

    /// Port of `max_len` / `max_ops`, lowered by `shape` and restored by it.
    size_t max_len_ = MAX_LEN_DEFAULT;
    int32_t max_ops_ = MAX_OPS_DEFAULT;

    /// Port of `serial`.
    uint32_t serial_ = 0;

    /// Port of `context`: text before and after the buffer, index 0 before.
    uint32_t context_[2][CONTEXT_LENGTH] = {};
    /// Port of `context_len`.
    size_t context_len_[2] = {0, 0};
};

} // namespace harfrust
