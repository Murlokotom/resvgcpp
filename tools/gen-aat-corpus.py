"""Build the AAT test corpus index from fonts already on the machine.

The pinned Rust baselines ship no font with a single AAT table, so the AAT engine
has no corpus to run on. Windows system fonts do carry `kern` (85 of 145 on a
stock install), which exercises the pair-kerning path end to end.

This script writes `test/svg/aat-corpus.json`: for each font, the AAT tables it
carries and the `kern` encoding/format set. `test/cpp/harfrust_aat_corpus_test.cpp`
reads that index and, for every font present on the machine, compares the port
against the crate.

Fonts are *referenced*, never copied: they are not redistributable, and the file
that reads the index skips a font that is not installed.
"""

import json
import pathlib
import struct
import sys

AAT_TAGS = ("morx", "mort", "kerx", "kern", "trak", "ankr", "feat", "ltag")

# The curated subset the AAT comparison runs on. The scan below still reports
# every font it finds, but only these are written to the index: comparing 85
# system fonts is slow and most of them exercise the same code path.
CURATED = ["arial.ttf", "verdana.ttf", "pala.ttf", "tahoma.ttf", "monbaiti.ttf"]
OUT = pathlib.Path(__file__).resolve().parents[2] / "test" / "svg" / "aat-corpus.json"


def table_directory(data: bytes):
    if data[:4] == b"ttcf":
        if len(data) < 16:
            return {}
        offset = struct.unpack(">I", data[12:16])[0]
        return table_directory(data[offset:]) if offset + 12 <= len(data) else {}
    if len(data) < 12:
        return {}
    num_tables = struct.unpack(">H", data[4:6])[0]
    if 12 + num_tables * 16 > len(data):
        return {}
    out = {}
    for i in range(num_tables):
        at = 12 + i * 16
        tag = data[at:at + 4].decode("latin1")
        off, length = struct.unpack(">II", data[at + 8:at + 16])
        out[tag] = (off, length)
    return out


def kern_shape(data: bytes, tables):
    """Return {"encoding": "OT"|"AAT", "formats": [...]} for the `kern` table."""
    if "kern" not in tables:
        return None
    off, length = tables["kern"]
    body = data[off:off + length]
    if len(body) < 4:
        return None
    if struct.unpack(">H", body[0:2])[0] == 0:
        n = struct.unpack(">H", body[2:4])[0]
        encoding, at, formats, header = "OT", 4, [], 6
    else:
        if len(body) < 8:
            return None
        n = struct.unpack(">I", body[4:8])[0]
        encoding, at, formats, header = "AAT", 8, [], 8
    for _ in range(min(n, 64)):
        if at + header > len(body):
            break
        sub_len = (struct.unpack(">H", body[at + 2:at + 4])[0]
                   if encoding == "OT" else struct.unpack(">I", body[at:at + 4])[0])
        coverage = struct.unpack(">H", body[at + 4:at + 6])[0]
        formats.append((coverage & 0xFF00) >> 8 if encoding == "OT" else coverage & 0xFF)
        if sub_len == 0 or at + sub_len > len(body):
            break
        at += sub_len
    return {"encoding": encoding, "formats": sorted(set(formats))}


def main(dirs):
    entries = []
    for d in dirs:
        for path in sorted(pathlib.Path(d).rglob("*")):
            if path.suffix.lower() not in (".ttf", ".otf", ".ttc"):
                continue
            try:
                data = path.read_bytes()
                tables = table_directory(data)
            except (OSError, struct.error):
                continue
            aat = sorted(t for t in AAT_TAGS if t in tables)
            if not aat:
                continue
            entries.append({
                "name": path.name,
                "path": str(path),
                "aat_tables": aat,
                "kern": kern_shape(data, tables),
            })

    total = len(entries)
    entries = [e for e in entries if e["name"] in CURATED]

    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(json.dumps({
        "note": ("Fonts referenced, not redistributed. Absent fonts are skipped by "
                 "the test that reads this file."),
        "generated_by": "resvgcpp/tools/gen-aat-corpus.py",
        "fonts": entries,
    }, indent=2) + "\n", encoding="utf-8")
    print(f"{total} fonts scanned, {len(entries)} curated -> {OUT}")
    for e in entries[:5]:
        print(" ", e["name"], e["aat_tables"], e["kern"])


if __name__ == "__main__":
    main(sys.argv[1:] or [r"C:\Windows\Fonts"])
