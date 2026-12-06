// Port of unicode-bidi-0.3.18/src/lib.rs (the `BidiInfo` surface `usvg` uses).

#include "lib.hpp"

#include <algorithm>
#include <optional>

#include "char_data.hpp"
#include "explicit.hpp"
#include "implicit.hpp"

namespace unicode_bidi {

namespace {

/// Port of `T::char_len` for a `&str`: the UTF-8 length of the character at `i`.
uint8_t char_len_at(std::string_view text, size_t i) {
    const auto c = static_cast<uint8_t>(text[i]);
    if (c < 0x80) return 1;
    if ((c >> 5) == 0x6) return 2;
    if ((c >> 4) == 0xE) return 3;
    return 4;
}

/// Port of `char_data::is_rtl`'s use in `compute_initial_info` (`RLE | RLO | RLI`).
constexpr bool class_is_rtl(BidiClass c) {
    return c == BidiClass::RLE || c == BidiClass::RLO || c == BidiClass::RLI;
}

/// Port of `T::char_len` over a decoded scalar.
uint32_t utf8_decode(std::string_view text, size_t i, uint8_t len) {
    const auto b0 = static_cast<uint8_t>(text[i]);
    switch (len) {
        case 1: return b0;
        case 2:
            return (uint32_t(b0 & 0x1F) << 6) | uint32_t(static_cast<uint8_t>(text[i + 1]) & 0x3F);
        case 3:
            return (uint32_t(b0 & 0x0F) << 12) |
                   (uint32_t(static_cast<uint8_t>(text[i + 1]) & 0x3F) << 6) |
                   uint32_t(static_cast<uint8_t>(text[i + 2]) & 0x3F);
        default:
            return (uint32_t(b0 & 0x07) << 18) |
                   (uint32_t(static_cast<uint8_t>(text[i + 1]) & 0x3F) << 12) |
                   (uint32_t(static_cast<uint8_t>(text[i + 2]) & 0x3F) << 6) |
                   uint32_t(static_cast<uint8_t>(text[i + 3]) & 0x3F);
    }
}

/// Port of `reorder_levels` (rule L1).
void reorder_levels(const std::vector<BidiClass>& line_classes, std::vector<Level>& line_levels,
                    std::string_view line_text, Level para_level) {
    std::optional<size_t> reset_from = 0;
    std::optional<size_t> reset_to;
    Level prev_level = para_level;

    for (size_t i = 0; i < line_text.size();) {
        const uint8_t length = char_len_at(line_text, i);
        const BidiClass cls = line_classes[i];
        switch (cls) {
            // Segment separator, paragraph separator.
            case BidiClass::B:
            case BidiClass::S:
                reset_to = i + length;
                if (!reset_from) reset_from = i;
                break;
            // Whitespace, isolate formatting.
            case BidiClass::WS:
            case BidiClass::FSI:
            case BidiClass::LRI:
            case BidiClass::RLI:
            case BidiClass::PDI:
                if (!reset_from) reset_from = i;
                break;
            // Retaining explicit formatting characters: also pin the level.
            case BidiClass::RLE:
            case BidiClass::LRE:
            case BidiClass::RLO:
            case BidiClass::LRO:
            case BidiClass::PDF:
            case BidiClass::BN:
                if (!reset_from) reset_from = i;
                for (size_t k = i; k < i + length; ++k) line_levels[k] = prev_level;
                break;
            default: reset_from.reset(); break;
        }
        if (reset_from && reset_to) {
            for (size_t k = *reset_from; k < *reset_to; ++k) line_levels[k] = para_level;
            reset_from.reset();
            reset_to.reset();
        }
        prev_level = line_levels[i];
        i += length;
    }
    if (reset_from) {
        for (size_t k = *reset_from; k < line_levels.size(); ++k) line_levels[k] = para_level;
    }
}

/// Port of `visual_runs_for_line` (rule L2).
std::vector<LevelRun> visual_runs_for_line(const std::vector<Level>& levels, size_t line_start,
                                           size_t line_end) {
    std::vector<LevelRun> runs;
    size_t start = line_start;
    Level run_level = levels[start];
    Level min_level = run_level;
    Level max_level = run_level;

    for (size_t i = start + 1; i < line_end; ++i) {
        const Level new_level = levels[i];
        if (new_level != run_level) {
            runs.emplace_back(start, i);
            start = i;
            run_level = new_level;
            if (run_level < min_level) min_level = run_level;
            if (run_level > max_level) max_level = run_level;
        }
    }
    runs.emplace_back(start, line_end);

    const size_t run_count = runs.size();

    // Stop at the lowest odd level.
    Level lowest_odd;
    min_level.new_lowest_ge_rtl(lowest_odd);
    while (max_level >= lowest_odd) {
        size_t seq_start = 0;
        while (seq_start < run_count) {
            if (levels[runs[seq_start].first] < max_level) {
                seq_start += 1;
                continue;
            }
            size_t seq_end = seq_start + 1;
            while (seq_end < run_count) {
                if (levels[runs[seq_end].first] < max_level) break;
                seq_end += 1;
            }
            std::reverse(runs.begin() + ptrdiff_t(seq_start), runs.begin() + ptrdiff_t(seq_end));
            seq_start = seq_end;
        }
        max_level.lower(1);
    }
    return runs;
}

} // namespace

BidiInfo BidiInfo::new_(std::string_view text, std::optional<Level> default_para_level) {
    BidiInfo info;
    info.text_ = text;

    // --- `compute_initial_info`: classes, paragraphs, base level --------------
    std::vector<BidiClass>& original_classes = info.original_classes_;
    original_classes.reserve(text.size());

    std::vector<size_t> isolate_stack;
    size_t para_start = 0;
    std::optional<Level> para_level = default_para_level;
    bool is_pure_ltr = true;
    bool has_isolate_controls = false;
    // `flags` is kept alongside `paragraphs`, exactly as `InitialInfoExt` does.
    std::vector<std::pair<bool, bool>> flags;

    for (size_t i = 0; i < text.size();) {
        const uint8_t len = char_len_at(text, i);
        const uint32_t cp = utf8_decode(text, i, len);
        const BidiClass cls = char_data::bidi_class(cp);
        original_classes.insert(original_classes.end(), len, cls);

        switch (cls) {
            case BidiClass::B: {
                // P1: the separator stays with the previous paragraph.
                const size_t para_end = i + len;
                Level level;
                Level::new_(para_level.value_or(Level::ltr()).number(), level);
                info.paragraphs_.push_back(ParagraphInfo{para_start, para_end, level});
                flags.emplace_back(is_pure_ltr, has_isolate_controls);
                para_start = para_end;
                para_level = default_para_level;
                is_pure_ltr = true;
                has_isolate_controls = false;
                isolate_stack.clear();
                break;
            }

            case BidiClass::L:
            case BidiClass::R:
            case BidiClass::AL: {
                if (cls != BidiClass::L) is_pure_ltr = false;
                if (!isolate_stack.empty()) {
                    const size_t start = isolate_stack.back();
                    if (original_classes[start] == BidiClass::FSI) {
                        // X5c: an FSI whose first strong character is R/AL is RLI.
                        for (uint8_t j = 0; j < char_len_at(text, start); ++j) {
                            original_classes[start + j] =
                                cls == BidiClass::L ? BidiClass::LRI : BidiClass::RLI;
                        }
                    }
                } else if (!para_level) {
                    // P2.
                    para_level = cls != BidiClass::L ? Level::rtl() : Level::ltr();
                }
                break;
            }

            case BidiClass::AN:
            case BidiClass::LRE:
            case BidiClass::RLE:
            case BidiClass::LRO:
            case BidiClass::RLO:
                is_pure_ltr = false;
                break;

            case BidiClass::RLI:
            case BidiClass::LRI:
            case BidiClass::FSI:
                is_pure_ltr = false;
                has_isolate_controls = true;
                isolate_stack.push_back(i);
                break;

            case BidiClass::PDI:
                if (!isolate_stack.empty()) isolate_stack.pop_back();
                break;

            default: break;
        }
        i += len;
    }

    if (para_start < text.size()) {
        Level level;
        Level::new_(para_level.value_or(Level::ltr()).number(), level);
        info.paragraphs_.push_back(ParagraphInfo{para_start, text.size(), level});
        flags.emplace_back(is_pure_ltr, has_isolate_controls);
    }

    // --- `BidiInfo::new`: resolve each paragraph ------------------------------
    std::vector<Level>& levels = info.levels_;
    levels.reserve(text.size());
    std::vector<BidiClass> processing_classes = original_classes;

    for (size_t p = 0; p < info.paragraphs_.size(); ++p) {
        const ParagraphInfo& para = info.paragraphs_[p];
        const bool pure_ltr = flags[p].first;
        const bool isolates = flags[p].second;

        const size_t para_len = para.end - para.start;
        levels.resize(levels.size() + para_len, para.level);
        if (para.level == Level::ltr() && pure_ltr) continue;

        // Per-byte lengths for this paragraph (`T::char_len` per byte; 0 for a
        // continuation byte).
        std::vector<uint8_t> char_lengths(para_len, 0);
        std::vector<size_t> char_starts(para_len, 0);
        for (size_t i = para.start; i < para.end;) {
            const uint8_t len = char_len_at(text, i);
            char_lengths[i - para.start] = len;
            char_starts[i - para.start] = utf8_decode(text, i, len);
            i += len;
        }

        // `explicit::compute` works on the paragraph slice; the port passes the
        // same vectors and offsets the runs afterwards.
        std::vector<BidiClass> para_original(original_classes.begin() + ptrdiff_t(para.start),
                                            original_classes.begin() + ptrdiff_t(para.end));
        std::vector<BidiClass> para_processing(processing_classes.begin() + ptrdiff_t(para.start),
                                               processing_classes.begin() + ptrdiff_t(para.end));
        std::vector<Level> para_levels(levels.begin() + ptrdiff_t(para.start),
                                       levels.begin() + ptrdiff_t(para.end));
        LevelRunVec para_runs;

        explicit_compute(char_lengths, para_original, para.level, para_levels, para_processing,
                         para_runs);

        std::vector<IsolatingRunSequence> sequences;
        isolating_run_sequences(para.level, para_original, para_levels, para_runs, isolates,
                                sequences);
        for (const auto& sequence : sequences) {
            resolve_weak(char_lengths, sequence, para_processing);
            resolve_neutral(char_lengths, char_starts, sequence, para_levels, para_original,
                            para_processing);
        }
        resolve_levels(para_processing, para_levels);

        // `assign_levels_to_removed_chars`: a run of removed characters takes the
        // level of what follows it, or the paragraph level at the end.
        size_t i = para_len;
        while (i > 0) {
            if (removed_by_x9(para_original[i - 1])) {
                i -= 1;
            } else {
                break;
            }
        }
        if (i < para_len) {
            for (size_t k = i; k < para_len; ++k) para_levels[k] = para.level;
        }

        std::copy(para_levels.begin(), para_levels.end(),
                  levels.begin() + ptrdiff_t(para.start));
        std::copy(para_processing.begin(), para_processing.end(),
                  processing_classes.begin() + ptrdiff_t(para.start));
    }

    return info;
}

std::vector<Level> BidiInfo::reordered_levels(const ParagraphInfo& para, size_t line_start,
                                              size_t line_end) const {
    std::vector<Level> levels = levels_;
    std::vector<BidiClass> line_classes(original_classes_.begin() + ptrdiff_t(line_start),
                                        original_classes_.begin() + ptrdiff_t(line_end));
    std::vector<Level> line_levels(levels.begin() + ptrdiff_t(line_start),
                                   levels.begin() + ptrdiff_t(line_end));
    reorder_levels(line_classes, line_levels, text_.substr(line_start, line_end - line_start),
                   para.level);
    std::copy(line_levels.begin(), line_levels.end(), levels.begin() + ptrdiff_t(line_start));
    return levels;
}

void BidiInfo::visual_runs(const ParagraphInfo& para, size_t line_start, size_t line_end,
                           std::vector<Level>& levels_out,
                           std::vector<LevelRun>& runs_out) const {
    levels_out = reordered_levels(para, line_start, line_end);
    runs_out = visual_runs_for_line(levels_out, line_start, line_end);
}

} // namespace unicode_bidi
