"""Compile the mod's UTF-8 labels for each of the IW5 SP language pages."""
import json
from pathlib import Path
import re

# The first three IDs are part of the original local preferences format.
LOCALES = ("english", "spanish", "russian", "french", "german", "italian", "british",
           "polish", "czech", "chinese", "taiwanese", "japanese", "korean", "thai")
ENCODINGS = ("ascii", "cp1252", "cp1251", "cp1252", "cp1252", "cp1252", "ascii",
             "cp1250", "cp1250", "gbk", "big5", "cp932", "cp949", "cp874")
ENGINE_IDS = (0, 4, 6, 1, 2, 3, 5, 7, 14, 11, 9, 10, 8, 12)


def label_limit(key):
    # Space for user names, status suffixes, control values and the trailing NUL.
    return {"GUEST 2": 23, "Name and soldier - ": 24, "USE PROFILE: ": 40,
            "CONFIRM DELETE: ": 40, "Use once - ": 40, "Use profile - ": 40,
            "ACTIVE: ": 24, "  [NEW PROFILE]": 32, "  [SAVED]": 32,
            "Soldier - Delta Bravo": 47, "Soldier - Delta Alpha": 47,
            " >   Square add   Triangle delete": 59, " >   X add   Y delete": 59,
            "Accept - ": 40, "Profile name": 23, "Session only": 27}.get(key, 63)


def catalog(source):
    rows = json.loads(source.read_text(encoding="utf-8"))
    keys = set()
    for row in rows:
        if len(row) != len(LOCALES) or row[0] in keys:
            raise ValueError(f"Missing language or duplicate menu string {row[0]!r}")
        key = row[0]
        keys.add(key)
        for value, encoding in zip(row, ENCODINGS):
            data = value.encode(encoding)
            if (not data.strip() or len(data) > label_limit(key) or
                    any(c < 32 or c == 127 for c in data) or
                    re.findall(r"\^\d", value) != re.findall(r"\^\d", key) or
                    len(key)-len(key.rstrip()) != len(value)-len(value.rstrip())):
                raise ValueError(f"Invalid menu string {value!r} for {key!r}")
    return rows


def compile_catalog(source: Path, output: Path) -> None:
    def literal(value, encoding):
        return '"' + ''.join(chr(c) if 32 <= c < 127 and c not in (34, 92)
                             else f'\\{c:03o}' for c in value.encode(encoding)) + '"'

    rows = catalog(source)
    lines = ["{" + ", ".join(literal(s, cp) for s, cp in zip(row, ENCODINGS)) + "},"
             for row in rows]
    output.write_text("\n".join(lines) + "\n", encoding="ascii")
    output.with_name("menu_limits.inc").write_text(
        ", ".join(str(label_limit(row[0])) for row in rows) + "\n", encoding="ascii")
