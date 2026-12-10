#!/usr/bin/env python3
"""Build the standalone Windows XP - Windows 11 MW3 Native Split Screen installer."""

import argparse
from pathlib import Path
import hashlib
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
import pefile

ROOT = Path(__file__).resolve().parent.parent
INST_DIR = Path(__file__).resolve().parent
OUTPUT_EXE = ROOT / "MW3_Native_SplitScreen_Setup.exe"
STOCK_SHA256 = "91948eeeab3338f8855f8d03d26f9f0e934cbcd7f21d26b80211ed4c7d650397"
PAYLOAD_MAGIC = 0x5033574D  # "MW3P"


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
    parser.add_argument("--output", type=Path, default=OUTPUT_EXE)
    args = parser.parse_args()
    compiler = shutil.which("i686-w64-mingw32-clang++")
    windres = shutil.which("i686-w64-mingw32-windres")
    if not compiler or not windres:
        parser.error("Add the LLVM-MinGW bin directory to PATH")
    with tempfile.TemporaryDirectory() as directory:
        build(Path(directory), args.stock, args.patched, args.output.resolve(), compiler, windres)
    return 0


def build(work: Path, stock: Path, patched: Path, output: Path, compiler: str, windres: str) -> None:
    payload_bin = work / "payload.bin"
    res_obj = work / "installer_res.o"
    cpp_obj = work / "installer.o"
    resources = work / "installer.rc"
    shutil.copyfile(INST_DIR / "installer.rc", resources)
    manifest = (INST_DIR / "installer.manifest").read_text(encoding="utf-8")
    (work / "installer.manifest").write_bytes(manifest.encode("utf-8"))

    print("1. Packing and compressing payload...")
    build_payload(payload_bin, stock, patched)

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
            str(output),
        ],
        check=True,
    )

    print("5. Auditing PE headers & XP import table...")
    verify_xp_pe(output)


if __name__ == "__main__":
    sys.exit(main())
