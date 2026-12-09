"""Transcribe the Arabic PUA packtab tables from harfrust's arabic_pua.rs.

The two lookup functions are `packtab` output: nested index expressions over a
u8 trie and a u16 leaf array. The tables ARE the map, so they are transcribed
verbatim; the index expressions are rewritten mechanically to C++ (widened
reads, `size_t` shifts) exactly as the USE table generator does.
"""

import pathlib
import re
import sys


def parse_arrays(src: str):
    out = {}
    for m in re.finditer(r"static (\w+): \[(\w+); (\d+)\] = \[(.*?)\];", src, re.S):
        name, ty, count, body = m.groups()
        values = [v.strip() for v in body.replace("\n", " ").split(",") if v.strip()]
        if len(values) != int(count):
            raise SystemExit(f"{name}: declared {count}, found {len(values)}")
        out[name] = (ty, values)
    return out


def rewrite(text: str, b4=None) -> str:
    """C++ form of a packtab index expression."""
    res, i = [], 0
    while i < len(text):
        m = re.match(r"(arabic_pua_u(?:8|16))\[", text[i:])
        if m:
            table = m.group(1)
            b = i + len(table) + 1
            depth, e = 1, b
            while e < len(text) and depth > 0:
                if text[e] == "[":
                    depth += 1
                elif text[e] == "]":
                    depth -= 1
                e += 1
            res.append(f"size_t({table}[{rewrite(text[b:e - 1])}])")
            i = e
            continue
        res.append(text[i])
        i += 1
    return "".join(res)


def extract_fn(src: str, name: str, limit_pattern: str):
    i = src.index(f"fn {name}(")
    brace = src.index("{", i)
    depth, end = 0, None
    for k in range(brace, len(src)):
        if src[k] == "{":
            depth += 1
        elif src[k] == "}":
            depth -= 1
            if depth == 0:
                end = k + 1
                break
    body = src[brace:end]
    m = re.search(r"if u < (\d+)usize", body)
    limit = int(m.group(1))
    # The expression is between the first `(` after `if u < Nusize {` and the
    # matching `)`, or the whole `arabic_pua_u16[...]` term for trad.
    return body, limit


def main(src_path, out_path):
    src = pathlib.Path(src_path).read_text(encoding="utf-8")
    arrays = parse_arrays(src)
    print("tables:", {k: len(v[1]) for k, v in arrays.items()})

    lines = [
        "// GENERATED FILE -- do not edit. Produced by",
        "// resvgcpp/tools/gen-harfrust-arabic-pua.py from",
        "// rust-libs/harfrust-0.16.1/src/ot/shaper/arabic_pua.rs, which is",
        "// HarfBuzz's `gen-arabic-pua.py` output. The packed trie is transcribed",
        "// literally, with the index expressions rewritten to C++.",
        "",
        "#pragma once",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace harfrust::ot::arabic_pua {",
        "",
    ]
    for name, (ty, values) in arrays.items():
        cty = {"u8": "uint8_t", "u16": "uint16_t"}[ty]
        lines.append(f"/// Port of `{name}`.")
        lines.append(f"inline constexpr {cty} {name}[{len(values)}] = {{")
        for k in range(0, len(values), 16):
            lines.append("    " + ", ".join(values[k:k + 16]) + ",")
        lines.append("};")
        lines.append("")

    # `arabic_pua_b4` is a nibble read.
    lines += [
        "/// Port of `arabic_pua_b4`.",
        "[[nodiscard]] inline uint8_t arabic_pua_b4(const uint8_t* a, size_t i) {",
        "    return uint8_t((a[i >> 1] >> ((i & 1) << 2)) & 15);",
        "}",
        "",
    ]

    # The two map functions, taken from the Rust source with the expression
    # rewritten. Both share the `if u < N { leaf } else { 0 }` shape.
    for fname in ("arabic_pua_simp_map", "arabic_pua_trad_map"):
        body, limit = extract_fn(src, fname, "")
        lines.append(f"/// Port of `{fname}`.")
        if fname == "arabic_pua_simp_map":
            expr = re.search(r"arabic_pua_u16\[(.*)\] as u16", body, re.S).group(1)
            cpp = "size_t(arabic_pua_u16[" + rewrite(expr) + "])"
        else:
            expr = re.search(r"arabic_pua_u16\[309usize\s*\+?\s*(.*?)\] as u16", body, re.S)
            # Safer: take everything after `arabic_pua_u16[` up to `] as u16`.
            start = body.index("(arabic_pua_u16[") + len("(arabic_pua_u16[")
            stop = body.rindex("] as u16")
            cpp = "size_t(arabic_pua_u16[" + rewrite(body[start:stop]) + "])"
        lines.append(f"[[nodiscard]] inline uint16_t {fname}(size_t u) {{")
        lines.append(f"    if (u >= {limit}) return 0;")
        lines.append(f"    return uint16_t({cpp});")
        lines.append("}")
        lines.append("")

    lines += ["} // namespace harfrust::ot::arabic_pua", ""]
    pathlib.Path(out_path).write_text("\n".join(lines), encoding="utf-8", newline="")
    print("written", out_path)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
