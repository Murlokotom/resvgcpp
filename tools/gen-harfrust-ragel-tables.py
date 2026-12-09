"""Transcribe ragel tables from a harfrust *_machine.rs into a C++ header.

The .rs file is ragel's own output, so its tables ARE the machine. Typing them
by hand is how a port drifts; this reads them and writes the arrays verbatim,
with the declared length checked against the parsed one.
"""

import pathlib
import re
import sys


def parse_tables(src: str):
    tables = []
    pattern = r"static (_\w+): \[(\w+(?:<[^>]+>)?); (\d+)\] = \[(.*?)\];"
    for m in re.finditer(pattern, src, re.S):
        name, ty, count, body = m.groups()
        values = [v.strip() for v in body.replace("\n", " ").split(",") if v.strip()]
        if len(values) != int(count):
            raise SystemExit(f"{name}: declared {count}, found {len(values)}")
        tables.append((name, ty, values))
    return tables


def cpp_type(ty: str) -> str:
    return {"i8": "int8_t", "u8": "uint8_t", "i16": "int16_t",
            "u16": "uint16_t", "i32": "int32_t", "u32": "uint32_t"}[ty]


def emit(tables, out_path: pathlib.Path, header_comment: str, namespace: str):
    lines = [header_comment, "", "#pragma once", "", "#include <cstdint>", "",
             f"namespace {namespace} {{", ""]
    for name, ty, values in tables:
        cty = cpp_type(ty)
        lines.append(f"/// Port of `{name}`.")
        lines.append(f"inline constexpr {cty} {name}[{len(values)}] = {{")
        row = []
        for i, v in enumerate(values):
            row.append(v)
            if len(row) == 16:
                lines.append("    " + ", ".join(row) + ",")
                row = []
        if row:
            lines.append("    " + ", ".join(row) + ",")
        lines.append("};")
        lines.append("")
    lines.append(f"}} // namespace {namespace}")
    lines.append("")
    out_path.write_text("\n".join(lines), encoding="utf-8", newline="")
    return sum(len(v) for _, _, v in tables)


if __name__ == "__main__":
    src_path = pathlib.Path(sys.argv[1])
    out_path = pathlib.Path(sys.argv[2])
    header_comment = sys.argv[3]
    namespace = sys.argv[4]

    src = src_path.read_text(encoding="utf-8")
    tables = parse_tables(src)
    total = emit(tables, out_path, header_comment, namespace)
    print(f"{src_path.name}: {len(tables)} tables, {total} values -> {out_path.name}")
