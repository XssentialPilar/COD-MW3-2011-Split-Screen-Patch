"""Embed both text sets in setup. Only the personal volume can carry recorded audio."""

from hashlib import sha256
import json
from pathlib import Path
import re
import struct
import zlib

TEXT_RESOURCE = 201


CATALOG = json.loads(Path(__file__).with_name("languages.json").read_bytes())
BASES = ("english", "spanish")


def entries():
    # Fixed order and destinations. No path or offset is read from an external archive.
    for i, language in enumerate(BASES):
        for kind in ("banks", "text"):
            for name, size, digest in CATALOG[language][kind]:
                if not (re.fullmatch(r"localized_"+language+r"_iw[0-9]{2}\.iwd" if kind == "banks"
                                     else r"mw3ss_[a-z]+\.bin", name)
                        and 0 < size < 512*1024**2 and re.fullmatch("[a-f0-9]{64}", digest)):
                    raise ValueError("Invalid input manifest")
                yield i, kind, name, size, digest


def voice_index(base):
    slots = CATALOG[BASES[1-base]]["slots"]
    payload = struct.pack("<16I", *slots)
    checksum = 2166136261
    for byte in payload:
        checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
    return struct.pack("<8I", 0x324c574d, base, 1-base, 4, 0, 0, len(payload), checksum) + payload


def personal_text(english, spanish):
    """Pin user-built indexes and their font without relaxing the native audio or zone checks."""
    import sys
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"src"))
    from index_languages import digest
    from menu_languages import LOCALES
    from prepare_text_packs import WIDE

    for base, folder in enumerate((english, spanish)):
        items = CATALOG[BASES[base]]["text"]
        font = folder/"mw3ss_font.bin"
        if font.is_symlink() or not 12 <= font.stat().st_size <= 9*1024**2:
            raise ValueError("Missing or oversized glyph page")
        page = font.read_bytes()
        magic, extra, checksum = struct.unpack_from("<3I", page)
        if (magic != 0x3154464d or not 0 < extra <= 5000 or len(page) != 12+(96+extra)*10+4096*2048
                or digest(page[12:]) != checksum):
            raise ValueError("Bad glyph page")
        for row in items:
            name = row[0]
            path = folder/name
            if path == font:
                data = page
            else:
                if path.is_symlink() or not 96 <= path.stat().st_size <= 2*1024**2:
                    raise ValueError(f"Invalid text file size for {name}")
                data = path.read_bytes()
                lang = path.stem.removeprefix("mw3ss_")
                magic, source, target, flags, rows, size, payload, check = struct.unpack_from("<8I", data)
                slots = struct.unpack_from("<16I", data, 32)
                if (magic != 0x324c574d or source != base or target != LOCALES.index(lang)
                        or not 1 <= rows <= 50000 or size != len(data)-96-16*rows
                        or payload != len(data)-32 or check != digest(data[32:])
                        or (target < 2 and (flags != 7 or list(slots) != CATALOG[lang]["slots"]))
                        or (target >= 2 and flags != (27 if lang in WIDE else 11))
                        or (lang in WIDE and slots[0] != checksum)):
                    raise ValueError(f"Incomplete or mismatched language index {name}")
            row[1:] = [len(data), sha256(data).hexdigest()]


def text_entries():
    """Check the exact filenames, base and count before assigning resource IDs."""
    expected = {"mw3ss_" + lang + ".bin" for lang in (
        "english", "spanish", "russian", "french", "german", "italian", "british", "polish",
        "czech", "chinese", "taiwanese", "japanese", "korean", "thai", "font")}
    index = TEXT_RESOURCE
    for base, lang in enumerate(BASES):
        rows = CATALOG[lang]["text"]
        if len(rows) != 14 or {row[0] for row in rows} != expected - {"mw3ss_"+lang+".bin"}:
            raise ValueError(f"Missing or unexpected text files for {lang}")
        for name, size, digest in rows:
            yield index, base, name, size, digest
            index += 1


def emit(work, resources, folders):
    def array(buf):
        return "{" + ",".join(map(str, buf)) + "}"

    def sha(value):
        return array(bytes.fromhex(value))

    ids = {}
    with resources.open("a", encoding="ascii") as rc:
        for resource, base, name, size, digest in text_entries():
            path = folders[base]/name
            if path.is_symlink() or path.stat().st_size != size:
                raise ValueError(f"Unexpected text input for {BASES[base]}/{name}")
            data = path.read_bytes()
            if sha256(data).hexdigest() != digest:
                raise ValueError(f"Unexpected text digest for {BASES[base]}/{name}")
            ids[base, name] = resource
            (work/f"{resource}.bin").write_bytes(zlib.compress(data, 9, wbits=-15))
            rc.write(f'\n{resource} RCDATA "{resource}.bin"\n')
    print(f"Packed {len(ids)} text and glyph resources for both bases")
    with (work/"media.h").open("w", encoding="ascii") as h:
        h.write("static const uint8_t zone_hash[][32] = {\n")
        for language in BASES:
            h.write(sha(CATALOG[language]["zone"]) + ",\n")
        h.write("};\nstatic const uint8_t voice_only[][96] = {\n")
        for i in range(2):
            h.write(array(voice_index(i)) + ",\n")
        h.write("};\nstatic const Media media[] = {\n")
        offset = 0
        for i, kind, name, size, digest in entries():
            resource = ids[i, name] if kind == "text" else 0
            h.write(f'{{L"{name}",{i},{resource},{size},{offset if not resource else 0}u,{sha(digest)}}},\n')
            if kind == "banks":
                offset += size
        if offset >= 0xf0000000:
            raise ValueError("Archive exceeds the installer limit")
        h.write(f"}};\nstatic const DWORD media_size = {offset}u;\n")


def embed(core, output, main):
    """Build a personal offline installer from the operator's own verified inputs."""
    if output.exists():
        raise FileExistsError(output)
    banks = 0
    output.parent.mkdir(exist_ok=True, parents=True)
    with core.open("rb") as src, output.open("xb") as out:
        try:
            out.write(src.read())
            for i, kind, name, size, digest in entries():
                if kind != "banks":
                    continue
                banks += 1
                path = main / name
                if path.is_symlink() or path.stat().st_size != size:
                    raise ValueError(f"Unexpected input size or link for {name}")
                found = sha256()
                with path.open("rb") as file:
                    while block := file.read(1024 * 1024):
                        found.update(block)
                        out.write(block)
                if found.hexdigest() != digest:
                    raise ValueError(f"Unexpected input digest for {name}")
        except BaseException:
            out.close()
            output.unlink()
            raise
    print(f"Verified both bases and {banks} audio archives, {output.stat().st_size:,} bytes")
