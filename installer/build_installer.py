#!/usr/bin/env python3
"""Build the standalone Windows XP - Windows 11 MW3 Native Split Screen installer."""

import argparse
from pathlib import Path
import hashlib
import io
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
import zipfile
import pefile
import language_bundle

ROOT = Path(__file__).resolve().parent.parent
INST_DIR = Path(__file__).resolve().parent
OUTPUT_EXE = ROOT / "MW3_Native_SplitScreen_Setup.exe"
STOCK_SHA256 = "91948eeeab3338f8855f8d03d26f9f0e934cbcd7f21d26b80211ed4c7d650397"
PAYLOAD_MAGIC = 0x5033574D  # "MW3P"
VERSION = "1.2.5"
PATCH_SHA256 = "dfd90a522b8ec4c011dfff5623779de21da94e9258051084232f87b8220c2715"
PADS_HASHES = {
    "MW3Pads.dll": "0f8b018553a64b4547ce8aeabc9593588d99a94a5fb667f00685109f6ef2ec6d",
    "SDL3.dll": "7edca2cb5de04f788dff650791f28d2f47c3e9dd55a8eaf847254a0a3dbbb13c",
    "SDL3-LICENSE.txt": "1c040b8271b37e5076359f8fd54240e371114112924d2df81ef87c7d6a1dfdfd",
    "OPUS-LICENSE.txt": "01e1167d54a096d123cf6dfbbeb19587278845c6481d2d66d545669846079551",
}
# Accept only verified prior builds. Never replace an
# unrelated executable just because an old stock backup happens to exist.
UPGRADE_FROM = (
    "896997adf6f52fab3e14e2ef1cf1bdbfd7afd0d2a43e21e17311ef09c80e066f",  # 1.2.4
    "81c5fc6fbf03da9d5fc242068dc59037f51d29a08de83ff9f9c57550497946d6",  # 1.2.3
    "d0c8a263d6ea9d0c59353983f7ba75cdba8834e4732aacd545080df5e33c1ed0",  # 1.2.2
    "87bbba55db5b3daee4ac8da1748119872767485a4fa60fcacabb687060f2aa08",  # 1.2.0 and 1.2.1
    "e8b91b0b426f70794aed81db4080d865312da24a9861de0b0d89323e3874e55c",  # 1.1.0
    "ee1d9e1f41adb8be4783adc06b0bb992e89a2a827464eee3ab3c24f5bab45f64",  # preview
    "38c6b9fd00828c2217e4d11781a878b48ce4d96940cb225ebc75992045084d4d",  # 1.0.0
    "56a31cfa01b061a83ccbcf122ac0774a6f8724b9e8394a2cb608772824e2d731",  # preview
    "c834011b0ef81aca43908fc7bce2d50b37317e3919097aac0cd9e975d9e533e7",
    "98c4dc40ca219e0b138e13684cfa17766c96ae6225995da0755e89bde8a1064e",
)


def hd_catalog() -> bytes:
    """Keep every variant available offline, including the unbound designs."""
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as archive:
        for platform, count in (("xbox", 99), ("playstation", 136)):
            base = ROOT / "assets" / platform
            icons = sorted((base / "HD").glob("*.png"))
            if len(icons) != count:
                raise ValueError(f"Incomplete {platform} catalog, expected {count} PNGs")
            for path in icons + [base / "preview.png", base / "README.md"]:
                data = path.read_bytes() if path.suffix == ".png" else path.read_text(encoding="utf-8").encode("utf-8")
                if path.suffix == ".png" and not data.startswith(b"\x89PNG\r\n\x1a\n"):
                    raise ValueError(f"Invalid PNG: {path}")
                archive.writestr(zipfile.ZipInfo(path.relative_to(ROOT / "assets").as_posix()), data)
        for name in ("index.json", "License.txt"):
            archive.writestr(zipfile.ZipInfo("playstation/" + name), (ROOT / "assets/playstation" / name).read_text(encoding="utf-8").encode("utf-8"))
    return out.getvalue()


def components(pads: Path) -> dict[str, bytes]:
    # Strict allowlist. Never package the running game's log, device IDs,
    # account details, local controls, profile store or an entire game folder.
    files = {}
    for name, expected in PADS_HASHES.items():
        data = (pads / name).read_bytes()
        if hashlib.sha256(data).hexdigest() != expected:
            raise ValueError(f"Unexpected 1.2.5 dependency: {name}")
        files[name] = data
    files["pads.ini"] = (ROOT / "pads/pads.ini").read_text(encoding="utf-8").replace("\n", "\r\n").encode("utf-8")
    files["pads.default.ini"] = files["pads.ini"]
    files["Guia.txt"] = (INST_DIR / "Guia.txt").read_text(encoding="utf-8").replace("\n", "\r\n").encode("utf-8-sig")
    # Keep the offline runtime guide independent of the repository landing page.
    files["Mandos.md"] = (ROOT / "pads/CONTROLLERS.md").read_text(encoding="utf-8").replace(
        "../assets/playstation/index.json", "Prompts-HD.zip").encode("utf-8")
    files["KENNEY-LICENSE.txt"] = (ROOT / "assets/playstation/License.txt").read_text(encoding="utf-8").encode("utf-8")
    files["Prompts-HD.zip"] = hd_catalog()
    return files


