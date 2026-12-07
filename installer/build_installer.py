#!/usr/bin/env python3
"""Build the standalone Windows XP - Windows 11 MW3 Native Split Screen installer."""

from pathlib import Path
import hashlib
import struct
import subprocess
import sys
import zlib
import pefile

ROOT = Path(__file__).resolve().parent.parent
INST_DIR = Path(__file__).resolve().parent
STAGED = ROOT / "Resolved second view lab" / "staged-full-fix-manual"
OUTPUT_EXE = ROOT / "MW3_Native_SplitScreen_Setup.exe"

LLVM_BIN = Path(
    r"C:\Users\DiegoPorro\AppData\Local\Microsoft\WinGet\Packages"
    r"\MartinStorsjo.LLVM-MinGW.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe"
    r"\llvm-mingw-20261020-ucrt-x86_64\bin"
)
CLANGXX = LLVM_BIN / "i686-w64-mingw32-clang++.exe"
WINDRES = LLVM_BIN / "i686-w64-mingw32-windres.exe"

PAYLOAD_MAGIC = 0x5033574D  # "MW3P"
FILES_TO_PACK = [
    ("iw5sp.exe", STAGED / "iw5sp.exe", 1),   # bit 0 = core patched executable
    ("splash.bmp", STAGED / "splash.bmp", 2), # bit 1 = required runtime asset
    ("logo.bmp", STAGED / "logo.bmp", 2),     # bit 1 = required runtime asset
]

ALLOWED_XP_DLLS = {
    "kernel32.dll",
    "user32.dll",
    "gdi32.dll",
    "comctl32.dll",
    "shell32.dll",
    "advapi32.dll",
    "ole32.dll",
}


def build_payload(payload_path: Path) -> None:
    entries = []
    blobs = []
    header_size = 16
    entry_size = 64 + 4 + 4 + 4 + 4 + 32  # 112 bytes
    data_offset = header_size + len(FILES_TO_PACK) * entry_size

    for rel_name, src_path, flags in FILES_TO_PACK:
        if not src_path.is_file():
            raise FileNotFoundError(f"Missing payload source file: {src_path}")
        raw = src_path.read_bytes()
        sha = hashlib.sha256(raw).digest()
        comp_obj = zlib.compressobj(level=9, method=zlib.DEFLATED, wbits=-15)
        comp = comp_obj.compress(raw) + comp_obj.flush()
        rel_bytes = rel_name.encode("ascii")
        if len(rel_bytes) >= 64:
            raise ValueError(f"Path too long: {rel_name}")
        entries.append((rel_bytes.ljust(64, b"\0"), flags, len(raw), len(comp), data_offset, sha))
        blobs.append(comp)
        data_offset += len(comp)
        print(f"  Packed {rel_name:12s} raw={len(raw):>8d} -> deflate={len(comp):>8d} sha256={sha.hex()[:16]}...")

    with payload_path.open("wb") as f:
        f.write(struct.pack("<4I", PAYLOAD_MAGIC, 1, len(entries), 0))
        for rel_padded, flags, raw_sz, comp_sz, off, sha in entries:
            f.write(struct.pack("<64s4I32s", rel_padded, flags, raw_sz, comp_sz, off, sha))
        for b in blobs:
            f.write(b)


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
    payload_bin = INST_DIR / "payload.bin"
    res_obj = INST_DIR / "installer_res.o"
    cpp_obj = INST_DIR / "installer.o"

    print("1. Packing and compressing payload...")
    build_payload(payload_bin)

    print("2. Compiling Win32 resources (manifest + compressed payload)...")
    subprocess.run(
        [str(WINDRES), "-I", str(INST_DIR), str(INST_DIR / "installer.rc"), "-O", "coff", "-o", str(res_obj)],
        check=True,
    )

    print("3. Compiling freestanding Win32 XP-11 installer (zero CRT)...")
    subprocess.run(
        [
            str(CLANGXX),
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
            str(CLANGXX),
            "-m32",
            "-nostdlib",
            "-s",
            "-Wl,--subsystem,windows:5.01",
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
            str(OUTPUT_EXE),
        ],
        check=True,
    )

    # Clean intermediate build objects
    for tmp in (payload_bin, res_obj, cpp_obj):
        tmp.unlink(missing_ok=True)

    print("5. Auditing PE headers & XP import table...")
    verify_xp_pe(OUTPUT_EXE)
    return 0


if __name__ == "__main__":
    sys.exit(main())
