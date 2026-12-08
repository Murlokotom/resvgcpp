// Port of harfrust-0.16.1/src/buffer.rs's `HB_BUFFER_SCRATCH_FLAG_*` constants.
//
// These live on `Buffer` upstream, but `GlyphInfo::init_unicode_props` raises
// two of them, and `GlyphInfo` is defined before `Buffer` (which owns the
// vector of them). A separate header breaks that cycle without moving the
// values: `Buffer` re-exports them as its own static constants.

#pragma once

#include <cstdint>

namespace harfrust::scratch_flags {

inline constexpr uint32_t HAS_DEFAULT_IGNORABLES = 0x00000001;
inline constexpr uint32_t HAS_NOTDEF = 0x00000002;
inline constexpr uint32_t HAS_GPOS_ATTACHMENT = 0x00000008;
inline constexpr uint32_t HAS_SPACE_FALLBACK = 0x00000010;
inline constexpr uint32_t HAS_CGJ = 0x00000020;
inline constexpr uint32_t HAS_VARIATION_SELECTOR_FALLBACK = 0x00000040;
inline constexpr uint32_t HAS_CONTINUATIONS = 0x00000080;
inline constexpr uint32_t HAS_FRACTION_SLASH = 0x00000100;
inline constexpr uint32_t HAS_BROKEN_SYLLABLE = 0x00000200;

/// Port of `HB_BUFFER_SCRATCH_FLAG_SHAPER0`, reserved for a shaper's own use.
/// Arabic uses it to remember that `stch` produced stretch tiles.
inline constexpr uint32_t ARABIC_HAS_STCH = 0x01000000;

} // namespace harfrust::scratch_flags