def write_bundle(work: Path, resources: Path, pads: Path) -> None:
    def sha_bytes(hex_hash):
        return "{" + ",".join(str(i) for i in bytes.fromhex(hex_hash)) + "}"

    with resources.open("a", encoding="utf-8") as rc, (work / "bundle.h").open("w", encoding="utf-8") as h:
        h.write("static const uint8_t known_builds[][32] = {\n")
        for digest in (STOCK_SHA256, PATCH_SHA256, *UPGRADE_FROM):
            h.write(sha_bytes(digest) + ",\n")
        h.write("};\nstatic const Component components[] = {\n")
        for resource, (name, data) in enumerate(components(pads).items(), 102):
            digest = hashlib.sha256(data).hexdigest()
            (work / f"{resource}.bin").write_bytes(zlib.compress(data, 9, wbits=-15))
            rc.write(f'\n{resource} RCDATA "{resource}.bin"\n')
            h.write(f'{{L"{name}",{resource},{len(data)},{sha_bytes(digest)}}},\n')
            print(f"  {name}: {len(data):,} bytes, SHA-256 {digest}")
        h.write("};\n")


ALLOWED_XP_DLLS = {
    "kernel32.dll",
    "user32.dll",
    "gdi32.dll",
    "comctl32.dll",
    "shell32.dll",
    "advapi32.dll",
    "ole32.dll",
}


def build_payload(payload_path: Path, stock_path: Path, patched_path: Path) -> None:
    stock, patched = stock_path.read_bytes(), patched_path.read_bytes()
    stock_hash = hashlib.sha256(stock).digest()
    if stock_hash.hex() != STOCK_SHA256 or len(patched) <= len(stock):
        raise ValueError("Expected the supported stock executable and a larger patched build")
    patched_hash = hashlib.sha256(patched).digest()
    if patched_hash.hex() != PATCH_SHA256:
        raise ValueError("This setup requires the verified 1.2.5 local co-op build")
    for platform in ("xbox", "playstation"):
        atlas = (ROOT / "assets" / platform / "buttons.bgra").read_bytes()
        if not atlas or atlas not in patched:
            raise ValueError(f"Missing {platform} runtime atlas")
    delta = bytearray(patched)
    for index, value in enumerate(stock):
        delta[index] ^= value
    compressor = zlib.compressobj(level=9, wbits=-15)
    data = compressor.compress(delta) + compressor.flush()
    header = struct.pack("<4I32s32s", PAYLOAD_MAGIC, 2, len(stock), len(patched), stock_hash, patched_hash)
    payload_path.write_bytes(header + data)
    print(f"Packed {len(data):,} bytes of differences; patched SHA-256: {patched_hash.hex()}")


def verify_xp_pe(exe_path: Path) -> None:
    pe = pefile.PE(str(exe_path), fast_load=True)
    pe.parse_data_directories(
        directories=[
            pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"],
            pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_RESOURCE"],
        ]
    )
    opt = pe.OPTIONAL_HEADER
    assert pe.FILE_HEADER.Machine == 0x14C, f"Expected x86 PE32, got 0x{pe.FILE_HEADER.Machine:X}"
    assert opt.Magic == 0x10B, f"Expected PE32 magic 0x10B, got 0x{opt.Magic:X}"
    assert opt.Subsystem == 2, f"Expected WINDOWS_GUI subsystem, got {opt.Subsystem}"
    assert (opt.MajorOperatingSystemVersion, opt.MinorOperatingSystemVersion) <= (5, 1), (
        f"OS version too high for XP: {opt.MajorOperatingSystemVersion}.{opt.MinorOperatingSystemVersion}"
    )
    assert (opt.MajorSubsystemVersion, opt.MinorSubsystemVersion) <= (5, 1), (
        f"Subsystem version too high for XP: {opt.MajorSubsystemVersion}.{opt.MinorSubsystemVersion}"
    )
    imports = []
    for entry in pe.DIRECTORY_ENTRY_IMPORT:
        dll = entry.dll.decode("ascii", "ignore").lower()
        imports.append(dll)
        if dll not in ALLOWED_XP_DLLS:
            raise AssertionError(f"Forbidden non-XP / CRT DLL import detected: {dll}")
    info = pe.VS_FIXEDFILEINFO[0]
    assert info.FileVersionMS == info.ProductVersionMS == 0x10002
    assert info.FileVersionLS == info.ProductVersionLS == 0x50000
    assert not (info.FileFlags & 2), "Unexpected prerelease flag"
    assert pe.get_overlay_data_start_offset() is None, "Private volume cannot be published"
    assert opt.CheckSum == pe.generate_checksum()
    pe.close()
    sha = hashlib.sha256(exe_path.read_bytes()).hexdigest()
    print(f"\nVERIFIED XP-11 PE32: {exe_path}")
    print(f"  Size: {exe_path.stat().st_size:,} bytes")
    print(f"  SHA-256: {sha}")
    print(f"  OS/Subsys: {opt.MajorOperatingSystemVersion}.{opt.MinorOperatingSystemVersion} / "
          f"{opt.MajorSubsystemVersion}.{opt.MinorSubsystemVersion} (Windows XP SP2+ -> Windows 11)")
    print(f"  Imports ({len(imports)}): {', '.join(imports)}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stock", type=Path)
    parser.add_argument("patched", type=Path)
    parser.add_argument("--pads", type=Path, help="Verified x86 modules and SDL3/Opus notices")
    parser.add_argument("--output", type=Path, default=OUTPUT_EXE)
    inputs = parser.add_mutually_exclusive_group()
    inputs.add_argument("--text", type=Path, nargs=2, metavar=("EN_BASE", "ES_BASE"),
                        help="Verified translation directories (default: staging/languages/english and spanish)")
    inputs.add_argument("--personal", type=Path, nargs=3, metavar=("MAIN","EN_BASE","ES_BASE"),
                        help="Embed both verified local banks and the two private sets of text indexes")
    args = parser.parse_args()
    compiler = shutil.which("i686-w64-mingw32-clang++")
    windres = shutil.which("i686-w64-mingw32-windres")
    if not compiler or not windres:
        parser.error("Add the LLVM-MinGW bin directory to PATH")
    with tempfile.TemporaryDirectory() as directory:
        pads = args.pads or args.patched.parent / "mw3-pads"
        output = args.output.resolve()
        if output in (args.stock.resolve(), args.patched.resolve()):
            parser.error("Output must be separate from both game files")
        folders = args.personal[1:] if args.personal else args.text
        if not folders:
            folders = [ROOT/"staging"/"languages"/lang for lang in language_bundle.BASES]
        # Only personal builds can substitute newly generated local translations.
        if args.personal:
            language_bundle.personal_text(*folders)
        else:
            for _, base, name, size, _ in language_bundle.text_entries():
                path = folders[base]/name
                if not path.is_file() or path.stat().st_size != size:
                    parser.error(f"Missing or incomplete text input for {language_bundle.BASES[base]}/{name}")
        core = Path(directory)/"core.exe" if args.personal else output
        build(Path(directory), args.stock, args.patched, core, compiler, windres, pads, folders)
        if args.personal:
            language_bundle.embed(core, output, args.personal[0])
    return 0


