#!/usr/bin/env python3
"""Generates the C++ Unicode tables of the harfrust port from the Rust tables.

harfrust ships its Unicode data as `packtab`-generated Rust: `ucd_table.rs` for
the UCD properties and `emoji_table.rs` for `Extended_Pictographic`. The tables
are large (19991 `u8` + 11240 `u16` entries, plus the composition maps) and the
lookup functions are nested multi-level index expressions, so transcribing them
by hand would guarantee a typo somewhere. This script reads the Rust sources and
emits the equivalent C++:

  * every `static NAME: [T; N] = [ ... ];` becomes an `inline constexpr` array of
    the same type and the same order, with `HB_CODEPOINT_ENCODE3*` calls folded
    to their numeric value;
  * every `pub(crate) fn f(u: usize) -> T` lookup body is translated expression
    for expression: `NUMusize` suffixes are dropped, `as usize`/`as u8` casts
    are dropped (C++ converts implicitly, and the surrounding return type does
    the same truncation Rust's `as` did), and `&a[OFF..]` becomes `a + OFF`.

Nothing is invented: the output is a transcription, and the accompanying
`harfrust_unicode_test` compares the generated lookups against the Rust crate
over the whole code point range.

Usage:
    python tools/gen-harfrust-unicode-tables.py [--check]

`--check` regenerates in memory and fails if the committed files differ.
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
RUST = REPO / "rust-libs" / "harfrust-0.16.1" / "src" / "unicode"
OUT = HERE.parent / "harfrust" / "src" / "unicode"

BANNER = """\
// GENERATED FILE -- do not edit.
//
// Produced by resvgcpp/tools/gen-harfrust-unicode-tables.py from
// rust-libs/harfrust-0.16.1/src/unicode/{source}
// ({description}).
//
// The Rust originals are `packtab` output: a flat byte array plus a nested
// index expression per property. Both are transcribed literally -- same array
// contents, same index arithmetic -- so a lookup here walks the same cells as
// the Rust one. `harfrust_unicode_test` verifies that over the whole code point
// range against the crate itself.
"""


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)
    return text


def read_description(text: str) -> str:
    m = re.search(r"Unicode \d+\.\d+\.\d+", text)
    if m:
        return m.group(0)
    m = re.search(r"#\s*Date:\s*([0-9-]+)", text)
    if m:
        return "emoji-data.txt, " + m.group(1)
    return "generated table"


# --------------------------------------------------------------- array parsing

_ENC3 = r"HB_CODEPOINT_ENCODE3_11_7_14\s*\(\s*(0x[0-9A-Fa-f]+|\d+)\s*,\s*(0x[0-9A-Fa-f]+|\d+)\s*,\s*(0x[0-9A-Fa-f]+|\d+)\s*\)"
_ENC3B = r"HB_CODEPOINT_ENCODE3\s*\(\s*(0x[0-9A-Fa-f]+|\d+)\s*,\s*(0x[0-9A-Fa-f]+|\d+)\s*,\s*(0x[0-9A-Fa-f]+|\d+)\s*\)"


def parse_number(tok: str) -> int:
    return int(tok, 16) if tok.startswith("0x") else int(tok)


def encode3(x: int, y: int, z: int) -> int:
    return ((x << 42) | (y << 21) | z) & 0xFFFF_FFFF_FFFF_FFFF


def encode3_11_7_14(x: int, y: int, z: int) -> int:
    return ((x & 0x07FF) << 21) | ((y & 0x007F) << 14) | (z & 0x3FFF)


def find_array(text: str, name: str) -> tuple[str, int, str]:
    """Returns (rust element type, declared length, inner body)."""
    m = re.search(
        r"static\s+" + name + r"\s*:\s*\[([^;]+);\s*(\d+)\s*\]\s*=", text
    )
    if not m:
        raise SystemExit(f"array {name} not found")
    etype, length = m.group(1).strip(), int(m.group(2))
    start = m.end()
    end = text.index("];", start)
    body = text[start:end]
    # The Rust spelling is `= \n [ item, ... `; drop the opening bracket.
    stripped = body.lstrip()
    if stripped.startswith("["):
        body = stripped[1:]
    return etype, length, body


def split_items(body: str) -> list[str]:
    """Splits the array body on top-level commas, keeping call items whole."""
    items: list[str] = []
    depth = 0
    cur = ""
    for ch in body:
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
        if ch == "," and depth == 0:
            if cur.strip():
                items.append(cur.strip())
            cur = ""
            continue
        cur += ch
    if cur.strip():
        items.append(cur.strip())
    return items


def array_values(body: str, etype: str) -> list[int]:
    items = split_items(body)
    values: list[int] = []
    for item in items:
        item = item.strip()
        if re.fullmatch(r"0x[0-9A-Fa-f]+|-?\d+", item):
            if item.startswith("-"):
                values.append(-parse_number(item[1:]))
            else:
                values.append(parse_number(item))
            continue
        m = re.fullmatch(_ENC3, item)
        if m:
            values.append(encode3_11_7_14(*(parse_number(g) for g in m.groups())))
            continue
        m = re.fullmatch(_ENC3B, item)
        if m:
            values.append(encode3(*(parse_number(g) for g in m.groups())))
            continue
        m = re.fullmatch(r"Script::([A-Z0-9_]+)", item)
        if m:
            values.append(("Script", m.group(1)))
            continue
        raise SystemExit(f"cannot parse array item {item!r} ({etype})")
    return values


CPP_TYPE = {
    "u8": "uint8_t",
    "u16": "uint16_t",
    "u32": "uint32_t",
    "u64": "uint64_t",
    "i32": "int32_t",
    "Script": "Script",
}

FORMAT = {
    "uint8_t": "0x{:02X}",
    "uint16_t": "0x{:04X}",
    "uint32_t": "0x{:08X}",
    "uint64_t": "0x{:016X}",
    "int32_t": "{}",
    "Script": "{}",
}


def emit_array(name: str, etype: str, declared: int, text: str) -> str:
    ctype = CPP_TYPE[etype]
    values = array_values(text, etype)
    if len(values) != declared:
        raise SystemExit(f"{name}: parsed {len(values)} of {declared} items")
    fmt = FORMAT[ctype]
    if ctype == "int32_t":
        fmt = "{}"
    rendered = []
    for v in values:
        if isinstance(v, tuple):
            rendered.append("Script::" + v[1])
        elif ctype == "int32_t":
            rendered.append(str(v))
        else:
            rendered.append(fmt.format(v))
    per_line = 1 if ctype in ("uint32_t", "uint64_t") else 8
    lines = []
    for i in range(0, len(rendered), per_line):
        chunk = rendered[i : i + per_line]
        sep = ",\n    " if per_line == 1 else ", "
        lines.append("    " + sep.join(chunk) + ",")
    out = [f"inline constexpr {ctype} {name}[{declared}] = {{"]
    out.extend(lines)
    out.append("};")
    return "\n".join(out)


# ----------------------------------------------------------- function parsing

def find_function(text: str, name: str) -> tuple[str, str]:
    """Returns (return type, body) of `fn name (u: usize) -> T { ... }`."""
    m = re.search(
        r"fn\s+" + name + r"\s*\(\s*u\s*:\s*usize\s*\)\s*->\s*(\w+)\s*\{", text
    )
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
    return m.group(1), text[m.end() : i - 1]


def find_helper(text: str, name: str) -> tuple[str, str, str]:
    """Returns (param name, param type, body) of `fn name (a: &[u8], i: usize) -> u8`."""
    m = re.search(
        r"fn\s+" + name + r"\s*\(\s*(\w+)\s*:\s*&\[u8\]\s*,\s*(\w+)\s*:\s*usize\s*\)\s*->\s*\w+\s*\{",
        text,
    )
    if not m:
        raise SystemExit(f"helper {name} not found")
    a, i = m.group(1), m.group(2)
    depth = 1
    j = m.end()
    while depth:
        if text[j] == "{":
            depth += 1
        elif text[j] == "}":
            depth -= 1
        j += 1
    return a, i, text[m.end() : j - 1]


def translate_expr(body: str, arrays: list[str], helpers: dict[str, str]) -> str:
    """Turns a packtab Rust expression body into the C++ equivalent."""
    expr = " ".join(body.split())

    # `&ARR[OFF..]` -> `ARR + OFF`; bare `&ARR` -> `ARR`.
    def slice_repl(m: re.Match[str]) -> str:
        return f"{m.group(1)} + {m.group(2)}"

    expr = re.sub(r"&\s*(\w+)\s*\[\s*(\d+)usize\s*\.\.\s*\]", slice_repl, expr)

    # Drop numeric suffixes.
    expr = re.sub(r"(\d+)usize", r"\1", expr)
    expr = re.sub(r"(\d+)u8\b", r"\1", expr)
    expr = re.sub(r"(\d+)u16\b", r"\1", expr)
    expr = re.sub(r"(\d+)u32\b", r"\1", expr)

    # Drop the `as T` casts; C++ converts implicitly and the function's return
    # type performs the same truncation Rust's `as` asked for.
    expr = re.sub(r"\)\s*as\s+u(?:8|16|32|64|size)\b", ")", expr)
    expr = re.sub(r"\)\s*as\s+i(?:8|16|32|64)\b", ")", expr)

    # Helper calls: `helper(&ARR, X)` for the no-offset form.
    for helper in helpers:
        expr = re.sub(rf"{helper}\(&(\w+)\s*,", rf"{helper}(\1,", expr)

    # The whole body is Rust's `if cond { a } else { b }` expression; C++ needs
    # a conditional expression instead.
    m = re.fullmatch(r"if (.+?) \{ (.*) \} else \{ (.*) \}", expr)
    if m:
        cond, then, other = m.group(1), m.group(2), m.group(3)
        return f"({cond}) ? ({then}) : ({other})"

    # `if u<918000 { A } else { 2 }` already reads as C++ once the suffix is gone.
    return expr.strip()


def emit_function(
    name: str, ret: str, body: str, arrays: list[str], helpers: dict[str, str]
) -> str:
    expr = translate_expr(body, arrays, helpers)
    ctype = CPP_TYPE[ret]
    header = f"inline {ctype} {name}(size_t u) {{"
    if not expr.startswith("return"):
        expr = "return " + expr
    if not expr.endswith(";"):
        expr += ";"
    return "\n".join(["// Packtab lookup, transcribed from the Rust expression.", header, "    " + expr, "}"])


def comment_block(text: str) -> str:
    """The Rust file's own header comment, as plain `//` lines."""
    m = re.search(r"/\* == Start of generated table == \*/(.*?)\*/", text, re.S)
    if not m:
        return ""
    out = []
    for line in m.group(1).splitlines():
        line = line.strip()
        line = re.sub(r"^/\*+", "", line).strip()
        line = re.sub(r"^\*+/$", "", line).strip()
        line = re.sub(r"^\*\s?", "", line).strip()
        if not line or line.startswith("# emoji-data"):
            continue
        out.append("// " + line)
    return "\n".join(out)


