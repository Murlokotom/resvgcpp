// Port of harfrust-0.16.1/src/ot/shaper/vowel_constraints.rs
//
// HarfBuzz inserts a dotted circle between two vowel signs that would otherwise
// reorder into a different, wrong vowel. Each script's list below comes from the
// USE script development spec, and the lists are the whole of the logic — so
// they are transcribed verbatim, in the same order, including the Tamil case
// that outputs a dotted circle without setting `matched`.
//
// Default ignorables are transparent: the look-ahead skips them, so a sequence
// split by a ZWJ still matches.

#include "ot/shaper/vowel_constraints.hpp"

#include <cstdint>

#include "buffer.hpp"
#include "buffer_glyph.hpp"
#include "script.hpp"

namespace harfrust::ot {

namespace {

/// Port of `buffer.info.get(pos)`, absolute rather than relative to `idx`.
const GlyphInfo* info_at(const Buffer& buffer, size_t pos) {
    const auto& infos = buffer.glyph_infos();
    return pos < infos.size() && pos < buffer.len() ? &infos[pos] : nullptr;
}

/// Port of `cur_glyph`: the glyph `i` places ahead, skipping default
/// ignorables. 0 matches nothing at the end of input.
uint32_t cur_glyph(const Buffer& buffer, size_t i) {
    size_t pos = buffer.idx();
    for (size_t n = 0; n < i; ++n) {
        if (pos >= buffer.len()) return 0;
        pos += 1;
        while (pos < buffer.len()) {
            const GlyphInfo* info = info_at(buffer, pos);
            if (info == nullptr || !info->is_default_ignorable()) break;
            pos += 1;
        }
    }
    const GlyphInfo* info = info_at(buffer, pos);
    return info == nullptr ? 0 : info->glyph_id;
}

/// Port of `next_vowel_constraint_glyph`.
void next_vowel_constraint_glyph(Buffer& buffer) {
    if (!buffer.allocation_successful()) return;
    buffer.next_glyph();
    while (true) {
        const GlyphInfo* info = buffer.cur(0);
        if (!buffer.allocation_successful() || info == nullptr || !info->is_default_ignorable()) {
            break;
        }
        buffer.next_glyph();
    }
}

/// Port of `output_dotted_circle`.
void output_dotted_circle(Buffer& buffer) {
    buffer.output_glyph(0x25CC);
    if (!buffer.allocation_successful()) return;
    const size_t out_idx = buffer.out_len() - 1;
    if (out_idx < buffer.out_info_mut().size()) {
        GlyphInfo& info = buffer.out_info_mut()[out_idx];
        info.init_unicode_props(buffer.scratch_flags_ref());
        info.clear_continuation();
    }
}

/// Port of `output_with_dotted_circle`.
void output_with_dotted_circle(Buffer& buffer) {
    output_dotted_circle(buffer);
    next_vowel_constraint_glyph(buffer);
}

} // namespace

void preprocess_text_vowel_constraints(Buffer& buffer) {
    if ((buffer.flags() & buffer_flags::DO_NOT_INSERT_DOTTED_CIRCLE) != 0) return;

    // Ugly ugly ugly business of adding dotted-circle in the middle of
    // vowel-sequences that look like another vowel. Data for each script
    // collected from the USE script development spec.
    //
    // https://github.com/harfbuzz/harfbuzz/issues/1019
    buffer.clear_output();

    const std::optional<Script> script = buffer.script();
    if (!script.has_value()) {
        buffer.sync();
        return;
    }

    // Each branch below is upstream's `match buffer.script { ... }` arm: a loop
    // over the buffer that looks one (or two) glyphs ahead and, when the pair
    // forms a vowel whose parts would reorder wrongly, emits a dotted circle
    // between them.
    const Script& s = *script;

    if (s == Script::DEVANAGARI) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            bool matched = false;
            switch (cur_glyph(buffer, 0)) {
                case 0x0905:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x093A:
                        case 0x093B:
                        case 0x093E:
                        case 0x0945:
                        case 0x0946:
                        case 0x0949:
                        case 0x094A:
                        case 0x094B:
                        case 0x094C:
                        case 0x094F:
                        case 0x0956:
                        case 0x0957:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                case 0x0906:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x093A:
                        case 0x0945:
                        case 0x0946:
                        case 0x0947:
                        case 0x0948:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                case 0x0909:
                    matched = 0x0941 == cur_glyph(buffer, 1);
                    break;
                case 0x090F:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x0945:
                        case 0x0946:
                        case 0x0947:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                case 0x0930:
                    // This arm moves the cursor itself, so it does *not* fall
                    // through to the shared `output_with_dotted_circle` below.
                    if (0x094D == cur_glyph(buffer, 1) && buffer.idx() + 2 < buffer.len() &&
                        0x0907 == cur_glyph(buffer, 2)) {
                        next_vowel_constraint_glyph(buffer);
                        next_vowel_constraint_glyph(buffer);
                        output_dotted_circle(buffer);
                    }
                    break;
                default: break;
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                // The dotted circle depends on the surrounding context, so the
                // matched run (possibly split across clusters by a transparent
                // default ignorable) must not be broken or concatenated.
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    } else if (s == Script::BENGALI) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            bool matched = false;
            switch (cur_glyph(buffer, 0)) {
                case 0x0985: matched = 0x09BE == cur_glyph(buffer, 1); break;
                case 0x098B: matched = 0x09C3 == cur_glyph(buffer, 1); break;
                case 0x098C: matched = 0x09E2 == cur_glyph(buffer, 1); break;
                default: break;
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    } else if (s == Script::GURMUKHI) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            bool matched = false;
            switch (cur_glyph(buffer, 0)) {
                case 0x0A05:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x0A3E:
                        case 0x0A48:
                        case 0x0A4C:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                case 0x0A72:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x0A3F:
                        case 0x0A40:
                        case 0x0A47:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                case 0x0A73:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x0A41:
                        case 0x0A42:
                        case 0x0A4B:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                default: break;
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    } else if (s == Script::GUJARATI) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            bool matched = false;
            switch (cur_glyph(buffer, 0)) {
                case 0x0A85:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x0ABE:
                        case 0x0AC5:
                        case 0x0AC7:
                        case 0x0AC8:
                        case 0x0AC9:
                        case 0x0ACB:
                        case 0x0ACC:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                case 0x0AC5:
                    matched = 0x0ABE == cur_glyph(buffer, 1);
                    break;
                default: break;
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    } else if (s == Script::ORIYA) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            bool matched = false;
            switch (cur_glyph(buffer, 0)) {
                case 0x0B05: matched = 0x0B3E == cur_glyph(buffer, 1); break;
                case 0x0B0F:
                case 0x0B13: matched = 0x0B57 == cur_glyph(buffer, 1); break;
                default: break;
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    } else if (s == Script::TAMIL) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            // Upstream declares `matched` and never sets it in this arm: the
            // pair branch emits its dotted circle eagerly and the shared branch
            // is dead. Transcribed as-is so the emitted glyphs match.
            const bool matched = false;
            if (0x0B85 == cur_glyph(buffer, 0) && 0x0BC2 == cur_glyph(buffer, 1)) {
                next_vowel_constraint_glyph(buffer);
                output_dotted_circle(buffer);
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    } else if (s == Script::TELUGU) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            bool matched = false;
            switch (cur_glyph(buffer, 0)) {
                case 0x0C12:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x0C4C:
                        case 0x0C55:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                case 0x0C3F:
                case 0x0C46:
                case 0x0C4A: matched = 0x0C55 == cur_glyph(buffer, 1); break;
                default: break;
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    } else if (s == Script::KANNADA) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            bool matched = false;
            switch (cur_glyph(buffer, 0)) {
                case 0x0C89:
                case 0x0C8B: matched = 0x0CBE == cur_glyph(buffer, 1); break;
                case 0x0C92: matched = 0x0CCC == cur_glyph(buffer, 1); break;
                default: break;
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    } else if (s == Script::MALAYALAM) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            bool matched = false;
            switch (cur_glyph(buffer, 0)) {
                case 0x0D07:
                case 0x0D09: matched = 0x0D57 == cur_glyph(buffer, 1); break;
                case 0x0D0E: matched = 0x0D46 == cur_glyph(buffer, 1); break;
                case 0x0D12:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x0D3E:
                        case 0x0D57:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                default: break;
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    } else if (s == Script::SINHALA) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            bool matched = false;
            switch (cur_glyph(buffer, 0)) {
                case 0x0D85:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x0DCF:
                        case 0x0DD0:
                        case 0x0DD1:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                case 0x0D8B:
                case 0x0D8F:
                case 0x0D94: matched = 0x0DDF == cur_glyph(buffer, 1); break;
                case 0x0D8D: matched = 0x0DD8 == cur_glyph(buffer, 1); break;
                case 0x0D91:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x0DCA:
                        case 0x0DD9:
                        case 0x0DDA:
                        case 0x0DDC:
                        case 0x0DDD:
                        case 0x0DDE:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                default: break;
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    } else if (s == Script::BRAHMI) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            bool matched = false;
            switch (cur_glyph(buffer, 0)) {
                case 0x11005: matched = 0x11038 == cur_glyph(buffer, 1); break;
                case 0x1100B: matched = 0x1103E == cur_glyph(buffer, 1); break;
                case 0x1100F: matched = 0x11042 == cur_glyph(buffer, 1); break;
                default: break;
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    } else if (s == Script::KHOJKI) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            bool matched = false;
            switch (cur_glyph(buffer, 0)) {
                case 0x11200:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x1122C:
                        case 0x11231:
                        case 0x11233:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                case 0x11206: matched = 0x1122C == cur_glyph(buffer, 1); break;
                case 0x1122C:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x11230:
                        case 0x11231:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                case 0x11240: matched = 0x1122E == cur_glyph(buffer, 1); break;
                default: break;
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    } else if (s == Script::KHUDAWADI) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            bool matched = false;
            switch (cur_glyph(buffer, 0)) {
                case 0x112B0:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x112E0:
                        case 0x112E5:
                        case 0x112E6:
                        case 0x112E7:
                        case 0x112E8:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                default: break;
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    } else if (s == Script::TIRHUTA) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            bool matched = false;
            switch (cur_glyph(buffer, 0)) {
                case 0x11481: matched = 0x114B0 == cur_glyph(buffer, 1); break;
                case 0x1148B:
                case 0x1148D: matched = 0x114BA == cur_glyph(buffer, 1); break;
                case 0x114AA:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x114B5:
                        case 0x114B6:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                default: break;
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    } else if (s == Script::MODI) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            bool matched = false;
            switch (cur_glyph(buffer, 0)) {
                case 0x11600:
                case 0x11601:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x11639:
                        case 0x1163A:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                default: break;
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    } else if (s == Script::TAKRI) {
        buffer.set_idx(0);
        while (buffer.idx() + 1 < buffer.len()) {
            const size_t start = buffer.out_len();
            bool matched = false;
            switch (cur_glyph(buffer, 0)) {
                case 0x11680:
                    switch (cur_glyph(buffer, 1)) {
                        case 0x116AD:
                        case 0x116B4:
                        case 0x116B5:
                            matched = true;
                            break;
                        default: break;
                    }
                    break;
                case 0x11686: matched = 0x116B2 == cur_glyph(buffer, 1); break;
                default: break;
            }
            next_vowel_constraint_glyph(buffer);
            if (matched) {
                output_with_dotted_circle(buffer);
                buffer.unsafe_to_break_from_outbuffer(start, buffer.out_len());
            }
        }
    }

    buffer.sync();
}

} // namespace harfrust::ot
