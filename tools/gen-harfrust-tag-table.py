#!/usr/bin/env python3
"""Generates the C++ OpenType language-tag tables of the harfrust port.

`tag_table.rs` is `gen-tag-table.py` output: a 1499-entry language table plus a
`tags_from_complex_language` function whose branches are a fixed set of shapes
(`lang_matches`, `strncmp && subtag_matches`, `subtag_matches`, `==`, and
`extend_from_slice` with one or more tags). Both are transcription, so they are
generated rather than retyped, and `--check` fails if the committed file drifts.

Usage:
    python tools/gen-harfrust-tag-table.py [--check]
"""

from __future__ import annotations

import argparse
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parent.parent
RUST = REPO / "rust-libs" / "harfrust-0.16.1" / "src" / "tag_table.rs"
OUT = HERE.parent / "harfrust" / "src" / "tag_table.hpp"

BANNER = """\
// GENERATED FILE -- do not edit.
//
// Produced by resvgcpp/tools/gen-harfrust-tag-table.py from
// rust-libs/harfrust-0.16.1/src/tag_table.rs, which is itself
// `gen-tag-table.py` output from HarfBuzz.
//
// Two things are transcribed: `OPEN_TYPE_LANGUAGES`, the BCP 47 -> OpenType
// language-system mapping, and `tags_from_complex_language`, whose branches are
// a fixed set of shapes that are translated one for one.
"""


def parse_languages(text: str) -> list[tuple[str, str]]:
    body_start = text.index("pub(crate) static OPEN_TYPE_LANGUAGES")
    body_end = text.index("pub fn tags_from_complex_language")
    body = text[body_start:body_end]
    rows = re.findall(r'LangTag \{ language: lang\(b"([^"]*)"\),\s+tag: Tag::new\(b"([^"]*)"\) \}',
                      body)
    if len(rows) != 1499:
        raise SystemExit(f"parsed {len(rows)} language rows, expected 1499")
    return rows


def translate_condition(cond: str) -> str:
    cond = cond.strip()
    cond = cond.replace("&language[1..]", "language.substr(1)")

    m = re.fullmatch(r'lang_matches\((.+?), "([^"]*)"\)', cond)
    if m:
        return f'lang_matches({m.group(1)}, "{m.group(2)}")'

    m = re.fullmatch(
        r'strncmp\((.+?), "([^"]*)", (\d+)\) && subtag_matches\(language, "([^"]*)"\)', cond)
    if m:
        return (f'strncmp({m.group(1)}, "{m.group(2)}", {m.group(3)})'
                f' && subtag_matches(language, "{m.group(4)}")')

    m = re.fullmatch(r'subtag_matches\(language, "([^"]*)"\)', cond)
    if m:
        return f'subtag_matches(language, "{m.group(1)}")'

    m = re.fullmatch(r'language\.substr\(1\) == "([^"]*)"', cond)
    if m:
        return f'language.substr(1) == "{m.group(1)}"'

    raise SystemExit(f"unparsed condition: {cond!r}")


def indent_of(line: str) -> int:
    return len(line) - len(line.lstrip(" "))