def generate(source: str, arrays: list[str], functions: list[str], helpers: list[str]) -> str:
    raw = (RUST / source).read_text(encoding="utf-8")
    text = strip_comments(raw)
    parts = [
        BANNER.format(source=source, description=read_description(raw)),
        "",
        "#pragma once",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
    ]
    if "Script::" in raw:
        parts.append('#include "script.hpp"')
        parts.append("")
    parts.append("namespace harfrust {")
    parts.append("namespace unicode {")
    parts.append("")
    parts.append(comment_block(raw))
    parts.append("")
    for h in helpers:
        a, i, body = find_helper(text, h)
        parts.append("/// Port of the Rust bit-extraction helper.")
        parts.append(f"inline uint8_t {h}(const uint8_t* {a}, size_t {i}) {{")
        parts.append("    return " + translate_expr(body, [], {}) + ";")
        parts.append("}")
        parts.append("")
    for a in arrays:
        etype, length, body = find_array(text, a)
        parts.append(emit_array(a, etype, length, body))
        parts.append("")
    for f in functions:
        ret, body = find_function(text, f)
        parts.append(emit_function(f, ret, body, arrays, helpers))
        parts.append("")
    parts.append("} // namespace unicode")
    parts.append("} // namespace harfrust")
    parts.append("")
    return "\n".join(parts)


UCD = dict(
    source="ucd_table.rs",
    arrays=[
        "ucd_sc_map",
        "ucd_dm1_p0_map",
        "ucd_dm1_p2_map",
        "ucd_dm2_u32_map",
        "ucd_dm2_u64_map",
        "ucd_u8",
        "ucd_u16",
        "ucd_palette",
    ],
    functions=["ucd_gc", "ucd_ccc", "ucd_bmg", "ucd_sc", "ucd_dm"],
    helpers=["ucd_b4"],
)

EMOJI = dict(
    source="emoji_table.rs",
    arrays=["emoji_u8"],
    functions=["emoji_is_extended_pictographic_u8"],
    helpers=["emoji_b4", "emoji_b1"],
)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()

    OUT.mkdir(parents=True, exist_ok=True)
    failed = False
    for item, out_name in ((UCD, "ucd_table.hpp"), (EMOJI, "emoji_table.hpp")):
        text = generate(**item)
        path = OUT / out_name
        if args.check:
            old = path.read_text(encoding="utf-8") if path.exists() else ""
            if old != text:
                print(f"{path} is out of date", file=sys.stderr)
                failed = True
        else:
            path.write_text(text, encoding="utf-8", newline="\n")
            print(f"wrote {path}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
