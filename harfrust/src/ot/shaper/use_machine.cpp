// Port of harfrust-0.16.1/src/ot/shaper/use_machine.rs
//
// USE's scanner is the only one of the four that walks a *filtered* view of the
// buffer: a ZWNJ is skipped unless it is followed by a mark, and CGJs are always
// skipped. That is what `included` decides, and `MachineCursor` is what makes
// every `+ 1` mean "the next included glyph". Ragel's tables assume exactly
// that, so the cursor is not an optimisation to fold away.
//
// Tables: `use_machine_table.hpp`.

#include "ot/shaper/use_machine.hpp"

#include <algorithm>

#include "buffer.hpp"
#include "buffer_glyph.hpp"
#include "ot/layout.hpp"
#include "ot/shaper/machine_cursor.hpp"
#include "ot/shaper/use_table_data.hpp"
#include "ot/shaper/use_machine_table.hpp"

namespace harfrust::ot::use_machine {

namespace {

/// Port of `use_syllable_machine_{start,first_final,error,en_main}`.
constexpr int32_t use_syllable_machine_start = 1;
constexpr int32_t use_syllable_machine_first_final = 1;
constexpr int32_t use_syllable_machine_error = -1;
constexpr int32_t use_syllable_machine_en_main = 1;

} // namespace

bool not_ccs_default_ignorable(const GlyphInfo& i) {
    return i.get_use_category() != use_table::use_category::CGJ;
}

/// Port of `included`: whether the cursor visits this glyph at all.
bool included(const GlyphInfo* infos, size_t i, const void* ctx) {
    const size_t len = *static_cast<const size_t*>(ctx);
    if (i >= len) return false;
    const GlyphInfo& glyph = infos[i];
    if (!not_ccs_default_ignorable(glyph)) return false;
    if (glyph.get_use_category() == use_table::use_category::ZWNJ) {
        for (size_t k = i + 1; k < len; ++k) {
            const GlyphInfo& next = infos[k];
            if (not_ccs_default_ignorable(next)) return !next.is_unicode_mark();
        }
    }
    return true;
}

namespace {

/// Port of `found_syllable`.
void found_syllable(size_t start, size_t end, uint8_t& syllable_serial, SyllableType kind,
                    Buffer& buffer) {
    const size_t stop = std::min(end, buffer.glyph_infos().size());
    for (size_t i = start; i < stop; ++i) {
        buffer.glyph_infos_mut()[i].set_syllable(
            uint8_t((syllable_serial << 4) | uint8_t(kind)));
    }

    ++syllable_serial;
    if (syllable_serial == 16) syllable_serial = 1;
}

} // namespace

namespace {

/// Port of `category_at`: the glyph's USE category, or a value no rule continues
/// with once the look-ahead memo says this (position, state) is doomed.
uint8_t category_at(const GlyphInfo* infos, size_t len, SyllableLookaheadMemo& memo, size_t p,
                    size_t ts, size_t te, int32_t cs) {
    if (p >= len) return 0;
    if (p - std::max(ts, te) >= MAX_SYLLABLE_LOOKAHEAD &&
        memo.is_doomed_revisit(p, ts, static_cast<uint32_t>(cs), len)) {
        return 0xFF;
    }
    return infos[p].get_use_category();
}

} // namespace

/// Port of `find_syllables`.
void find_syllables(Buffer& buffer) {
    int32_t cs = 0;
    const size_t len = buffer.len();
    const GlyphInfo* infos = buffer.glyph_infos().data();

    MachineCursor<GlyphInfo> p0(infos, len, included, &len);
    MachineCursor<GlyphInfo> p = p0;
    MachineCursor<GlyphInfo> ts = p0;
    MachineCursor<GlyphInfo> te = p0;
    const MachineCursor<GlyphInfo> pe = p0.end();
    const MachineCursor<GlyphInfo> eof = p0.end();
    int32_t act = 0;
    uint8_t syllable_serial = 1;
    SyllableLookaheadMemo memo = SyllableLookaheadMemo::new_();

    const auto found = [&](SyllableType kind) {
        found_syllable(ts.index(), te.index(), syllable_serial, kind, buffer);
    };
    const auto raise_broken = [&]() {
        buffer.or_scratch_flags(Buffer::SCRATCH_FLAG_HAS_BROKEN_SYLLABLE);
    };

    cs = use_syllable_machine_start;
    ts = p0;
    te = p0;
    act = 0;

    int32_t _trans = 0;
    int32_t _keys = 0;
    int32_t _inds = 0;
    int32_t _ic = 0;

    while (p != pe || p == eof) {
        bool resume = false;
        while (true) {
            // from-state actions: a `match` on the state.
            if (_use_syllable_machine_from_state_actions[cs] == 3) ts = p;

            if (p == eof) {
                if (_use_syllable_machine_eof_trans[cs] > 0) {
                    _trans = int32_t(uint32_t(_use_syllable_machine_eof_trans[cs]) - 1);
                }
            } else {
                _keys = cs << 1;
                _inds = _use_syllable_machine_index_offsets[cs];
                const uint8_t cat = category_at(infos, len, memo, p.index(), ts.index(),
                                                te.index(), cs);
                if (cat <= 57 && cat >= 1) {
                    _ic = _use_syllable_machine_char_class[int32_t(cat) - 1];
                    if (_ic <= _use_syllable_machine_trans_keys[_keys + 1] &&
                        _ic >= _use_syllable_machine_trans_keys[_keys]) {
                        _trans = _use_syllable_machine_indices
                            [_inds + (_ic - _use_syllable_machine_trans_keys[_keys])];
                    } else {
                        _trans = _use_syllable_machine_index_defaults[cs];
                    }
                } else {
                    _trans = _use_syllable_machine_index_defaults[cs];
                }
            }

            cs = _use_syllable_machine_cond_targs[_trans];

            if (_use_syllable_machine_cond_actions[_trans] != 0) {
                switch (_use_syllable_machine_cond_actions[_trans]) {
                    case 7: te = p + 1; break;
                    case 16: te = p + 1; found(SyllableType::ViramaTerminatedCluster); break;
                    case 14: te = p + 1; found(SyllableType::SakotTerminatedCluster); break;
                    case 12: te = p + 1; found(SyllableType::StandardCluster); break;
                    case 20:
                        te = p + 1;
                        found(SyllableType::NumberJoinerTerminatedCluster);
                        break;
                    case 18: te = p + 1; found(SyllableType::NumeralCluster); break;
                    case 10: te = p + 1; found(SyllableType::SymbolCluster); break;
                    case 25: te = p + 1; found(SyllableType::HieroglyphCluster); break;
                    case 5:
                        te = p + 1;
                        found(SyllableType::BrokenCluster);
                        raise_broken();
                        break;
                    case 4: te = p + 1; found(SyllableType::NonCluster); break;
                    case 15:
                        te = p;
                        p = p - 1;
                        found(SyllableType::ViramaTerminatedCluster);
                        break;
                    case 13:
                        te = p;
                        p = p - 1;
                        found(SyllableType::SakotTerminatedCluster);
                        break;
                    case 11:
                        te = p;
                        p = p - 1;
                        found(SyllableType::StandardCluster);
                        break;
                    case 19:
                        te = p;
                        p = p - 1;
                        found(SyllableType::NumberJoinerTerminatedCluster);
                        break;
                    case 17:
                        te = p;
                        p = p - 1;
                        found(SyllableType::NumeralCluster);
                        break;
                    case 9:
                        te = p;
                        p = p - 1;
                        found(SyllableType::SymbolCluster);
                        break;
                    case 24:
                        te = p;
                        p = p - 1;
                        found(SyllableType::HieroglyphCluster);
                        break;
                    case 21:
                        te = p;
                        p = p - 1;
                        found(SyllableType::BrokenCluster);
                        raise_broken();
                        break;
                    case 23:
                        te = p;
                        p = p - 1;
                        found(SyllableType::NonCluster);
                        break;
                    case 1:
                        p = te - 1;
                        found(SyllableType::SymbolCluster);
                        break;
                    case 22:
                        switch (act) {
                            case 8:
                                p = te - 1;
                                found(SyllableType::NonCluster);
                                break;
                            case 9:
                                p = te - 1;
                                found(SyllableType::BrokenCluster);
                                raise_broken();
                                break;
                            default: break;
                        }
                        break;
                    case 6: te = p + 1; act = 8; break;
                    case 8: te = p + 1; act = 9; break;
                    default: break;
                }
            }

            break;  // '_again
        }

        if (p == eof) {
            if (cs >= 1) break;  // '_resume
        } else {
            // to-state action: a `match` on the state.
            if (_use_syllable_machine_to_state_actions[cs] == 1) ts = p0;
            p = p + 1;
            resume = true;
        }

        if (!resume) break;
    }
}

} // namespace harfrust::ot::use_machine