class Translator:
    def __init__(self, lines: list[str]):
        self.lines = lines
        self.i = 0
        self.out: list[str] = []

    def peek(self) -> str | None:
        while self.i < len(self.lines):
            line = self.lines[self.i]
            stripped = line.strip()
            if not stripped or stripped.startswith("//"):
                self.i += 1
                continue
            return line
        return None

    def emit(self, level: int, text: str) -> None:
        self.out.append("    " * level + text)

    def parse_block(self, base_indent: int, level: int) -> None:
        """Parses statements until a `}` at `base_indent` (not consumed)."""
        while True:
            line = self.peek()
            if line is None:
                return
            ind = indent_of(line)
            stripped = line.strip()
            if ind < base_indent:
                return
            if ind == base_indent and stripped == "}":
                return

            if ind != base_indent:
                raise SystemExit(f"unexpected indent: {line!r}")

            self.i += 1

            if stripped == "false":
                self.emit(level, "return false;")
                continue
            if stripped == "return true;":
                self.emit(level, "return true;")
                continue

            m = re.match(r"if (.*) \{$", stripped)
            if m:
                self.emit(level, f"if ({translate_condition(m.group(1))}) {{")
                self.parse_block(base_indent + 4, level + 1)
                # Consume the closing brace.
                closing = self.peek()
                if closing is None or closing.strip() != "}":
                    raise SystemExit("expected a closing brace for if")
                self.i += 1
                self.emit(level, "}")
                continue

            if stripped == "match language.as_bytes()[0] {":
                self.emit(level, "switch (uint8_t(language.empty() ? 0 : language[0])) {")
                self.parse_match(level + 1)
                closing = self.peek()
                if closing is None or closing.strip() != "}":
                    raise SystemExit("expected a closing brace for match")
                self.i += 1
                self.emit(level, "}")
                continue

            if stripped.startswith("tags.push("):
                tag = re.search(r'Tag::new\(b"([^"]*)"\)', stripped)
                if not tag:
                    raise SystemExit(f"unparsed push: {stripped}")
                self.emit(level, f'tags.push(Tag::from_bytes("{tag.group(1)}"));')
                continue

            if stripped.startswith("let possible_tags = &["):
                tags = []
                while True:
                    nxt = self.peek()
                    if nxt is None:
                        raise SystemExit("unterminated possible_tags")
                    self.i += 1
                    if nxt.strip().startswith("];"):
                        break
                    t = re.search(r'Tag::new\(b"([^"]*)"\)', nxt)
                    if t:
                        tags.append(t.group(1))
                for t in tags:
                    self.emit(level, f'tags.push(Tag::from_bytes("{t}"));')
                continue

            if stripped.startswith("tags.extend_from_slice("):
                continue

            raise SystemExit(f"unparsed statement: {stripped!r}")

    def parse_match(self, level: int) -> None:
        while True:
            line = self.peek()
            if line is None:
                return
            stripped = line.strip()
            if stripped == "}":
                return
            self.i += 1

            m = re.match(r"b'(.)' => \{$", stripped)
            if m:
                self.emit(level, f"case '{m.group(1)}': {{")
                self.parse_block(indent_of(line) + 4, level + 1)
                closing = self.peek()
                if closing is None or closing.strip() != "}":
                    raise SystemExit("expected a closing brace for match arm")
                self.i += 1
                self.emit(level + 1, "break;")
                self.emit(level, "}")
                continue

            if stripped == "_ => {}":
                self.emit(level, "default: break;")
                continue

            raise SystemExit(f"unparsed match arm: {stripped!r}")


def translate_function(text: str) -> str:
    start = text.index("pub fn tags_from_complex_language")
    body = text[start:]
    lines = body.splitlines()[1:]  # skip the signature line
    tr = Translator(lines)
    tr.out = ["bool tags_from_complex_language(std::string_view language, ThreeTags& tags) {"]
    tr.parse_block(4, 1)
    tr.out.append("    return false;")
    tr.out.append("}")
    return "\n".join(tr.out)


