"""Bind the verified IW5SP client globals to the guest on its drawing thread.

The PC compiler folded localClientNum into thousands of absolute operands.
Changing CG_GetLocalClientGlobals alone leaves the inlined callers on J1.
Only the pinned SP build, its cg/hand operands and enumerated handle operations
are supported. The PE generator verifies the instruction bytes before editing.
"""

import struct


CG = 0x96F098
CG_SIZE = 0x388AC
HANDS = 0xA7606C
HANDS_SIZE = 0x28
BLUR_OFFSET = 0x38C98
SHAKE_OFFSET = BLUR_OFFSET + 2 * 0x1C
FIRST_PERSON_OFFSET = SHAKE_OFFSET + 2 * 0x94 + 4 + 2 * 16
CONTEXT_SIZE = FIRST_PERSON_OFFSET + 2 * (72 + 24 + 4) + 4  # hands, aim, draw fractions and J2 stance
THREAD_OFFSET = CG_SIZE + HANDS_SIZE
HANDLE_MAP_SIZE = 0x1008
REGIONS = (("player cg", CG, CG + CG_SIZE),
           ("player hands", HANDS, HANDS + HANDS_SIZE),
           ("player scene pointer", 0xA760F4, 0xA760F8))

# These literals are decimal 9,999,999 and 10,000,000 (time conversion).
# The effect and camera entries replay their own stock or guest load.
NON_POINTER_LITERALS = {0x98967F, 0x989680}
HANDLE_MAP_OPERANDS = (
    (0x41727E, "66 89 04 4D"), (0x421B24, "0F BF 04 45"),
    (0x47E634, "0F BF 04 4D"), (0x47E65A, "66 89 14 4D"),
    (0x481F81, "BE"), (0x48C418, "66 89 0C 55"), (0x4D75D3, "68"),
    (0x4FC761, "BE"), (0x509D81, "BE"),
)
# PC rendering passes local client zero. Keep queued FX handles permanently
# unique, even after the main thread leaves the guest context.
HANDLE_PRODUCERS = (
    (0x45F587, "8D 84 00 00 08 00 00", "B8 02 08 00 00"),
    (0x4C5249, "8D 84 50 00 08 00 00", "8D 80 02 08 00 00"),
    (0x51E808, "8D 84 48 00 08 00 00", "8D 80 02 08 00 00"),
    (0x57806C, "8D 84 43 00 08 00 00", "8D 83 02 08 00 00"),
    (0x579122, "8D 94 4D 00 08 00 00", "8D 95 02 08 00 00"),
)


