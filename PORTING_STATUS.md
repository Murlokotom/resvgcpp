<!-- This document is part of the porting process and is kept for
     provenance. It refers to files in the private porting workspace
     (Rust baselines, test harnesses) that are not part of this
     repository. -->

# resvgcpp Porting Status

## Session 2026-12-09 (harfrust AAT engine: `trak`, `kern`, `kerx`, `morx`, `mort`)

**Status: the AAT engine is ported.** Every applicator is now a real planner
decision that runs from the shaping pipeline in upstream's order.

| Piece | Location | Status |
|---|---|---|
| State tables (legacy + extended) | `read-fonts/src/tables/aat.hpp` | Ported, `harfrust_aat_state_test` |
| `Lookup` (formats 0/2/4/6/8/10) | `read-fonts/src/tables/aat.hpp` | Ported, record offsets corrected |
| Shared context, safe-to-break | `harfrust/src/aat/common.{hpp,cpp}` | Ported |
| `trak` | `harfrust/src/aat/trak.{hpp,cpp}` | Ported, `harfrust_trak_test` |
| `kern` (formats 0/1/2/3) | `harfrust/src/aat/kern.{hpp,cpp}` | Ported, `harfrust_kern_test` |
| `kerx` (formats 0/1/2/4/6) | `harfrust/src/aat/kerx.{hpp,cpp}` | Ported, `harfrust_kerx_test` |
| `morx` (0/1/2/4/5 + `compile_flags`) | `harfrust/src/aat/morx.{hpp,cpp}` | Ported, `harfrust_morx_test` |
| `mort` (0/1/2/4/5 + `compile_flags`) | `harfrust/src/aat/morx.{hpp,cpp}`, `read-fonts/src/tables/mort.hpp` | Ported, `harfrust_mort_test` |
| `DUMBER_SHAPER` selection | `harfrust/src/planner.cpp` | Ported, `harfrust_mort_test` |
| `remove_deleted_glyphs` | `harfrust/src/aat/layout.cpp` | Ported |

Real bugs found and fixed while doing this (each changed behaviour, not just
style):

- The three reserved AAT state classes are `0/1/2`, not `0xFFFF/0x1FF/0x1FE`.
  Every state machine clamped an out-of-range class to a column past its own
  state array, and never probed an end-of-text transition.
- The legacy state array is one **byte** per cell (not `u16`), and its entry
  offsets are already byte offsets (not indices).
- `Lookup` formats 2/4/6 have a **12-byte** header; records start at +12, and
  `segment_first`/`segment_last` were both reading the first u16.
- `kerx` format 2 skips `rowWidth` as a `u32`; its reader didn't exist at all for
  format 0 or 6.
- `Buffer::make_room_for` under-sized the separate output array.
- `Buffer::move_to` was missing the whole rewind half (`shift_forward`).

**AAT has a real corpus now.** None of the pinned fonts carries an AAT table, so
five fonts already on the machine (`arial`, `verdana`, `pala`, `tahoma`,
`monbaiti`) are referenced from `test/svg/aat-corpus.json` and compared against
the crate by `test/rust/harfrust_dump/aat_corpus.py`. They are **5/5
byte-identical**; the comparison is what found the `kern` cursor bug and the
GPOS-extension mis-dispatch. The 17 corpus fonts also stay at 17/17 on
`harfrust_dump`.

No AAT table, subtable kind or shaper clone is unported. **`mort`** is ported
(`harfrust_mort_test`) on the legacy state table, so a `mort`-only font
substitutes like the reference, and **`DUMBER_SHAPER`** is selected when an AAT
table runs with a non-default shaper, as upstream does (HarfBuzz issue 1528).

The five-font AAT corpus is compared against the crate directly; the table
readers and each engine also have a hand-built-table unit test
(`harfrust_{mort,morx,kerx,kern,trak}_test`).

Corpus parity after the AAT work: **1679/1679 at tolerance 0** for both shaping
backends, `harfrust_dump` 17/17, AAT five-font corpus 5/5.

Last updated: 2026-12-09 (**`mort` and `DUMBER_SHAPER` close the last AAT gaps**;
whole corpus pixel-identical at tol=0 for HARFBUZZ and PORTED)

## Rules Snapshot
- 1 Rust file -> 1 C++20 module, matching names where possible.
- Keep Rust source commented in `.cpp` until verified.
- Do not modify anything under `rust-libs/` (git clones of upstream baselines: `resvg`, `tiny-skia` (crate in repo root, `path/` submodule = tiny-skia-path), `roxmltree-0.21.1`, `simplecss-0.2.2`, `resvg-test-suite`).
- Build: MSYS2 UCRT64, Ninja, C++20, Debug.

## Build Status
- `resvgcpp` Debug build: **PASSING** (after real C++ `lowp` stage implementations + blitter `memset2d`/`blit_mask` port; blend smoke tests green).

## Toolchain (verified 2026-12-03)
- MSYS2 UCRT64: `cmake 4.5.1`, `ninja 1.13.2`, `g++ 16.2.0`, `clang++/clangd/clang-tidy/clang-format 23.1.5`,
  `gdb 18.1` (libstdc++ pretty-printers present), `python 3.14.10`.
- **Speaker directive**: stay on **Debug** until the end; Release build is the last step.
- Full clean Debug rebuild is ~20 s and incremental single-TU + link is ~6 s, so no compiler cache is needed.
- `oxipng 10.2.1` installed (`pacman -S mingw-w64-ucrt-x86_64-oxipng`) for reference-image compression
  (`oxipng -o max --strip safe <file>`, per `rust-libs/filtra/AGENTS.md`).
- A9 text stack available: `freetype 2.15.0` (`include/freetype2/ft2build.h`) and
  `harfbuzz 15.2.0` (`include/harfbuzz/hb.h`), both discoverable via `pkg-config`.
- **Sanitizers are not available in UCRT64**: `-fsanitize=address|undefined` fails to link and the
  `mingw-w64-ucrt-x86_64-compiler-rt` package ships no ASan/UBSan runtimes (only `builtins`/`fuzzer`/`profile`).
  ASan/UBSan exist only in the CLANG64 environment. Offered substitute, confirmed working:
  build a second Debug dir with `-D_GLIBCXX_DEBUG -D_GLIBCXX_ASSERTIONS` (all 177 TUs compile, catches OOB).

## tiny-skia-path

| Rust | C++ | Status | Notes |
|---|---|---:|---|
| `scalar.rs` | `scalar.hpp` | Ported/builds | Not verified |
| `floating_point.rs` | `floating_point.hpp` | Ported/builds | Extended NormalizedF32 helpers |
| `f32x2_t.rs` | `f32x2_t.hpp` | Ported/builds | `new` -> `new_` |
| `f32x4_t.rs` | `f32x4_t.hpp` | Ported/builds | Not verified |
| `lib.rs` (basics) | `lib.hpp` | Partial | Point/LengthU32 basics |
| `transform.rs` | `transform.hpp/.cpp` | Ported/builds | Not verified |
| `size.rs` | `size.hpp` | Ported/builds | Not verified |
| `rect.rs` | `rect.hpp/.cpp` | Ported/builds | Not verified |
| `path.rs` | `path.hpp/.cpp` | Ported/builds | Path fields/accessors adapted; `Path_clear` free fn |
| `path_builder.rs` | `path_builder.hpp/.cpp` | Ported/builds | Not verified |
| `path_geometry.rs` | `path_geometry.hpp/.cpp` | Ported/builds | Not verified |
| `dash.rs` | `dash.hpp/.cpp` | Ported/builds | Not verified |
| `stroker.rs` | `stroker.hpp/.cpp` | Ported/builds | Large; not verified |

Tests ported/passing: `stroker_tests.cpp`, `dash_tests.cpp`, `path_geometry_tests.cpp`.

## tiny-skia

| Rust | C++ | Status | Notes |
|---|---|---:|---|
| `math.rs` | `math.hpp` | Ported/builds | Not verified |
| `fixed_point.rs` | `fixed_point.hpp` | Ported/builds | Not verified |
| `geom.rs` | `geom.hpp` | Ported/builds | Not verified |
| `blend_mode.rs` | `blend_mode.hpp` | Ported/builds | Not verified |
| `color.rs` | `color.hpp/.cpp` | Ported/builds | Not verified |
| `alpha_runs.rs` | `alpha_runs.hpp/.cpp` | Ported/builds | Not verified |
| `blitter.rs` | `blitter.hpp/.cpp` | Ported/builds | Trait -> virtual base; BlitterMask |
| `edge.rs` | `edge.hpp/.cpp` | Ported/builds | Index-based prev/next for scan |
| `edge_builder.rs` | `edge_builder.hpp/.cpp` | Ported/builds | Not verified |
| `edge_clipper.rs` | `edge_clipper.hpp/.cpp` | Ported/builds | ClippedEdges uses std::vector; not verified |
| `line_clipper.rs` | `line_clipper.hpp/.cpp` | Ported/builds | Not verified |
| `path_geometry.rs` | `path_geometry.hpp/.cpp` | Ported/builds | Uses path64 |
| `path64/*` | `path64/*` | Ported/builds | point64/mod/quad64/cubic64/line_cubic_intersections |
| `scan/mod.rs` | `scan/mod.hpp/.cpp` | Partial | fill_rect/fill_rect_aa |
| `scan/path.rs` | `scan/path.hpp/.cpp` | Ported/builds | Non-AA fill path; not verified |
| `scan/path_aa.rs` | `scan/path_aa.hpp/.cpp` | Ported/builds | SuperBlitter AA fill; not verified |
| `scan/hairline.rs` | `scan/hairline.hpp/.cpp` | Ported/builds | Non-AA hairline stroke; not verified |
| `scan/hairline_aa.rs` | `scan/hairline_aa.hpp/.cpp` | Ported/builds | AA hairline/fill_rect/stroke; not verified |
| `mask.rs` | `mask.hpp/.cpp` | Partial | fill_path/intersect_path wired via scan path/path_aa; no tiling/DrawTiler/pipeline blitter |
| `pixmap.rs` | `pixmap.hpp/.cpp` | Partial | Core buffers; PNG/paint/pipeline APIs TODO |
| `painter.rs` | `painter.hpp/.cpp` | Partial | Paint/FillRule + fill_rect/fill_path/stroke_path with DrawTiler tiled rendering (large pixmaps), hairline stroke, treat_as_hairline, apply_mask, draw_pixmap (Nearest/Bilinear/Bicubic via Pattern) |
| `pipeline/mod.rs` | `pipeline/mod.hpp/.cpp`, `pipeline/stage.hpp`, `pipeline/contexts.hpp` | Partial | Stage/contexts/builder/compile/run; stage dispatch partial |
| `pipeline/blitter.rs` | `pipeline/blitter.hpp/.cpp` | Ported/builds | RasterPipelineBlitter; memset2d/blit_mask TODO; not verified |
| `pipeline/highp.rs` | `pipeline/highp.hpp/.cpp` | Partial | core stages + blend/composite/HSL + bicubic + gamma (2/22/sRGB) + gradient/evenly_spaced_2_stop/xy_to_unit_angle/xy_to_radius ported from Rust; 2pt-conical stages ported; remaining lowp/edge cases TODO |
| `pipeline/lowp.rs` | `pipeline/lowp.hpp/.cpp` | Partial | Real stage implementations ported: move/premult/uniform/load-store/blend/source_over_rgba, mask/scale/lerp u8/1float, seed_shader, transform, pad_x1/reflect_x1/repeat_x1, gradient, evenly_spaced_2_stop_gradient, xy_to_radius; stage table + tail programs wired. Verified via blend smoke tests. Remaining lowp stages TODO (gather, bicubic/bilinear lowp variants, 2pt conical, apply_vector_mask, etc.) |
| `shaders/mod.rs` | `shaders/mod.hpp/.cpp` | Ported/builds | `SpreadMode`, `Shader` (SolidColor/Linear/Radial/Sweep/Pattern kind tags), `is_opaque`, `push_stages`, `transform`, `apply_opacity` (Rust `g.base.apply_opacity`) |
| `shaders/gradient.rs` | `shaders/gradient.hpp/.cpp` | Ported/builds | `DEGENERATE_THRESHOLD`, `GradientStop::new`, `Gradient::new` (dummy first/last stops, monotonic clamp, uniform-step detection), `push_stages` (2-stop vs general `GradientCtx`, PadX1 only when uniform), `apply_opacity` |
| `shaders/linear_gradient.rs` | `shaders/linear_gradient.hpp/.cpp` | Ported/builds | `LinearGradient::new` (degenerate Pad/Reflect/Repeat fallbacks), `points_to_unit_ts`, `ts_from_sin_cos_at`, `average_gradient_color` (f32x4); verified by `gradients_png_test`/`gamma_png_test` |
| `shaders/radial_gradient.rs` | `shaders/radial_gradient.hpp/.cpp` | Ported/builds | `RadialGradient::new` (all degenerate pad/zero-start-radius paths), `new_radial_unchecked`, `FocalData`, `GradientType` (tag+payloads), `create`, `map_to_unit_x`, `ts_from_poly_to_poly`, `from_poly2`, `push_stages` (radial/strip/focal stage chains); `gradients_png_test` passes |
| `shaders/sweep_gradient.rs` | `shaders/sweep_gradient.hpp/.cpp` | Ported/builds | `SweepGradient::new` (degenerate pad hard-stop, full-circle -> Pad), `push_stages` (`XYToUnitAngle`, concentric scale/bias); `gradients_png_test` passes |
| `shaders/pattern.rs` | `shaders/pattern.hpp/.cpp` | Ported/builds | `Pattern`/`PixmapPaint`/`FilterQuality`, filter-quality stage selection, opacity; `pattern_png_test` passes |
| `lib.rs` | `lib.hpp` | Partial | Aliases/re-exports; temporary include strategy |

