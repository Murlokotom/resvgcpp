# Module reference

Every Rust crate that `resvg` needs has one C++ module in `resvgcpp/` with the
same directory name. Inside a module the layout mirrors the crate:
`<crate>/src/<file>.cpp` is the port of the upstream crate's `<crate>/src/<file>.rs`.

Each port was produced from a pinned upstream release: a git checkout at a
specific commit, or a crates.io tarball with a recorded SHA-256. The version
numbers below are those pins, so a ported file can always be diffed against the
exact upstream source it mirrors.

Status vocabulary:

* **ported** — implemented in C++ and equivalence-verified
* **ported (harness)** — implemented and verified against the Rust original by a
  dedicated harness in `test/`
* **linked** — not ported; the upstream C/C++ library is linked instead
* **partial** — the parts the corpus exercises are ported; the rest is stubbed or
  documented as unreachable

## `tiny-skia-path`

Source: crate `tiny-skia-path` v0.12.0 (repo `linebender/tiny-skia`, subdirectory `path/`).

Ported: path geometry and segments, `PathBuilder`, transforms, `Rect`/`Size`/
`IntRect`, the stroker, dash handling, scalar and wide-vector maths
(`f32x2_t`, `f32x4_t` as scalar shims — documented deviation).

Status: **ported**. This is the foundation every other module builds on.

## `tiny-skia`

Source: crate `tiny-skia` v0.12.0.

Ported: pixmaps, blending, the scanline rasteriser (anti-aliased and not),
gradients, patterns, masks, the painter, path geometry helpers.

Status: **ported**. The wide/SIMD types are scalar shims (`wide/` in Rust); the
arithmetic matches because the shims reproduce the same operation order.

## `svgtypes`

Source: crate `svgtypes` (resvg workspace).

Ported: colour, length, number, transform, path data, paint, viewBox, font
shorthand, aspect ratio, and the rest of the SVG value parsers.

Status: **ported**.

## `roxmltree`

Source: crate `roxmltree` 0.21.1.

Ported: the XML tokenizer, the tree builder, namespaces, entities, and the
`Document`/`Node`/`Attribute` API. Two behaviours are load-bearing and were fixed
during the port: XML line-ending normalisation (`\r\n` → `\n`) and attribute value
normalisation.

Status: **ported**.

## `simplecss`

Source: crate `simplecss` 0.2.2.

Ported: the stylesheet parser, selectors, and the specificity/ordering model.
The selector tokenizer is a full port, including the rule that an unsupported
pseudo-class discards the whole selector (rather than ignoring just that part).

Status: **ported**.

## `filtra_types`, `filtra_core`, `filtra_kernels`, `filtra`

Source: crate `filtra` (repo `LaurenzV/filtra`, crates in the matching subdirectories).

Ported: all filter primitives, the planner and the executor, and every kernel
(blur, colour matrices, convolution, morphology, lighting, turbulence, …).

The Rust crate ships SIMD kernels (AVX2/NEON) plus scalar fallbacks and asserts
they agree; the port implements the scalar kernels, with an optional AVX2
backend (`RESVGCPP_SIMD_AVX2`, see `simd_avx2.hpp`) for the four operations
where hand-written intrinsics beat the compiler. Verified by comparing the port
against the crate on identical inputs: **105/105 byte-identical** across
21 primitives and five image sizes.

Status: **ported (harness)**.

## `data-url`

Source: crate `data-url` 0.3.2.

Ported: `data:` URL parsing and base64/percent decoding.

Status: **ported**.

## `imagesize`

Source: crate `imagesize` 0.15.0.

Ported: header sniffing for the raster formats `resvg` accepts.

Status: **ported**.

## `fontdb`

Source: crate `fontdb` 0.24.0.

Ported: the font database, face parsing, family/style handling, CSS-style
matching, and directory loading. `load_system_fonts` follows the Rust
`windows`/`macos`/`linux`(no-fontconfig) branches.

`load_font_file` maps the file the way the `memmap-fonts` feature does
(`mmap.cpp` has the `_WIN32` and POSIX branches). Reading a 7.3 MB colour-emoji
font with `fread` cost 4.6 ms against 0.06 ms for the mapping, and fontdb only
touches the tables it parses, so this is what closes the text-parse gap.

Status: **ported**.

## `read-fonts`

Source: crate `read-fonts` 0.47.0.