def build(work: Path, stock: Path, patched: Path, output: Path, compiler: str, windres: str, pads: Path, folders) -> None:
    payload_bin = work / "payload.bin"
    res_obj = work / "installer_res.o"
    cpp_obj = work / "installer.o"
    resources = work / "installer.rc"
    shutil.copyfile(INST_DIR / "installer.rc", resources)
    manifest = (INST_DIR / "installer.manifest").read_text(encoding="utf-8")
    (work / "installer.manifest").write_bytes(manifest.encode("utf-8"))

    print("1. Packing and compressing payload...")
    build_payload(payload_bin, stock, patched)
    write_bundle(work, resources, pads)
    language_bundle.emit(work, resources, folders)

    print("2. Compiling Win32 resources (manifest + compressed payload)...")
    subprocess.run(
        [windres, "-I", str(work), str(resources), "-O", "coff", "-o", str(res_obj)],
        check=True,
    )

    print("3. Compiling freestanding Win32 XP-11 installer (zero CRT)...")
    subprocess.run(
        [
            compiler,
            "-Os",
            "-m32",
            "-fno-exceptions",
            "-fno-rtti",
            "-fno-stack-protector",
            "-mno-stack-arg-probe",
            "-ffreestanding",
            "-fno-threadsafe-statics",
            "-Wall",
            "-Wextra",
            "-I", str(work),
            "-c",
            str(INST_DIR / "installer.cpp"),
            "-o",
            str(cpp_obj),
        ],
        check=True,
    )

    print("4. Linking standalone PE32 (subsystem 5.01 / Windows XP)...")
    subprocess.run(
        [
            compiler,
            "-m32",
            "-nostdlib",
            "-s",
            "-Wl,--subsystem,windows:5.01",
            "-Wl,--no-insert-timestamp",
            "-Wl,--major-os-version=5",
            "-Wl,--minor-os-version=1",
            "-Wl,--major-subsystem-version=5",
            "-Xlinker", "--stack=2097152,131072",
            "-Wl,--minor-subsystem-version=1",
            "-Wl,-e,_WinMainCRTStartup@0",
            str(cpp_obj),
            str(res_obj),
            "-lkernel32",
            "-luser32",
            "-lgdi32",
            "-lcomctl32",
            "-lshell32",
            "-ladvapi32",
            "-lole32",
            "-luuid",
            "-o",
            str(work / "setup.exe"),
        ],
        check=True,
    )

    print("5. Auditing PE headers & XP import table...")
    candidate = work / "setup.exe"
    with pefile.PE(str(candidate), fast_load=True) as pe:
        pe.OPTIONAL_HEADER.CheckSum = pe.generate_checksum()
        data = pe.write()
    candidate.write_bytes(data)
    verify_xp_pe(candidate)
    output.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(candidate, output)
    print(f"Created {output}")


if __name__ == "__main__":
    sys.exit(main())
