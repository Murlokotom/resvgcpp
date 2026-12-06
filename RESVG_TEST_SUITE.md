<!-- This document is part of the porting process and is kept for
     provenance. It refers to files in the private porting workspace
     (Rust baselines, test harnesses) that are not part of this
     repository. -->

# resvg-test-suite (local copy)

## Source
- Upstream: https://github.com/linebender/resvg-test-suite
- Local path: `rust-libs/resvg-test-suite` inside the porting workspace
- Cloned commit: `d8e0643` (`Merge pull request #54 from xStrom/mainbranch`)
- License: MIT (see `resvg-test-suite/LICENSE`)

This directory is a pristine git clone, ignored by the root `.gitignore` (`/rust-libs/resvg-test-suite/`). It is pinned to the upstream commit above and verified by `tools/check-rust-libs.ps1`.

## Purpose
Official regression test suite used by resvg. For each SVG test there is an expected PNG with the same base name in the same directory. It is intended for pixel-comparison/rendering conformance testing once `resvgcpp` can render SVGs.

## Top-level structure
- `tests/` - SVG tests and expected PNGs.
- `resources/` - external files referenced by SVG tests (images, css, etc.).
- `fonts/` - fonts used by tests.
- `tools/` - helper tools (`vdiff`, `qtsvgrender`, `chrome-svgrender`, etc.).
- `site/` - support table/site generation scripts.
- `check.py` - pre-commit/style/consistency checks for the suite.
- `results.csv` - manual comparison results across renderers.
- `stats.py` - generates chart data/SVG from `results.csv`.
- `README.md`, `LICENSE`.

## Test corpus (`tests/`)
Observed counts at clone time:
- Total SVG files: **1679**
- Total PNG files: **1679**

Categories:
- `filters`: 397
- `masking`: 93
- `paint-servers`: 149
- `painting`: 304
- `shapes`: 133
- `structure`: 247
- `text`: 356

Naming/conventions (from `check.py`):
- Element/attribute tests should have unique titles and titles <= 60 chars.
- Most elements must have unique `id` attributes; some tags/files are explicitly exempt.
- Most SVG lines should be <= 100 chars, with a small allowlist.
- Unneeded `xlink` namespace should not be present, with allowlist.

Typical test layout:
- `tests/<category>/<subfeature>/<name>.svg`
- `tests/<category>/<subfeature>/<name>.png` (expected render)

Example: `tests/structure/svg/attribute-value-via-ENTITY-reference.svg`.

## Resources/fonts
- `resources/` includes linked images/svgs and `README.md` notes for special cases (`empty.png`, `green-rect.png`, `ub.png`, `ub.svg`).
- `fonts/` includes Noto/Amiri/MPLUS1p/Sedgwick/SourceSansPro fonts and licenses; tests may depend on these fonts being available.

## `results.csv`
CSV header:
`title,chrome,firefox,safari,resvg,batik,inkscape,librsvg,svgnet,qtsvg`

Status values used by `stats.py`:
- `0` = UNKNOWN
- `1` = PASSED
- `2` = FAILED
- `3` = CRASHED

`stats.py` skips UNKNOWN entries and can generate SVG1/SVG2 charts.

## C++ test harness (future rendering)
C++ scaffold added in `test/cpp/`:
- `resvg_test_suite.hpp` - discovers suite cases, resolves paths, loads expected PNGs through `stb_image`, compares RGBA buffers with tolerance, and provides helpers for future render callbacks.
- `resvg_test_suite_scan_test.cpp` - smoke test that verifies local suite presence/structure and enumerates SVG/PNG pairs.

Intended future use:
1. Implement/port `resvgcpp` SVG render entrypoint (e.g. render SVG file to `tiny_skia::Pixmap`/RGBA buffer).
2. Add a C++ runner test that iterates selected `ResvgTestSuiteCase`s, renders SVG, compares to expected PNG using `resvg_test_suite.hpp` utilities.
3. Start with small allowlisted categories/cases; expand as parser/renderer features land.
4. Record any intentional diffs/tolerances with rationale in `resvgcpp/PORTING_STATUS.md` or dedicated test report.

## Notes for porting
- The suite is large (1679 cases); do not run all cases until renderer coverage is sufficient.
- Many tests rely on exact resource/font resolution relative to the test file; runner should set cwd or resolve paths carefully.
- Some tests represent undefined/edge behavior; use `results.csv`/upstream expectations as guidance, but validate against current resvg behavior when needed.
- Keep the downloaded suite unmodified; generated outputs should go to build/temp dirs.