Ported: the SFNT directory, `head`/`hhea`/`hmtx`/`maxp`/`OS/2`/`post`/`vhea`/
`vmtx` metrics tables, `cmap` (formats 0/2/4/6/8/10/12/13/14/15), `glyf`/`loca`,
the CBLC/CBDT bitmap tables and GDEF.

Status: **ported (harness)**. The `cmap` and `glyf` layers were verified with
dedicated harnesses over all corpus fonts; GDEF against HarfBuzz over every
glyph of all corpus fonts.

**Deliberate scope decision: this module is "what `usvg` needs", not a full
port of the crate.** Upstream `read-fonts` also owns the *parsing* of the
GSUB/GPOS layout tables (`generated_gsub.rs`, `generated_gpos.rs`,
`generated_layout.rs`), with `harfrust` owning only their application. The port
instead parses those tables inside `harfrust/src/ot/lookup/build.cpp`, because
`read-fonts` here was grown to the surface `usvg` reaches and nothing more.

That keeps the crate split visible where it matters — `harfrust` still has one
file per upstream source (`build.rs` holds the readers, `gsub.rs`/`gpos.rs`/
`context.rs` the appliers) — while avoiding a second copy of every generated
layout record for a consumer that never asks for one. The cost is that a future
consumer wanting GSUB/GPOS *parsing* without shaping would have to reach into
`harfrust` rather than `read-fonts`; if that ever happens, the readers move.

## `skrifa`

Source: crate `skrifa` 0.50.0.

Ported: only the surface `usvg` uses — font metrics, style metrics, the charmap,
outline drawing, and bitmap strikes. `COLR`/`SVG` glyph tables are not ported
(no corpus font has them; Rust returns `None` for the same fonts).

Status: **ported (harness)**.

## `harfrust`

Source: crate `harfrust` 0.16.1.

**Two interchangeable backends**, selected by `RESVGCPP_HARFRUST`:

* `HARFBUZZ` (default, **linked, not ported**). The Rust crate states "Matches
  HarfBuzz 15.2.0", and this backend links HarfBuzz 15.2.0 configured in font
  units (`hb_font_set_scale(upem, upem)`), which is exactly what
  `harfrust::Scale::default()` does. Clusters are byte offsets because it uses
  `hb_buffer_add_utf8`.
