"""Transcribe harfrust's tag_reverse.rs, which is generated from HarfBuzz."""

import pathlib
import re
import sys

src = pathlib.Path(sys.argv[1]).read_text(encoding="utf-8")
out = pathlib.Path(sys.argv[2])

m = re.search(r"static OT_LANGUAGES_REVERSE: &\[\(\[u8; 4\], &str\)\] = &\[(.*?)\n\];", src, re.S)
if not m:
    raise SystemExit("table not found")
rows = re.findall(r'\(\*b"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)"\)', m.group(1))
print(f"{len(rows)} entries")

lines = [
    "// GENERATED FILE -- do not edit. Produced by",
    "// resvgcpp/tools/gen-harfrust-tag-reverse.py from",
    "// rust-libs/harfrust-0.16.1/src/tag_reverse.rs, which is generated from",
    "// HarfBuzz's `hb-ot-tag-table.hh` by `scripts/gen-tag-reverse.py`.",
    "",
    "#pragma once",
    "",
    "#include <cstddef>",
    "#include <cstdint>",
    "",
    "namespace harfrust::tag_reverse {",
    "",
    "/// Port of `OT_LANGUAGES_REVERSE`: (OpenType language tag, BCP 47), sorted by",
    "/// the tag so `Language::from_tag` can binary-search it.",
    "struct ReverseEntry {",
    "    uint8_t tag[4];",
    "    const char* language;",
    "};",
    "",
    f"inline constexpr ReverseEntry OT_LANGUAGES_REVERSE[{len(rows)}] = {{",
]
for tag, lang in rows:
    b = tag.encode("utf-8")
    assert len(b) == 4, (tag, b)
    t = ", ".join(f"0x{c:02X}" for c in b)
    esc = lang.replace("\\", "\\\\").replace('"', '\\"')
    lines.append(f'    {{{{{t}}}, "{esc}"}},')
lines += ["};", "", "} // namespace harfrust::tag_reverse", ""]
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text("\n".join(lines), encoding="utf-8", newline="")
print("written", out)