## svgtypes

| Rust File | C++ Module | Status | Notes |
|-----------|------------|--------|-------|
| `error.rs` | `error.hpp/.cpp` | Partial | Error enum, to_string, Result<T>/Result<void> helper (C++ deviation) |
| `stream.rs` | `stream.hpp/.cpp` | Partial | Core Stream, ByteExt, UTF-8 ident parsing, quoted string, consume/skip/slice, number_or_percent/list_separator; parse_number/list_number declared here but impl in number.cpp |
| `number.rs` | `number.hpp/.cpp` | Partial | Number/NumberListParser, Stream::parse_number/parse_list_number; smoke test PASS |
| `length.rs` | `length.hpp/.cpp` | Partial | Length/LengthUnit/LengthListParser, parse_length/parse_list_length, length_from_str; smoke test PASS |
| `angle.rs` | `angle.hpp/.cpp` | Partial | Angle/AngleUnit, parse_angle/parse_list_angle, angle_from_str, to_degrees; smoke test PASS |
| `color.rs` | `color.hpp/.cpp` | Partial | Color, parse_color (hex/rgb/rgba/hsl/hsla/hwb/named), color_from_str; smoke test PASS |
| `colors.rs` | `colors.hpp/.cpp` | Partial | Named color lookup table (static map, behavior-equivalent to PHF); 148 colors |
| `viewbox.rs` | `viewbox.hpp/.cpp` | Partial | ViewBox/ViewBoxError, viewbox_from_str; smoke test PASS |
| `aspect_ratio.rs` | `aspect_ratio.hpp/.cpp` | Partial | AspectRatio/Align, from_str; smoke test PASS |
| `points.rs` | `points.hpp/.cpp` | Partial | PointsParser iterator; smoke test PASS |
| `paint_order.rs` | `paint_order.hpp/.cpp` | Partial | PaintOrder/PaintOrderKind, from_str (never errors); smoke test PASS |
| `funciri.rs` | `funciri.hpp/.cpp` | Partial | IRI/FuncIRI, Stream::parse_iri/parse_func_iri; smoke test PASS |
| `enable_background.rs` | `enable_background.hpp/.cpp` | Partial | EnableBackground enum+parse; smoke test PASS |
| `directional_position.rs` | `directional_position.hpp/.cpp` | Partial | DirectionalPosition, Stream::parse_directional_position, to Length; smoke test PASS |
| `paint.rs` | `paint.hpp/.cpp` | Partial | Paint/PaintFallback/paint_from_str; smoke test PASS |
| `transform.rs` | `transform.hpp/.cpp` | Partial | Transform, TransformListParser/Token, transform_from_str; smoke test PASS. Note: header name collides with tiny-skia-path/transform.hpp - test CMake uses per-target include order workaround. |
| `transform_origin.rs` | `transform_origin.hpp/.cpp` | Partial | TransformOrigin/TransformOriginError, from_str; smoke test PASS |
| `font.rs` | `font.hpp/.cpp` | Partial | FontFamily, parse_font_families, FontShorthand::from_str; smoke test PASS |
| `path.rs` | `path.hpp/.cpp` | Partial | PathSegment, PathParser, SimplePathSegment, SimplifyingPathParser; arc-to-cubic ported from kurbo logic (C++ deviation: inline, no kurbo dep); smoke test PASS |
| `filter_functions.rs` | `filter_functions.hpp/.cpp` | Partial | FilterValue, FilterValueListParser, FilterValueListParserError; drop-shadow/color/angle/length parsing; smoke tests PASS. C++ deviation: Angle has no None unit, parse_filter_angle reimplemented per Rust filter_functions rules. |
| other svgtypes modules | - | Not started | lib.rs |

## roxmltree (in-tree dependency, no external deps)

| Rust (roxmltree 0.21.1) | C++ | Status | Notes |
|---|---|---:|---|
| `lib.rs` / `parse.rs` / `tokenizer.rs` | `roxmltree/src/lib.hpp/.cpp`, `parse.hpp/.cpp`, `tokenizer.hpp/.cpp` | Partial/Stub | Pragmatic in-tree C++20 port with no external deps. Implements basic DOM parse, Node traversal, attributes, tag names, text/comments/PI, namespace storage, TextPos/Error/ParsingOptions scaffolding. Bugfix: xmlns URI stored as owned (no dangling borrow). Not full roxmltree 0.21.1 behavior parity (DTD/entities/normalization/full namespace resolution/positions/all error kinds incomplete). Smoke test `roxmltree_smoke_test.cpp` PASS. |

## simplecss (in-tree dependency, no external deps)

| Rust (simplecss 0.2.2) | C++ | Status | Notes |
|---|---|---:|---|
| `lib.rs` / `selector.rs` / `stream.rs` | `simplecss/src/lib.hpp/.cpp`, `selector.cpp`, `stream.hpp/.cpp` | Verified | Full port of every tokenizer token, the `Element` trait, `Selector` matching, `specificity()` and the stylesheet driver (`consume_statement` / `consume_at_rule` / `consume_rule_set` / `consume_declarations` / `parse_more`). The earlier hand-rolled approximation silently *ignored* unsupported pseudo-classes; the real parser drops the whole selector, which is what the W3C corpus exercises. Verified on 271 W3C SVG WG cases plus the 1676-case resvg corpus. |

## usvg