* `PORTED` (**usable**). The in-tree C++ port of `harfrust`, same
  `harfrust::` API, no external shaping library. It is the whole crate: tags,
  scripts, directions, features, languages, the Unicode property layer, the
  buffer (including its in-place output mode), `SetDigest`, `Scale`, the
  GSUB/GPOS readers, all five GSUB lookup types and all six GPOS position kinds
  plus the context kinds, normalisation, the fallback positioner, the Hebrew,
  Hangul, Thai, Arabic and Indic shapers, the feature map, the planner and
  `shape()`.
  It renders the corpus identically to the crate at tolerance 0, and
  `harfrust_dump` matches the crate glyph for glyph on all 17 corpus fonts.

  **Every shaper is ported**, including the four that were first skipped as "no
  corpus font needs them" - which was true but not a reason to leave a Rust file
  without a C++ module:

  * Indic: the syllable machine is ragel's own output, transcribed;
  * Khmer: the COENG+RO subscript rule and the left-matra move;
  * Myanmar: the single position pass and its dense-table machine;
  * USE: the scanner over a filtered buffer view, the topographical masks, and
    the 91-script alternation in `categorize`;
  * `arabic_fallback`: synthesises the GSUB lookups a legacy Arabic font lacks
    by serialising them to bytes and parsing them back through the same
    `build_lookup` a real table uses.

  Machines and tables are generated, never retyped:
  `tools/gen-harfrust-ragel-tables.py` for the ragel output and
  `tools/gen-harfrust-use-table.py` for the USE trie.

  Every shaper table also carries the hooks that are easy to leave null by
  accident: Hangul's `create_data`/`setup_masks` (without them every jamo shaped
  unmasked) and Arabic's `create_data` (without it the `stch` record pause never
  ran). `apply_stch` has a test driven from a synthetic buffer, because no corpus
  font has the feature.

  What is *not* identical to upstream is the corpus, not the code: no corpus font
  selects USE, Khmer, Myanmar or the fallback, so those paths are verified by
  construction and by the crate comparison, not by pixels. `PORTING_STATUS.md`
  says so per module.

  **Not ported**, and this is a real gap rather than a corpus limitation:

  * **AAT** (`aat/{common,kern,kerx,layout,map,mod,morx,trak}.rs`, ~7,200 lines).
    The second shaping engine (`morx`/`kerx`/`kern`/`trak`), used by Apple system
    fonts. **Ported**: the read-fonts tables (`tables/{aat,ltag,feat,ankr,trak,
    kern,kerx,morx,mort}.hpp`), the shared context and safe-to-break accelerators
    (`aat/common`), the feature map (`aat/map`, `aat/morx`'s `compile_flags`), the
    `morx` engine with all five subtable kinds, `kerx` with all five of its
    formats, `kern` with all four, and `trak`. `apply_morx`/`apply_kerx`/
    `apply_kern`/`apply_trak` are real planner decisions and run from the shaping
    pipeline in the same order upstream uses.
    `mort` (the pre-`morx` engine) is ported too, on the legacy state table, so a
    font whose only shaping is `mort` now substitutes as the reference does.
    `DUMBER_SHAPER` is selected when an AAT table runs with a non-default shaper,
    as upstream does (HarfBuzz issue 1528). **No AAT table or shaper clone is
    unported.**
    **Verification**: the tables against `harfrust_aat_tables_test`, and each
    engine against a hand-built table in `harfrust_{morx,kerx,kern,trak}_test`,
    because no corpus font carries a single AAT table. The engine is therefore
    *unit-verified*, not corpus-verified.
  * **`ot/shaper/arabic_pua.rs`**: `nominal_glyph` remaps codepoints through a PUA
    table for legacy Windows symbol fonts (OS/2 page `0xB200`/`0xB300`). The port
    maps them directly, so such a font resolves glyphs differently.
  * **`tag_reverse.rs`** and the `LanguageTags`/`ScriptTags` public types: the
    reverse OT-language-tag table. Absent from the port's public surface.

**Two CMake targets** because both backends define the same `harfrust::`
symbols (that is the point of a drop-in backend) and cannot share a library:

* `harfrust` — the one a consumer links. Its composition follows
  `RESVGCPP_HARFRUST`: `HARFBUZZ` builds the shim (`src/lib.cpp`) over the
  system library; `PORTED` builds the same sources as `harfrust-ported` with
  `RESVGCPP_HARFRUST_PORTED` set, so `lib.hpp` presents the port's own types and
  no HarfBuzz is linked.
* `harfrust-ported` — the in-tree port (`src/*.cpp` mirroring the Rust tree),
  always built, with no HarfBuzz dependency. The port's own tests link it
  directly.

**Status: both backends work.** The ported side is filled in stage by stage; see
`PORTING_PLAN.md` and `PORTING_STATUS.md`.

## `unicode` (inside `harfrust`)

Source: `harfrust-0.16.1/src/unicode/{mod.rs,ucd_table.rs,emoji_table.rs}`.

The Unicode property layer the shaper needs for normalisation, script
resolution and Arabic/Indic joining. Upstream has two providers behind the `icu`
feature; the crates build without it, so the port follows the inline `packtab`
tables.

The tables themselves are **generated**, never hand-written:
`tools/gen-harfrust-unicode-tables.py` transcribes `ucd_table.rs` and
`emoji_table.rs` into `harfrust/src/unicode/{ucd_table,emoji_table}.hpp` — the
same array contents and the same nested index expressions, with the Rust `if
cond { a } else { b }` lookup bodies turned into conditional expressions.

Status: **ported (harness)**. Verified two ways:

* `harfrust_unicode_dump` (C++) vs `test/rust/unicode_props_dump` on all
  1 114 112 code points, comparing combining class, script, decomposition and
  composition: **0 differences**.
* `harfrust_unicode_hb_test` compares the properties harfrust keeps
  crate-private (general category, mirroring) against HarfBuzz over the whole
  range, and the predicates on hand-picked code points: **0 mismatches**.

## `unicode-bidi`

Source: crate `unicode-bidi` 0.3.18.

Ported: the full UAX #9 algorithm as the crate structures it — explicit levels,
weak/neutral resolution, bracket pairs, level runs, and reordering. Byte-indexed
like the crate.

Status: **ported (harness)**. Verified over 1.1 M lines.

## `unicode-script`, `unicode-vo`

Source: crates `unicode-script` 0.5.8 and `unicode-vo` 0.1.0.

Ported: the property tables (generated mechanically from the crate sources) and
the lookup functions `usvg` uses.

Status: **ported (harness)**. Verified over the whole Unicode code space.

## `kurbo`

Source: crate `kurbo` 0.13.1.

Ported: `Point`, `Vec2`, `Line`, `QuadBez`, `CubicBez` and the arc-length
parameterisation (`arclen`, `inv_arclen`, `solve_itp`) — the only surface
`usvg`'s text-on-path code uses.

Status: **ported (harness)**. 26/30 cases bit-identical; 4 differ by 1–2 ULP in
`inv_arclen` only (documented in `PORTING_STATUS.md`).

## `zune-jpeg`

Source: crates `zune-jpeg` 0.5.15 and `zune-core` 0.5.1.

Ported: the bit reader, Huffman tables, header parsing, the sequential and
progressive scan loops, the integer IDCT, the upsamplers and the colour
conversion. The AVX2 kernels are not ported; zune-jpeg asserts its SIMD and
scalar kernels produce identical output, and this was confirmed here
(`DecoderOptions::default()` vs `new_safe()` → 0 differing pixels).

Status: **ported (harness)**. The decoded RGBA buffer is byte-identical to the
Rust crate for the corpus JPEG.

## `usvg`

Source: crate `usvg` (resvg workspace, pinned to the v0.51.0 tag).

Ported: the full document → tree pipeline — `svgtree` (own tree with resolved
styles), every `parser/*` module (shapes, style, paint servers, clip paths,
masks, filters, markers, images, text, `use`, `switch`, the converter), the tree
types with their bounding-box caches, and the whole text stack (`cache`,
`layout`, `flatten`, `mod`).

Not ported: `writer.rs` (the tree → SVG serialiser) — out of scope by decision,
the port only consumes SVG.

Status: **ported**.

## `resvg` → `resvgcpp`

Source: crates `resvg` and `resvg-c-api` (resvg workspace).

Ported: rendering (`render`, `path`, `clip`, `mask`, `filter`, `image`) and the
complete C API, exported both as a C++ library and as a C ABI
(`resvg/include/resvgcpp/resvg.h`).

Not ported: `main.rs` (the CLI) — out of scope by decision.

Status: **ported**.

## `third_party`

Source: none in Rust; the Rust crates are `png`, `gif` and (for JPEG) `zune-jpeg`.

`stb_image` (public domain / MIT) decodes PNG and GIF. JPEG goes through the
ported `zune-jpeg`, so the RGB bytes match the Rust baseline exactly.

Status: **linked**.

## About the process documents

`PORTING_STATUS.md`, `PORTING_PLAN.md` and `RESVG_TEST_SUITE.md` describe how the
port was produced and verified. They reference the private porting workspace
(Rust baselines and comparison harnesses) and are kept here for provenance, not
as usage documentation.

## Known deviations from the Rust source

These are deliberate and documented at the point of use:

* Rust `Result`/`Option` return signatures become `std::optional` / `bool` where
  C++ has no equivalent, and error enums become tag structs.
* Keywords (`new`) and colliding names get a `_` suffix (`PathBuilder::new_`).
* SIMD kernels are implemented as scalar loops with the same operation order.
* `filtra` `Transform` lives in its own header to break an include cycle.
* `FontCache::resolved` keys on `usvg::Font` rather than `Arc<ResolvedFont>`.
* `usvg::Tree::apply_style_sheet` (and `resvg_tree_apply_stylesheet` in the C
  API) has no Rust equivalent: it restyles an already parsed tree the way
  lunasvg's `Document::applyStyleSheet` does, by re-parsing with the accumulated
  sheets injected as `Options::style_sheet`. Trees from `from_xmltree` cannot be
  restyled and return `false`.

## Dependency replacements still to be ported

Two dependencies are linked rather than ported, and are the remaining
"not really a port" items:

1. **HarfBuzz** (`harfrust`). Porting would mean reimplementing a shaping engine
   of ~1 MB of Rust. Not planned until the rest of the project is stable.
2. **zlib** (`flate2`). Only used for SVGZ; the algorithm is a stable spec and
   zlib is available everywhere. Low priority.

Both are isolated behind one module each (`harfrust/`, and the `decompress_svgz`
function in `usvg`), so replacing them later touches one directory.
