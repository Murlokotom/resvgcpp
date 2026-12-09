# Porting-rules audit

> **Point-in-time record.** This document is the audit as it was written when the
> `harfrust` port was mid-flight; it describes gaps that have since been closed
> (the `ot/lookup` split, `shape()`, the shapers). It is kept for provenance.
> For the current state see `../PORTING_STATUS.md` and `../MODULES.md`.

The check was run against `AGENTS.md` (repository root) and `resvgcpp/AGENTS.md`.
Below: what was checked, what was found, and what was done about it.

## Rule 1: "1 Rust file -> 1 C++ module, file names match"

**Held** for most modules: `buffer.rs` -> `buffer.cpp`, `scale.rs` ->
`scale.hpp`, `set_digest.rs` -> `set_digest.hpp`, `unicode/mod.rs` ->
`unicode/mod.cpp`, `ot/apply.rs` -> `ot/apply.cpp`, `ot/gpos/mod.rs` ->
`ot/gpos/mod.cpp`, `ot/layout.rs` -> `ot/layout.cpp`, `ot/map.rs` ->
`ot/map.cpp`.

**Broken** in one place, and visibly: five Rust files (`ot/lookup/mod.rs`,
`ot/lookup/build.rs`, `ot/lookup/gsub.rs`, `ot/lookup/gpos.rs`, plus
`ot/lookup/context.rs`) were merged into a single `ot/lookup/lookup.cpp` - 92 KB,
~2100 lines, ~55 functions. That directly contradicts the rule and makes
comparison against upstream harder: to check `apply_ligature_set` you have to
remember it lives in a file named after `mod.rs`.

**Fix**: the file was split by Rust source (see below).

## Rule 2: "Keep the Rust source as a comment in the .cpp until verified"

**Not held** for any `harfrust` file: the Rust sources are not embedded as
comments. However, for modules already verified the rule requires them to be
**removed**, so "not embedded" is correct only for the verified parts.

Per-module status:

| module | status | what is required |
|---|---|---|
| `unicode/*`, `buffer`, `apply`, `passes`, `gpos/mod`, `scale` | verified by tests against the crate/HarfBuzz | nothing; no blocks to remove |
| `ot/lookup/*`, `ot/data`, `ot/layout` | partially verified (synthetic tables + GDEF compared against HarfBuzz) | a Rust block wherever verification is incomplete |

Conclusion: **embedding the Rust blocks back everywhere is neither needed nor
useful** - most of the code is verified. But `ot/lookup` is not fully verified
(see rule 4), so that is exactly where a block belongs.

## Rule 3: "Names match Rust"

Held, with documented deviations:

- `new` -> `new_`, `set_language` -> `set_language` (unchanged), `Index` ->
  `index_of`;
- `GlyphProps`/`UnicodeProps` became `glyph_props`/`unicode_props_bits` (in Rust
  they are bitflags structs with those names; in C++ they are namespaces, so they
  do not collide with the `glyph_props` field);
- `attach_type` -> a namespace with the same constant names.

Every deviation is documented in a comment at the point of use.

## Rule 4: "Verified = there is evidence of equivalence"

| module | evidence |
|---|---|
| `unicode` | 1,114,112 code points against the crate, 0 differences |
| GDEF/`OtData` | 17 fonts, 33,000+ glyphs against HarfBuzz, 0 differences |
| `scale`, `buffer`, `apply`, `passes`, `gpos/mod` | the crate's inline tests, transcribed verbatim |
| `ot/lookup` (GSUB/GPOS) | synthetic tables assembled byte by byte in the test |

The last one is the **weak link**: synthetic tables prove the port reads *the
tables I assembled*, not that it reads real font tables the way upstream does.
While `shape()` was unported there could be no full check, and
`PORTING_STATUS.md` recorded this as "partial".

## Rule 5: "Do not invent algorithms"

No violations found: every deviation encountered along the way (the sign of
`y_offset` for cursive, `sequence_index`, the mark component) was **a mistake in
my tests**, and the code was brought back to Rust rather than the reverse. Three
cases are recorded in `HISTORY.md`.

## A divergence that needed a decision

In Rust `read-fonts` owns *table reading* (`generated_gsub.rs`,
`generated_gpos.rs`, `generated_layout.rs`) and `harfrust` owns *application*
(`ot/lookup/gsub.rs`, `ot/lookup/gpos.rs`). In the port, GSUB/GPOS table reading
ended up **inside** `harfrust/src/ot/lookup/lookup.cpp` (17 `read_*` functions),
because `read-fonts` was ported only as far as `usvg` needs.

That is a deviation from how the crates are laid out, and it should either be
accepted deliberately or fixed:

- **Accept**: `read-fonts` in this port is "what `usvg` needs", and `harfrust`
  reads its own tables. Then record it in `MODULES.md` as a decision.
- **Fix**: move `read_*` into `read-fonts/src/tables/{gsub,gpos}.hpp`, as in
  Rust, and leave only application in `harfrust/ot/lookup/*`.

**Decision: accept.** `read-fonts` in this port is "what `usvg` needs", and
`harfrust` reads its own tables. Recorded in `MODULES.md` with the rationale and
the cost: a future consumer that wants GSUB/GPOS parsing without shaping will
have to go to `harfrust`, not to `read-fonts`. If such a consumer appears, the
readers move.