| Rust | C++ | Status | Notes |
|---|---|---:|---|
| `tree/geom.rs` | `usvg/src/tree/geom.hpp/.cpp` | Partial | ViewBox::to_transform, BBox, aligned_pos, approx_zero_ulps helpers; smoke/build PASS, not Rust-test verified |
| `tree/mod.rs` | `usvg/src/tree/mod.hpp/.cpp` | Partial | Core enums/structs scaffold (Color/Paint/Fill/Stroke/Gradient/Pattern/ClipPath/Mask/Group/Path/Image/Tree, Node variant, Stroke::to_tiny_skia, Group::should_isolate, Path::new_simple, Tree paint-server/clip/mask/filter vectors + collect_paint_servers with subroot walk, Group::collect_clip_paths/collect_masks/collect_filters dedup by shared_ptr identity); bounding boxes ported: Path/Group bounding_box/abs_bounding_box/stroke_bounding_box/abs_stroke_bounding_box, `GroupBoundingBoxes` cache (OnceLock analogue, eager fill + `*_computed` empty slots), Group::node_*_bounding_box dispatchers (Image done, Text TODO), `ImageKind::actual_size`, `Image::bounding_box/abs_bounding_box/subroots`, `Group::empty`/`ClipPath::empty`, node_to_parent_coordinates, union_of_children, Node::subroots (Group/Path/Image; Text TODO), Path::subroots, calculate_stroke_bbox. Text/Other bbox semantics TODO |
| `tree/text.rs` | `usvg/src/tree/text.hpp/.cpp` | Stub/Partial | Core text enums/structs scaffolded (Font/FontStyle/Stretch/Variation, Dominant/AlignmentBaseline, BaselineShift, TextSpan/Chunk/Path/Flow/Text, WritingMode, decorations); layout/parser/writer semantics TODO |
| `tree/filter.rs` | `usvg/src/tree/filter.hpp/.cpp` | Partial | Filter wrapper with id/rect; Deref-like API and full filter semantics TBD |
| `parser/svgtree/names.rs` | `usvg/src/parser/svgtree/names.hpp/.cpp` | Partial | EId/AId lookups and helper methods; smoke/build PASS |
| `parser/svgtree/mod.rs` | `usvg/src/parser/svgtree/mod.hpp/.cpp` | Verified | Document/Node/Attribute/Descendants data structures and accessors; HrefIter; `ancestors()` self-inclusive. `attribute` now also implements the Rust `is_possible_none` rule (the `none`-initial attributes resolve to `None`), and `find_attribute` follows the Rust split: inheritable properties walk the ancestors, non-inheritable ones only look at the node and its direct parent. |
| `parser/svgtree/parse.rs` | `usvg/src/parser/svgtree/parse.hpp/.cpp` | Partial | Basic roxmltree->svgtree parse: elements/text/attrs/id links, `<style>` collection + simplecss rule application, `style` attr declarations, !important precedence (basic), basic non-inheritable-aware `find_attribute`. `use` href resolution ported: parse_children_depth/parse_element_node(ignore_ids)/parse_use_element/parse_linked_element/resolve_href (unprefixed `href` wins over `xlink:href`; DEFAULT_MAX_DEPTH=1024). Missing: full CSS specificity cascade ordering, full inheritance/postprocessing/text prep/href/IRI/entity/error parity. Rust source commented in cpp; smoke test PASS |
| `parser/svgtree/text.rs` | `usvg/src/parser/svgtree/text.hpp/.cpp` | Stub | Skeleton only; text prep TODO |
| `parser/options.rs` | `usvg/src/parser/options.hpp/.cpp` | Partial | Options/defaults/get_abs_path + `ImageHrefResolver` (`make_default()` = data/string resolvers); rendering enums deduped with tree; no font resolver/features yet; Rust source commented in cpp |
| `parser/units.rs` | `usvg/src/parser/units.hpp/.cpp` | Partial | Real port: convert_length (all units, percent per-aid view_box bases), convert_user_length, convert_list, resolve_font_size (ancestors walk incl. named sizes; fixed loop bound to include the node itself matching Rust `rev().skip(1)`), convert_named_font_size; Rust source commented in cpp. Not yet Rust-test verified |
| `parser/mod.rs` | `usvg/src/parser/mod.hpp/.cpp` | Partial/Stub | Error/ErrorKind + Tree::from_str/from_data/`from_data_nested` (nested SVG clears `resources_dir`, forwards `resolve_data`, never resolves external hrefs); Rust source commented in cpp |
| `parser/shapes.rs` | `usvg/src/parser/shapes.hpp/.cpp` | Partial | convert dispatch (rect/circle/ellipse/line/polyline/polygon/path), convert_path_data (SimplifyingPathParser), rounded-rect arcs + ellipse arcs via arc_from_svg_arc/arc_to_cubic_beziers (kurbo port), resolve_rx_ry, path_length (adaptive subdivision arclen, C++ deviation: own arclen impl instead of kurbo), author_path_length; Rust source commented in cpp |
| `parser/converter.rs` | `usvg/src/parser/converter.hpp/.cpp` | Partial | Shared State struct + Cache (paint/clip/mask/filter maps, gen_*_id collision-checked id generation); resolve_svg_size (percent/aspect-ratio/viewBox), convert_doc (viewBox mapping via ViewBox::to_transform, background_color rect path, update_paint_servers + collect_paint_servers + collect_clip_paths/masks/filters wiring), convert_element/children/group (opacity/blend/isolate/id, clip-path resolution before `required` check), convert_path_node (visibility/rendering/paint-order + style module with has_bbox, ContextElement::PathNode process_paint calls, marker conversion), convert_clip_path_elements(+_impl: graphic filter, visibility, use TODO). TODO: use/switch/text/image dispatch (use -> use_node::convert, switch TODO, nested svg -> use_node::convert_svg), mask/filter conversion, restore_viewbox bbox calc (needs abs_bounding_box machinery) |
| `parser/style.rs` | `usvg/src/parser/style.hpp/.cpp` | Partial | resolve_fill/resolve_stroke (color paints + FuncIRI paint servers via paint_server module, fallback handling, clip-path black-fill/no-stroke rules, fill/stroke-opacity, width/miterlimit/linecap/linejoin), convert_paint (None/Inherit/ContextFill/ContextStroke/CurrentColor/Color/FuncIRI), from_fallback, conv_dasharray (negative/zero-sum/odd-count rules), calibrate_path_dashes (author_length=0 infinite-gap rule + scale). Rust source commented in cpp; smoke test PASS |
| `parser/paint_server.rs` | `usvg/src/parser/paint_server.hpp/.cpp` | Partial | convert/convert_linear/convert_radial (gradient stops normalization: 3 passes), find_gradient_with_stops (href chain, cycle detection via svgtree href_iter), resolve_attr (lg/rg coord inheritance rules), convert_units/convert_spread_method/convert_color_interpolation, stops_to_color, ServerOrColor, Paint::units/content_units, uses_object_bounding_box, paint_to_user_coordinates (bbox pre-concat + generated id), process_paint (context branches TODO), update_paint_servers (Group/Path recursion; Image/Text/pattern/use-context TODO). Rust source commented in cpp; smoke tests PASS |
| `parser/marker.rs` | `usvg/src/parser/marker.hpp/.cpp` | Partial | Real port: is_valid (clipPath ancestor check), convert (start/mid/end dispatch, FuncIRI resolution via element_by_id), resolve (stroke_scale with userSpaceOnUse/stroke-width rules, convert_rect refX/refY/markerWidth/markerHeight [reads node attributes; fixed to match Rust convert_user_length semantics], viewBox mapping via ViewBox::to_transform, overflow clip-path creation, Segment list with quad->cubic lifting, calc_vertex_angles tangents/calc_angle, draw_markers start/middle/end), draw_markers. Rust source commented in cpp; marker smoke tests PASS |
| `parser/clippath.rs` | `usvg/src/parser/clippath.hpp/.cpp` | Partial | Real port: convert (userSpaceOnUse cacheable path, objectBoundingBox via Transform::from_bbox, clip-path on clip-path recursion via resolve_clip_path_transform, transform units rules), resolve_clip_path_transform, node_resolve_transform (local helper). Wired into convert_group_with_overrides. Rust source commented in cpp; clip smoke cases in usvg_parse_smoke_test PASS |
| `parser/use_node.rs` | `usvg/src/parser/use_node.hpp/.cpp` | Partial | Real port: convert/convert_impl (context_element fill/stroke tagged UseNode, orig_ts/new_ts, symbol branch: symbol_x/y offset + symbol_size + view_box override + clips_content clip group via clip_element + inner convert_group with cleared id/identity transform; svg branch: use_size reset + per-attr override; plain branch: orig_ts.pre_concat(new_ts) + convert_children), convert_svg (nested svg: viewbox_transform, new_state.view_box, get_clip_rect clip group), clip_element, get_clip_rect, clips_content, svg_size, symbol_size, viewbox_transform, convert_children. Fix: attribute-reading convert_user_length semantics (x/y/width/height read from node attrs). Rust source commented in cpp; use/nested-svg smoke tests PASS |
| `parser/image.rs` | `usvg/src/parser/image.hpp/.cpp` | **Ported (parse-side verified e2e)** | 1:1 port: `ImageHrefResolver` (data/string pairs) + `default_data_resolver` (mime switch: jpg/jpeg, png, gif, webp, svg+xml -> load_sub_svg, text/plain magic sniff + SVG fallback, else None) + `default_string_resolver` (path exists check, format by extension/content sniff), `convert`, `convert_inner` (AspectRatio slice `g2` clip-rect group with id swap, manual `GroupBoundingBoxes`), `get_href_data` (data URL mime + decode -> resolve_data, else resolve_string), `get_image_data_format`, `get_image_file_format`, `load_sub_svg` (`Tree::from_data_nested`, overflow clip group), `fit_view_box`. Backed by `resvgcpp/{data-url,imagesize}`. Corpus: `<image>` parse diffs gone; remaining `_image` diffs are render-side (A8) |
| `parser/filter.rs` | `usvg/src/parser/filter.hpp/.cpp` | **Ported (unverified)** | Full port @ c11c678; `feImage` raster (`xlink:href` -> `get_href_data` + `Size::from_wh(subregion|filter_region)` + `convert_inner`) now implemented (was an A5 stub). Needs A6/A8 executor to verify |
| `parser/mask.rs` | `usvg/src/parser/mask.hpp/.cpp` | **Ported (unverified)** | Full port @ c11c678; needs A8 render side to verify |
| `parser/switch.rs` | `usvg/src/parser/switch.hpp/.cpp` | Ported/builds | `conditional_processing` + convert; not Rust-test verified |
| `parser/*` remaining | - | Not started | `text.rs` (needs ttf-parser/fontdb stack) |
| `writer.rs` | - | Not started | optional feature (out of scope, approved exception) |

## data-url (dependency of the usvg image parser)

| Rust | C++ | Status | Notes |
|---|---|---:|---|
| `forgiving_base64.rs` | `data-url/src/forgiving_base64.hpp/.cpp` | Ported/builds | Deviation: `Decoder::feed(input,len,out)` / `finish(out)` append into `std::vector<uint8_t>` instead of Rust's streaming closure sink |
| `mime.rs` | `data-url/src/mime.hpp/.cpp` | Ported/builds | `Mime::mime_type()/subtype()` -> fields `type_`/`subtype` |
| `lib.rs` | `data-url/src/lib.hpp/.cpp` | Ported/builds | `DataUrl::process`, `mime_type_get()`, `decode_to_vec()` -> `optional<pair<vector<uint8_t>, optional<FragmentIdentifier>>>` |

## imagesize (dependency of the usvg image parser)

| Rust | C++ | Status | Notes |
|---|---|---:|---|
| `lib.rs` | `imagesize/src/lib.hpp/.cpp` | Ported/builds | `blob_size(std::span<const uint8_t>)`; `ImageResult<T>` -> `std::optional<T>` |
| `util.rs` | `imagesize/src/util.hpp/.cpp` | Ported/builds | `BufRead + Seek` -> `imagesize::Reader` cursor (seek past EOF allowed, reads then fail) |
| `formats/*.rs` (22) | `imagesize/src/formats/*.hpp/.cpp` | Ported/builds | 1:1 file mapping (aesprite, astc, bmp, exr, farbfeld, gif, hdr, ico, ilbm, jpeg, jxl, ktx2, png, pnm, psd, qoi, tga, tiff, vtf, webp, mod) |
| `container/*.rs` (6) | `imagesize/src/container/*.hpp/.cpp` | Ported/builds | pkm/atc/dds/pvrtc/heif; payload enums -> `Kind` tag + `int compression` |

## filtra_types (dependency scaffold)
| Rust | C++ | Status | Notes |
|---|---:|---|---|
| `lib.rs` / all types | `filtra_types/src/*` | **Ported (unverified)** | Full port @ 2197a7a: all 17 primitives (blend..turbulence), Filter/Node/Input/Rect/Subregion with push+subregion semantics, FilterFunction to_primitive/extend, filter_from_functions. Variants model Rust enums. Not yet exercised e2e (needs A3 usvg filter parsing + A8 render side) |

## filtra_core (A7, pixel algorithms shared by the filtra crates)

| Rust | C++ | Status | Notes |
|---|---|---:|---|
| `lib.rs` | `filtra_core/src/lib.hpp` | Ported/builds | Re-export header; mirrors `pub mod`/`pub use` |
| `rect.rs` | `rect.{hpp,cpp}` | Ported/builds | `IntRect` (`x0/y0/x1/y1`), `new_`, `intersect`, `union`, `grow`, `contains`, saturating `translate` |
| `color_space.rs` | `color_space.{hpp,cpp}` | Ported/builds | `ColorSpace` + `srgb_to_linear`/`linear_to_srgb` tables |
| `convolve_matrix.rs` | `convolve_matrix.{hpp,cpp}` | Ported/builds | `Convolution` struct (`size`/`weights`/`target`/`bias`/`edge_mode`/`preserve_alpha`) |
| `turbulence.rs` | `turbulence.{hpp,cpp}` | Ported/builds | `Turbulence` struct (seed/base_frequency/octaves/stitch_tile/fractal_noise/origin) |
| `lighting.rs` | `lighting.{hpp,cpp}` | Ported/builds | `Reflection`/`Light` (Distant/Point/Spot)/`Lighting`, variants as tag structs |
| `blur.rs` | `blur.{hpp,cpp}` | Ported/builds | `Span` arithmetic (`halved`/`doubled`/`doubling_reads`/`grow`), `Op`, `Pass`, `Blur::new_` decimation planner, `spans()`; Euclidean div-by-2 via `>> 1` |

## filtra_kernels (A7, pixel kernels)

