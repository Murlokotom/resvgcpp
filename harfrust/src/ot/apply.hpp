// Port of harfrust-0.16.1/src/ot/apply.rs, part 1: matching glyph patterns.
//
// This is the machinery every lookup uses to decide whether a rule applies at
// the current buffer position: it walks the buffer skipping glyphs a lookup
// ignores, matches the rule's glyph ids, and reports how far it got. It is
// where HarfBuzz's subtlest behaviour lives, so the port keeps the original
// control flow and its comments rather than tidying it.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "buffer.hpp"
#include "ot/data.hpp"
#include "ot/layout.hpp"
#include "scale.hpp"
#include "set_digest.hpp"

namespace harfrust::ot {

/// Port of `MAX_NESTING_LEVEL`.
inline constexpr size_t MAX_NESTING_LEVEL = 64;
/// Port of `MAX_CONTEXT_LENGTH`.
inline constexpr size_t MAX_CONTEXT_LENGTH = 64;
/// Port of `MAX_SYLLABLE_LENGTH`.
inline constexpr size_t MAX_SYLLABLE_LENGTH = 64;

/// Port of `MatchPositions`: the buffer positions a context rule matched.
using MatchPositions = std::vector<uint32_t>;

/// Port of `MatchResult`.
enum class MatchResult { Match, NotMatch, Skip };

/// Port of `MayMatch`.
enum class MayMatch { No, Yes, Maybe };

/// Port of `MaySkip`.
enum class MaySkip { No, Yes, Maybe };

/// The glyph-id predicate a rule uses. Rust passes `impl Fn(&mut GlyphInfo, u32)
/// -> bool`; the port uses a `std::function` so a lookup can pass either a
/// glyph-id comparison or a closure that consults the font.
using MatchFn = std::function<bool(GlyphInfo&, uint32_t)>;


/// Port of `LayoutData`: the read-only data one shaping run resolves.
struct LayoutData {
    const OtData* ot = nullptr;
    uint16_t units_per_em = 0;
};

class ApplyContext;
class SkippingIterator;

/// Port of `Matcher`: the ignore/mask rules for one lookup.
class Matcher {
public:
    Matcher() = default;

    /// Port of `Matcher::new`.
    static Matcher new_(const ApplyContext& ctx, bool context_match);

    /// Port of `may_match`.
    [[nodiscard]] MayMatch may_match(const GlyphInfo& info, uint32_t glyph_data,
                                     const MatchFn* match_func) const {
        if ((info.mask & mask) == 0) return MayMatch::No;
        if (match_func) {
            // Rust takes `&mut GlyphInfo`; the predicate only reads in practice.
            GlyphInfo& mutable_info = const_cast<GlyphInfo&>(info);
            return (*match_func)(mutable_info, glyph_data) ? MayMatch::Yes : MayMatch::No;
        }
        return MayMatch::Maybe;
    }

    /// Port of `may_skip`.
    [[nodiscard]] MaySkip may_skip(const OtData& ot, const GlyphInfo& info,
                                   uint32_t lookup_props) const;

    uint32_t lookup_props = 0;
    Mask mask = 0;
    bool ignore_zwnj = false;
    bool ignore_zwj = false;
    bool ignore_hidden = false;
    bool per_syllable = false;
};

/// Port of `ApplyContext`.
///
/// Holds the buffer cursor state the lookups share: which lookup is running,
/// its flags and mask, the nesting budget, and the two matchers (one for the
/// lookup itself, one for context matching).
class ApplyContext {
public:
    ApplyContext(LayoutTableKind table_index, const LayoutData& layout, Scale scale,
                 Buffer& buffer);

    // ---- state -----------------------------------------------------------

    LayoutTableKind table_index;
    LayoutData layout;
    Scale scale;
    Buffer* buffer;

    /// The layout table the current pass is walking, and whether it is GSUB.
    /// Rust reaches these through `layout.ot` (`ot.lookup(...)`); the port
    /// keeps them here because the lookup cache is built per application.
    const LayoutTable* table = nullptr;
    bool is_subst = false;

    bool per_syllable = false;
    uint16_t lookup_index = 0xFFFF;
    uint32_t lookup_props = 0xFFFFFFFF;
    size_t nesting_level_left = MAX_NESTING_LEVEL;
    bool auto_zwnj = true;
    bool auto_zwj = true;
    bool random = false;
    uint32_t random_state = 1;
    std::optional<uint8_t> new_syllables;
    int32_t last_base = -1;
    uint32_t last_base_until = 0;

    /// Port of `match_positions` / `match_positions_len`.
    MatchPositions match_positions = MatchPositions(1, 0);
    size_t match_positions_len = 0;

    /// Port of `scale_x` / `scale_y`.
    [[nodiscard]] int32_t scale_x(float v) const { return scale.scale_x_f(v); }
    [[nodiscard]] int32_t scale_y(float v) const { return scale.scale_y_f(v); }

    /// Port of `random_number`.
    uint32_t random_number() {
        random_state = uint32_t((uint64_t(random_state) * 48271) % uint32_t(INT32_MAX));
        return random_state;
    }

    /// Port of `set_lookup_mask`.
    void set_lookup_mask(Mask mask) {
        lookup_mask_ = mask;
        last_base = -1;
        last_base_until = 0;
    }
    /// Port of `lookup_mask`.
    [[nodiscard]] Mask lookup_mask() const { return lookup_mask_; }

    /// Port of `update_matchers`.
    void update_matchers() {
        matcher_ = Matcher::new_(*this, false);
        context_matcher_ = Matcher::new_(*this, true);
    }

    [[nodiscard]] const Matcher& matcher() const { return matcher_; }
    [[nodiscard]] const Matcher& context_matcher() const { return context_matcher_; }

