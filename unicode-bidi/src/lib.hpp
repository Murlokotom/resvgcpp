// Port of unicode-bidi-0.3.18/src/lib.rs (the `BidiInfo` surface `usvg` uses).
//
// `usvg` calls exactly two things: `BidiInfo::new(text, Some(Level::ltr()))` and
// `visual_runs(paragraph, line)`, then reads `levels[run.start].is_ltr()` and
// slices the text by the returned runs. Everything below is what those two calls
// need: paragraph splitting, initial info, explicit/implicit resolution, L1
// reordering and L2 run ordering.
//
// The whole crate is byte-indexed (`levels` and `original_classes` have one entry
// per byte), which the port keeps: it is observable, because `usvg` slices by
// byte range.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "level.hpp"
#include "prepare.hpp"

namespace unicode_bidi {

/// Port of `ParagraphInfo`.
struct ParagraphInfo {
    /// The paragraph's byte range, including its separator.
    size_t start = 0;
    size_t end = 0;
    /// The paragraph embedding level.
    Level level;
};

/// Port of `BidiInfo`.
class BidiInfo {
public:
    /// Port of `BidiInfo::new`.
    static BidiInfo new_(std::string_view text, std::optional<Level> default_para_level);

    /// Port of the `text` field.
    std::string_view text() const { return text_; }
    /// Port of the `original_classes` field.
    const std::vector<BidiClass>& original_classes() const { return original_classes_; }
    /// Port of the `levels` field.
    const std::vector<Level>& levels() const { return levels_; }
    /// Port of the `paragraphs` field.
    const std::vector<ParagraphInfo>& paragraphs() const { return paragraphs_; }

    /// Port of `reordered_levels` (rule L1).
    std::vector<Level> reordered_levels(const ParagraphInfo& para, size_t line_start,
                                        size_t line_end) const;

    /// Port of `visual_runs`: the levels after L1, and the L2-ordered runs.
    void visual_runs(const ParagraphInfo& para, size_t line_start, size_t line_end,
                     std::vector<Level>& levels_out, std::vector<LevelRun>& runs_out) const;

private:
    std::string_view text_;
    std::vector<BidiClass> original_classes_;
    std::vector<Level> levels_;
    std::vector<ParagraphInfo> paragraphs_;
};

} // namespace unicode_bidi