def generate() -> str:
    raw = RUST.read_text(encoding="utf-8", errors="replace")
    languages = parse_languages(raw)
    function = translate_function(raw)

    parts = [BANNER, "#pragma once", "", "#include <array>", "#include <cstddef>",
             "#include <cstdint>", "#include <string_view>", "", '#include "tag.hpp"', "",
             "namespace harfrust::tag_table {", ""]

    parts.append("/// Port of `LangTag`: a BCP 47 language prefix and the OpenType")
    parts.append("/// language-system tag it maps to.")
    parts.append("struct LangTag {")
    parts.append("    std::array<uint8_t, 4> language{};")
    parts.append("    Tag tag;")
    parts.append("};")
    parts.append("")

    parts.append("/// Port of `OPEN_TYPE_LANGUAGES`, in the order the Rust table states.")
    parts.append("inline constexpr std::array<LangTag, %d> OPEN_TYPE_LANGUAGES = {{" % len(languages))
    for lang_text, tag in languages:
        padded = (lang_text + "\0\0\0\0")[:4]
        bytes_text = ", ".join(str(b) for b in padded.encode("latin-1", errors="replace"))
        parts.append('    {{%s}, Tag::from_bytes("%s")},' % (bytes_text, tag))
    parts.append("}};")
    parts.append("")

    parts.append("// Port of `ThreeTags`: the at-most-three tags a language resolves to.")
    parts.append("class ThreeTags {")
    parts.append("public:")
    parts.append("    static constexpr size_t CAPACITY = 3;")
    parts.append("")
    parts.append("    /// Port of `SmallVec::push`: the fourth tag is dropped, which the")
    parts.append("    /// callers guard against with `is_full`.")
    parts.append("    void push(Tag tag) {")
    parts.append("        if (len_ < CAPACITY) items_[len_++] = tag;")
    parts.append("    }")
    parts.append("    [[nodiscard]] bool is_full() const { return len_ >= CAPACITY; }")
    parts.append("    /// Port of `SmallVec::left`: how many more fit.")
    parts.append("    [[nodiscard]] size_t left() const { return CAPACITY - len_; }")
    parts.append("    [[nodiscard]] size_t size() const { return len_; }")
    parts.append("    [[nodiscard]] const Tag* data() const { return items_; }")
    parts.append("    [[nodiscard]] const Tag& operator[](size_t i) const { return items_[i]; }")
    parts.append("    [[nodiscard]] const Tag* begin() const { return items_; }")
    parts.append("    [[nodiscard]] const Tag* end() const { return items_ + len_; }")
    parts.append("")
    parts.append("private:")
    parts.append("    Tag items_[CAPACITY]{};")
    parts.append("    size_t len_ = 0;")
    parts.append("};")
    parts.append("")
    parts.append("}")
    parts.append("")

    parts.append("namespace harfrust::tag_table {")
    parts.append("")
    parts.append("/// Port of `lang_matches`: `language` starts with `spec`, followed by")
    parts.append("/// nothing or a `-`.")
    parts.append("bool lang_matches(std::string_view language, std::string_view spec) {")
    parts.append("    if (language.substr(0, spec.size()) != spec) return false;")
    parts.append("    return language.size() == spec.size() ||")
    parts.append('           (language.size() > spec.size() && language[spec.size()] == \'-\');')
    parts.append("}")
    parts.append("")
    parts.append("/// Port of `subtag_matches`: `subtag` occurs in `language` at a")
    parts.append("/// boundary.")
    parts.append("bool subtag_matches(std::string_view language, std::string_view subtag) {")
    parts.append("    for (size_t i = 0; i + subtag.size() <= language.size(); ++i) {")
    parts.append("        if (language.substr(i, subtag.size()) != subtag) continue;")
    parts.append("        if (i + subtag.size() == language.size()) return true;")
    parts.append("        const char c = language[i + subtag.size()];")
    parts.append("        const bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||")
    parts.append("                          (c >= '0' && c <= '9');")
    parts.append("        if (!alnum) return true;")
    parts.append("    }")
    parts.append("    return false;")
    parts.append("}")
    parts.append("")
    parts.append("/// Port of `strncmp`: the first `n` bytes of `language` are `spec`.")
    parts.append("bool strncmp(std::string_view language, std::string_view spec, size_t n) {")
    parts.append("    return language.substr(0, n) == spec.substr(0, n);")
    parts.append("}")
    parts.append("")
    parts.append("/// Port of `tags_from_complex_language`.")
    parts.extend(function.splitlines())
    parts.append("")
    parts.append("} // namespace harfrust::tag_table")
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