    /// Port of `recurse`: applies `sub_lookup_index`, then restores the
    /// context's lookup props and match positions.
    std::optional<bool> recurse(uint16_t sub_lookup_index);

    /// Port of the `set_glyph_class`-based replacement helpers.
    void replace_glyph(uint32_t glyph_id);
    std::optional<bool> replace_glyph_inplace(uint32_t glyph_id);
    void replace_glyph_with_ligature(uint32_t glyph_id, uint16_t class_guess);
    void output_glyph_for_component(uint32_t glyph_id, uint16_t class_guess);

private:
    /// Port of `set_glyph_class`. Returns false when the buffer cursor is
    /// out of range, which the callers turn into `index_failed`.
    bool set_glyph_class(uint32_t glyph_id, uint16_t class_guess, bool ligature, bool component);

    Mask lookup_mask_ = 1;
    Matcher matcher_;
    Matcher context_matcher_;

    friend class Matcher;
    friend class SkippingIterator;
};

/// Port of `match_info`.
[[nodiscard]] MatchResult match_info(const Matcher& matcher, GlyphInfo& info,
                                     const OtData& ot, uint32_t lookup_props,
                                     uint32_t glyph_data, const MatchFn* match_func,
                                     uint8_t syllable);

/// Port of `check_glyph_property`.
[[nodiscard]] bool check_glyph_property(const OtData& ot, const GlyphInfo& info,
                                        uint32_t match_props);

/// Port of `spend_skip_ops`.
void spend_skip_ops(Buffer& buffer, size_t count);

/// Port of `SkippingIterator`: walks the buffer in either direction, skipping
/// glyphs the matcher says to skip.
class SkippingIterator {
public:
    /// Port of `with_match_fn`.
    SkippingIterator(ApplyContext& ctx, bool context_match, MatchFn match_fn);

    /// Port of `set_match_position`.
    void set_match_position(size_t idx, size_t position) {
        const size_t count = idx + 1;
        if (count > match_positions_->size()) match_positions_->resize(count, 0);
        (*match_positions_)[idx] = static_cast<uint32_t>(position);
    }

    /// Port of `set_lookup_props`.
    void set_lookup_props(uint32_t props) { lookup_props_ = props; }

    /// Port of `index`.
    [[nodiscard]] size_t index() const { return buf_idx_; }
    /// Port of `may_skip`.
    [[nodiscard]] MaySkip may_skip(const GlyphInfo& info) const {
        return matcher_->may_skip(*ot_, info, lookup_props_);
    }

    /// Port of `next` / `next_with_data`.
    bool next(std::optional<size_t*> unsafe_to = std::nullopt) {
        return next_with_data(unsafe_to, 0);
    }
    bool next_with_data(std::optional<size_t*> unsafe_to, uint32_t glyph_data);

    /// Port of `prev` / `prev_with_data`.
    bool prev(std::optional<size_t*> unsafe_from = std::nullopt) {
        return prev_with_data(unsafe_from, 0);
    }
    bool prev_with_data(std::optional<size_t*> unsafe_from, uint32_t glyph_data);

    /// Port of `reset`.
    std::optional<bool> reset(size_t start_index);
    /// Port of `reset_back`.
    std::optional<bool> reset_back(size_t start_index);
    /// Port of `reset_fast`.
    void reset_fast(size_t start_index) { buf_idx_ = start_index; }

    /// Port of `match_at` / `match_back_at`.
    [[nodiscard]] MatchResult match_at(size_t idx, uint32_t glyph_data);
    [[nodiscard]] MatchResult match_back_at(size_t idx, uint32_t glyph_data);

    Buffer& buffer;

private:
    bool next_slow(size_t start, std::optional<size_t*> unsafe_to, uint32_t glyph_data);
    bool prev_slow(size_t start, std::optional<size_t*> unsafe_from, uint32_t glyph_data);

    const OtData* ot_ = nullptr;
    const Matcher* matcher_ = nullptr;
    MatchPositions* match_positions_ = nullptr;
    size_t buf_len_ = 0;
    size_t buf_idx_ = 0;
    MatchFn match_func_;
    uint32_t lookup_props_ = 0;
    uint8_t syllable_ = 0;
};

/// Port of `match_input`.
std::optional<bool> match_input(ApplyContext& ctx, std::span<const uint32_t> input,
                                const MatchFn* match_func, size_t& end_position,
                                uint8_t* p_total_component_count);

/// Port of `match_backtrack`.
bool match_backtrack(ApplyContext& ctx, std::span<const uint32_t> backtrack,
                     const MatchFn* match_func, size_t& match_start);

/// Port of `match_lookahead`.
bool match_lookahead(ApplyContext& ctx, std::span<const uint32_t> lookahead,
                     const MatchFn* match_func, size_t start_index, size_t& end_index);

/// Port of `match_glyph`.
bool match_glyph(GlyphInfo& info, uint32_t value);
/// Port of `match_always`.
bool match_always(GlyphInfo& info, uint32_t value);

/// Port of read-fonts' `SequenceLookupRecord`: a context rule's "apply lookup
/// `lookup_list_index` at sequence position `sequence_index`".
struct SequenceLookupRecord {
    uint16_t sequence_index = 0;
    uint16_t lookup_list_index = 0;
};

/// Port of `apply_lookup`: applies a context rule's nested lookups, shifting the
/// recorded match positions when one of them changes the buffer length.
void apply_lookup(ApplyContext& ctx, size_t input_len, size_t match_end,
                  std::span<const SequenceLookupRecord> lookups);

/// Port of `ligate_input`: replaces `count` matched glyphs with one ligature.
std::optional<bool> ligate_input(ApplyContext& ctx, size_t count, size_t match_end,
                                 uint8_t total_component_count, uint32_t lig_glyph);

} // namespace harfrust::ot