def bind_player_contexts(pe, staged, decoded, data, code_va, code, context_entry):
    def file_offset(site):
        return pe.get_offset_from_rva(site - pe.OPTIONAL_HEADER.ImageBase)

    def checked(site, expected):
        offset = file_offset(site)
        if staged[offset:offset + len(expected)] != expected:
            raise ValueError(f"Unverified IW5 player instruction at {site:#x}")
        return offset

    def edit_literal(site, prefix, old, new):
        prefix = bytes.fromhex(prefix)
        offset = checked(site, prefix + struct.pack("<I", old))
        struct.pack_into("<I", staged, offset + len(prefix), new)

    # These globals are outside cg. PC has just one of each: indexing the
    # second blur with stride 0x1C formerly landed inside the first shake.
    # Rebase every producer, tick, clear, save and sample as a unit.
    for site, prefix, field in (
        (0x463FC3, "83 3C B5", 4), (0x463FCB, "8D 34 B5", 0),
        (0x4AD54F, "8D 04 8D", 0), (0x4FC503, "3B 3C B5", 0),
        (0x4FC50A, "8D 34 B5", 0), (0x536A0D, "D9 04 8D", 0x18),
    ):
        edit_literal(site, prefix, 0x952894 + field, data + BLUR_OFFSET + field)
    for site, prefix in ((0x41F03A, "05"), (0x4240F1, "81 C1"),
                         (0x4E387F, "05"), (0x54C666, "81 C3")):
        edit_literal(site, prefix, 0x9528B0, data + SHAKE_OFFSET)

    handles = data + CONTEXT_SIZE
    for site, prefix in HANDLE_MAP_OPERANDS:
        edit_literal(site, prefix, 0x17BBEC0, handles)
    for site in (0x481FA8, 0x4FC784, 0x509DA8):
        edit_literal(site, "81 FE", 0x17BCEC4, handles + HANDLE_MAP_SIZE)
    edit_literal(0x4D75CC, "68", 0x1004, HANDLE_MAP_SIZE)

    def jump(at, to):
        return b"\xe9" + struct.pack("<i", to - (at + 5))

    def bind(site, native, guest):
        offset = checked(site, native)
        start = code_va + len(code)
        # Save flags and EAX, compare the thread actually presenting J2 with
        # the current x86 TEB.ClientId.UniqueThread, then replay the original
        # instruction with the original stack, flags and register values.
        if site in (0x4FC524, 0x4FC529):
            # scr_blur may arrive outside the draw scope. After pushfd the
            # explicit client argument of 4FC4F0 is at [esp+14h].
            select = bytes.fromhex("9C 83 7C 24 14 01")
        else:
            select = (bytes.fromhex("9C 50 64 A1 24 00 00 00 3B 05") +
                      struct.pack("<I", data + THREAD_OFFSET) + b"\x58")
        select += bytes([0x74, 1 + len(native) + 5])
        code.extend(select + b"\x9d" + native)
        code.extend(jump(code_va + len(code), site + len(native)))
        code.extend(b"\x9d" + guest)
        code.extend(jump(code_va + len(code), site + len(native)))
        staged[offset:offset + len(native)] = jump(site, start).ljust(len(native), b"\x90")

    sites = {}
    for ref in decoded:
        site, value = ref.instruction_va, ref.operand_va
        if ref.region not in ("player cg", "player hands", "player scene pointer") or site in (0x42C3AE, 0x42C49B):
            continue
        if ref.form == "immediate" and value in NON_POINTER_LITERALS:
            continue
        # The cleanup adapter handles slot 1 directly; stock slot 0 retains
        # its own record and native register-indexed teardown implementation.
        if 0x464820 <= site < 0x4648B0:
            continue
        original = ref.instruction_bytes
        if len(original) < 5 or ref.assembly.split()[0] in ("call", "jmp", "ret"):
            raise ValueError(f"Unexpected client reference at {site:#x}")
        guest = sites.setdefault(site, bytearray(original))
        old = struct.pack("<I", value)
        if original.count(old) != 1:
            raise ValueError(f"Ambiguous client operand at {site:#x}")
        pos = original.index(old)
        if ref.region == "player cg":
            target = data + value - CG
        elif ref.region == "player hands":
            target = data + CG_SIZE + value - HANDS
        else:
            target = data + THREAD_OFFSET + 8
        struct.pack_into("<I", guest, pos, target)
    # 44CA30 publishes input sensitivity, weapon/offhand, view motion and
    # latched buttons before it draws the scene. The PC enters with render
    # slot zero for both cameras. Route these four publishers to the owner.
    bind(0x44CA5B, bytes.fromhex("8B 74 24 0C 51"), bytes.fromhex("BE 01 00 00 00 51"))
    # The stock instruction converts one frame's duration to x87. Sample the
    # owning hand at the point the engine actually advances its animation.
    site = 0x40CE3F
    del sites[site]
    native = bytes.fromhex("DB 05 74 4B 98 00")
    offset = checked(site, native)
    start = code_va + len(code)
    stub = bytearray.fromhex("9C 60 FF 37 56 54 6A 10 E8")  # DObj, hand, args, op
    stub += struct.pack("<i", context_entry - (start + len(stub) + 4))
    stub += bytes.fromhex("83 C4 10 50 DB 04 24 83 C4 04 61 9D")
    code.extend(stub)
    code.extend(jump(code_va + len(code), site + len(native)))
    staged[offset:offset + len(native)] = jump(site, start) + b"\x90"

    for site, guest in sorted(sites.items()):
        native = pe.get_data(site - pe.OPTIONAL_HEADER.ImageBase, len(guest))
        bind(site, native, guest)
    for site, native, guest in HANDLE_PRODUCERS:
        bind(site, bytes.fromhex(native), bytes.fromhex(guest))
    # End iterators can point past the array, even into the next global. Only
    # these CMP immediates are bounds. Reads of those global addresses are real.
    for site, prefix, end in ((0x42D3F7, "81 FE", 0xA76098),
                              (0x4662E9, "81 FE", 0xA76094),
                              (0x53CF89, "81 FF", 0xA760A4),
                              (0x577D42, "81 FE", 0xA76094)):
        prefix = bytes.fromhex(prefix)
        bind(site, prefix + struct.pack("<I", end),
             prefix + struct.pack("<I", data + CG_SIZE + end - HANDS))
    return len(sites)
