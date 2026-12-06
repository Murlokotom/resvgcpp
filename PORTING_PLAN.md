<!-- This document is part of the porting process and is kept for
     provenance. It refers to files in the private porting workspace
     (Rust baselines, test harnesses) that are not part of this
     repository. -->

# resvgcpp Porting Plan

Created: 2026-12-03. Companion to `PORTING_STATUS.md` (per-module detail lives there;
this file is the roadmap + rules of engagement + open-bug log).

## User Directive (2026-12-03)
- **Priority: full source-file coverage first.** Port every Rust source file of the
  library to C++ before hunting render diffs.
- **Intermediate render errors are acceptable** while coverage is incomplete.
- **Do not get bogged down**: if a diff requires untangling ambiguous relationships
  for too long, mark it in PORTING_STATUS.md / this file and move on with porting.

## Approved Decisions (user, 2026-12-03)
1. **Scope**: library + C API only. `usvg/src/writer.rs` and `resvg/src/main.rs`
   (CLI) are OUT of scope (documented exceptions).
2. **`<image>` decoding**: use **stb_image** (analog of Rust `png`/`jpeg` deps).
3. **Text stack**: implement with **FreeType** first; text SVGs get a separate
   tolerance class (not required to be pixel-exact while FreeType-based).
   **Port ttf-parser + fontdb 1:1 at the very end** to reach tol=0 on text.

## Completion Criteria (definition of done)
1. E2E: every SVG the original resvg renders is rendered **pixel-identical (tol=0)**
   by the C++ C API; negative cases fail with identical error codes.
   Text cases: separate tolerance class until ttf-parser/fontdb are ported.
2. Full corpus green in **Debug and Release**.
3. 1:1 file mapping: every Rust file of tiny-skia-path / tiny-skia / svgtypes / usvg /
   resvg (+ filtra analog) has a C++ module or a documented approved exception.
4. No module left "build-only, not verified"; Rust comment blocks removed from
   verified files.
5. Hygiene: build green, `tools/check-rust-libs.ps1` 6/6 OK, no untriaged TODOs in
   PORTING_STATUS.md.

## Phase A — Source Coverage (current priority)
Order follows dependencies; keep build green after each batch. Render-diff triage
is deferred to Phase B.