| Rust | C++ | Status | Notes |
|---|---|---:|---|
| `lib.rs` | `lib.hpp` | Ported/builds | Re-export header (21 kernels) |
| `simd.rs` | `simd.{hpp,cpp}` | Ported/builds (scalar shim) | `Vec<T,N>` per-lane scalar emulation of fearless_simd; `Wide`; `for_each_chunk`/`for_each_output_chunk`/`for_each_pixel_chunk`; `unpack`/`pack`/`premultiply`/`unpremultiply`; AVX2-exact `pow`/`log2`/`exp2`/`mul_add`/`round`/`to_int`; `interleave_u32x8`/`deinterleave_u32x8`/`unzip_low`/`unzip_high` |
| `dispatch.rs` | `dispatch.hpp` | Ported | `dispatch!` collapsed to a single `Simd` token (no runtime CPU dispatch) |
| `pixmap.rs` | `pixmap.{hpp,cpp}` | Ported/builds | `Source`/`Target`/`Layout`/`RowsMut`; `copy_row`, `for_each_segment` |
| `mul_q15.rs` | `mul_q15.{hpp,cpp}` | Ported/builds | `_mm256_mulhrs_epi16` semantics: `(a*b + (1<<14)) >> 15`, low 16 bits |
| `alpha.rs` `arithmetic.rs` `blend.rs` `color_matrix.rs` `color_space.rs` `component_transfer.rs` `composite.rs` `flood.rs` `merge.rs` `offset.rs` `tile.rs` `convolve_matrix.rs` `displacement_map.rs` | `*.{hpp,cpp}` | Ported/builds | 13 kernels ported earlier in this batch |
| `blur.rs` | `blur.{hpp,cpp}` | Ported/builds | `PAD=32`, `MAX_TAPS=13`, `GAUSS_FRACTION=6`; `Plane` + padded rows, `Input`/`Op` (`Copy`/`Halve`/`Double`/`Gauss`), `Pass` ring buffer with `held` slots, horizontal/vertical steps, `times3`/`round_bits`/`fixed_weights`/`weighted` |
| `morphology.rs` | `morphology.{hpp,cpp}` | Ported/builds | van Herk/Gil-Werman `sliding`; `BAND=8` transpose via `transpose8` (`interleave_u32x8` x3 rounds); `accumulate`/`min_max`/`assign` |
| `lighting.rs` | `lighting.{hpp,cpp}` | Ported/builds | `alpha_row` padding, Sobel `gradient`, `shade` (Distant/Point/Spot + cone AA), diffuse/specular |
| `turbulence.rs` | `turbulence.{hpp,cpp}` | Ported/builds | `Lattice` (SVG 1.1 §15.24 gradients + shuffled selector), `Noise` (`stitch_frequency`, `MAX_OCTAVES=24`), `lattice_cell`/`s_curve`/`wrap`; unzip-based channel unpack |

## resvg

| Rust | C++ | Status | Notes |
|---|---|---:|---|
| `lib.rs` | `resvg/src/lib.hpp`, `render.cpp` (`render`/`render_node`/`max_filter_bbox`) | Partial | `max_filter_bbox` incl. saturating clamp + `IntRect` fallback; `render`/`render_node` wired |
| `render.rs` | `resvg/src/render.{hpp,cpp}` | Partial | `Context`, `render_nodes`, `render_node` (Group/Path/Image), `render_group`, `render_layer` (clip -> filter -> mask), `convert_blend_mode`. **Gap**: Text arm (`TODO` in `render_node`) |
| `path.rs` | `resvg/src/path.{hpp,cpp}` | Ported/builds | fill/stroke/opacity/clip wiring; gradients via tiny-skia shaders |
| `clip.rs` | `resvg/src/clip.{hpp,cpp}` | Ported/builds | `apply` + clip-path recursion |
| `geom.rs` | — | **MISSING** | `fit_to_rect` is currently inlined in `render.cpp` (`render_layer`); needs its own 1:1 module |
| `image.rs` | `resvg/src/image.{hpp,cpp}` | Ported/builds | `render`, `render_inner`, `render_vector`, `render_raster`, `decode_raster`, `rgb_to_pixmap`, `rgba_to_pixmap`. Codec: vendored stb_image v2.34 (`resvgcpp/third_party`) replaces png/zune-jpeg/gif/image-webp; WebP undecodable (not in corpus). PNG still uses `rgba_to_pixmap` (double rounding) rather than `Pixmap::decode_png`'s `premultiply_u8`; 9 JPEG cases differ by max_diff=2 (codec sampling) |
| `mask.rs` | `resvg/src/mask.{hpp,cpp}` | Ported/builds | `apply` (empty-root transparent fill, rect-clipped alpha mask, nested recursion), `into_linear_rgb`, `SRGB_TO_LINEAR_RGB_TABLE`; wired after clip in `render_layer` |
| `filter.rs` | `resvg/src/filter.{hpp,cpp}` | Ported/builds | `apply` (`ts.get_scale()` -> `filtra::Transform`, `BufferPool::new_(0)`, `PixmapMut::from_data`) + `render_image` (subregion transform, `Context{bbox, bbox}`, re-enters `render_nodes`). Wired in `render_layer` |
| `main.rs` | — | Out of scope | CLI, approved exception |

## read-fonts (A9 dependency: the SFNT/metric/charmap layer `skrifa` sits on)

`usvg`'s text pipeline talks to fonts only through `skrifa`, which is a thin facade over
`read-fonts`. The port therefore needs the `read-fonts` subset those calls reach before
`usvg/src/text/cache.rs` can exist.

