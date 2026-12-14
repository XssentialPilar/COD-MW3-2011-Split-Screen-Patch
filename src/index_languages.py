"""Build a private, reversible IW5 language index from installed SP fastfiles.

Run with the primary game root followed by additional game roots. The index
contains local game data. Never put it in the repository or the installer.
"""
import argparse
import hashlib
from collections import Counter
from pathlib import Path
import re
import struct
import zlib

from menu_languages import LOCALES
FF = b"IWffu100\x01\x00\x00\x00"
# Serialized LocalizeEntry consists of a value and key. Both can be inline,
# or a repeated value can reference the virtual string block.
INLINE = b"\xff" * 4
RECORD = re.compile(rb"(?:(?:\xff{8})([^\0\xff]{0,4095})\0|(...0)\xff{4})([A-Z][A-Za-z0-9_ ./+-]{1,126})\0", re.S)
SUB = (b"SUBTITLE_", b"VIDSUBTITLES_")


def entries(data):
    start = 0
    while True:
        start = data.find(INLINE * 2, start)
        if start < 0:
            return
        m = RECORD.match(data, start)
        if not m:
            start += 1
            continue
        values, aliases, rows = {}, [], []
        while m:
            val, ref, key = m.groups()
            if val is not None:
                values[start - 8 * len(rows)] = val
            else:
                ref = int.from_bytes(ref, "little") - 0x30000000
                aliases.append(ref)
            rows.append((key, val, ref))
            start = m.end()
            m = RECORD.match(data, start)
        # Each record contributes 8 temporary bytes outside the virtual
        # string stream. Resolve references only with an unambiguous alignment.
        delta = None
        if len(set(aliases)) >= 4:
            candidates = Counter(offset - ref for ref in sorted(set(aliases))[:32]
                                 for offset in values)
            best = candidates.most_common(2)
            if best and best[0][1] >= 4 and (len(best) == 1 or best[0][1] >= best[1][1] + 3):
                delta = best[0][0]
        for key, val, ref in rows:
            if val is None and delta is not None:
                val = values.get(ref + delta)
            if val and b"_" in key and not re.search(rb"[\x01-\x08\x0b\x0c\x0e-\x1f]", val):
                yield key, val


def read_zone(file):
    with file.open("rb") as stream:
        header = stream.read(21)
        if not header.startswith(FF):
            return {}
        inflater = zlib.decompressobj()
        data = bytearray()
        while chunk := stream.read(1024 * 1024):
            data.extend(inflater.decompress(chunk, 512 * 1024**2 - len(data)))
            if len(data) >= 512 * 1024**2:
                raise ValueError("Oversized fastfile")
        if not inflater.eof or inflater.unused_data or len(data) < 60 or int.from_bytes(data[:4], "little") + 44 != len(data):
            raise ValueError(f"Invalid fastfile {file.name}")
    return dict(entries(data))


def primary_name(root):
    with (root / "localization.txt").open("rb") as config:
        return config.readline(128).decode("utf-8-sig").strip().lower()


def collect(root, name=None):
    if name is None:
        name = primary_name(root)
    if name not in LOCALES:
        raise ValueError("Unsupported language")
    folder = root / "zone" / name
    if not folder.is_dir() or folder.is_symlink():
        raise ValueError("Missing native language directory")
    tables = {}
    for f in sorted(folder.glob("*.ff")):
        if f.is_symlink() or f.name.startswith(("mp_", "patch_mp_", "localized_")) or f.name.endswith("_mp.ff"):
            continue
        table = read_zone(f)
        if table:
            tables[f.name] = table

    for f in sorted((root / "zone/dlc").glob(name + "_*.ff")):
        if f.is_symlink():
            continue
        table = read_zone(f)
        if table:
            tables[f.name[len(name)+1:]] = table
    return name, tables


def discover(root, primary):
    """Only offer SP pairs for which content anchors exist."""
    for name in UI:
        zone = root / "zone" / name
        if name == primary or not zone.is_dir() or zone.is_symlink():
            continue
        try:
            candidate = collect(root, name)
        except (OSError, ValueError, zlib.error) as error:
            print(f"Skipping {name} text: {error}")
            continue
        if any(identify(*candidate)):
            yield candidate


# Content anchors come from the observed SP installations. Treat the locale
# in the path as a claim until the actual payload agrees with it.
UI = {
    "english": (b"OPTIONS", b"Audio", b"Video", b"Controls"),
    "spanish": (b"OPCIONES", b"Sonido", b"Imagen", b"Controles"),
}
CAPTIONS = {
    "english": (b"The jammer's 500 meters north", b"There's a clocktower in Hereford"),
    "spanish": (b"El inhibidor est\xe1 a 500 metros", b"En la torre del reloj de Hereford"),
}
VOICE_SAMPLE = "sound/voiceovers/manhattan/manhattan_snd_2_28.wav"
VOICE_HASH = {
    "english": "ae0a5c5f0448eaf402806be2d1301a408c9f46311010641671a0dd9e1e1de3f8",
    "spanish": "c202b7676b52b7653c6b41491645fe9f9e38aab50adefaaca328ac939a4a5ffc",
}


def identify(name, tables):
    ui = tables.get("code_post_gfx.ff", {})
    keys = (b"MENU_OPTIONS_UPPER_CASE", b"MENU_AUDIO", b"MENU_VIDEO", b"MENU_CONTROLS")
    menu = tuple(ui.get(k) for k in keys) == UI.get(name)
    mission = tables.get("ny_manhattan.ff", {}).get(b"SUBTITLE_MANHATTAN_SND_LEGIT15", b"")
    movie = tables.get("common.ff", {}).get(b"VIDSUBTITLES_CASTLE_CINE_VIDEO11_1", b"")
    if name not in CAPTIONS:
        return menu, False
    a, b = CAPTIONS[name]
    return menu, a in mission and b in movie