| # | Batch | Rust files (missing/partial) | Notes |
|---|---|---|---|
| A0 | svgtree parse gaps already half-done | parse.rs: CSS specificity cascade; insert_attribute semantics (see Open Bugs) | small, finish now |
| A1 | switch | usvg/parser/switch.rs (converter.cpp has TODO at ~499) + systemLanguage | small file, quick win |
| A2 | filtra types full | filtra_types/* | prerequisite for filters |
| A3 | usvg filter conversion | usvg/parser/filter.rs, usvg/tree/filter.rs | |
| A4 | usvg mask conversion | usvg/parser/mask.rs + tree mask semantics | |
| A5 | usvg image conversion | **DONE (parse-side)** @ `d0ba918`: `usvg/parser/image.rs` + `tree` Image bbox/subroots + `data-url` + `imagesize` | stb_image codec is render-side (A8) |
| A6 | tiny-skia shaders | **DONE** @ `6bdd76a`: `shaders/{gradient,linear_gradient,radial_gradient,sweep_gradient}.{hpp,cpp}` split to 1:1 + `pattern` | full stage chains for radial/strip/focal; `gradients_png_test`/`gamma_png_test`/`pattern_png_test` pass |
| A7 | tiny-skia pipeline tail | remaining highp/lowp stages (gather, bicubic lowp variants, 2-pt conical, apply_vector_mask), pixmap paint APIs, mask tiling/DrawTiler | needed by gradients/pattern/filters |
| A8 | resvg render-side | resvg/src/{geom.rs, image.rs, mask.rs, filter.rs}; finish lib.rs/render.rs gaps | filter.rs is the biggest single file |
| A9 | text (FreeType tier) | usvg/text/{mod,cache,layout,flatten,colr}.rs, usvg/parser/text.rs, svgtree/text.rs, tree/text.rs completion | FreeType; tolerance class; ttf-parser/fontdb 1:1 deferred to Phase C |
| A10 | roxmltree parity | DTD/ENTITY, namespace resolution, error kinds | fixes structure_svg ENTITY cases |
| A11 | simplecss parity | full selector tokens, specificity cascade ordering | fixes structure_style/style-attribute cases |
| A12 | wide/* SIMD types | Rust wide/{f32x4_t,f32x8_t,f32x16_t,i32x4_t,i32x8_t,u16x16_t,u32x4_t,u32x8_t}.rs | scalar shims OK; document as deviation (port is scalar) |

## Phase B — E2E Diff Triage & Parity Fixes (after coverage)
Rule (AGENTS.md): no new algorithms; first verify both sides call the same
function analogs with the same parameters. Work by category, largest first:
filters (~440 cases) → masking_mask (37) → paint-servers_pattern (27) →
painting (47: context-fill/stroke 11, paint-order 12, marker 10, misc) →
structure_image (16) → structure_switch (12) → structure_style/svg (13) →
singles (transform-origin 4, stroke-miterlimit units, opacity-on-root, ...).
Baseline at plan creation: full corpus tol=0 → total=1676 passed=1154 diff=522
missing=0; rust/cpp both render 1676, 3 identical negative skips (err 6,1,6).
After BUG-1 fix (2026-12-03): passed=1169 diff=507.
After A2+A3+A4: passed=1154 diff=522 → recount baseline.
After A5 (2026-12-03, `d0ba918`): total=1676 passed=1198 diff=478 missing=0.
The 18 remaining `_image` diffs are render-side (A8), not parse-side.
After A6 (2026-12-03, `6bdd76a`): total=1676 passed=1198 diff=478 missing=0 (unchanged).

## Checkpoint 2026-12-03 (stopped on request, `HEAD = 6fdc5a3`)
- Build PASSING, tree clean, `rust-libs/` untouched.
- **1:1 coverage**: tiny-skia-path 13/13, tiny-skia 45/45, data-url 3/3, imagesize 29/29,
  simplecss 3/3, roxmltree 3/3 (upstream `tokenizer_tests.rs` is test-only).
  Gaps: usvg 24/31 (missing `lib.rs`, text/{cache,colr,flatten,layout}.rs; `main.rs` +
  `writer.rs` are approved exceptions), resvg 5/9 (missing `filter.rs`, `geom.rs`,
  `image.rs`, `mask.rs`; `main.rs` exception), svgtypes 20/21 (`lib.rs` module root),
  filtra_types 5/23 files (all 17 primitives implemented but merged into `primitive/mod`).
- **Pipeline stage tables verified**: highp has 0 unsupported stages (79/79 registered);
  lowp matches Rust `lowp::STAGES` exactly (43 implemented / 36 `null_fn`).
- **Actual next blocker is not tiny-skia**: it is the missing **filtra CPU executor**
  (`filtra/src/{cpu,plan}`, `filtra_kernels/src/*`), which gates 342 filter diffs and
  `resvg/src/filter.rs`. Then A8 raster decode (stb_image) and A8 mask, then A9 text.
- Full detail table: `PORTING_STATUS.md` § "Checkpoint 2026-12-03".

## Phase C — Closure
1. Port remaining Rust inline tests for all modules marked "not verified".
2. Remove Rust comment blocks from verified files.
3. Release-build full run (float semantics under optimization).
4. Port ttf-parser + fontdb 1:1; move text cases into the strict tol=0 class.
5. Final PORTING_STATUS.md sweep; HISTORY.md up to date.

## Replacing the linked dependencies (post-parity roadmap)

Parity is reached, but two dependencies are still *linked* rather than ported.
They are isolated behind one module each, so replacing them is additive.

### 1. `harfrust` -> port, replacing HarfBuzz

`harfrust-0.16.1` is a Rust reimplementation of HarfBuzz. The port links system
HarfBuzz 15.2.0 instead (`resvgcpp/harfrust/src/lib.*`), which was justified
because the crate documents itself as matching that exact version, and the
whole corpus is byte-identical.

To port it:

1. Add `rust-libs/harfrust-0.16.1` to the manifest (already present) and read
   `src/` ? the crate is a Rust transliteration of HarfBuzz's `src/hb-ot-shape*`,
   so the port is mostly mechanical.
2. Order: buffers and clusters, Unicode funcs, the OpenType layout tables
   (`GSUB`/`GPOS` contexts), then the shaping driver.
3. Keep the current `harfrust::shape` signature so `usvg/src/text/layout.cpp`
   does not change; swap the implementation behind it.
4. Verify with the existing harness (`test/rust/harfrust_dump` vs
   `test/cpp/harfrust_dump`) plus the full corpus at tol=0.

Effort: large (the crate is ~1 MB of Rust). Do it last.

### 2. zlib -> port, replacing `flate2`

Only `usvg::decompress_svgz` uses it (`parser/mod.cpp`). `flate2` is itself
mostly a wrapper over `miniz_oxide`. Port `miniz_oxide`'s inflate and route
`decompress_svgz` through it.

Effort: small, self-contained. Verify with the `.svgz` corpus cases and the
existing parse-error expectations.

### 3. `stb_image` -> port `png` and `gif`

`stb_image` decodes PNG and GIF for `<image>` payloads. The Rust crates are
`png` and `gif`. JPEG already goes through the ported `zune-jpeg`, which is why
only PNG/GIF remain. The corpus already matches, so this is a purity task.

Order: `png` first (more corpus coverage), then `gif`. Verify with byte-level
decoder harnesses like the `zune-jpeg` one, then the corpus.

### Tracking

Each replacement gets its own `HISTORY.md` entry and a row update in
`resvgcpp/MODULES.md` (status `linked` -> `ported`).

## Open Bugs / Suspensions (work in progress log)
### BUG-1 `fill="inherit"` renders black (painting_fill_inherit, painting_color_inherit) — FIXED (2026-12-03)
- Fix applied: parse.cpp restructured to the Rust push-model — attributes are
  pushed into `doc.attrs` BEFORE the node is appended; the node captures its
  attribute range at append time (parse.rs 383-389). `resolve_inherit` now
  walks self-inclusive ancestors starting AT `parent_id`. CSS rules and the
  `style` attribute go through the ported `insert_attribute` closure (dedupe
  within the node range + `!important` precedence swap, parse.rs 308-348).
  `write_declaration` now ports the `font` shorthand (12 defaults incl.
  LineHeight/FontSizeAdjust + declared props) and `marker` shorthand.
  Non-element XML children no longer create Text nodes (Rust skips them;
  text is handled by svgtree/text.rs). The id→links map is built in one pass
  after parsing (parse.rs 119-125).
- Ported svgtree/text.cpp (text.rs): parse_svg_text_element_impl,
  resolve_tref_text, get_xmlspace, trim_text, trim_text_nodes,
  collect_text_nodes. `parse_tag_name`/`parse_element_node` moved out of the
  anonymous namespace (external linkage) so text.cpp can call them.
- Follow-up fix: svgtypes color.cpp rgb/rgba alpha now uses
  `parse_list_number()` (percent alpha is invalid per svgtypes test
  rgba_with_percent_alpha); hsl-branch `)` / `/` check order restored.
- Verification: painting_fill_inherit, painting_color_inherit,
  structure_style_attribute-selector (crash repro), painting_fill_rgba-0-127-0-50percent
  all pixel-identical (tol=0). Full corpus: 1676 rendered, passed=1169
  (was 1154), diff=507 (was 522), same 3 negative skips. No regressions.
- Baseline references: rust-libs/resvg/crates/usvg/src/parser/svgtree/parse.rs
  (lines 240-392, 467-591), svgtree/mod.rs (attribute/has_attribute/find_attribute).

## Session Hygiene Rules (from AGENTS.md, reminder)
- Never edit rust-libs/; `tools/check-rust-libs.ps1` must pass before/after work.
- All tests in test/ only; outputs to test/out/, refs to test/svg/ref/.
- 1 Rust file -> 1 C++20 module; names match Rust; Rust source as comments until verified.
- Commit in small batches + HISTORY.md entry each; save to git whenever a problem is fixed.
- Ninja/Copy-Item gotcha: after restoring a file, bump its LastWriteTime or it won't
  recompile (phantom regression risk during bisects).