| Rust | C++ | Status | Notes |
|---|---|---:|---|
| `font_data.rs` | `src/font_data.hpp` | Ported/verified | Bounds-checked BE reads (`read_u8/u16/i16/u32/i32`), `slice`/`split_off`; failures are `nullopt` = `ReadError::OutOfBounds` |
| `types.rs` | `src/types.hpp` | Ported/verified | `Tag`, `GlyphId` (u32), `Point<T>`, `BoundingBox<T>` |
| `font-types/version.rs` | `src/version.hpp` | Ported/verified | `Version16Dot16` (major<<16\|minor<<12, minor clamped to 9), `versions::` constants, `MajorMinor`, `Compatible` = same major && minor >= |
| `font-types` fixed | `src/fixed.hpp` | Ported/verified | `FixedBase` + `Fixed` (32.16), `F26Dot6`, `F2Dot14`, `F48Dot16` with the crate's rounding/wrapping rules |
| `lib.rs` (`FileRef`/`CollectionRef`/`FontRef`) | `src/font.{hpp,cpp}` | Ported/verified | `TableDirectory` (lazy records, `is_sorted`), `TTCHeader`, `ttcf` v1/v2 extended offset list; `table_data` = binary search when sorted else linear scan; offset 0 or a table past EOF = missing; `from_index` |
| `table_provider.rs` | `src/table_provider.hpp` | Ported/verified | `prefer_extended` semantics: a present-but-unparsable uppercase table is an error, not a fallback (`TableIsMissing` match). `hmtx`/`vmtx` counts from `selected_hhea`/`selected_vhea`; `h_glyph_metric_records` prefers `HMTX` |
| `tables/{head,maxp,hhea,vhea,post,os2,hmtx,vmtx}.rs` | `src/tables/*.hpp` | Ported/verified | Layouts + MIN_SIZEs: `head` 54, `maxp` 6 / `MAXP` 7, `hhea` 36 / `HHEA` 38, `vhea` 36 / `VHEA` 38, `post` 32, `OS/2` 78 (version gates at 1/2/5); `hmtx`/`vmtx` = `LongMetric` + trailing side bearings + `GlyphMetricRecords` (`stated_advance` clamps to the last record and is zero past `num_glyphs`) |
| `tables/glyf.rs` + `loca.rs` | `src/tables/glyf.{hpp,cpp}` | Ported/verified | `Glyph` (header, contour ends, `read_points_fast` incl. read-to-end flag scan + repeat clamp + wrapping adds), `Loca` (`read(FontData,bool)`; a non-multiple length is `InvalidArrayLen`, i.e. unusable; `get_raw`/`get`) |
| `tables/glyf/outline/{path,load,scale}.rs` | `src/tables/glyf/outline/{path,load}.{hpp,cpp}` | Ported/**verified** | Unscaled path only (`DrawOptions::default()` => `ppem: None`). Important: that path is still **26.6**, not font units, so `to_f32` divides by 64 and implied midpoints keep half units. `outline_to_path` state machine, `midpoint_i32` = `wrapping_add(a,b)/2`, `scale_phantom`/`phantom_from_font_units`, composite 16.16 `FixedTransform` math, `has_overlapping_contours`, `MAX_RECURSION_DEPTH`/`MAX_OUTLINE_POINTS`/`MAX_COMPOSITE_EDGES` |
| `model/metrics/{global,style}.rs` | `src/model/{metric.hpp,metrics,style}.{hpp,cpp}` | Ported/**verified** | `metric()` at an empty location (no `MVAR` => zero delta), `LineBox`/`make_line_box` (abs-normalised ends), `units_per_em` clamp 16..=16384 else 1000, `Metrics::from_sfnt`, the four-step `h_line`, `StyleMetrics::from_sfnt`; every field matches Rust on all 17 corpus fonts |
| `tables/cmap.rs` (+ `generated_cmap.rs`) | `src/tables/cmap.{hpp,cpp}` | Ported/**verified** | `Cmap`/`Dmap`/`EncodingRecord`/`PlatformId`; formats 0/2/4/6/8/10/12/13/14/15 with the generated MIN_SIZEs; `UvsSubtable` (14/15) with `map_variant` + `iter_with_limits`; malformed ranges read as empty arrays, like `read_array(..).unwrap_or_default()` |

Not yet ported (needed for the `usvg` text batch): the `model::Font` facade
(`axes`/`instance_builder`/`metrics`/`style_metrics`/`outline_glyphs`/`bitmap_strikes`/
`color_glyphs`/`names`/`tables().svg()`).

Verification: `test/rust/skrifa_dump` (against pinned `skrifa-0.50.0`) vs
`test/cpp/skrifa_dump.cpp`. Over all 17 corpus fonts the two outputs are **IDENTICAL**
(273 136 lines): every `Metrics` field, every `StyleMetrics` field, the charmap flags, a
656-codepoint sample, the whole `mappings()` table, `variant_mappings()`, and **every glyph
path of every font** (command counts, advance/bearing, and a bit-exact digest over each
emitted `f32`). The harness found four real `glyf` bugs (26.6 vs font units, signed
midpoint rounding, an unscaled composite phantom, and two composite buffer mistakes), all
fixed in the loader.

## skrifa (A9 dependency: the font facade `usvg` calls)

| Rust | C++ | Status | Notes |
|---|---|---:|---|
| `charmap.rs` | `skrifa/src/charmap.{hpp,cpp}` | Ported/**verified** | `MappingSelection::new` (reverse record scan, priority `Symbol > UnicodeFull > UnicodeBmp`, `Unicode/5` reserved for UVS), `SupportedSubtable` = formats 4/12/13, `CodepointSubtable` incl. the U+F000..F0FF symbol retry, `Charmap` + `MappingIndex`/`TableMappingIndex`. Deviation: `mappings()`/`variant_mappings()` are materialized instead of lazy iterators, same order/filtering |

| `outline/mod.rs` + `outline/glyf` + read-fonts `OutlineContext for &Font` | `skrifa/src/outline.{hpp,cpp}` | Ported/**verified** | `OutlineSource`, `DrawOptions`, `DrawnMetrics`, `FontOutlineContext`, `GlyfContext` (with the `h_line` fallback only read when there are no vertical metrics), `GlyfGlyph`, `OutlineGlyphs`. A `DrawOptions` with a `ppem` is refused (hinted/26.6 scaler not ported; `usvg` never passes one) |

Not yet ported: `font.rs`, `metrics.rs`, `instance.rs`, `variation.rs`, `bitmap.rs`,
`color/*`, `string.rs` (the parts of the `Font` facade `usvg` has not reached yet).

## usvg text (A9)

| Rust | C++ | Status | Notes |
|---|---|---:|---|
| `text/cache.rs` | `usvg/src/text/cache.{hpp,cpp}` | Ported/builds | `GlyphId`, `BitmapImage`, `FontInstance`, `LoadedFont::instance` (no axes in the corpus, so every request is the default instance), `FontCache` (`load` memoizes failures, `outline`), `with_optical_sizing`, `outline_glyph`, `is_apple_color_emoji`. `colr`/`svg`/`raster` return `nullopt`: the corpus has no COLR/CPAL/SVG/sbix fonts, so Rust's own `color_glyphs().is_empty()` / `tables().svg().is_err()` / `bitmap_strikes().is_empty()` guards give the same answer. `is_apple_color_emoji` is `false` until the `name` table is ported |
| `parser/options.rs` (`fontdb`) | `usvg/src/parser/options.{hpp,cpp}` | Ported/builds | `Options::fontdb` is now `std::shared_ptr<fontdb::Database>` (the verified port) instead of the old thin scaffold; `fontdb_mut()` is the real `Arc::make_mut` clone-on-write, so the C-API font setters mutate the database the text pipeline queries |

| `text/layout.rs` (types + metrics) | `usvg/src/text/layout.{hpp,cpp}` | Ported/**verified** | `ByteIndex` (`code_point_at`), `ResolvedFont` with all accessors and the two baseline tables, `FontsCache`, `resolve_font` (the full fallback chain: `16..=16384` upem gate, x-height 45% fallback, strike-through `x_height/2`, underline `-upem/9` and `upem/12`, sub/super `upem/5` and `upem/3`), `span_contains`, `chunk_span_at`, `is_word_separator_characters`, `process_anchor`. **IDENTICAL over 119 lines** for all 17 corpus fonts |

The rest of the text pipeline is now ported too, and the whole thing renders:

| Rust | C++ | Status | Notes |
|---|---|---:|---|
| `text/layout.rs` (rest) | `usvg/src/text/layout.{hpp,cpp}` | Ported/**verified** | `process_chunk` (whole-chunk shaping plus per-span overwrite with the cluster-length merge in both directions), `convert_span`, `convert_decoration` (returns a full `Path` carrying the decoration's own paint), `collect_decoration_spans` (uses `cluster.transform`, not the composed accessor), the four `apply_*` passes, `resolve_clusters_positions` + `_path`, `collect_normals`, `resolve_baseline`, `layout_text`. `GlyphCluster::transform` is `path_transform.post_concat(transform)`; the order matters for `writing-mode: tb`. Verified against the real `usvg::Tree` across the text corpus |
| `text/flatten.rs` | `usvg/src/text/flatten.{hpp,cpp}` | Ported/**verified** | Glyph batching, decoration cloning (only `rendering_mode` overridden), COLR/SVG/raster branches kept as the same three-way `if` |
| `text/mod.rs` | `usvg/src/text/mod.{hpp,cpp}` | Ported/**verified** | `FontResolver`, `has_char`, `shape_text*`, `convert` |
| `text/colr.rs` | - | Not ported | No COLR/CPAL font in the corpus; `FontCache::colr` returns `nullopt`, which is what Rust does for a font without those tables |
| `parser/text.rs` | `usvg/src/parser/text.{hpp,cpp}` | Ported/**verified** | `convert`, `CollectTextChunks`, `convert_font`, variations, decoration, baseline shift, `resolve_text_flow` |
| `Node::Text` render arms | `resvg/src/{render,clip}.cpp` | Ported/**verified** | recurse into `text.flattened`, exactly as Rust does |

Real defects found while verifying, each one by diffing the parsed `usvg::Tree` against
the actual crate instead of re-implementing the parse in the harness:

- roxmltree never normalised `\r\n` to `\n` in text, nor `\n`/`\r`/`\t` in attribute
  values, and `StringStorage::as_str()` returned a stale view after in-place mutation.
- `convert_decoration` returned geometry only, so decorations lost the paint of the
  `text-decoration` declaration they came from.
- The `Node::*bounding_box` / `subroots` dispatchers had no `Text` arm, so a filtered
  `<text>` produced an empty bbox and was dropped entirely.
- `parse_linked_element` had no `Text` arm, so `<use xlink:href="#some-text">` built an
  empty text node.
- `paint_server::node_to_user_coordinates` / `uses_context_bbox` had no `Text`/`Image`
  arm, so `objectBoundingBox` gradients on text were never resolved.
- `Tree::from_data_nested` did not forward `fontdb`/`font_resolver`, so a nested SVG's
  text had no fonts.
- `shapes::path_length` read `seg.p3` for `MoveTo`/`LineTo` (the point is in `p1`) and
  re-implemented arclength instead of using the verified `kurbo` port.
- `process_chunk`'s "new font uses more glyphs" branch was a no-op stub, so glyphs were
  silently dropped in mixed-font chunks.

A real lifetime bug was found while verifying this slice: `FontCache::load` kept a
`FontRef` borrowing the temporary that `with_face_data` returns, so every font read back as
`raw_units_per_em == 0` and `resolve_font` rejected all of them. `LoadedFont` now owns the
bytes.

## Unicode dependencies of text/layout.rs

`layout.rs` is the only `usvg` file that reaches these crates, and each port is verified
over the whole code space rather than by sampling.

| Rust | C++ | Status | Notes |
|---|---|---:|---|
| `unicode-vo-0.1.0` | `unicode-vo/src/lib.{hpp,cpp}` | Ported/**verified** | `Orientation` + `char_orientation`, 218 generated ranges. Used once, to decide whether a vertical cluster is upright or rotated. **IDENTICAL over 1 112 064 codepoints** |
| `unicode-script-0.5.8` | `unicode-script/src/lib.{hpp,cpp}` | Ported/**verified** | Full `Script` enum (175 variants, crate discriminants 0..=171 then 0xFD..0xFF), `get_script`, `UnicodeScript::script` (unmapped -> `Unknown`), `is_recommended`. `ScriptExtension` not ported: `usvg` reads only `char::script()`. **IDENTICAL over 1 112 068 lines** |
| `unicode-bidi-0.3.18` | `unicode-bidi/src/{level,char_data,explicit,prepare,implicit,lib}.{hpp,cpp}` | Ported/**verified** | Full UAX #9 as the crate structures it: `Level` (0..=125 explicit / 0..=126 implicit), the 1505-range bidi-class table and 64 bracket pairs, X1-X8 with the status stack and overflow counters, BD7/BD13 level runs and isolating run sequences, W1-W7, N0-N2, L1 and L2. Byte-indexed like the crate, which is observable because `usvg` slices text by run range. **IDENTICAL over 1 112 139 lines** (73 rule-targeted strings + every Unicode scalar value with its class, levels and runs) |
| `kurbo-0.13.1` | `kurbo/src/lib.{hpp,cpp}` | Ported/builds | `Point`/`Vec2`/`Line`/`QuadBez`/`CubicBez` with `eval`/`deriv`/`raise`/`subdivide`/`subsegment`/`arclen`/`inv_arclen` and `solve_itp`. 26/30 harness cases bit-identical; 4 differ by 1-2 ULP in `inv_arclen` only (positions agree to 1e-16 relative), from the ITP `1u64 << nmax` rescaling vs the compiler's `log2`/`ceil`. Needed because 48 corpus SVGs use `<textPath` |
| `harfrust` | `harfrust/src/lib.{hpp,cpp}` | Ported/**verified** | Links system HarfBuzz 15.2.0 (harfrust 0.16.1 states "Matches HarfBuzz 15.2.0"; UCRT64 ships exactly that), like zlib for svgz. Shapes in **font units** via `hb_font_set_scale(upem, upem)`, matching `Scale::default()`. `push_str` uses `hb_buffer_add_utf8` for byte-offset clusters. Fixed a real bug: `hb_tag_from_string` misread little-endian tags so `kern 0` was silently dropped. **All 17 corpus fonts identical** across 20 strings x 2 directions x 4 feature sets (glyphs, clusters, advances, offsets) |
| `harfrust-0.16.1/src/unicode/{mod,ucd_table,emoji_table}.rs` | `harfrust/src/unicode/*.{hpp,cpp}` | Ported/**verified** | The Unicode property layer: properties via the generated `packtab` tables (built by `tools/gen-harfrust-unicode-tables.py`, never hand-written), plus canonical compose/decompose including the algorithmic Hangul path, modified combining class, general category, mirroring, default-ignorable, variation selector, Extended_Pictographic, vertical and space fallback. **IDENTICAL over 1 114 112 code points** (ccc, script, decomposition, composition) against the crate; general category and mirroring also **0 mismatches vs HarfBuzz** over the whole range |
| `harfrust-0.16.1/src/{set_digest.rs,ot/mod.rs}` | `harfrust/src/{set_digest.hpp,ot/data.{hpp,cpp}}` | Ported/**verified** | `SetDigest`/`RuleSetDigest` (the three-mask Bloom filter lookups use to skip work) and `OtData`: the GSUB/GPOS/GDEF view, GDEF glyph classes, mark attachment classes and mark glyph sets, plus the `glyph_props` packing that `check_glyph_property` matches on. The port builds a fresh `OtData` per shaping run instead of memoising through `OtCache`; the cache only ever repeats a pure function of the font bytes. New `read-fonts/src/tables/gdef.{hpp,cpp}` reads the GDEF header, MarkGlyphSets and its offsets. **GDEF classes identical to HarfBuzz over all 17 corpus fonts** (33 000+ glyphs) |
| `harfrust-0.16.1/src/scale.rs` | `harfrust/src/scale.hpp` | Ported/**verified** | `Scale`: HarfBuzz's rounding for advances, offsets and glyph extents (`scale_x`/`scale_y` on ints via the fixed-point multiplier, `scale_x_f`/`scale_y_f` rounding halves towards +inf, `scale_extents` rounding each corner outward, and the sign-preserving advance clamp). With `usvg`'s default scale the multipliers are `1 << 16`, so the int paths are the identity. Covered by `harfrust_scale_test` |
| `harfrust-0.16.1/src/ot/lookup/gpos.rs` (parts 1-2) | `harfrust/src/ot/lookup/lookup.{hpp,cpp}` | Ported/**partial** | `ValueRecord` (offset + `ValueFormat`, fields read on demand, `record_byte_len` = two bytes per set bit), `apply_value` with the `X_ADVANCE`-only fast path and the general field walk in the format's bit order, **all GPOS positioning kinds**: `SinglePos` 1-2, `PairPos` 1-2, `CursivePos`, `MarkBasePos`, `MarkLigPos` and `MarkMarkPos`. `CursivePos` resolves the entry/exit anchors, rounds the difference rather than subtracting rounded anchors, adjusts the four direction cases, swaps child/parent unless `RIGHT_TO_LEFT` is set, and re-hangs an existing cursive chain with `reverse_cursive_minor_offset` (bounded by `MAX_NESTING_LEVEL`, loop-safe). The mark kinds share `Marks`/`AnchorRows`/`attach_mark` and `find_mark_base` with its `last_base` memo, the `IGNORE_MARKS` search and the `accept_base`/`accept_ligature` rules. `MarkMarkPos` takes the immediately preceding glyph rather than searching, and checks the ligature-id/component compatibility. `position_finish_offsets` then folds every recorded chain into final positions, with `advance_sums` keeping that linear in a run of marks and `propagate_attachment_offsets` bounded by `MAX_NESTING_LEVEL`. The context lookups are ported too: `SequenceContext` and
       `ChainedSequenceContext` formats 1 (glyph rules), 2 (class rules) and 3
       (coverage), which is what drives `apply_lookup`. `PairPos` shares Rust's `SecondGlyph` search across a lookup's pair subtables, binary-searches the sorted pair set, and applies `apply_pair` (both values, then the cursor advance with the harfbuzz 3824/3888 unsafe-to-break case when the second value is non-empty). `PairPos2` looks up the two classes and the matrix cell, treating a class outside the matrix as no match. Placement values are signed and add; advances saturate as Rust's `saturating_add` does. The device/variation-index fields are read to keep the cursor honest and then ignored, which is what upstream does when no variation store exists — and `usvg` never shapes a variable font |
| `harfrust-0.16.1/src/ot/lookup/{mod.rs,build.rs}` | `harfrust/src/ot/lookup/lookup.{hpp,cpp}` | Ported/**partial** | `CachedLookup`/`CachedSubtable` and the builder: the props packing (lookup flags plus the mark filtering set in the high word), the reverse flag (GSUB type 8, or type 7 whose extension is type 8), extension-subtable unwrapping and the per-subtable digest. **All five GSUB lookup types are ported** — `SingleSubst` (1), `MultipleSubst` (2), `AlternateSubst` (3), `LigatureSubst` (4) and `ReverseChainSubst` (8) — plus GPOS `SinglePos` and `PairPos`. GSUB is therefore complete. `MultipleSubst` keeps HarfBuzz's three cases (empty deletes, one replaces in place, several multiply with the component index in the low nibble). `AlternateSubst` selects by `(lookup_mask & glyph_mask) >> trailing_zeros(lookup_mask)` with the `rand` randomisation. `LigatureSubst` keeps the "find the second glyph once, then reject by first component" optimisation and delegates to `match_input`/`ligate_input`. `ReverseChainSubst` refuses to nest, matches its two coverage arrays through `match_backtrack`/`match_lookahead`, and applies in place. `CachedLookup::apply` picks `apply_with_second` when any subtable adjusts pairs, so the shared second-glyph search is reproduced. A lookup of another type builds with no subtables and cannot apply, which is what upstream does when a subtable fails to build. `harfrust_gsub_test` builds synthetic GSUB/GPOS tables byte by byte |
| `harfrust-0.16.1/src/ot/layout.rs` (the pass loops) | `harfrust/src/ot/passes.{hpp,cpp}` | Ported/**verified** | `apply_forward` (candidate scan via digest + mask + glyph property, then apply-or-advance), `apply_backward` (the reverse search over `info[..=idx]`), `apply_string` (empty/zero-mask guards, the per-pass `len/16` charge, GSUB through the output buffer vs GPOS in place) and `is_in_place`. Verified through `harfrust_gsub_test` |
| `harfrust-0.16.1/src/ot/apply.rs` (parts 1-2) | `harfrust/src/ot/{apply,apply_context}.{hpp,cpp}` | Ported/**verified** | The whole matching and application core: `Matcher` (the ignore/mask rules, with GSUB vs GPOS and context vs non-context differences), `SkippingIterator` (forward and backward walks with skipped-run charging and the unsafe-to-break endpoints), `match_input` (including the ligature-component rules and the `MAX_CONTEXT_LENGTH` guard), `match_backtrack`, `match_lookahead`, `check_glyph_property`, `spend_skip_ops`, `apply_lookup` (the match-position shifting when a recursed lookup changes the buffer length), `ligate_input` (base vs mark ligature classification, the mark-component rewrite and the trailing-mark fixup), and the context's `set_glyph_class`/`replace_glyph`/`replace_glyph_inplace`/`replace_glyph_with_ligature`/`output_glyph_for_component`/`recurse`. `harfrust_apply_test` transcribes the crate's own inline tests over all reverse/skips/terminal/budget combinations; `harfrust_ligature_test` covers ligation and position shifting at the level each rule works at. `recurse` now resolves nested lookups through `CachedLookup` |
| `harfrust-0.16.1/src/buffer.rs` | `harfrust/src/{buffer,buffer_glyph}.{hpp,cpp}` | Ported/**verified** | `GlyphInfo`/`GlyphPosition`/`GlyphFlags` plus the buffer: `push_str`/`push`/`push_latin1`/`push_utf16`/`push_codepoints`, `clear`/`reset`/`set_length`/`reserve` with `max_len` accounting, `guess_segment_properties`, `reverse`/`reverse_range`. The in-place output mode is complete too: `clear_output`/`sync`, `replace_glyph(s)`/`output_glyph`/`output_info`/`copy_glyph`/`next_glyph(s)`/`skip_glyph`, `move_to` with the shared-to-separate split, `delete_glyph`/`delete_glyphs_inplace`, `merge_clusters`/`merge_out_clusters`/`set_masks`, `spend_ops`/`charge_ops`, `enter`/`leave`. The `impl GlyphInfo` accessors from `ot/layout.rs` (Unicode props, ligature fields, classified props) live beside the fields they read, since C++ cannot extend a struct from another header. Rust's `declare_buffer_var!` type-punned fields are named members (documented deviation); its `bytemuck` reuse of `pos` for separate output is a dedicated vector (same bytes, no punning). Covered by `harfrust_buffer_test`, `harfrust_buffer_output_test` and `harfrust_glyph_info_test` |
| `harfrust-0.16.1/src/ot/shaper/{use_,use_machine,use_table}.rs` | `harfrust/src/ot/shaper/{use,use_machine,use_table}.cpp`, `use_table_data.hpp` | Ported | The Universal Shaping Engine: the scanner over a *filtered* buffer view (`included`: ZWNJ skipped unless followed by a mark, CGJ always), the topographical joining masks, and the repha / pre-base reordering. `MachineCursor` makes "next" mean "next included glyph", which the ragel tables assume. The 91-script alternation in `categorize` and the Indic `indy3` tag both select it. Table generated by `tools/gen-harfrust-use-table.py`; its category names are resolved to numbers so the data is plain. Not reachable from any corpus font |
| `harfrust-0.16.1/src/ot/shaper/{khmer,khmer_machine}.rs` | `harfrust/src/ot/shaper/{khmer,khmer_machine}.cpp`, `khmer_machine_table.hpp` | Ported | COENG+RO moves to the front and takes `pref`, the rest takes `cfar`; left matras move to the syllable start. Machine tables generated by `tools/gen-harfrust-ragel-tables.py`. Not reachable from any corpus font |
| `harfrust-0.16.1/src/ot/shaper/{myanmar,myanmar_machine}.rs` | `harfrust/src/ot/shaper/{myanmar,myanmar_machine}.cpp`, `myanmar_machine_table.hpp` | Ported | One position pass (reph extent, pre-base, base, then a state machine over the tail) then a sort; the machine's tables are the dense `indices` form, not the sparse key/range form the others use. `MYANMAR_ZAWGYI_SHAPER` is the same table with every hook null, as upstream. Not reachable from any corpus font |
| `harfrust-0.16.1/src/ot/shaper/arabic_fallback.rs` | `harfrust/src/ot/shaper/arabic_fallback.{hpp,cpp}` | Ported | Synthesises the GSUB lookups a legacy Arabic font lacks: the presentation-form recipe and the Windows-1256 one both serialise lookups to bytes and parse them back through the same `build_lookup` a real table goes through, so the fallback cannot diverge from real lookups. Wired to Arabic's fallback pause. Not reachable from any corpus font |
| `harfrust-0.16.1/src/ot/shaper/indic{,_machine,_table}.rs`, `syllabic.rs`, `vowel_constraints.rs` | `harfrust/src/ot/shaper/{indic,indic_reorder,indic_machine,syllabic,vowel_constraints}.{hpp,cpp}`, `indic_table.hpp` | Ported | The full Indic shaper. `indic_machine.cpp` is ragel's generated `.rs` transcribed with its own control flow (the `_resume`/`_again` loops and one table lookup per symbol), because that shape *is* the machine; `indic_table.hpp` and `indic_reorder.cpp`'s category table are generated by `tools/gen-harfrust-indic-table.py` and checked with `--check`. `indic.cpp` has the plan, the feature pipeline, `setup_masks`/`setup_syllables` and the decompose/compose pair; `indic_reorder.cpp` has both reordering passes; `syllabic.cpp` the dotted-circle insertion and syllable-cut recording; `vowel_constraints.cpp` the generator's per-script output. Contract notes: `is_one_of` is false for a ligated glyph; the matra loop must iterate `(start + 1..=new_pos).rev()`, whose last step reads `start`; `INDIC_CONFIGS[0]` has reph position `BeforePost`. Verified by `harfrust_indic_table_test`, `harfrust_indic_machine_test`, and `harfrust_dump` matching the crate on all 17 corpus fonts including Devanagari |
| `harfrust-0.16.1/src/ot/shaper/{mod,hebrew,hangul,thai,arabic}.rs` | `harfrust/src/ot/shaper/*.{hpp,cpp}` | Ported/**verified** | The shaper trait (`OtShaper` as a table of optional hooks, so `shape()` cannot call a hook that does nothing) and `categorize` in its upstream order, plus the Hebrew compose/reorder, the full Hangul preprocess (precomposed, partially composed and fully decomposed paths, with the `ljmo`/`vjmo`/`tjmo` features), Thai (the unconditional SARA AM decomposition and reorder, then the private-use fallback state machines) and Arabic joining (the six-state joining machine, the Mongolian variation-selector propagation and the modifier-mark reordering). `arabic_table.rs` is generated by `tools/gen-harfrust-arabic-tables.py`, never retyped. Every branch of `categorize` now selects a real shaper. Covered by `harfrust_{hebrew,hangul,thai,arabic}_test`; the Hangul and Thai font-dependent branches use a `FakeFont` seam because the corpus has no CJK face |
| `harfrust-0.16.1/src/normalize.rs` | `harfrust/src/normalize.{hpp,cpp}` | Ported/**partial** | HarfBuzz's normalisation, which is not Unicode's: three rounds (decompose, reorder by modified combining class, recompose), each short-circuiting when the font already has a glyph. Keeps the stable insertion sort bounded by `MAX_COMBINING_MARKS` (it is quadratic) and the rule that recomposition never combines a ccc=0 character with its starter, which is what keeps Hangul precomposed syllables unmixed with jamo. The shaper hooks are parameters rather than a plan-carrying context. Covered by `harfrust_normalize_test` |
| `harfrust-0.16.1/src/fallback.rs` | `harfrust/src/fallback.{hpp,cpp}` | Ported/**verified** | `recategorize_marks` (the table that turns a combining class into the direction a mark hangs, per script), `position_marks` (base box narrowed to the base advance, ligature-component splitting, the em/16 gap and both "don't shift too much" corrections), `fallback_spaces` (em, figure, punctuation and narrow spaces) and `fallback_kern` (an upstream stub, kept as one). The plan enters as `direction` and `script` only. Covered by `harfrust_fallback_test`, which asserts the arithmetic with its derivation |
| `read-fonts-0.47.0/src/model/metrics/glyph.rs` | `read-fonts/src/model/glyph_metrics.{hpp,cpp}` | Ported/**partial** | `GlyphMetrics`: horizontal and vertical advances, glyph extents and the vertical origin (the loaded `glyf` phantom point, with the extents-based fallback). The extents sources are the two this port can draw from, `CBDT` and `glyf`; a font whose glyphs live in `sbix`, `COLR`, `VARC`, `CFF` or Type 1 charstrings reports no extents rather than a guessed box, and the file says so. No such font is in the corpus |
| `harfrust-0.16.1/src/{holder,planner,plan,tag}.rs` + `tag_table.rs` | `harfrust/src/{planner,plan,tag}.{hpp,cpp}`, `tag_table.hpp` (generated) | Ported/**verified** | The feature map (`OtMap`/`OtMapBuilder`: feature merge rules, mask-bit allocation, per-stage lookup collection), the planner's feature order and the GSUB/GPOS-vs-fallback decision, the plan key, and the BCP 47 -> OpenType tag resolution. `tag_table.rs` is generated by `tools/gen-harfrust-tag-table.py`. Corpus renders identically under both backends |
| `harfrust-0.16.1/src/shape.rs` | `harfrust/src/shape.{hpp,cpp}`, `ot/gsub/mod.cpp` | Ported/**verified** | The pipeline: Unicode props, dotted circle, cluster formation, native direction, shaper preprocessing, `substitute_pre`/`position`/`substitute_post`, flag propagation, plus `apply_layout_table` and the buffer digest. `RESVGCPP_HARFRUST=PORTED` renders 1678/1679 corpus documents identical to the crate at tolerance 0; the one difference is `tests/text/text/zalgo.svg` |

## filtra (A7 part 2, the filter executor)

| Rust | C++ | Status | Notes |
|---|---|---|---|
| `lib.rs` | `filtra/src/lib.{hpp,cpp}` | Ported/builds | Generic `apply<I>` (template; callback instead of closure), re-exports `IntRect`/`types` |
| `lib.rs` (`Transform`) | `filtra/src/transform.hpp` | Ported/builds | Deviation: own header, to break the `lib.hpp` <-> `plan/planner.hpp` cycle; `new_`, `covered_pixels` |
| `plan/mod.rs` | `filtra/src/plan/mod.{hpp,cpp}` | Ported/builds | `Plan`, `ImageId`, `Step` as `std::variant` of 17 tag structs, `reads()` (returns `std::vector`), `writes()` |
| `plan/buffers.rs` | `filtra/src/plan/buffers.{hpp,cpp}` | Ported/builds | `assign_buffers`, `Buffers{count, images}`, private `Pool` (smallest-fitting free buffer, `swap_remove` semantics) |
| `plan/planner.rs` | `filtra/src/plan/planner.hpp` | Ported/builds | `Planner<I>` template + `plan<I>`; `covered_pixels`, `matrix`, `std_dev`, `offset_source`, `light`, `color_in`, `premultiplied_rgba8`, `convolve_matrix`, `regions`; Rust-saturating `as_i32`/`as_u32`/`as_i64` |
| `cpu/mod.rs` | `filtra/src/cpu/mod.{hpp,cpp}` | Ported/builds | `BufferPool` (`new_`, `memory`, `shrink_to`, `take`, `keep`, `execute`) |
| `cpu/pixmap.rs` | `filtra/src/cpu/pixmap.{hpp,cpp}` | Ported/builds | `PixmapMut` (`from_data`, `bounds`, `source`, `target`) |
| `cpu/executor.rs` | `filtra/src/cpu/executor.cpp` | Ported/builds | `Location`/`Image`/`Store`/`Inputs` (file-local), `execute_step` for all 17 steps, in-place output detection, out-of-region flood |

## Checkpoint 2026-12-03 (stop-and-record)

Recorded at `HEAD = 6fdc5a3`, working tree **clean**, build **PASSING** (`ninja: no work to do`).

### 1:1 file coverage (Rust `.rs` -> C++ `.hpp/.cpp` stem)

| Crate | Rust files | Missing | Missing files |
|---|---:|---:|---|
| `tiny-skia-path` (`tiny-skia/path/src`) | 13 | **0** | — |
| `tiny-skia` | 45 | **0** | — |
| `data-url` | 3 | **0** | — |
| `imagesize` | 29 | **0** | — |
| `simplecss` | 3 | **0** | — |
| `roxmltree` | 3 | **0** | — (upstream `tokenizer_tests.rs` is a test-only file) |
| `svgtypes` | 21 | 1 | `lib.rs` (module-root / re-exports only; no behavior) |
| `usvg` | 31 | 7 | `lib.rs` (root), `main.rs` (out of scope), `writer.rs` (out of scope), `text/cache.rs`, `text/colr.rs`, `text/flatten.rs`, `text/layout.rs` |
| `resvg` | 9 | 2 | `geom.rs` (still inlined in `render.cpp`), `main.rs` (out of scope) |
| `filtra_types` | 23 | 18 | one file per primitive (`primitive/*.rs`); all 17 primitives **are** implemented, but merged into `src/primitive/mod.{hpp,cpp}` instead of 1:1 files |

So the concrete remaining coverage work is: **A7** (no file gaps, but unimplemented
pipeline internals), **A8** (`resvg/geom.rs` only - `image`/`mask`/`filter` are ported),
**A9** (usvg text 4 files), plus the `filtra_types/primitive/*` file split and the
`svgtypes/lib.rs` module root.

### Pipeline stage tables (verified against Rust this session)
- `highp.cpp`: all 79 `Stage` enum values registered, **0** `unsupported` left.
- `highp transform stage`: now nests `mad(x, sx, mad(y, kx, tx))` exactly like Rust. The previous flat `x*sx + y*kx + tx` rounded differently, which shifted every patterned/layer composite by 1-2 px.
- `lowp.cpp`: `STAGES` table matches Rust `lowp::STAGES` entry-for-entry, i.e. exactly
  the same 43 stages have a lowp implementation and the same 36 are `null_fn`.
- Not a gap: `xy_to_unit_angle` / `apply_concentric_scale_bias` are genuinely
  implemented in `highp.cpp` (they were false positives from a bad grep heuristic).
- **Real A7 gap is the filtra CPU executor**, not tiny-skia stages.

### E2E corpus baseline (after A7 part 2) - historical, superseded
- `resvg_capi_cpp`: `rendered=1676 failed=3` (same 3 intentional negative cases).
- `resvg_capi_cmp_test` tol=0: `total=1676 passed=1491 diff=185 missing=0`.
  (superseded 2026-12-04: that run had an empty font database, see the session note above)
- Diff composition: filters 50, painting 39, masking 37, paint-servers 30, structure 29.
- 23 of the 50 remaining filter diffs are `feConvolveMatrix` with a `<pattern>` fill source, i.e. they
  are the same root cause as the 30 paint-servers diffs: `convert_pattern` is not ported, so the
  filtered rect paints fully transparent.

### Session 2026-12-04 (text harness honesty + C-API font surface)
- **The 397 text cases were passing vacuously.** The e2e driver never loaded any fonts, so the
  Rust reference and the C++ port both rendered `<text>` as nothing and compared equal. The
  driver now mirrors `resvg/crates/resvg/tests/integration/main.rs`: every `.ttf/.ttc/.otf/.otc`
  in `resvg-test-suite/fonts/` is loaded in sorted order and the generic families are wired to
  Noto Serif / Noto Sans / Yellowtail / Sedgwick Ave Display / Noto Mono.
- Honest e2e tol=0 baseline is therefore **1280/1676**, not 1667. All 396 diffs are text layout
(387) plus the 9 known JPEG codec cases; no non-text/non-JPEG regression remains.
- `usvg::Options` now carries a `fontdb` (`std::shared_ptr<FontDatabase>`) with `fontdb_mut()`
  reproducing `Arc::make_mut`, exactly like `parser/options.rs`. `FontDatabase` currently records
  loaded sources + generic family names; face metadata and `query()` arrive with the A9 text batch.
- `resvg/src/c_api.{hpp,cpp}`: added the missing Rust entry points `resvg_options_load_font_data`,
  `resvg_options_load_system_fonts`, and `resvg_options_set_{serif,sans_serif,cursive,fantasy,
  monospace}_family`; `resvg_options_load_font_file` now really reads the file and returns
  `RESVG_ERROR_FILE_OPEN_FAILED` on I/O failure instead of always returning OK.

### Session 2026-12-04 (transform stage + layer geometry parity)
- `tiny-skia/src/pipeline/highp.cpp` `transform()` now matches Rust's mad nesting; this was the
  cause of the `feTurbulence` / layer-composite byte drift. e2e tol=0: **1667/1676**.
- `resvgcpp/CMakeLists.txt`: `-ffp-contract=off` for GCC (Rust never implicitly contracts
  `a + b * c` into an FMA; explicit `std::fma` still fuses).
- Remaining 9 diffs are all the JPEG codec substitution class (stb_image vs zune-jpeg),
  `pixels=57/6400 max_diff=2` (`float-size` 72 px).

### Blockers in dependency order
1. **Pattern paint servers** (`usvg/src/parser/paint_server.rs::convert_pattern`): nothing parses
   `<pattern>` yet, so pattern fills/strokes render empty. Blocks 30 paint-servers + 23 filter diffs.
2. **A8 raster decode**: `tiny_skia::Pixmap::decode_png` is still comment-only in
   `pixmap.cpp`; `resvg/src/image.rs` does not exist. Needs the stb_image bridge
   (header already vendored at `test/cpp/stb_image.h`).
3. **A8 mask**: `resvg/src/mask.rs` + `Mask::from_pixmap` wiring (`tiny-skia` side exists).
4. **A9 text**: `Text` bbox / `Text::subroots` still `nullopt`; `render_node` has no Text arm.

## Session 2026-12-03 (A5 image batch)
- Ported `data-url` 0.3.2 and `imagesize` 0.15.0 as 1:1 C++ modules (`resvgcpp/data-url`, `resvgcpp/imagesize`), wired via `add_subdirectory` + `usvg` link libs.
- Ported `usvg/src/parser/image.rs` -> `parser/image.{hpp,cpp}`: resolvers, `convert`/`convert_inner`, `get_href_data`, format sniffing, `load_sub_svg`, `fit_view_box`.
- `Options::image_href_resolver` (`ImageHrefResolver::make_default()`); `Tree::from_data_nested`.
- `usvg::GroupBoundingBoxes` lazy-ish cache; `ImageKind::actual_size`, `Image` bbox/subroots; Image arms in all `Group::node_*_bounding_box` dispatchers; `Node::subroots` Image arm.
- `converter.cpp`: `EId::Image` dispatch. `filter.cpp`: `feImage` raster branch implemented.
- Corpus: rendered=1676 failed=3; cmp tol=0 passed=1198 diff=478 missing=0. No `<image>` parse diffs remain - all 18 `_image` diffs are SVG-embedded/raster **rendering** (A8: `resvg/src/render.rs` `Node::Image` + PNG decode).
- Build: **PASSING**; `rust-libs/` clean (9/9 baselines verified).

## Session 2026-12-03 (A7 part 1: filtra_core + filtra_kernels)
- Ported `filtra_core` 1:1: `rect`, `color_space`, `convolve_matrix`, `turbulence`, `lighting`, `blur`, `lib`
  (`resvgcpp/filtra_core/src`, new `CMakeLists.txt`, `add_subdirectory` in root).
- Ported all 20 `filtra_kernels` modules 1:1 (`resvgcpp/filtra_kernels/src`, new `CMakeLists.txt`,
  `add_subdirectory` in root): `lib`, `simd`, `dispatch`, `pixmap`, `mul_q15`, `alpha`, `arithmetic`,
  `blend`, `blur`, `color_matrix`, `color_space`, `component_transfer`, `composite`, `convolve_matrix`,
  `displacement_map`, `flood`, `lighting`, `merge`, `morphology`, `offset`, `tile`, `turbulence`.
- `fearless_simd` is emulated by a scalar `Vec<T, N>` layer with AVX2-exact semantics: `mul_add` = `std::fma`,
  `round` = `trunc(x + copysign(0.49999997f, x))`, `to_int` = `_mm256_cvttps_epi32` (NaN/out-of-range ->
  `INT32_MIN`), `mul_q15` = `_mm256_mulhrs_epi16`, wrapping integer lanes, masked unsigned shifts.
  `dispatch!` collapses to one `Simd` token, matching the Avx2 dispatch the Ryzen 7 7700 selects.
- Fixed during build: relative include paths in `filtra_kernels`/`filtra_core` headers, `u32` -> `uint32_t`
  in the non-comment parts of `pixmap.{hpp,cpp}`, `Vec::splat` constexpr-ness for `constexpr` tables,
  unary `-` on `Vec`, `f32x4 abs`, span-vs-vector mismatches in `blur`'s `vertical` Double arm,
  `Blur`/`Span`/`spans` include in `blur.hpp`, `EdgeMode`/`convolve_matrix` include chain,
  `as_i64` (saturating `f64 as i64`) in `turbulence` for huge/finite-noise edge cases.
- Deviation: `filtra_types::primitive/mod.hpp` includes are still resolved via relative paths
  (`../../filtra_types/src/primitive/mod.hpp`) to keep 1:1 file mapping without moving files.
- Build: **PASSING** (MSYS2 UCRT64, Ninja, C++20, Debug); `filtra_kernels`/`filtra_core` clean under
  `-Wall -Wextra -Wpedantic`; `rust-libs/` untouched.
- TODO: filtra proper (`filtra/src/{lib,plan/*,cpu/*}`) executor, then `resvg/src/filter.rs` + the
  `render_node` filter loop, then rerun the 342-case filter diff group.

## Session 2026-12-03 (A7 part 2: filtra executor + resvg filter wiring)
- Ported the `filtra` crate 1:1 into `resvgcpp/filtra/src`: `lib` (`apply<I>` + `Transform`),
  `plan/mod` (`Plan`/`Step` variant/`ImageId`/`reads`/`writes`), `plan/buffers` (`assign_buffers` + `Pool`),
  `plan/planner` (`Planner<I>` + all helpers), `cpu/mod` (`BufferPool`), `cpu/pixmap` (`PixmapMut`),
  `cpu/executor` (`Store`/`Inputs`/`execute_step` for all 17 steps). New `CMakeLists.txt` + root
  `add_subdirectory`.
- Deviation: `Transform` lives in `filtra/src/transform.hpp`; `lib.hpp` (generic `apply`) and
  `plan/planner.hpp` both include it, which avoids an include cycle.
- Ported `resvg/src/filter.rs` -> `resvgcpp/resvg/src/filter.{hpp,cpp}` and wired the filter loop into
  `render_layer` (previously a `TODO`); `resvg` now links `filtra`.
- **Fixed a real A7 part 1 bug**: `filtra_kernels::Target::rows_mut()` passed the row width in pixels
  instead of bytes, so every kernel aborted in `std::span::subspan` on the first non-empty target.
  Kernels had only been compiled before, never run.
- E2E: tol=0 `passed=1198` -> **`passed=1491`**, `diff=478` -> **`diff=185`**; filter diffs 342 -> 50.
- Remaining filter diffs are dominated by **unported pattern paint servers** (`convert_pattern` is a
  `TODO` in `usvg/src/parser/paint_server.cpp`); 23 `feConvolveMatrix` cases use a `<pattern>` fill as
  their source and render fully transparent as a result.
- Build: **PASSING** (Debug, Ninja, UCRT64); `rust-libs/` pristine (checker 9/9).

## Next Batches
1. **Pattern paint servers**: port `usvg/src/parser/paint_server.rs::convert_pattern`,
   `find_pattern_with_children`, `resolve_pattern_attr`, and the `Pattern` arm of
   `paint_to_user_coordinates`/`push_pattern_transform`. This alone should clear the 30
   paint-servers diffs and most of the 23 pattern-fed `feConvolveMatrix` diffs.
2. **A8 render side**: `resvg/src/{geom,image,mask}.rs` (geom extraction, stb_image PNG decode,
   `Mask::from_pixmap`); then the remaining filter diffs (`complex-transform`, `feMorphology`
   radius 0.5, `feImage`).
3. **A9 text**: port the 4 missing `usvg/src/text/*` files on FreeType/HarfBuzz; add the `Text` arm to `render_node`.
4. **A10/A11**: `roxmltree`/`simplecss` parity passes. **A12**: wide/SIMD shims.
5. **B/C**: diff triage of the remaining 50 filter / 39 painting / 37 masking / 30 paint-server / 29 structure groups,
   then closure (tol=0 whole corpus incl. text, identical error codes, Release build).

## Session 2026-12-02 (pipeline batch)
- `pipeline/lowp.cpp`: ported real C++ stage implementations from Rust: move/premultiply/uniform_color,
  load/store 8888+tail, load/store u8, load_mask_u8/mask_u8, scale_u8/lerp_u8, scale_1_float/lerp_1_float,
  blends (`blend_fn!`/`blend_fn2!` semantics), source_over_rgba(+tail), seed_shader, transform,
  pad_x1/reflect_x1/repeat_x1, gradient, evenly_spaced_2_stop_gradient, xy_to_radius; split/join/mad/gradient helpers.
- Fixed C++ port bugs: `u16` -> `uint16_t` cast, member `min()` for `plus`, helper order, `slice16_mask_at_xy` -> `slice_mask_at_xy`.
- Fixed critical `store_8888_tail` port bug (break-before-write -> write-before-break).
- `pipeline/blitter.cpp`: ported `RasterPipelineBlitter::blit_rect` memset2d fast path and `blit_mask` (AAMaskCtx + blit_mask_rp run);
  fixed `blit_v`/`blit_anti_h2`/`blit_anti_v2` to match Rust mask-based behavior.
- `pipeline/highp.cpp`: fixed `color` HSL blend to use `r*da,g*da,b*da` (matching Rust `color_k`).
- `painter.cpp`: implemented hairline coverage modulation for `should_pre_scale_coverage` blend modes.
- Build: **PASSING** (MSYS2 UCRT64, Ninja, Debug, C++20).
- Smoke tests: `pipeline_uniform_color_test`, `blend_smoke_test`, `draw_pixmap_test`,
  `pixmap_fill_rect_test`, `apply_mask_test` **PASS**.
- Ported Rust blend tests: `test/cpp/pipeline_blend_test.cpp` (49 cases from `tiny-skia/src/pipeline/mod.rs blend_tests`) **PASS**.
- `scan/path_aa.cpp`: added defensive right-edge clamp in `SuperBlitter::blit_h` (symmetric to existing left hack) to prevent AlphaRuns buffer overflow on out-of-bounds AA spans; fixes `fill::aa_endless_loop`/degenerate cases.
- `edge.cpp`/`edge.hpp`: fixed LineEdge x computation in constructor (`fdot6::to_fdot16(x0) + fdot6_units` -> `fdot6::to_fdot16(x0 + fdot6_units)`); fixed `LineEdge::update` signature/behavior to take FDot16 y and shift `>>10` like Rust (fixes quadratic/cubic edge stepping).
- `pipeline/highp.cpp`: `store_8888`/`store_8888_tail`/`store_u8` use `unnorm`+`round_int()` (ties-to-even) matching Rust, replacing `*255+0.5` truncation.
- Ported Rust fill tests subset: `test/cpp/fill_test.cpp` (tiny_float_rect, tiny_float_rect_aa, tiny_rect_aa, overflow_in_walk_edges_1, aa_endless_loop, line_curve) **PASS**.
- Added Rust integration tests (C++): `fill_png_test.cpp` (29) **PASS**, `hairline_png_test.cpp` (28) **PASS**, `stroke_png_test.cpp` (6) **PASS**, `pixmap_png_test.cpp` (7) **PASS**, `gamma_png_test.cpp` (1) **PASS**, `dash_png_test.cpp` (7) **PASS**, `skia_dash_test.cpp` (3) **PASS**, `path_test.cpp` (22) **PASS**, `png_decode_test.cpp` (4, stb_image-equivalent decode checks; Pixmap::load_png API not yet ported) **PASS**, `mask_png_test.cpp` (12) **PASS**, `pattern_png_test.cpp` (10, 2 bicubic/bilinear cases tol=1) **PASS**, `gradients_png_test.cpp` (22, 4 cases tol=1: reflect-lq/pad-hq/focal-on-circle/sweep) **PASS**. Test infra: `test/cpp/test_util.hpp`, third-party `test/cpp/stb_image.h` (public domain). Tolerance cases are maxd=1 scalar float rounding vs Rust reference images.

## Session 2026-12-02 (use/clippath batch)
- `converter.cpp`: fixed `EId::Use` missing from both `is_graphic` switches (convert_element + convert_clip_path_elements); `use` now dispatches to `use_node::convert` in both. `convert_clip_path_elements` Use branch calls the real converter instead of a dead TODO.
- `converter.cpp convert_group_with_overrides`: clip-path resolution moved before the `required` check (matches Rust); failed clip-path resolution drops the group; `required` now includes `clip_path != nullptr`.
- `use_node.cpp`: fixed attribute-reading bug - `node.convert_user_length(AId::X, state, def)` in Rust reads the node attribute and falls back to `def`; the C++ port was converting the constant default and ignoring attributes. Affected: svg_size, symbol_size, convert_impl x/y/symbol_x/symbol_y, convert_svg x/y, use_size width/height overrides. `use x=20 y=30` now produces translate(20,30).
- `marker.cpp convert_rect`: same fix for refX/refY/markerWidth/markerHeight; marker transform is now `translate(vertex) ∘ rotate ∘ scale ∘ translate(-refX,-refY)`; smoke-test expectations recalibrated (tx=5/ty=45 etc.).
- `usvg_parse_smoke_test.cpp`: use-case expectations updated to match Rust tree shape (cloned rect flattens into use group; nested svg = outer clip group (identity) + inner group with translate+scale).
- Removed temporary `test/cpp/usvg_debug_test.cpp`.
- Build: **PASSING**. All 25 test exes PASS. Baselines (`rust-libs/`) clean.   

## Known Deviations / Risks
- `f32x2::new` and similar constructors renamed to `new_` where C++ keyword conflicts.
- `Path::clear` Rust method mapped to `Path_clear(Path&&)` free function.
- `tiny-skia/src/lib.hpp` currently uses relative includes to tiny-skia-path to avoid lib.hpp collision.
- `Edge` prev/next represented as `std::optional<uint32_t>` indices (scan-compatible) instead of Rust pointer links.
- Several modules are build-only, not behavior-verified.