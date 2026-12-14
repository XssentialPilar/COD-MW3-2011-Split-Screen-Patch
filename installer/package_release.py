"""Verify the embedded resources and prepare the two Windows downloads."""

import argparse
from hashlib import sha256
from pathlib import Path
import struct
import zipfile
import zlib

import pefile
from language_bundle import text_entries, BASES

from build_installer import PATCH_SHA256, PAYLOAD_MAGIC, STOCK_SHA256, VERSION, components, verify_xp_pe


def require(ok, message):
    if not ok:
        raise ValueError(message)


def checksum(name, data):
    return f"{sha256(data).hexdigest()}  {name}\n"


def package(setup, pads):
    require(setup.name == "MW3_Native_SplitScreen_Setup.exe", "Use the published setup filename")
    require(setup.stat().st_size < 64*1024**2, "Unexpected volume in public installer")
    verify_xp_pe(setup)
    files = components(pads)
    binary = setup.read_bytes()
    with pefile.PE(data=binary, fast_load=True) as pe:
        pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_RESOURCE"]])
        group = next(e for e in pe.DIRECTORY_ENTRY_RESOURCE.entries if e.id == 10)
        resources = {}
        for entry in group.directory.entries:
            require(len(entry.directory.entries) == 1, "Unexpected language variant")
            data = entry.directory.entries[0].data.struct
            resources[entry.id] = pe.get_data(data.OffsetToData, data.Size)
    texts = list(text_entries())
    expected = list(range(101, 102 + len(files))) + [row[0] for row in texts]
    require(len(texts) == 28 and sorted(resources) == expected, "Missing translations or unexpected payload")
    for number, base, name, size, digest in texts:
        stream = zlib.decompressobj(-15)
        data = stream.decompress(resources[number], size + 1)
        require(stream.eof and not stream.unused_data and len(data)==size and sha256(data).hexdigest()==digest,
                f"Invalid text or glyph data for {BASES[base]}/{name}")
    print("Verified 26 text indexes and both matching glyph pages")
    magic, version, _, size, original, target = struct.unpack_from("<4I32s32s", resources[101])
    require((magic, version) == (PAYLOAD_MAGIC, 2), "Unexpected patch format")
    require((original.hex(), target.hex()) == (STOCK_SHA256, PATCH_SHA256), "Wrong game build")
    require(len(zlib.decompress(resources[101][80:], -15)) == size, "Broken patch")
    for number, (name, data) in enumerate(files.items(), 102):
        require(zlib.decompress(resources[number], -15) == data, f"Stale component {name}")

    # Ship only the verified installer, English guides and redistributable notices.
    setup_hash = checksum(setup.name, binary)
    members = {
        setup.name: binary,
        "SHA256-Setup.txt": setup_hash.encode("ascii"),
        "Guide.txt": files["Guia.txt"],
        "Controllers.md": files["Mandos.md"],
    }
    for name in ("KENNEY-LICENSE.txt", "SDL3-LICENSE.txt", "OPUS-LICENSE.txt"):
        members[name] = files[name]
    archive = setup.with_name(f"MW3_Native_SplitScreen_{VERSION}.zip")
    with zipfile.ZipFile(archive, "w") as out:
        for name, data in members.items():
            out.writestr(zipfile.ZipInfo(name), data, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    with zipfile.ZipFile(archive) as check:
        require(check.namelist() == list(members), "Unexpected files in archive")
        for name, data in members.items():
            require(check.read(name) == data, f"Archive mismatch for {name}")
    sums = setup_hash + checksum(archive.name, archive.read_bytes())
    setup.with_name("SHA256SUMS.txt").write_bytes(sums.encode("ascii"))
    print(sums, end="")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("setup", type=Path)
    parser.add_argument("pads", type=Path)
    args = parser.parse_args()
    package(args.setup, args.pads)
