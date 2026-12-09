"""Transcribe harfrust's aat/layout.rs: the FEATURE_TYPE / FEATURE_SELECTOR
constants and the feature_mappings table.

These are Apple's own constants, converted to numbers upstream. The identifiers
and numbers are copied literally; the table is regenerated, not retyped.
"""

import pathlib
import re
import sys

src = pathlib.Path(sys.argv[1]).read_text(encoding="utf-8")
out = pathlib.Path(sys.argv[2])

# Constants: `pub const NAME: u8 = 0x..;` and the `class::` aliases.
consts = []
for m in re.finditer(r"pub const (\w+)\s*:\s*u(?:8|16|32)\s*=\s*([^;]+);", src):
    consts.append((m.group(1), m.group(2).strip()))

# Resolve simple aliases to numbers so the header needs no ordering.
table = dict(consts)


def resolve(name, depth=0):
    if depth > 8:
        raise SystemExit(f"unresolved: {name}")
    v = table.get(name)
    if v is None:
        return name
    v = v.strip()
    if re.fullmatch(r"(0x[0-9A-Fa-f]+|\d+)", v):
        return v
    if re.fullmatch(r"\w+", v):
        return resolve(v, depth + 1)
    return v


m = re.search(r"pub static feature_mappings: &\[FeatureMapping\] = &\[(.*?)\n\];", src, re.S)
rows = re.findall(r'FeatureMapping::new\(b"(\w+)", (\w+), (\w+), (\w+)\)', m.group(1))

lines = [
    "// GENERATED FILE -- do not edit. Produced by",
    "// resvgcpp/tools/gen-harfrust-aat-layout.py from",
    "// rust-libs/harfrust-0.16.1/src/aat/layout.rs, which holds Apple's AAT",
    "// feature constants and their OpenType feature-tag mapping.",
    "",
    "#pragma once",
    "",
    "#include <array>",
    "#include <cstdint>",
    "",
    "#include \"tag.hpp\"",
    "",
    "namespace harfrust::aat::layout {",
    "",
    "/// Port of the `FEATURE_TYPE_*` / `FEATURE_SELECTOR_*` constants.",
]
seen = set()
for name, _ in consts:
    if name in seen:
        continue
    seen.add(name)
    value = resolve(name)
    cty = "uint16_t" if int(value, 0) > 0xFF else "uint8_t"
    lines.append(f"inline constexpr {cty} {name} = {value};")

lines += [
    "",
    "/// Port of `FeatureMapping`.",
    "struct FeatureMapping {",
    "    Tag ot_feature_tag;",
    "    uint8_t aat_feature_type;",
    "    uint8_t selector_to_enable;",
    "    uint8_t selector_to_disable;",
    "};",
    "",
    f"/// Port of `feature_mappings`: {len(rows)} OpenType-to-AAT feature mappings,",
    "/// sorted by `ot_feature_tag` so `add_feature` can binary-search it.",
    f"inline constexpr std::array<FeatureMapping, {len(rows)}> feature_mappings = {{{{",
]
for tag, ftype, en, dis in rows:
    lines.append(
        f"    {{tag_from_bytes('{tag[0]}', '{tag[1]}', '{tag[2]}', '{tag[3]}'), {ftype}, {en}, {dis}}},")
lines += ["}};", "", "} // namespace harfrust::aat::layout", ""]

out.write_text("\n".join(lines), encoding="utf-8", newline="")
print(f"{len(consts)} constants, {len(rows)} mappings -> {out.name}")
