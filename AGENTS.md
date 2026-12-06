# Working on resvgcpp

`resvgcpp` is a source-faithful **C++20 port of [resvg](https://github.com/linebender/resvg)**
and of the Rust crates it depends on. The reference Rust sources are *not* in
this repository: the port was produced in a separate workspace that pins every
baseline to an upstream commit or crates.io checksum.

## The one rule that matters

**A port must behave exactly like the Rust original.** Not "roughly", not "well
enough": the same pixels, the same error codes, the same arithmetic. When in
doubt, read the Rust source and reproduce its control flow literally, including
integer overflow and float rounding.

Concretely:

* Keep the Rust structure. One `.rs` file maps to one `.cpp` (and `.hpp` when it
  had a public surface), with the same directory path under `<crate>/src/`.
* Keep the Rust names. Methods, free functions and locals should match; only
  C++-mandated deviations get a suffix (`new` → `new_`). Note any other deviation
  in a comment at the point of use.
* Reproduce the arithmetic, not just the formula. Order of operations matters:
  `n / 255.0` and `n * (1.0 / 255.0)` differ in the last bit for half the byte
  values, and `f32::to_degrees` multiplies by a specific constant rather than
  computing `180/π` at runtime.
* Don't "fix" upstream quirks. If the Rust code has an odd branch, keep it, and
  leave a comment saying why it exists.

## Include style

Headers are included with the crate prefix:

```cpp
#include "usvg/src/tree/mod.hpp"
#include "tiny-skia/src/pixmap.hpp"
```

Two crates both ship a `path.hpp` and 17 ship a `lib.hpp`, so a bare
`#include "path.hpp"` can silently pick the wrong file. Relative `../../other-crate/src/x.hpp`
is also correct and relies on the mirrored install layout — keep that shape.

Never put a crate's `src/` directory itself on the include path; it would shadow
the same-named headers of other crates.

## Adding a crate

1. Add `<crate>/src/…` mirroring the Rust tree, plus a `<crate>/CMakeLists.txt`
   with a library target named after the crate.
2. Add `<crate>` to the `add_subdirectory` list and to both `foreach` loops in
   the install section of the top-level `CMakeLists.txt` (targets and headers).
3. Give the target the same public include treatment as its siblings:
   a `BUILD_INTERFACE` on its `src/`, and `INSTALL_INTERFACE` entries for both
   `${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp` and
   `${CMAKE_INSTALL_INCLUDEDIR}/resvgcpp/<crate>/src`.
4. Describe it in `MODULES.md`.

## Building

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

Requirements: CMake ≥ 3.20, a C++20 compiler, pkg-config with HarfBuzz, and
zlib. On Windows the project is developed against MSYS2 UCRT64.

Two options matter:

| Variable | Default | Effect |
|---|---|---|
| `RESVGCPP_LIBRARY_TYPE` | `STATIC` | Type of the `resvgcpp` library: `STATIC`, `SHARED`, `MODULE` |
| `BUILD_SHARED_LIBS` | `OFF` | Type of the internal ported libraries |

## Verification

A change is only done when the output is unchanged. The porting workspace has the
machinery for that: it builds the original Rust `resvg` C API from the pinned
sources and compares the resulting images against this port **pixel by pixel at
tolerance 0** over ~1700 SVG documents, plus a W3C corpus.

If you change anything that affects rendering and cannot run that comparison,
say so explicitly rather than claiming parity.

## Licence

Dual-licensed MIT / Apache-2.0, matching the upstream crates. New files should
carry the same licence.
