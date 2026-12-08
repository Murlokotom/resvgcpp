#!/usr/bin/env python3
"""Generates the C++ Arabic tables of the harfrust port from the Rust tables.

`arabic_table.rs` is `packtab`/`gen-arabic-table.py` output: one packed byte
array with a nested index expression for the joining type, plus three literal
tables (shaping forms, and the two- and three-glyph ligatures). All of it is
transcription, so it is generated rather than retyped.

Usage:
    python tools/gen-harfrust-arabic-tables.py [--check]
"""

from __future__ import annotations

import argparse
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parent.parent
RUST = REPO / "rust-libs" / "harfrust-0.16.1" / "src" / "ot" / "shaper"
OUT = HERE.parent / "harfrust" / "src" / "ot" / "shaper" / "arabic_table.hpp"

BANNER = """\
// GENERATED FILE -- do not edit.
//
// Produced by resvgcpp/tools/gen-harfrust-arabic-tables.py from
// rust-libs/harfrust-0.16.1/src/ot/shaper/arabic_table.rs
// ({description}).
//
// The Rust file is `gen-arabic-table.py` output: a packed byte array with a
// nested index expression for the joining type, and three literal tables. Both
// are transcribed literally, so a lookup here walks the same cells as the Rust
// one.
"""


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)
    return text


def read_description(text: str) -> str:
    names = re.findall(r"# ([A-Za-z-]+-\d+\.\d+\.\d+\.txt)", text)
    if names:
        return ", ".join(dict.fromkeys(names))
    return "generated table"


def parse_array(text: str, name: str, etype: str) -> tuple[int, list[int]]:
    m = re.search(r"static\s+" + name + r"\s*:\s*\[" + etype + r";\s*(\d+)\s*\]\s*=", text)
    if not m:
        raise SystemExit(f"array {name} not found")
    declared = int(m.group(1))
    start = text.index("[", m.end() - 1)
    end = text.index("];", start)
    body = text[start + 1 : end]
    values = [int(v) for v in re.findall(r"\d+", body)]
    if len(values) != declared:
        raise SystemExit(f"{name}: parsed {len(values)} of {declared}")
    return declared, values



def parse_shaping(text: str) -> list[tuple[int, list[int]]]:
    """Parses `SHAPING_TABLE: &[(u16, [u16; 4])]`."""
    m = re.search(r"SHAPING_TABLE\s*:\s*&\[\(u16,\s*\[u16;\s*(\d+)\]\)\]\s*=\s*&\[", text)
    if not m:
        raise SystemExit("SHAPING_TABLE not found")
    width = int(m.group(1))
    start = text.index("[", m.end() - 1)
    end = text.index("];", start)
    body = text[start + 1 : end]
    out = []
    for item in re.finditer(r"\((0x[0-9A-Fa-f]+),\s*\[([^\]]+)\]\)", body):
        cp = int(item.group(1), 16)
        forms = [int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]+)", item.group(2))]
        if len(forms) != width:
            raise SystemExit(f"SHAPING_TABLE: {len(forms)} forms != {width}")
        out.append((cp, forms))
    return out


def parse_pairs(text: str, name: str) -> list[tuple[tuple[int, ...], int]]:
    """Parses `&[([a, b, ...], c)]` style tables."""
    m = re.search(name + r"\s*:\s*&\[\(\s*\[u16;\s*(\d+)\s*\]\s*,\s*u16\s*\)\s*\]\s*=\s*&\[",
                  text)
    if not m:
        raise SystemExit(f"table {name} not found")
    n = int(m.group(1))
    start = text.index("[", m.end() - 1)
    end = text.index("];", start)
    body = text[start + 1 : end]
    out = []
    for item in re.finditer(r"\(\[([^\]]+)\],\s*(0x[0-9A-Fa-f]+)\)", body):
        keys = tuple(int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]+)", item.group(1)))
        if len(keys) != n:
            raise SystemExit(f"{name}: key width {len(keys)} != {n}")
        out.append((keys, int(item.group(2), 16)))
    return out


def find_function(text: str, name: str) -> tuple[str, str]:
    m = re.search(name + r"\s*\(\s*u\s*:\s*usize\s*\)\s*->\s*(\w+)\s*\{", text)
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


CPP_TYPE = {"u8": "uint8_t", "u16": "uint16_t"}


