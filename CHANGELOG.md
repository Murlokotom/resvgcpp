# Changelog

All notable changes to resvgcpp are recorded here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project aims
at [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

The porting process itself (Rust baselines, per-module status, comparison with the
reference renderer) is tracked in the private porting workspace; this file only
records what a consumer of the library sees.

## [0.5.0] - 2026-12-09

The public C API and the library targets are unchanged, so this is a drop-in
replacement for v0.4.0.

This release tracks upstream **resvg v0.51.0** (`b923c756`); `0.5.0` is this
project's own version. It completes the ported text-shaping backend: the whole
AAT engine is now implemented, so the `PORTED` build no longer differs from the
reference on Apple fonts.

### Added

- **The whole AAT text-shaping engine** in the `PORTED` backend:
  `trak` (per-size tracking), `kern` (all four formats), `kerx` (all five),
  `morx` (all five subtable kinds) and `mort` (the pre-`morx` engine, on the
  legacy state table). `apply_trak`/`apply_kern`/`apply_kerx`/`apply_morx` are
  planner decisions that run from the shaping pipeline in upstream's order, so a
  font that relies on Apple's shaping tables now shapes like the reference.
- **`DUMBER_SHAPER` selection** when an AAT table runs with a non-default
  shaper, as upstream does (HarfBuzz issue 1528): a scripted shaper no longer
  asks for features the AAT map already handled.
- **Arabic PUA symbol-font remapping** in `nominal_glyph` for legacy Windows
  fonts (OS/2 page `0xB200`/`0xB300`), and the reverse OT-language-tag table
  behind `LanguageTags`/`ScriptTags`.

### Fixed

- A `LayoutData` with no OpenType tables no longer dereferences a null `ot` when
  glyph classes are applied.
- `kern` applied no pair after GSUB rewrote the buffer; the cursor was an
  absolute index where the kernel expects a buffer-relative one.
- `CachedSubtable` holds one payload variant instead of sixteen fields.

### Corpus

- The AAT path is compared against the crate over five AAT-carrying fonts and is
  5/5 byte-identical. The full corpus stays 1679/1679 pixel-identical at
  tolerance 0 under both shaping backends.

## [0.4.0] - 2026-12-08

The public C API is unchanged, so this is a drop-in replacement for v0.3.0.

This release tracks upstream **resvg v0.51.0** (`b923c756`). That number is the
Rust renderer's version, not this project's: the port has its own 0.x line, and
`0.4.0` is the next step on it.

### Added

- **A second, self-contained text-shaping backend.** `-DRESVGCPP_HARFRUST=PORTED`
  builds the in-tree C++ port of the `harfrust` crate and links no shaping
  library; the default keeps linking the system HarfBuzz 15.2.0 that the crate
  documents itself as matching. The ported backend is complete - GSUB, GPOS,
  normalisation, the fallback positioner and the Hebrew, Hangul, Thai, Arabic
  and Indic shapers - and renders the corpus identically to the HarfBuzz one.
  The C API is the same either way; only the `harfrust-ported` library target
  and the absence of a HarfBuzz dependency differ. A building consumer can drop
  HarfBuzz entirely.

### Changed

- **Baseline moved to resvg v0.51.0** (`b923c756`), up from 0.50.0 + 19 commits.
  The rendered output for the corpus is unchanged.

### Fixed

- **`clip-path` referencing a non-`<clipPath>` element** (upstream `003d2fe6`).
  The check moved from the start of `clippath::convert` to the reference itself,
  so a `clip-path` on a shape or group with no own `<clipPath>` resolves
  correctly, and a dangling reference to any other element is ignored instead of
  invalidating the whole clip.
- **Hidden shapes no longer contribute to `objectBoundingBox` clip bounds**
  (upstream `bb15b793`). A shape with `visibility: hidden` inside a `<clipPath>`
  is dropped before any paint is resolved, so it cannot enlarge the bounding box
  the clip is scaled against.

### Corpus

- Three new upstream tests vendored:
  `masking/clipPath/clip-path-on-children-referencing-a-non-clipPath-element`,
  `...-on-self-referencing-a-non-clipPath-element` and
  `reference-to-a-non-clipPath-element`. 1679 renderable documents, all
  pixel-identical at tolerance 0.

- Both shaping backends are compared over the same 1679 documents at tolerance
  0, and the ported one matches the HarfBuzz one pixel for pixel.

## [0.3.0] - 2026-12-06

### Added

- **`svg2png`, an optional command-line converter.** `-DRESVGCPP_BUILD_TOOLS=ON`
  builds it (off by default, so linking the library does not pull in zlib for a
  tool); `-DRESVGCPP_INSTALL_TOOLS=ON` installs it. It converts one file or a
  whole directory (`--dir`, `--recursive`), resizes (`-w`/`-h`, one of them keeps
  the aspect ratio), applies a stylesheet (`--style`, or `--style-at-parse` for
  the upstream parse-time path), loads fonts from a directory or the system, and
  can pin the generic font families for reproducible output. Its PNG output is
  byte-identical to the reference renderer's over the whole corpus.

- **Dynamic styling.** `resvg_tree_apply_stylesheet(tree, css)` and the C++
  equivalent `usvg::Tree::apply_style_sheet(css)` restyle an already parsed
  document, so one parse can be rendered with several stylesheets - the same
  workflow as lunasvg's `Document::applyStyleSheet`. Each call adds a sheet, a
  later one overrides an earlier one at equal specificity, `!important` and
  specificity behave as during a normal parse, and an empty string clears every
  applied sheet. This is an extension over the Rust C API.

### Performance

- **Font files are mapped, not read.** `fontdb::load_font_file` now maps the
  file (`_WIN32` and POSIX branches), matching the `memmap-fonts` feature the
  reference build enables. A 7.3 MB colour-emoji font went from 6.4 ms to 1.8 ms
  per document.
- The per-document font cache shares the face bytes that `fontdb` already holds
  instead of copying them, as Rust's `LoadedFont::new` does for in-memory
  sources.
- Text parsing improved from 1.71x to 1.40x the reference (parse over the whole
  corpus: 1.35x -> 1.23x); the emoji and Japanese cases went from 8.2x to 1.56x.

### Fixed

- **`resvg_options_set_stylesheet` did nothing.** The port stored
  `Options::style_sheet` but `svgtree::Document::parse` did not take an injected
  stylesheet, so the value never reached the CSS resolver. It is now threaded
  through the way the Rust original does it (`resolve_css` parses the injected
  sheet first, then the document's own `<style>` elements, so internal rules win
  at equal specificity). Verified pixel-identical to the reference renderer with
  injected sheets, including `!important`, specificity and combinators.
- `Options::max_depth` is now honoured during parsing as well.

## [0.2.0] - 2026-12-06

A performance release. The rendered output is unchanged: the whole corpus is
still pixel-identical to the reference renderer at tolerance 0.

### Added

- `RESVGCPP_SIMD` (`OFF` / `AVX2` / `NATIVE`, default `OFF`) chooses the code
  generation level for the ported kernels. The reference renderer picks its SIMD
  backend at run time; this port has a single scalar backend, so the choice is
  made at build time.
- `RESVGCPP_LTO` (default `OFF`) turns on interprocedural optimisation. The Rust
  original is one crate built with intra-crate ThinLTO, so small helpers the
  port keeps in `.cpp` files are inlined there and are real calls here.
- `RESVGCPP_SIMD_AVX2` (default `OFF`) replaces the handful of `filtra_kernels`
  operations that gain most from hand-written intrinsics - the float to RGBA8
  `pack`, `to_int`, `round` and `mul_q15` - and vectorises the two pixel
  loaders. Independent of `RESVGCPP_SIMD`: it can be enabled on an otherwise
  portable build. Requires x86-64.

### Changed

- The `wide` SIMD types and the pixel-sampling helpers are now inline, as the
  Rust originals are marked `#[inline(always)]`. Without that every operator was
  a function call, which was the largest single source of the gap.
- `-fno-math-errno` is applied, so `std::sqrt` becomes `vsqrtps` instead of a
  `sqrtf` call. The value is correctly rounded either way and was checked
  identical over 800k inputs including NaN, inf and denormals. This is not
  `-ffast-math`: no reassociation or FMA contraction is enabled.

### Fixed

- `kurbo::arclen_rec` used `std::min`, which propagates NaN, where Rust's
  `f64::min` returns the other argument. For a degenerate curve the error
  estimate became NaN, every accuracy test failed and the recursion ran to
  `depth >= 20` - about a million quadratures, 84 ms per call, to compute a
  length of zero. This affected closed text paths.

### Performance

Render phase over the whole corpus, against the Rust reference (median of
interleaved runs):

| configuration | ratio to Rust | within 2x |
|---|---:|---:|
| 0.1.0 | 6.5x | 0.7% |
| + inline the `wide` types, LTO option | 1.9x | 71% |
| + AVX2 kernels, pixel loaders, `-fno-math-errno` | **1.16x** | **98.5%** |

Parse improved from 2.3x to 1.3x over the same period. The defaults are
unchanged and portable; the fastest numbers need the three options above.

## [0.1.0] - 2026-12-06

First public release.

### Added

- A C++20 port of the whole `resvg` rendering stack: `tiny-skia-path`,
  `tiny-skia`, `svgtypes`, `roxmltree`, `simplecss`, `filtra` (types, core,
  kernels, planner), `data-url`, `imagesize`, `fontdb`, `read-fonts`, `skrifa`,
  `kurbo`, `zune-jpeg`, the `unicode-bidi` / `unicode-script` / `unicode-vo`
  tables, and `usvg`.
- `resvgcpp`, the renderer itself, including a C API that is a drop-in
  replacement for the Rust crate's `resvg.h`.
- Every ported library is available as its own CMake target
  (`resvgcpp::tiny-skia`, `resvgcpp::usvg`, ...) as well as through the
  aggregate `resvgcpp::resvgcpp`.
- `find_package(resvgcpp)` support, with a mirrored `<prefix>/include/resvgcpp/<crate>/src/`
  header tree so the crate-prefixed and relative includes used by the sources
  keep working after installation.
- Selectable library type: `RESVGCPP_LIBRARY_TYPE` (`STATIC`, `SHARED`,
  `MODULE`) independent of `BUILD_SHARED_LIBS` for the internal libraries.

### Verified

- Pixel-identical output against the original Rust `resvg` C API on the whole
  `resvg-test-suite` corpus (1676 documents) at tolerance 0, in both Debug and
  Release builds, with identical error codes on the negative cases.
- A further 271-document W3C SVG WG corpus, also compared at tolerance 0.

### Linked, not ported

- **HarfBuzz 15.2.0** for text shaping, matching the Rust `harfrust` crate which
  documents itself as compatible with that exact version.
- **zlib** for SVGZ decompression.

Both are isolated behind a single module each, so replacing them later is
additive. See `MODULES.md`.
