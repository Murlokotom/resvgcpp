#!/usr/bin/env python3
"""Generates the C++ Indic category table of the harfrust port.

`indic_table.rs` is `gen-indic-table.py` output: a 42-entry value table
(each entry packs the Indic syllabic category in the low byte and the
positional category in the high byte) plus a `packtab` lookup that maps a
codepoint to its index. Both are transcription, so they are generated rather
than retyped, and `--check` fails if the committed file drifts.

Usage:
    python tools/gen-harfrust-indic-table.py [--check]
"""

from __future__ import annotations

import argparse
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parent.parent
RUST = REPO / "rust-libs" / "harfrust-0.16.1" / "src" / "ot" / "shaper" / "indic_table.rs"
RUST_INDIC = REPO / "rust-libs" / "harfrust-0.16.1" / "src" / "ot" / "shaper" / "indic.rs"
OUT = HERE.parent / "harfrust" / "src" / "ot" / "shaper" / "indic_table.hpp"

BANNER = """\
// GENERATED FILE -- do not edit.
//
// Produced by resvgcpp/tools/gen-harfrust-indic-table.py from
// rust-libs/harfrust-0.16.1/src/ot/shaper/indic_table.rs, which is
// `gen-indic-table.py` output from HarfBuzz.
//
// Each `indic_values` entry packs the Indic syllabic category in the low byte
// and the positional category in the high byte; the `packtab` index maps a
// codepoint to an entry. Both are transcribed literally.
"""


def parse_constants() -> dict[str, int]:
    """The `category::*` and `position::*` constants `indic_values` combines."""
    text = RUST_INDIC.read_text(encoding="utf-8")
    out: dict[str, int] = {}
    for mod in ("category", "position"):
        i = text.index("pub mod " + mod + " {")
        j = text.index("\n}", i)
        for name, value in re.findall(r"pub const (\w+): u8 = (\d+);", text[i:j]):
            out[name] = int(value)
    if not out:
        raise SystemExit("no category/position constants found")
    return out


def parse_aliases(text: str) -> dict[str, str]:
    """The `use OT_X as _OT_X` lines that rename an enum for the table."""
    out: dict[str, str] = {}
    for original, alias in re.findall(r"use\s+(\w+)\s+as\s+(_\w+)\s*;", text):
        out[alias] = original
    return out


def parse_values(text: str, name: str, constants: dict[str, int]) -> list[int]:
    """`indic_values` is `indic_combine_categories(_OT_x, _POS_y)` per entry."""
    m = re.search(r"static\s+" + name + r"\s*:\s*\[u16;\s*(\d+)\s*\]\s*=", text)
    if not m:
        raise SystemExit(f"array {name} not found")
    declared = int(m.group(1))
    start = text.index("[", m.end() - 1)
    end = text.index("];", start)
    body = text[start + 1 : end]
    aliases = parse_aliases(text)
    resolve = lambda alias: constants[aliases.get(alias, alias)]
    values = []
    for syllabic, positional in re.findall(
        r"indic_combine_categories\(\s*(_OT_\w+)\s*,\s*(_POS_\w+)\s*\)", body
    ):
        values.append(resolve(syllabic) | (resolve(positional) << 8))
    if len(values) != declared:
        raise SystemExit(f"{name}: parsed {len(values)} of {declared}")
    return values


def parse_array(text: str, name: str, etype: str) -> tuple[int, list[int]]:
    m = re.search(r"static\s+" + name + r"\s*:\s*\[" + etype + r";\s*(\d+)\s*\]\s*=", text)
    if not m:
        raise SystemExit(f"array {name} not found")
    declared = int(m.group(1))
    start = text.index("[", m.end() - 1)
    end = text.index("];", start)
    values = [int(v) for v in re.findall(r"\d+", text[start + 1 : end])]
    if len(values) != declared:
        raise SystemExit(f"{name}: parsed {len(values)} of {declared}")
    return declared, values


def find_function(text: str, name: str) -> str:
    m = re.search(name + r"\s*\(\s*u\s*:\s*usize\s*\)\s*->\s*u8\s*\{", text)
    if not m:
        raise SystemExit(f"function {name} not found")
    depth = 1
    i = m.end()
    while depth:
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
        i += 1
    return text[m.end() : i - 1]


def translate_expr(body: str) -> str:
    expr = " ".join(body.split())
    expr = re.sub(r"&\s*(\w+)\s*\[\s*(\d+)usize\s*\.\.\s*\]", r"\1 + \2", expr)
    expr = re.sub(r"(\d+)usize", r"\1", expr)
    expr = re.sub(r"\)\s*as\s+u(?:8|16|32|64|size)\b", ")", expr)
    expr = re.sub(r"\)\s*as\s+i(?:8|16|32|64)\b", ")", expr)
    m = re.fullmatch(r"if (.+?) \{ (.*) \} else \{ (.*) \}", expr)
    if m:
        return f"({m.group(1)}) ? ({m.group(2)}) : ({m.group(3)})"
    return expr.strip()


def emit_array(name: str, ctype: str, values: list[int]) -> str:
    fmt = "0x%02X" if ctype == "uint8_t" else "0x%02X"
    per_line = 16 if ctype == "uint8_t" else 8
    lines = []
    for i in range(0, len(values), per_line):
        lines.append("    " + ", ".join(fmt % v for v in values[i : i + per_line]) + ",")
    out = [f"inline constexpr {ctype} {name}[{len(values)}] = {{"]
    out.extend(lines)
    out.append("};")
    return "\n".join(out)


def generate() -> str:
    raw = RUST.read_text(encoding="utf-8")
    text = re.sub(r"/\*.*?\*/", " ", raw, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)

    constants = parse_constants()
    values = parse_values(text, "indic_values", constants)
    _, table = parse_array(text, "indic_u8", "u8")
    body = find_function(text, "indic_get_categories_index")

    parts = [BANNER, "", "#pragma once", "", "#include <cstdint>", "#include <utility>", "",
             "namespace harfrust::ot::indic_table {", ""]
    parts.append("/// Port of `indic_values`: each entry packs the syllabic category in")
    parts.append("/// the low byte and the positional category in the high byte.")
    parts.append(emit_array("indic_values", "uint16_t", values))
    parts.append("")
    parts.append("/// Port of `indic_u8`: the `packtab` byte array the index walks.")
    parts.append(emit_array("indic_u8", "uint8_t", table))
    parts.append("")
    parts.append("/// Port of `indic_get_categories_index`.")
    parts.append("inline uint8_t indic_get_categories_index(size_t u) {")
    parts.append("    return " + translate_expr(body) + ";")
    parts.append("}")
    parts.append("")
    parts.append("/// Port of `get_categories`: (syllabic, positional).")
    parts.append("inline std::pair<uint8_t, uint8_t> get_categories(uint32_t u) {")
    parts.append("    const uint16_t v = indic_values[indic_get_categories_index(u)];")
    parts.append("    return {uint8_t(v & 0xFF), uint8_t(v >> 8)};")
    parts.append("}")
    parts.append("")
    parts.append("} // namespace harfrust::ot::indic_table")
    parts.append("")
    return "\n".join(parts)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()

    generated = generate()
    if args.check:
        old = OUT.read_text(encoding="utf-8") if OUT.exists() else ""
        if old != generated:
            print(f"{OUT} is out of date", file=sys.stderr)
            return 1
        return 0
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(generated, encoding="utf-8", newline="\n")
    print(f"wrote {OUT}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
