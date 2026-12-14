"""Verify the split-screen findings against the exact installed PC builds."""

import argparse
import hashlib
import re
import struct
import subprocess
from pathlib import Path
from typing import NamedTuple

import pefile


BUILDS = {
    "iw5sp.exe": (
        "91948eeeab3338f8855f8d03d26f9f0e934cbcd7f21d26b80211ed4c7d650397",
        {
            0x42C478: "E8 43 98 FD FF",
            0x405D18: "33 C0 E9 91 88 17 00",
            0x57E5C1: "2B 05 C8 8A A9 00",
            0x57E5E3: "89 0D C8 8A A9 00 E8 92 FE FF FF",
            0x57E5EE: "69 DB 5C BE 00 00 81 C3 B0 63 B3 00",
            0x57E609: "FF 80 70 10 00 00 8B 88 70 10 00 00 83 E1 3F C1 E1 06",
            0x57E61B: "8D 7C 01 70 B9 10 00 00 00 8D 74 24 0C F3 A5",
            0x429353: "A3 0C 22 B4 00",
            0x4388C3: "69 C0 5C BE 00 00 C6 80 B0 63 B3 00 00",
            0x42976B: "A3 10 22 B4 00",
            0x42938A: "A3 1C 22 B4 00",
            0x429AAE: "68 7C 22 B4 00 68 D0 6E 51 00 68 78 3B 84 00",
            0x429A8D: "68 88 22 B4 00 68 30 F4 57 00 68 D4 BC 84 00",
            0x55883A: "89 70 04 89 48 08 8B 15 D8 07 75 01 89 10",
            0x57D315: "69 F6 30 02 00 00 89 44 24 0C 81 C6 D8 8A A9 00",
            0x42943E: "A3 08 8D A9 00",
            0x5DF010: "C3 CC CC CC",
            0x4B9F9E: "E8 0D 6B 02 00",
            0x693BBF: "E8 EC CE E4 FF",
            0x4E0BB3: "A1 28 D9 1C 02 8B 08 8B 91 A8 00 00 00 83 C4 04 50 FF D2",
            0x4A2237: "E8 24 82 06 00",
            0x50A47A: "69 F6 18 36 00 00 81 C6 90 BD A9 00",
            0x50A4C0: "8B BE 70 10 00 00 8B C7 2B 86 74 10 00 00",
            0x50A4D2: "83 F8 20 7E 05 B8 20 00 00 00",
            0x50A4F4: "E8 C7 81 F3 FF",
            0x4426CC: "69 FF 78 3E 00 00 81 C7 C8 2A E0 01 B9 10 00 00 00 50 F3 A5",
            0x48D3A7: "69 DB 70 02 00 00 56 81 C3 D8 7A 19 01 8B 83 0C 01 00 00",
            0x499A74: "68 F0 7C 00 00 6A 00 68 94 EC DF 01",
            0x499AC7: "89 8E 74 3E 00 00",
            0x515FBC: "C7 05 F0 10 93 00 01 00 00 00 74 24",
            0x515FC8: "8B 15 28 8A D5 01 89 15 F0 10 93 00",
            0x5161B6: "68 88 61 01 00 57 BB 02 00 00 00 68 48 1D 38 01",
            0x5161D0: "89 1D FC 7E 39 01",
            0x5161DE: "C7 05 D0 7E 39 01 48 1D 38 01",
            0x516220: "89 01 05 C4 B0 00 00 81 C1 70 02 00 00 83 EA 01 75 EE",
            0x441766: "69 C9 88 01 00 00 83 B9 18 62 B3 00 03",
            0x510694: "BE 10 62 B3 00",
            0x5106B8: "81 C6 88 01 00 00 47 81 FE 98 63 B3 00 7C D9",
            0x429537: "A3 98 63 B3 00",
            0x42971C: "A3 9C 63 B3 00",
            0x42936F: "A3 A0 63 B3 00",
            0x57D80F: "BB B0 63 B3 00 E8 27 FF FF FF 83 C4 08 F7 05 44 74 B3 00",
            0x530543: "68 5C BE 00 00 6A 00 68 B0 63 B3 00",
            0x530562: "68 18 36 00 00 6A 00 68 90 BD A9 00",
            0x429657: "A3 A8 F3 A9 00",
            0x47D7BC: "68 60 E1 84 00 A3 8C EC DF 01 E8 25 C0 09 00",
            0x47D7D9: "A3 80 6E E0 01",
            0x4856CD: "68 98 22 00 00 6A 00 68 78 61 96 00 E8 02 1B 2B 00",
            0x48572E: "89 B0 78 61 96 00",
            0x4314A1: "A3 10 84 96 00",
            0x61D094: "8B 34 81 0F B6 46 04",
            0x6138D7: "8B 49 0C 56 8B 34 81",
            0x419E49: "69 F6 00 32 00 00 68 00 32 00 00 8D 9E F0 2E 96 00",
            0x419E5D: "E8 7E D3 31 00",
            0x4B0752: "8B 15 18 84 96 00 D9 1C 24 D9 42 0C",
            0x4A2304: "C7 80 18 62 B3 00 06 00 00 00",
        },
    ),
    "iw5mp.exe": (
        "741ea53ee4d2693f006383f23eeecbfc316447df16d713bc15921b0a1cb9f067",
        {
            0x490D3F: "E8 0C 7C 2E 00 83 F8 01 7E 0F",
            0x778950: "B8 01 00 00 00 C3",
            0x50C290: "C3 CC CC CC",
        },
    ),
}


