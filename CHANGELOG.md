# Changelog

All notable changes to resvgcpp are recorded here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project aims
at [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

The porting process itself (Rust baselines, per-module status, comparison with the
reference renderer) is tracked in the private porting workspace; this file only
records what a consumer of the library sees.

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
