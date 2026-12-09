# resvgcpp

A source-faithful **C++20 port of [resvg](https://github.com/linebender/resvg)** —
the SVG renderer — together with the full stack of Rust libraries it depends on.

The goal is behavioural parity, not a re-implementation: every Rust file has one
C++ counterpart that mirrors its control flow, its arithmetic (including integer
overflow and float rounding) and its edge cases. Parity is measured the hard way:
the reference renderer (the original Rust `resvg` C API) and this port are run
over the same SVG corpus and the resulting images are compared **pixel by pixel at
tolerance 0**.

Current status: **1676 / 1676 corpus cases pixel-identical at tol=0**, in both
Debug and Release builds, with identical error codes on the three negative cases.

## What is ported

| C++ module | Rust crate | Role |
|---|---|---|
| `tiny-skia-path` | `tiny-skia-path` | Path geometry, stroking, dashing |
| `tiny-skia` | `tiny-skia` | Rasterisation, gradients, patterns, clipping |
| `svgtypes` | `svgtypes` (resvg workspace) | SVG value parsers |
| `roxmltree` | `roxmltree` | XML parser |
| `simplecss` | `simplecss` | CSS parser |
| `filtra_types`, `filtra_core`, `filtra_kernels`, `filtra` | `filtra` | SVG filter engines |
| `data-url` | `data-url` | `data:` URL decoding |
| `imagesize` | `imagesize` | Raster image size probing |
| `fontdb` | `fontdb` | Font database and matching |
| `read-fonts` | `read-fonts` | OpenType table reading |
| `skrifa` | `skrifa` | Font metrics, outlines, charmaps, bitmaps |
| `harfrust` | `harfrust` | Text shaping (HarfBuzz by default, or the in-tree port) |
| `unicode-bidi` | `unicode-bidi` | UAX #9 bidirectional algorithm |
| `unicode-script` | `unicode-script` | Script property |
| `unicode-vo` | `unicode-vo` | Vertical orientation property |
| `kurbo` | `kurbo` | Bézier arc-length maths for text on a path |
| `zune-jpeg` | `zune-jpeg` + `zune-core` | JPEG decoder |
| `usvg` | `usvg` | SVG tree construction, layout, text |
| `resvg` → `resvgcpp` | `resvg` + `resvg-c-api` | Rendering and the C API |
| `third_party` | `png`, `gif` crates | Raster decoding via `stb_image` |

Every Rust baseline lives in the porting workspace, which records its upstream
URL and the exact commit or crates.io checksum. The port is a 1:1 mirror, so a
`.cpp` file here can always be traced back to the upstream `.rs` file it ports.

Text shaping has **two interchangeable backends**. By default the link is to
HarfBuzz 15.2.0, which the Rust `harfrust` crate documents itself as matching;
`-DRESVGCPP_HARFRUST=PORTED` instead builds the in-tree C++ port of that crate
and links no shaping library at all. Both render the test corpus identically.

**zlib** is linked for SVGZ decompression and is not ported.

See `PORTING_PLAN.md` for the remaining plan.

## Building

Requirements:

* CMake ≥ 3.20
* A C++20 compiler (GCC 11+, Clang 14+, MSVC 19.30+)
* pkg-config and HarfBuzz development files, unless
  `-DRESVGCPP_HARFRUST=PORTED` is used (see below)
* zlib

```sh
cmake -S resvgcpp -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

On Windows the project is developed against **MSYS2 UCRT64**; put
`C:\msys64\ucrt64\bin` on `PATH` so CMake finds pkg-config, HarfBuzz and zlib.

### Text shaping backend

`harfrust` is the only crate with a choice of implementation:

| `RESVGCPP_HARFRUST` | Meaning |
|---|---|
| `HARFBUZZ` (default) | Link the system HarfBuzz 15.2.0, which the Rust `harfrust` crate documents itself as matching |
| `PORTED` | Use the in-tree C++ port of `harfrust`; no external shaping library |

Both are supported. `HARFBUZZ` is the default because a system library is one
thing to link and one to trust; `PORTED` builds the whole crate from this tree
and needs no shaping library, which is what a consumer embedding resvgcpp on a
platform without HarfBuzz wants.

`PORTED` covers the OpenType shaping path completely: GSUB, GPOS, normalisation,
the fallback positioner and every OpenType shaper the crate has - Hebrew, Hangul,
Thai, Arabic, Indic, USE, Khmer and Myanmar, plus the Arabic fallback shaper for
legacy fonts. The ported backend renders the same 1679-document corpus at
tolerance 0 as the HarfBuzz one.

It is **not** a complete port of the crate. What is still missing, and why it
does not show up in that comparison:

* **AAT** (`morx`/`kerx`/`kern`/`trak`, ~7,200 lines). The second shaping engine,
  used by Apple system fonts. No corpus font has any of those tables, so the
  port's `apply_morx`/`apply_kerx`/`apply_trak` stay false and a font that relies
  on them shapes differently than under Rust.
* **Arabic PUA remapping** for legacy Windows symbol fonts (OS/2 page 0xB200 /
  0xB300). `nominal_glyph` maps the codepoint through a PUA table upstream; the
  port does not, so such a font maps differently.
* **`LanguageTags`** (the OT-language-tag -> BCP-47 reverse table), part of the
  crate's public API.
* **`COLR`/`SVG` colour glyphs** in `usvg`: `FontCache::colr` returns nothing.

`MODULES.md` and `PORTING_STATUS.md` have the per-file detail.

### Library type

Two independent switches:

| Variable | Values | Meaning |
|---|---|---|
| `BUILD_SHARED_LIBS` | `OFF` (default) / `ON` | Type of the **internal** dependency libraries |
| `RESVGCPP_LIBRARY_TYPE` | `STATIC` (default) / `SHARED` / `MODULE` | Type of the **public** `resvgcpp` library |

They are separate so a static `resvgcpp` can sit on shared internals and vice
versa.

```sh
# Everything static
cmake -S resvgcpp -B build -DBUILD_SHARED_LIBS=OFF -DRESVGCPP_LIBRARY_TYPE=STATIC

# One shared library containing the whole port
cmake -S resvgcpp -B build -DBUILD_SHARED_LIBS=ON  -DRESVGCPP_LIBRARY_TYPE=SHARED
```

### SIMD level

The reference renderer picks its SIMD backend at run time, so one Rust binary
uses AVX2 where available and falls back elsewhere. This port has a single
scalar backend, so the equivalent choice is made at build time:

| `RESVGCPP_SIMD` | Meaning |
|---|---|
| `OFF` (default) | Portable scalar build |
| `AVX2` | Enable AVX2/FMA/BMI — every x86-64 CPU since 2013 |
| `NATIVE` | `-march=native`; fastest, but the binary may fault on older CPUs |

```sh
cmake -S resvgcpp -B build -DCMAKE_BUILD_TYPE=Release -DRESVGCPP_SIMD=AVX2
```

Without a wider ISA the port stays functionally identical but is several times
slower: the raster pipeline and the filter kernels are 16-lane loops that only
the vectoriser can make fast. Measured over the resvg corpus (render phase,
against the Rust reference), `AVX2` takes the median ratio from 5.7x to 2.4x
and the share of cases within 3x from 56% to 85%, with the output still
identical at tolerance 0. Gains are concentrated in filters, masks and paint
servers; simple shapes are dominated by fixed per-document overhead and may be
slightly slower.

### Link-time optimisation

The Rust reference is compiled as one crate with intra-crate ThinLTO, so the
small helpers the port keeps in `.cpp` files — the scan blitters, `AlphaRuns`,
`PixmapRef::gather`, the highp pipeline stages — are all inlined there. A C++
build without LTO pays a real call for each of them inside per-pixel loops.

| `RESVGCPP_LTO` | Meaning |
|---|---|
| `OFF` (default) | Plain build; every target is a normal archive |
| `ON` | `-flto` everywhere; no effect on the output |

```sh
cmake -S resvgcpp -B build -DCMAKE_BUILD_TYPE=Release \
  -DRESVGCPP_SIMD=AVX2 -DRESVGCPP_LTO=ON
```

Measured against the same build without LTO, the render phase drops by 22% over
the whole corpus and 12% on a fixed set of filter-heavy cases. It is off by
default because it changes every target and lengthens the build.

### Hand-written AVX2 kernels

`RESVGCPP_SIMD` only widens the code generation and lets the compiler vectorise
the scalar kernels. `RESVGCPP_SIMD_AVX2` is separate: it swaps the handful of
operations where GCC's own vectorisation is far from the hardware into explicit
intrinsics inside `filtra_kernels`.

| `RESVGCPP_SIMD_AVX2` | Meaning |
|---|---|
| `OFF` (default) | Portable scalar kernels; any compiler and target |
| `ON` | `simd_avx2.hpp` replaces `pack`/`unpack`, `to_int`, `round` and `mul_q15` |

```sh
cmake -S resvgcpp -B build -DCMAKE_BUILD_TYPE=Release \
  -DRESVGCPP_SIMD_AVX2=ON          # add -DRESVGCPP_SIMD=AVX2 for the whole port
```

The two switches are independent on purpose: enabling the AVX2 kernels on an
otherwise portable build speeds up the filter-heavy cases without requiring
AVX2 for the rest of the port, and the scalar build stays available for any
compiler. Requires an x86-64 target; CMake refuses the option elsewhere.

Worth it because these intrinsics are much faster than what GCC generates from
the scalar loops: `pack` (the float to RGBA8 conversion every kernel ends with)
12-14x, `to_int` 6-8x, `round` 3.7-4.7x, `mul_q15` 3.4x. Add, multiply, min,
max and the 16-bit lanes are already emitted as the expected vector
instructions, so they deliberately stay scalar; an intrinsic version measured
no faster.

Effect, render phase, median of three interleaved runs:

| build | render | vs Rust |
|---|---:|---:|
| Rust reference | 363 ms | 1.00x |
| portable, no SIMD option | 742 ms | 2.04x |
| + AVX2 kernels | 604 ms | **1.66x** |
| `-mavx2`, no kernels | 694 ms | 1.91x |
| `-mavx2` + kernels | 634 ms | 1.75x |

Filters improve 23% (0.93 -> 0.71 ms median). The share of cases within 3x goes
from 92.8% to 98.7%. Output is bit-identical: `pack`/`unpack` checked against
every one of the 2^24 RGBA patterns and `round` against 800k values.

### Pixel loaders

The same switch also covers the two hot pixel loaders, `highp::load_8888` and
`lowp::load_8888`, which were the top self-samples in every render profile.
They now read the 32/64 bytes as vectors and extract channels with shifts
instead of walking the RGBA structs lane by lane; that is 4x faster in
isolation.

Two small changes are unconditional rather than behind the option, because they
are plain code generation:

* `-fno-math-errno`, so `std::sqrt` can become `vsqrtps` instead of a `sqrtf`
  call (112 such calls in the release binary, in the gamma stages, the conical
  gradients and the lighting kernels). The value is correctly rounded either
  way and was verified identical over 800k inputs including NaN, inf and
  denormals. This is not `-ffast-math`, which would also allow reassociation.
* `highp::unnorm` and `PixmapRef::gather` are inlined, as the Rust originals
  are.

Combined with the above, the render phase over the whole corpus went from
487 ms to 390 ms (-20%), and the share of cases within 2x from 91.2% to 98.3%.

### Font loading

`fontdb::load_font_file` maps the file instead of reading it, the way the
reference build's `memmap-fonts` feature does. Reading a 7.3 MB colour-emoji font
with `fread` took 4.6 ms; mapping it takes 0.06 ms and the tables are faulted in
only as the parser touches them. The port also stopped copying the face bytes
into the per-document font cache where Rust shares them.

That was the whole text-parse gap: a single 7.3 MB font cost 6.4 ms per document
against the reference's 2.8 ms, and now costs 1.8 ms.

| | before | after |
|---|---:|---:|
| corpus parse | 1.35x | **1.23x** |
| text cases parse | 1.71x | **1.40x** |
| emoji / Japanese cases parse | 8.2x | **1.56x** |

### Tests

The comparison suite is not part of this repository: it needs the Rust reference
renderer and the SVG corpora, both of which live in the porting workspace next to
this tree. Building this project on its own (`cmake -S . -B build`) therefore
builds the libraries only.

In the workspace, a top-level `CMakeLists.txt` adds the test tree and
`-DRESVGCPP_BUILD_TESTS=ON` (the default) builds the harnesses as well.

## Using it

The install exposes **every** ported library as its own target, so a consumer can
take just the part it needs. `resvgcpp::resvgcpp` is the aggregate: it links
`usvg`, `tiny-skia` and `filtra`, and provides the renderer and the C API.

| Target | Contents |
|---|---|
| `resvgcpp::resvgcpp` | The renderer + the C API (links the three below) |
| `resvgcpp::usvg` | SVG → tree: parsing, CSS, text layout |
| `resvgcpp::tiny-skia` | Rasteriser (pixmaps, paths, gradients, blurs) |
| `resvgcpp::tiny-skia-path` | Path geometry, stroking, dashing |
| `resvgcpp::filtra`, `::filtra_core`, `::filtra_kernels`, `::filtra_types` | SVG filter engine |
| `resvgcpp::svgtypes` | SVG value parsers (colours, lengths, transforms, …) |
| `resvgcpp::roxmltree`, `::simplecss` | XML and CSS parsers |
| `resvgcpp::fontdb`, `::read-fonts`, `::skrifa`, `::harfrust` | Fonts and text shaping |
| `resvgcpp::unicode-bidi`, `::unicode-script`, `::unicode-vo`, `::kurbo` | Text support |
| `resvgcpp::zune-jpeg`, `::imagesize`, `::data_url`, `::stb_image` | Raster decoding |

### All libraries at once (C++)

```cmake
find_package(resvgcpp REQUIRED)

add_executable(app main.cpp)
target_link_libraries(app PRIVATE resvgcpp::resvgcpp)
```

```cpp
#include "usvg/src/tree/mod.hpp"
#include "resvg/src/render.hpp"
```

### Just one library

Headers are installed in a mirrored tree, so include paths look the same as in
the sources:

```cmake
find_package(resvgcpp REQUIRED)

# Only the rasteriser, without usvg or the renderer.
add_executable(raster raster.cpp)
target_link_libraries(raster PRIVATE resvgcpp::tiny-skia)
```

```cpp
#include "tiny-skia/src/pixmap.hpp"
#include "tiny-skia/src/painter.hpp"
#include "tiny-skia-path/src/rect.hpp"

auto pixmap = tiny_skia::Pixmap::new_(64, 64);
tiny_skia::Paint paint;
paint.set_color_rgba8(0x20, 0x60, 0xC0, 0xFF);
auto rect = tiny_skia_path::Rect::from_xywh(0, 0, 64, 64);
pixmap->as_mut().fill_path(tiny_skia_path::PathBuilder::from_rect(*rect), paint,
                           tiny_skia::FillRule::Winding,
                           tiny_skia_path::Transform::identity(), nullptr);
```

### C

The C API is a drop-in replacement for the upstream `resvg.h`.

```cmake
find_package(resvgcpp REQUIRED)

add_executable(app main.c)
target_link_libraries(app PRIVATE resvgcpp::resvgcpp)
```

```c
#include <resvgcpp/resvg.h>

resvg_options *opt = resvg_options_create();
resvg_options_load_system_fonts(opt);

resvg_render_tree *tree = NULL;
resvg_error err = resvg_parse_tree_from_file("image.svg", opt, &tree);
/* ... resvg_render(tree, transform, width, height, pixmap) ... */
```

### Dynamic styling

One document can be rendered with different CSS without being parsed again, in
the spirit of lunasvg's `Document::applyStyleSheet`. This is an extension over
the Rust C API, which only styles at parse time (`resvg_options_set_stylesheet`).

```c
resvg_render_tree *tree = NULL;
resvg_parse_tree_from_data(svg, svg_len, opt, &tree);

resvg_tree_apply_stylesheet(tree, summer_css);
resvg_render(tree, resvg_transform_identity(), w, h, summer_pixels);

resvg_tree_apply_stylesheet(tree, winter_css);
resvg_render(tree, resvg_transform_identity(), w, h, winter_pixels);

resvg_tree_apply_stylesheet(tree, "");   /* back to the original document */
```

Each call **adds** a stylesheet. A later sheet overrides an earlier one at equal
specificity, so the two renders differ; `!important` and specificity are honoured
exactly as during a normal parse, and an inline `style` attribute still wins over
a plain rule. An empty string clears everything applied so far.

From C++ the same is available on the parsed tree:

```cpp
#include "usvg/src/tree/mod.hpp"

usvg::Tree tree = *usvg::Tree::from_str(svg_text, options);
tree.apply_style_sheet(".sky { fill: #4A90E2; }");
```

It re-runs the normal parse with the accumulated sheets injected as
`Options::style_sheet`, so every CSS feature a `<style>` element already supports
applies; the cost is one parse per call (about 1 ms for a small document). It
returns `false` for trees that were not parsed from bytes, and leaves the tree
untouched when the restyled document fails to parse.

### Command-line tool: `svg2png`

Optional, and off by default so that a consumer that only links the library does
not need zlib or an install step for the tool:

```sh
cmake -S resvgcpp -B build -DRESVGCPP_BUILD_TOOLS=ON -DRESVGCPP_INSTALL_TOOLS=ON
```

It builds `svg2png`, a small front end over the C API:

```sh
svg2png in.svg                       # -> in.png
svg2png in.svg out.png
svg2png in.svg out.png -w 512        # height follows the aspect ratio
svg2png in.svg out.png -w 512 -h 256 # exact size
svg2png in.svg out.png --style theme.css
svg2png --dir art/ --out png/ --style theme.css
svg2png --dir art/ --out png/ --recursive --style theme.css
```

`--style` restyles each document with `resvg_tree_apply_stylesheet`;
`--style-at-parse` uses the upstream `resvg_options_set_stylesheet` instead. The
two agree unless a document has its own `<style>` with a rule of equal
specificity, in which case the document wins in both. `--fonts <dir>` loads the
font files in a directory, `--system-fonts` adds the system ones, and
`--serif`/`--sans-serif`/`--cursive`/`--fantasy`/`--monospace` pin the family
mapping for reproducible output.

For a directory, the relative layout is preserved under `--out`, and
`.svg`/`.svgz` files are picked up. Image size comes from the document unless
`-w`/`-h` override it.

### Installing

```sh
cmake --install build --prefix /usr/local
```

installs the libraries, the full header tree, and a CMake package config so
`find_package(resvgcpp)` works from other projects.

```
<prefix>/
  bin/                        DLLs on Windows
  lib/                        static or shared libraries
  lib/cmake/resvgcpp/         resvgcppConfig.cmake, resvgcppTargets.cmake
  include/resvgcpp/resvg.h    the public C header
  include/resvgcpp/<crate>/src/   one mirrored tree per ported crate
  share/doc/resvgcpp/         README, CHANGELOG, licences
```

The mirrored layout matters: 17 crates provide a `src/lib.hpp` and 15 a
`src/mod.hpp`, so a flat include directory would either collide or lose files.
Keeping `<crate>/src/` also makes the `../../sibling/src/x.hpp` includes resolve
exactly as they do in the source tree.

## Project layout

```
resvgcpp/
  CMakeLists.txt        top-level build, options, install rules
  cmake/                package config template
  CHANGELOG.md
  LICENSE-MIT, LICENSE-APACHE
  <crate>/              one directory per ported Rust crate
    src/                the ported sources (also the public headers)
  resvg/
    include/resvgcpp/   the public C header
    src/                the renderer and the C API implementation
```

The directory names and the file names inside them mirror the Rust crates and
modules one-to-one, so `usvg/src/parser/text.cpp` is the port of the Rust crate's
`usvg/src/parser/text.rs`.

## Documentation

| Document | Contents |
|---|---|
| `README.md` | This file: build, install, and using the libraries |
| `CHANGELOG.md` | Release history |
| `MODULES.md` | Per-crate detail: what was ported, what is linked, what is stubbed |
| `STRUCTURE.md` | Build graph, targets, include layout, install tree |
| `AGENTS.md` | Rules for contributing to the port |
| `PORTING_STATUS.md` | Per-module verification notes |
| `PORTING_PLAN.md` | Roadmap of what remains linked rather than ported |

## Licence

The ported code derives from MIT/Apache-2.0 licensed Rust crates; this project is
dual-licensed under the same terms. See `LICENSE-MIT` and `LICENSE-APACHE`.