CLIENT_REGIONS = (
    ("client state", 0xB363B0, 0xB4220C),
    ("interface context", 0x966178, 0x968410),
    ("local entity free-list head", 0x962EEC, 0x962EF0),
    ("local entity pool", 0x962EF0, 0x9660F0),
    ("local entity active-list head", 0x9660F0, 0x966154),
    ("view perturbation state", 0xA863B8, 0xA86700),
    ("view perturbation counters", 0xA86704, 0xA86714),
    ("view perturbation history", 0xA86718, 0xA86A60),
    ("local target state", 0x94D290, 0x94E0F0),
    ("input", 0xA98AD8, 0xA98D08),
    ("local command queue", 0xA9BD90, 0xA9F3A8),
    ("connection state", 0xB36210, 0xB36398),
)
CONNECTION_LOOP_BOUNDS = {
    (0x48B50A, 0xB363A0),
    (0x5106BF, 0xB36398),
}


class ClientReference(NamedTuple):
    region: str
    instruction_va: int
    operand_va: int
    form: str
    instruction_bytes: bytes
    assembly: str


def client_references(path, regions=CLIENT_REGIONS):
    """Read decoded operands. An operand can be a bound or an address."""
    instruction = re.compile(r"^\s*([0-9a-f]+):\s+((?:[a-f0-9]{2}\s+)+)(.*)$")
    literal = re.compile(r"\b0x([0-9a-f]{6,8})\b")
    memory = re.compile(r"\[([^\]]+)\]")
    scan = subprocess.run(
        ["llvm-objdump", "-d", "--x86-asm-syntax=intel", str(path)],
        check=True,
        stdout=subprocess.PIPE,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    for line in scan.stdout.splitlines():
        match = instruction.match(line)
        if not match:
            continue
        address, hex_bytes, asm = match.groups()
        instruction_va = int(address, 16)
        raw = bytes.fromhex(hex_bytes)
        seen = set()
        for operand in literal.finditer(asm):
            target = int(operand[1], 16)
            region = next((label for label, start, end in regions
                           if start <= target < end), None)
            is_bound = (instruction_va, target) in CONNECTION_LOOP_BOUNDS
            if not (region or is_bound) or target in seen or struct.pack("<I", target) not in raw:
                continue
            seen.add(target)
            if is_bound:
                region, form = "connection state", "loop bound"
            else:
                expr = next((part for part in memory.finditer(asm)
                             if part.start(1) <= operand.start() < part.end(1)), None)
                if expr is None:
                    form = "immediate"
                else:
                    form = "absolute memory" if expr[1] == operand[0] else "memory with register"
            yield ClientReference(region, instruction_va, target, form, raw, " ".join(asm.split()))


def inventory_client_references(path):
    print("\nClient operand candidates, for manual review")
    print("region\tinstruction VA\toperand VA\tform\tbytes\tinstruction")
    for ref in client_references(path):
        print(f"{ref.region}\t0x{ref.instruction_va:X}\t0x{ref.operand_va:X}\t{ref.form}\t"
              f"{ref.instruction_bytes.hex(' ')}\t{ref.assembly}")


def inspect(path):
    expected_digest, checks = BUILDS[path.name]
    data = path.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    if digest != expected_digest:
        raise ValueError(f"{path.name}: unsupported build (SHA-256 {digest})")

    pe = pefile.PE(data=data, fast_load=True)
    if pe.FILE_HEADER.Machine != 0x14C or pe.OPTIONAL_HEADER.Magic != 0x10B:
        raise ValueError(f"{path.name}: expected PE32 x86")

    print(f"{path.name} SHA-256 {digest}")
    image_base = pe.OPTIONAL_HEADER.ImageBase
    for va, hex_bytes in checks.items():
        expected = bytes.fromhex(hex_bytes)
        rva = va - image_base
        actual = pe.get_data(rva, len(expected))
        if actual != expected:
            raise ValueError(f"{path.name}: bytes changed at VA 0x{va:X}")
        offset = pe.get_offset_from_rva(rva)
        print(f"  VA 0x{va:08X}  file 0x{offset:06X}  {actual.hex(' ')}")

    if path.name == "iw5sp.exe":
        stride = struct.unpack("<I", pe.get_data(0x57E5F0 - image_base, 4))[0]
        base = struct.unpack("<I", pe.get_data(0x57E5F6 - image_base, 4))[0]
        second_base = base + stride
        ring = second_base + 0x70
        count = second_base + 0x1070
        print(f"  P2 base 0x{second_base:08X}, console variable pointer at base")
        print(f"  P2 ring [0x{ring:08X}, 0x{count:08X}) overlaps command records")
        print(f"  P2 sequence counter would increment [0x{count:08X}]")
        input_stride = struct.unpack("<I", pe.get_data(0x57D317 - image_base, 4))[0]
        input_base = struct.unpack("<I", pe.get_data(0x57D321 - image_base, 4))[0]
        print(f"  P2 input base 0x{input_base + input_stride:08X} aliases cl_anglespeedkey")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game_dir", type=Path)
    parser.add_argument("--client-references", action="store_true",
                        help="inventory x86 client operand candidates using llvm-objdump")
    args = parser.parse_args()
    try:
        for name in BUILDS:
            inspect(args.game_dir / name)
        if args.client_references:
            inventory_client_references(args.game_dir / "iw5sp.exe")
    except (OSError, ValueError, pefile.PEFormatError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