def coverage(native, other, caption):
    expected = {(file, key) for file, table in native.items() for key in table
                if key.startswith(SUB) == caption}
    matched = {(f, k) for f, k in expected if k in other.get(f, {})}
    # Some keys are aliases in only one locale. Reject missing maps, incomplete
    # packs and tiny samples while retaining verified translations on retail SP.
    minimum = 3000 if caption else 7000
    return (len(matched) >= minimum and len(matched) * 100 >= len(expected) * 98
            and {f for f, k in matched} == {f for f, k in expected})


def audio(root, language):
    from zipfile import BadZipFile
    try:
        return read_audio(root, language)
    except (BadZipFile, OSError, ValueError, zlib.error, RuntimeError) as error:
        print(f"Skipping {language} audio: {error}")
        return {}, [0] * 16


def read_audio(root, language):
    from zipfile import ZipFile
    banks = [0] * 16
    samples = {}
    sample_hash = None
    for file in sorted((root / "main").glob(f"localized_{language}_iw??.iwd")):
        slot = int(file.stem[-2:])
        if slot >= len(banks) or file.is_symlink():
            raise ValueError("Unsupported voice bank")
        with ZipFile(file) as archive:
            for item in archive.infolist():
                key = item.filename.lower().replace("\\", "/")
                if item.is_dir() or not key.startswith(("sound/voiceovers/", "sound/battlechatter/")):
                    continue
                if not key.endswith(".wav") or item.file_size > 64*1024**2:
                    raise ValueError("Unexpected voice asset")
                data = archive.read(item)  # verifies CRC even for deflated audio
                if (len(data) < 44 or data[:4] != b"RIFF" or data[8:12] != b"WAVE" or
                        int.from_bytes(data[4:8], "little") + 8 != len(data)):
                    raise ValueError(f"Invalid voice file in {file.name}")
                if key == VOICE_SAMPLE:
                    sample_hash = hashlib.sha256(data).hexdigest()
                samples[key] = item.CRC
                banks[slot] = len(archive.infolist())
    if not sample_hash or sample_hash != VOICE_HASH.get(language) or len(samples) < 19000:
        raise ValueError("Unrecognized or incomplete voice pack")
    return samples, banks


def digest(data):
    h = 2166136261
    for byte in data:
        h = ((h ^ byte) * 16777619) & 0xffffffff
    return h


def build(primary, alternate, base_audio, alt_audio):
    source, native = primary
    target, other = alternate
    if source == target:
        raise ValueError("Both installations use the same language")
    if source not in UI or target not in UI:
        raise ValueError("Unverified language pair for native asset indexing")
    voices, banks = alt_audio
    baseline = base_audio[0]
    if (not baseline or baseline.keys() != voices.keys() or
            sum(v != baseline[k] for k, v in voices.items()) < len(baseline)//2):
        banks = [0] * 16

    pairs = {}
    for file, table in native.items():
        for key, value in table.items():
            text = other.get(file, {}).get(key)
            if not text:
                continue
            # An alias may be shared across zones. Never guess between two
            # different translations for the same key and source value.
            if pairs.setdefault((key, value), text) != text:
                pairs[key, value] = None
    keys = {k for (k, v), w in pairs.items() if w}
    ui1, sub1 = identify(source, native)
    ui2, sub2 = identify(target, other)
    flags = int(ui1 and ui2 and coverage(native, other, False))
    if sub1 and sub2 and coverage(native, other, True):
        flags |= 2
    if any(banks):
        flags |= 4
    if not flags:
        raise ValueError("No verified language channels")
    print(f"{source} -> {target}: {len(keys)} keys, "
          f"{sum(k.startswith(SUB) for k in keys)} caption keys, "
          f"{len(voices) if any(banks) else 0} matching voice paths")
    return serialize(source, target, flags, banks, pairs)


def serialize(source, target, flags, banks, pairs):
    strings = bytearray()
    offsets = {}
    def add(s):
        if s not in offsets:
            offsets[s] = len(strings)
            strings.extend(s + b"\0")
        return offsets[s]
    records = sorted((digest(k), add(k), add(v), add(w)) for (k, v), w in pairs.items() if w and w != v)
    payload = struct.pack("<16I", *banks) + b"".join(struct.pack("<4I", *r) for r in records) + strings
    header = struct.pack("<8I", 0x324c574d, LOCALES.index(source), LOCALES.index(target),
                         flags, len(records), len(strings), len(payload), digest(payload))
    if len(header) + len(payload) > 2*1024**2:
        raise ValueError("Language table exceeds the reserved arena")
    return header + payload


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("additional", type=Path, nargs="?",
                        help="Optional second installation. Defaults to scanning the game's own zone folders.")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    primary = collect(args.game)
    source = args.additional or args.game
    candidates = ([collect(source)] if args.additional else list(discover(source, primary[0])))
    if not candidates:
        print("No verified additional SP text in this installation.")
        return
    base_audio = audio(args.game, primary[0])
    for alt in candidates:
        data = build(primary, alt, base_audio, audio(source, alt[0]))
        path = (args.output or args.game) / ("mw3ss_" + alt[0] + ".bin")
        with path.open("xb") as output:
            output.write(data)


if __name__ == "__main__":
    main()
