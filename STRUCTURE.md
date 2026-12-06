# Project structure

## Directory layout

```
resvgcpp/
  CMakeLists.txt            top-level build: options, subdirectories, install
  cmake/
    resvgcppConfig.cmake.in CMake package config template (find_package support)
  README.md                 overview and usage
  AGENTS.md                 (at the repo root) porting and maintenance rules
  DOCS/                     this documentation set
  MODULES.md                per-crate reference

  tiny-skia-path/           one directory per ported Rust crate
  tiny-skia/
  svgtypes/
  roxmltree/
  simplecss/
  filtra_types/
  filtra_core/
  filtra_kernels/
  filtra/
  data-url/
  imagesize/
  fontdb/
  read-fonts/
  unicode-vo/
  unicode-script/
  unicode-bidi/
  kurbo/
  harfrust/
  skrifa/
  zune-jpeg/
  usvg/
  third_party/              vendored stb_image
  resvg/
    include/resvgcpp/       public C header (resvg.h)
    src/                    renderer + C API implementation
  CHANGELOG.md, LICENSE-*, AGENTS.md
```

Each module directory has the same internal shape:

```
<crate>/
  CMakeLists.txt            one library target named after the crate
  src/                      the ported sources (and the headers, same tree)
```

`<crate>/src/x.cpp` ports the crate's `<crate>/src/x.rs`. Directories and file
names are kept identical so the mapping is mechanical.

## Build graph

The dependency graph is the one from the Rust workspace:

```
svgtypes ─┐
tiny-skia-path ─┤
tiny-skia ──────┤
filtra_types ───┤
filtra_core ────┼─> filtra ─┐
filtra_kernels ─┘           │
                            ├─> usvg ─> resvgcpp
read-fonts ─> skrifa ───────┤
fontdb ─────────────────────┤
harfrust (system HarfBuzz) ─┤
kurbo ──────────────────────┤
unicode-bidi/-script/-vo ───┤
roxmltree, simplecss ───────┤
data-url, imagesize ────────┤
zune-jpeg ──────────────────┤
third_party (stb_image) ────┘
```

CMake target names match the directory names, with the one exception that the
public target is `resvgcpp` (aliased `resvgcpp::resvgcpp`) while its directory is
`resvg/`, because that is the Rust crate name.

## Targets

| Target | Type | Notes |
|---|---|---|
| `<crate>` (22 targets) | library | follows `BUILD_SHARED_LIBS` |
| `resvgcpp` | library | follows `RESVGCPP_LIBRARY_TYPE`, alias `resvgcpp::resvgcpp` |
| `<harness>` in `test/cpp` | executable | workspace only: one per equivalence harness |

## Include layout

There is no separate `include/` tree for the ported modules: the source tree is
the header tree, exactly as in Rust. Headers are included with their crate
prefix:

```cpp
#include "usvg/src/tree/mod.hpp"
#include "tiny-skia/src/pixmap.hpp"
#include "resvg/src/render.hpp"
```

That prefix matters. `tiny-skia-path/src/path.hpp` and `resvg/src/path.hpp` have
the same basename, so the crate prefix is what disambiguates them; adding a
module's `src/` to the include path directly would shadow the other one.

The one public include directory is `resvg/include/`, which exposes the C header
as `<resvgcpp/resvg.h>`.

## CMake variables

| Variable | Default | Effect |
|---|---|---|
| `BUILD_SHARED_LIBS` | `OFF` | Type of the internal dependency libraries |
| `RESVGCPP_LIBRARY_TYPE` | `STATIC` | Type of `resvgcpp` (`STATIC`, `SHARED`, `MODULE`) |
| `RESVGCPP_BUILD_TESTS` | `ON` | Workspace build only: add the test tree |
| `RESVGCPP_INSTALL` | `ON` | Emit install and export rules |

`CMAKE_POSITION_INDEPENDENT_CODE` is forced `ON` so the same objects can feed
either library type.

## Install tree

```
<prefix>/
  bin/                       DLLs on Windows
  lib/                       static or shared libraries
  lib/cmake/resvgcpp/        resvgcppConfig.cmake, resvgcppTargets.cmake
  include/resvgcpp/resvg.h   the public C header
  include/resvgcpp/<crate>/src/   one mirrored header tree per ported crate
  share/doc/resvgcpp/        README, CHANGELOG, licences
```

`find_package(resvgcpp)` then provides `resvgcpp::resvgcpp` plus one target per
ported crate, all exported from the same targets file.

Headers are installed **mirrored**, not flattened: `<crate>/src/?` keeps the
directory depth the sources expect, so `#include "<crate>/src/x.hpp"` and
`#include "../../other/src/x.hpp"` both resolve after installation. This is also
what prevents the same-named headers from colliding: 17 crates ship a
`src/lib.hpp`, 15 a `src/mod.hpp`, and 5 a `src/path.hpp`.

`resvgcppConfig.cmake.in` calls `pkg_check_modules(HARFBUZZ)` because the port
links the system HarfBuzz; that is the only external runtime dependency.

## Tests

The tests are **not** part of this repository. They live in the porting workspace,
next to it, because the end-to-end comparison needs the Rust reference renderer
and the SVG corpora. The workspace root has its own `CMakeLists.txt`:

```cmake
project(port LANGUAGES CXX)
add_subdirectory(resvgcpp)
if(RESVGCPP_BUILD_TESTS)
  add_subdirectory(test/cpp)
endif()
```

so `cmake -S . -B build` from the workspace builds library plus tests, while
`cmake -S resvgcpp -B build` inside this tree builds the libraries alone.

`test/cpp/CMakeLists.txt` uses `RESVGCPP_SOURCE_DIR` (derived from its own
location, overridable) to point at this tree; `${CMAKE_SOURCE_DIR}` is the
workspace root there, not the library root.
