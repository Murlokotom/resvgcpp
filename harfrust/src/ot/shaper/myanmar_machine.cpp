// Port of harfrust-0.16.1/src/ot/shaper/myanmar_machine.rs
//
// Ragel's output, transcribed as written. Myanmar's machine differs from
// Khmer's in two ways that matter: the action numbers are the condition numbers
// themselves (no action table indirection for `cond_actions`), and the to-state
// action is a plain `match` on the state, not a table lookup into `actions`.
//
// Tables: `myanmar_machine_table.hpp`.

#include "ot/shaper/myanmar_machine.hpp"

#include <algorithm>

#include "buffer.hpp"
#include "ot/shaper/myanmar.hpp"
#include "ot/shaper/myanmar_machine_table.hpp"

namespace harfrust::ot::myanmar_machine {

namespace {

/// Port of `myanmar_syllable_machine_{start,first_final,error,en_main}`.
constexpr int32_t myanmar_syllable_machine_start = 0;
constexpr int32_t myanmar_syllable_machine_first_final = 0;
constexpr int32_t myanmar_syllable_machine_error = -1;
constexpr int32_t myanmar_syllable_machine_en_main = 0;

} // namespace

// Called from every syllable action, so one shared copy keeps the machine small.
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

/// Port of `find_syllables_myanmar`.
void find_syllables_myanmar(Buffer& buffer) {
    int32_t cs = 0;
    size_t ts = 0;
    size_t te = 0;
    int32_t act = 0;
    size_t p = 0;
    const size_t pe = buffer.len();
    const size_t eof = buffer.len();
    uint8_t syllable_serial = 1;

    const auto found = [&](SyllableType kind) {
        found_syllable(ts, te, syllable_serial, kind, buffer);
    };
    const auto raise_broken = [&]() {
        buffer.or_scratch_flags(Buffer::SCRATCH_FLAG_HAS_BROKEN_SYLLABLE);
    };

    cs = myanmar_syllable_machine_start;
    ts = 0;
    te = 0;
    act = 0;

    int32_t _trans = 0;
    int32_t _keys = 0;
    int32_t _inds = 0;
    int32_t _ic = 0;

    while (p != pe || p == eof) {
        bool resume = false;
        while (true) {
            // from-state actions: a `match` on the state itself here.
            if (_myanmar_syllable_machine_from_state_actions[cs] == 2) ts = p;

            if (p == eof) {
                if (_myanmar_syllable_machine_eof_trans[cs] > 0) {
                    _trans = int32_t(uint32_t(_myanmar_syllable_machine_eof_trans[cs]) - 1);
                }
            } else {
                // Myanmar's tables are the dense form: a per-state key range and
                // a packed `indices` array, not the sparse key/range split.
                _keys = cs << 1;
                _inds = _myanmar_syllable_machine_index_offsets[cs];
                const uint8_t cat =
                    (p < buffer.len() && p < buffer.glyph_infos().size())
                        ? buffer.glyph_infos()[p].get_myanmar_category()
                        : uint8_t(0);
                if (cat <= 57 && cat >= 1) {
                    _ic = _myanmar_syllable_machine_char_class[int32_t(cat) - 1];
                    if (_ic <= _myanmar_syllable_machine_trans_keys[_keys + 1] &&
                        _ic >= _myanmar_syllable_machine_trans_keys[_keys]) {
                        _trans = _myanmar_syllable_machine_indices
                            [_inds + (_ic - _myanmar_syllable_machine_trans_keys[_keys])];
                    } else {
                        _trans = _myanmar_syllable_machine_index_defaults[cs];
                    }
                } else {
                    _trans = _myanmar_syllable_machine_index_defaults[cs];
                }
            }

            cs = _myanmar_syllable_machine_cond_targs[_trans];

            // `cond_actions` holds the action number directly here.
            if (_myanmar_syllable_machine_cond_actions[_trans] != 0) {
                switch (_myanmar_syllable_machine_cond_actions[_trans]) {
                    case 8:
                        te = p + 1;
                        found(SyllableType::ConsonantSyllable);
                        break;
                    case 4:
                        te = p + 1;
                        found(SyllableType::NonMyanmarCluster);
                        break;
                    case 10:
                        te = p + 1;
                        found(SyllableType::BrokenCluster);
                        raise_broken();
                        break;
                    case 3:
                        te = p + 1;
                        found(SyllableType::NonMyanmarCluster);
                        break;
                    case 7:
                        te = p;
                        p = p - 1;
                        found(SyllableType::ConsonantSyllable);
                        break;
                    case 9:
                        te = p;
                        p = p - 1;
                        found(SyllableType::BrokenCluster);
                        raise_broken();
                        break;
                    case 12:
                        te = p;
                        p = p - 1;
                        found(SyllableType::NonMyanmarCluster);
                        break;
                    case 11:
                        switch (act) {
                            case 2:
                                p = te - 1;
                                found(SyllableType::NonMyanmarCluster);
                                break;
                            case 3:
                                p = te - 1;
                                found(SyllableType::BrokenCluster);
                                raise_broken();
                                break;
                            default: break;
                        }
                        break;
                    case 6:
                        te = p + 1;
                        act = 2;
                        break;
                    case 5:
                        te = p + 1;
                        act = 3;
                        break;
                    default: break;
                }
            }

            break;  // '_again
        }

        if (p == eof) {
            if (cs >= 0) break;  // '_resume
        } else {
            // to-state action: a `match` on the state, not a table walk.
            if (_myanmar_syllable_machine_to_state_actions[cs] == 1) ts = 0;
            ++p;
            resume = true;
        }

        if (!resume) break;
    }
}

} // namespace harfrust::ot::myanmar_machine