def emit_array(name: str, etype: str, declared: int, values: list[int], ctype: str) -> str:
    rendered = []
    for v in values:
        if ctype == "uint8_t":
            rendered.append("0x%02X" % v)
        else:
            rendered.append("0x%04X" % v)
    per_line = 8 if ctype == "uint8_t" else 4
    lines = []
    for i in range(0, len(rendered), per_line):
        lines.append("    " + ", ".join(rendered[i : i + per_line]) + ",")
    out = [f"inline constexpr {ctype} {name}[{declared}] = {{"]
    out.extend(lines)
    out.append("};")
    return "\n".join(out)


def translate_expr(body: str) -> str:
    expr = " ".join(body.split())
    expr = re.sub(r"&\s*(\w+)\s*\[\s*(\d+)usize\s*\.\.\s*\]", r"\1 + \2", expr)
    expr = re.sub(r"(\d+)usize", r"\1", expr)
    expr = re.sub(r"\)\s*as\s+u(?:8|16|32|64|size)\b", ")", expr)
    expr = re.sub(r"\)\s*as\s+i(?:8|16|32|64)\b", ")", expr)
    expr = re.sub(r"arabic_joining_b4\(&(\w+)\s*,", r"arabic_joining_b4(\1,", expr)
    m = re.fullmatch(r"if (.+?) \{ (.*) \} else \{ (.*) \}", expr)
    if m:
        return f"({m.group(1)}) ? ({m.group(2)}) : ({m.group(3)})"
    return expr.strip()


def generate() -> str:
    raw = (RUST / "arabic_table.rs").read_text(encoding="utf-8")
    text = strip_comments(raw)

    declared, values = parse_array(text, "arabic_joining_u8", "u8")
    ret, body = find_function(text, "arabic_joining_joining_type_u8")

    shaping = parse_shaping(text)
    lig3 = parse_pairs(text, "LIGATURE_3_TABLE")
    lig2 = parse_pairs(text, "LIGATURE_TABLE")
    ligmark = parse_pairs(text, "LIGATURE_MARK_TABLE")

    parts = [BANNER.format(description=read_description(raw)), "", "#pragma once", "",
             "#include <array>", "#include <cstddef>", "#include <cstdint>", "#include <utility>", "",
             "namespace harfrust::ot::arabic_table {", ""]

    parts.append("/// Port of `arabic_joining_b4`.")
    parts.append("inline uint8_t arabic_joining_b4(const uint8_t* a, size_t i) {")
    parts.append("    return (a[i>>1]>>((i&1)<<2))&15;")
    parts.append("}")
    parts.append("")

    parts.append(emit_array("arabic_joining_u8", "u8", declared, values, "uint8_t"))
    parts.append("")

    parts.append("// Packtab lookup, transcribed from the Rust expression.")
    parts.append(f"inline {CPP_TYPE[ret]} arabic_joining_joining_type_u8(size_t u) {{")
    parts.append("    return " + translate_expr(body) + ";")
    parts.append("}")
    parts.append("")

    # Shaping forms: codepoint -> [isolated, final, initial, medial].
    parts.append("/// Port of `SHAPING_TABLE`: the four presentation forms of each")
    parts.append("/// codepoint, in the order (isolated, final, initial, medial).")
    parts.append("inline constexpr std::array<std::pair<uint16_t, std::array<uint16_t, 4>>, "
                 f"{len(shaping)}> SHAPING_TABLE = {{{{")
    for cp, forms in shaping:
        parts.append("    {0x%04X, {0x%04X, 0x%04X, 0x%04X, 0x%04X}}," %
                     (cp, forms[0], forms[1], forms[2], forms[3]))
    parts.append("}};")
    parts.append("")

    for name, table, n in (("LIGATURE_3_TABLE", lig3, 3), ("LIGATURE_TABLE", lig2, 2),
                           ("LIGATURE_MARK_TABLE", ligmark, 2)):
        parts.append(f"/// Port of `{name}`.")
        parts.append(f"inline constexpr std::array<std::pair<std::array<uint16_t, {n}>, "
                     f"uint16_t>, {len(table)}> {name} = {{{{")
        for keys, value in table:
            key_text = ", ".join("0x%04X" % k for k in keys)
            parts.append(f"    {{{{ {key_text} }}, 0x{value:04X}}},")
        parts.append("}};")
        parts.append("")

    parts.append("} // namespace harfrust::ot::arabic_table")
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
