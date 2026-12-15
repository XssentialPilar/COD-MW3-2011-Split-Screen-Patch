"""Run the local PE's player contexts on x86 without starting MW3 or Direct3D.

Usage: python tests/test_split_player_context.py path/to/iw5sp.exe
Requires pefile and Unicorn. Only allocator/free callbacks use a test heap.
"""
import struct

from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBP, UC_X86_REG_EBX, UC_X86_REG_EDI, UC_X86_REG_EDX,
                               UC_X86_REG_EIP, UC_X86_REG_ESI, UC_X86_REG_ESP)

from iw5_player_bindings import BLUR_OFFSET, CG, CG_SIZE, CONTEXT_SIZE, HANDS, SHAKE_OFFSET


class Game:
    stack = 0x10010000
    stop = 0x1001FF00
    source = 0x10020000
    model = 0x10030000

    def __init__(self, path):
        pe = pefile.PE(path, fast_load=True)
        image = pe.OPTIONAL_HEADER
        self.cpu = Uc(UC_ARCH_X86, UC_MODE_32)
        self.cpu.mem_map(image.ImageBase, image.SizeOfImage)
        self.cpu.mem_write(image.ImageBase, pe.get_memory_mapped_image())
        self.cpu.mem_map(0x10000000, 0x90000)
        self.cpu.mem_map(0, 0x1000)  # Flat emulated FS, x86 TEB thread ID.
        self.put(0x24, 22)
        self.guest = self.word(0x4D75D4) - CONTEXT_SIZE
        self.arena = image.ImageBase + pe.sections[-2].VirtualAddress
        rx = image.ImageBase + pe.sections[-1].VirtualAddress
        call = rx + 0x2240 + 6
        assert self.cpu.mem_read(call, 1) == b"\xe8"
        self.module = call + 5 + struct.unpack("<i", self.cpu.mem_read(call + 1, 4))[0]
        self.live = {}
        self.heap = 0x10040000
        self.put(0x17BCEC4, 1)
        self.put(0x17BADB0, 2047)
        for address in (0x607F60, 0x48D5D0, 0x434270):
            self.cpu.hook_add(UC_HOOK_CODE, self.allocator, begin=address, end=address)

    def word(self, address):
        return struct.unpack("<I", self.cpu.mem_read(address, 4))[0]

    def put(self, address, value):
        self.cpu.mem_write(address, struct.pack("<I", value))

    def allocator(self, cpu, address, size, user):
        esp = cpu.reg_read(UC_X86_REG_ESP)
        arg = self.word(esp + 4)
        if address == 0x434270:
            assert self.live.pop(arg) == self.word(esp + 8)
        else:
            assert 0 < arg <= 64
            self.live[self.heap] = arg
            cpu.reg_write(UC_X86_REG_EAX, self.heap)
            self.heap += (arg + 15) & ~15
        cpu.reg_write(UC_X86_REG_EIP, self.word(esp))
        cpu.reg_write(UC_X86_REG_ESP, esp + 4)

    def run(self, address, end):
        self.cpu.emu_start(address, end, count=1500000)
        assert self.cpu.reg_read(UC_X86_REG_EIP) == end, hex(address)

    def call(self, address, *args):
        self.cpu.reg_write(UC_X86_REG_ESP, self.stack)
        for i, arg in enumerate((self.stop, *args)):
            self.put(self.stack + 4 * i, arg)
        self.run(address, self.stop)
        assert self.cpu.reg_read(UC_X86_REG_ESP) == self.stack + 4
        return self.cpu.reg_read(UC_X86_REG_EAX)

    def op(self, action, ptr=0):
        return self.call(self.module, action, ptr)

    def target(self, call):
        assert self.cpu.mem_read(call, 1) == b"\xe8"
        return call + 5 + struct.unpack("<i", self.cpu.mem_read(call + 1, 4))[0]

    def guest_field(self, addr):
        return self.guest + addr - CG

    def equip(self, seat, hand):
        # Real native paths for handle selection, allocating the XAnimTree,
        # constructing a DObj from a one-bone fixture model and binding it.
        self.cpu.reg_write(UC_X86_REG_ESP, self.stack)
        self.cpu.reg_write(UC_X86_REG_EBX, hand)
        self.put(self.stack + 0x530, 0)
        self.run(0x578060, 0x578077)
        handle = self.word(self.stack + 0x24)
        assert handle == 0x800 + seat * 2 + hand
        self.put(self.stack + 0x10, 0)
        self.run(0x578178, 0x578199)
        self.put(self.stack + 0x2C, self.model)
        self.put(self.stack + 0x30, 0)
        self.put(self.model + 4, 1)
        self.cpu.reg_write(UC_X86_REG_EAX, handle)
        self.cpu.reg_write(UC_X86_REG_ESI, 1)
        assert self.cpu.reg_read(UC_X86_REG_EDI) == 5 * hand
        self.run(0x578218, 0x578238)
        records = self.guest + CG_SIZE if seat else HANDS
        obj = self.word(records + 0x14 * hand)
        tree = self.word(records + 0x14 * hand + 4)
        assert obj == self.call(0x421B20, handle, 0)
        assert self.word(obj) == tree
        assert self.word(tree) == (self.guest_field(0x9945F4) if seat else 0x9945F4)
        return obj, tree


def verify(path):
    g = Game(path)
    assert g.call(0x4647A0) == CG and g.op(1) == 0
    assert g.op(0, g.source) == 0  # Seat zero must never be admitted as guest.
    g.put(g.source + 0x104, 1)
    g.put(g.source, 100)
    g.put(g.source + 0xB0, 17)
    g.put(g.source + 0x324, 7)
    g.put(g.source + 0x334, 2)
    g.put(0x984B88 + 0x330, 13)
    primary = [g.equip(0, hand) for hand in range(2)]
    host_before = g.cpu.mem_read(CG, CG_SIZE)
    assert g.op(0, g.source) == g.guest_field(0x984B88)
    first = g.word(g.guest + 0x28)
    g.put(g.source + 0x20C, 2)
    g.op(0, g.source)
    assert g.word(g.guest + 0x28) == first and g.word(first + 0x20C) == 2
    g.put(g.source, 110)
    g.cpu.mem_write(g.source + 0x1C, struct.pack("<3f", 1500, -125, 20))
    g.cpu.mem_write(g.source + 0x11C, struct.pack("<f", 60))
    g.put(g.source + 0xB0, 18)
    g.op(0, g.source)
    assert g.word(g.guest + 0x24) == first
    assert g.word(g.word(g.guest + 0x28)) == 110
    for field in (0x96F0AC, 0x984B80, 0x984B84):
        g.put(g.guest_field(field), 77)
    assert g.op(1) == 1 and g.op(1) == 0
    assert g.cpu.mem_read(g.guest_field(0x98F960), 12) == struct.pack("<3f", 1500, -125, 80)
    assert g.word(g.guest_field(0x9A09DC)) == 0x1D37090
    assert g.call(0x40DDD0, 0) == 0  # Actual scene consumer on Resistance's first guest frame.
    assert all(g.word(g.guest_field(f)) == 77 for f in (0x96F0AC, 0x984B80, 0x984B84))
    assert g.call(0x4647A0) == g.guest
    def verify_poses():
        assert g.call(0x562060, 0, 1) == 0x9AC1A4
        for seat, base in enumerate((0x9A0A38, g.guest_field(0x9A0A38))):
            for hand in range(2):
                assert g.call(0x562060, 0, 0x800 + 2 * seat + hand) == base + hand * 0x60
    verify_poses()
    g.put(0x24, 44)
    assert g.call(0x4647A0) == CG  # Unrelated worker during the guest pass.
    verify_poses()
    g.put(0x24, 22)
    secondary = [g.equip(1, hand) for hand in range(2)]
    all_models = primary + secondary
    assert len({obj for obj, _ in all_models}) == len({tree for _, tree in all_models}) == 4
    assert g.call(0x4D4A70, g.guest_field(0x984B88)) == 7
    assert g.call(0x4D4A70, 0x984B88) == 13
    g.op(2)
    assert g.call(0x4647A0) == CG
    assert g.word(g.guest_field(0x9A1A0C)) == 110
    assert g.word(g.guest_field(0x9A1A4C)) == 18
    assert g.cpu.mem_read(CG, CG_SIZE) == host_before
    g.op(3)
    g.op(3)  # Repeated teardown must preserve J1 and free J2 exactly once.
    assert g.op(1) == 0
    for i, (obj, tree) in enumerate(primary):
        assert g.call(0x421B20, 0x800 + i, 0) == obj and tree in g.live
        assert g.call(0x421B20, 0x802 + i, 0) == 0 and secondary[i][1] not in g.live
    g.put(g.source, 1)
    assert g.op(0, g.source) and g.op(1)
    assert g.word(g.guest_field(0x9A1A0C)) == 1
    new_guest = [g.equip(1, hand) for hand in range(2)]
    assert all(tree in g.live for obj, tree in new_guest)
    assert all(tree not in g.live for obj, tree in secondary)
    g.op(2)
    g.op(3)
    g.call(0x464820, 0)
    assert not g.live
    print("PASS: seat ownership, snapshots, weapon selection, event history and worker isolation")
    print("PASS: four native DObj/XAnimTree pairs, handles, independent destruction and map re-entry")


def verify_command_publication(path):
    game = Game(path)
    host_queue = game.arena + 0x9000
    guest_queue = host_queue + 0xBE5C
    for seat, weapon, offhand, buttons in ((0, 25, 3, 1), (1, 12, 4, 0x30)):
        if seat:
            game.op(8)
        field = game.guest_field if seat else int
        game.put(field(0x9945BC), weapon)
        game.put(field(0x994CC0), offhand)
        game.put(field(0x9A19EC), buttons)
        game.cpu.reg_write(UC_X86_REG_ESP, game.stack)
        game.put(game.stack + 4, 0)  # The physical render slot on PC.
        game.run(0x44CA30, 0x44CADE)
        esp = game.cpu.reg_read(UC_X86_REG_ESP)
        assert game.word(esp) == seat and game.word(esp + 4) == field(0x98F948)
        queue = guest_queue if seat else host_queue
        assert (game.word(queue + 0x28), game.word(queue + 0x2C),
                game.word(queue + 0x54)) == (weapon, offhand, buttons)
    assert game.word(host_queue + 0x28) == 25 and game.word(host_queue + 0x54) == 1
    print("PASS: first-person weapon, offhand and queued buttons reach the owning client")


def verify_game_entry(path):
    g = Game(path)
    render = g.arena + 0x33000
    g.put(0x1E06E80, g.model)
    g.put(g.model + 12, g.model + 32)
    g.cpu.mem_write(g.model + 32, b"so_survival_mp_paris\x00")
    g.put(0x9310F0, 2)
    g.put(g.arena + 0x8008, 6)
    g.put(g.arena + 0x8190, 6)
    g.put(0x1E02B0C, 4)
    g.put(0x1E06980, 0x1197D48)
    g.put(0x1197BE4, 0x1381D48)
    g.put(0x1197E54, 0x138CE0C)
    g.put(0x138CE0C + 0x104, 1)
    g.put(0x138CE0C + 0x108, 123)
    for pc in (0x517EF0, 0x465090, 0x430050, 0x43D4E0):
        g.cpu.mem_write(pc,b"\xc3")
    g.call(g.target(0x4C3044), 1)
    assert g.word(g.guest_field(0x984B88 + 0x108)) == 123
    # com_maxfps limits completed pairs. Preserve the user's dvar and the
    # original single-view limit whenever a menu owns presentation.
    for cap, menu, players, passes in ((60,0,2,120), (0,0,2,0), (60,1,2,60), (60,0,1,60)):
        g.put(g.source+12,cap)
        g.put(0x1C00ED4,menu)
        g.put(0x9310F0,players)
        g.cpu.reg_write(UC_X86_REG_EDX,g.source)
        g.cpu.reg_write(UC_X86_REG_ESP,g.stack)
        g.run(0x458655,0x45865E)
        assert g.cpu.reg_read(UC_X86_REG_ESI) == passes and g.word(g.source+12) == cap
        assert g.cpu.reg_read(UC_X86_REG_ESP) == g.stack
    g.put(0x9310F0,2)
    visited = []
    g.cpu.hook_add(UC_HOOK_CODE, lambda cpu, *args: visited.append(cpu.reg_read(UC_X86_REG_ESI)),
                   begin=0x4662C0, end=0x4662C0)
    for seat in (1, 0):
        g.call(g.target(0x5CC3EC), 0, seat)
    assert visited == [g.guest + CG_SIZE, g.guest + CG_SIZE + 0x14, HANDS, HANDS + 0x14]
    assert g.call(0x4647A0) == CG
    g.put(render + 176, 0xFFFFFFFF)
    # The first frame must load the map's native vision set for each camera.
    # Replace the asset lookup and character query only. Run IW5's blend loop.
    g.put(0x929930, g.model+128)
    g.cpu.mem_write(g.model+128, b"map_vision\0")
    g.cpu.mem_write(0x575f60, b"\xb0\x01\xc3")
    g.cpu.mem_write(0x576470, b"\xd9\xee\xc3")
    for seat in (1, 0):
        g.put(render, seat)
        g.call(g.target(0x42c375), 0, 0x9a0af8, 2350+seat)
        track = g.guest_field(0x9a0af8) if seat else 0x9a0af8
        assert g.word(track+0xc9c)==1 and g.word(track+0xca4)==2350+seat
        assert bytes(g.cpu.mem_read(track+0xcf8,11))==b"map_vision\0"
        if seat:
            assert not g.word(0x9a0af8+0xc9c)
            assert g.word(g.guest_field(0x98f9a0))==2351
        assert g.call(0x4647a0)==CG
    print("PASS: separate native vision initialization and map clocks before the first view")
    # Exercise the stock effect block that precedes the main camera selection.
    # Stop at its native updater to inspect the actual definition, start and duration.
    for owner, effect, start, duration in ((0, 2, 1000, 600), (1, 0, 0, 0),
                                           (1, 3, 1900, 450), (0, 0, 0, 0)):
        g.put(render, owner)
        base = g.guest_field if owner else int
        other = int if owner else g.guest_field
        g.put(base(0x9850A0),effect)
        g.put(base(0x9850A4),start)
        g.put(base(0x9850A8),duration)
        other_before = bytes(g.cpu.mem_read(other(0x9A09DC),12))
        g.cpu.reg_write(UC_X86_REG_ESP, g.stack)
        g.run(0x42C3AE,0x4A9DC0)
        sp = g.cpu.reg_read(UC_X86_REG_ESP)
        expected = (0x1D37090 + 0x268*effect, start, duration)
        assert g.word(sp+4) == owner
        assert struct.unpack("<3I",g.cpu.mem_read(sp+8,12)) == expected
        assert struct.unpack("<3I",g.cpu.mem_read(base(0x9A09DC),12)) == expected
        assert bytes(g.cpu.mem_read(other(0x9A09DC),12)) == other_before
        assert g.call(0x4647A0) == (g.guest if owner else CG)
        g.cpu.reg_write(UC_X86_REG_ESP, sp+4)
        g.run(0x42C409,0x42C40E)
        assert g.cpu.reg_read(UC_X86_REG_ESP) == sp+20
        assert g.call(0x4647A0) == CG
    print("PASS: alternating native effect definitions, private durations and scope release")
    # The prepass must pick the same seat as the later draw and keep its LOD origin.
    lod_views = []
    def lod(cpu, pc, size, user):
        sp = cpu.reg_read(UC_X86_REG_ESP)
        lod_views.append(g.word(sp+4))
    g.cpu.mem_write(0x4B0850,b"\xc3")
    g.cpu.hook_add(UC_HOOK_CODE,lod,begin=0x4B0850,end=0x4B0850)
    g.cpu.mem_write(0x98F948, struct.pack("<4I2f", 0, 0, 1920, 1200, 1.2, .75))
    g.put(g.guest_field(0x98F950), 0)
    g.cpu.mem_write(g.guest_field(0x984BA4), struct.pack("<3f", 10., -3., 8.))
    g.cpu.mem_write(g.guest_field(0x984B88+0x11C), struct.pack("<f", 55.))
    g.cpu.mem_write(g.guest_field(0x984B88+0x10C), struct.pack("<3f", 0., 90., 0.))
    g.put(0x98F994, 0x42A00000)
    g.put(g.guest_field(0x98F994), 0x43000000)
    for counter in (0,1):
        g.put(render,counter)
        g.cpu.reg_write(UC_X86_REG_EBP,0)
        g.call(g.target(0x42C387),0x98F948,0x3f800000)
    assert lod_views == [0x98F948,g.guest_field(0x98F948)]
    assert g.cpu.mem_read(lod_views[1], 24)==g.cpu.mem_read(lod_views[0], 24)
    assert struct.unpack("<3f",g.cpu.mem_read(lod_views[1]+24,12))==(10., -3., 63.)
    assert struct.unpack("<f",g.cpu.mem_read(lod_views[1]+40,4))[0]>.999
    assert not g.word(0x98f960)
    assert g.word(g.guest_field(0x98F994)) == g.word(0x98F994)
    g.put(render, 1)
    g.cpu.reg_write(UC_X86_REG_ESP, g.stack)
    g.run(0x42C49B, 0x42C4A0)
    assert g.cpu.reg_read(UC_X86_REG_EAX) == 123 and g.word(render + 176) == 2
    assert g.call(0x4647A0) == g.guest
    g.op(2)
    g.put(0x9310F0, 1)
    g.put(render + 176, 0xFFFFFFFF)
    g.run(0x42C49B, 0x42C4A0)
    assert g.call(0x4647A0) == CG and g.word(render + 176) == 0xFFFFFFFF
    print("PASS: Resistance publication, hand archives, draw entry and single-player guard")


def verify_guest_camera(path):
    g = Game(path)
    guest_ps = g.guest_field(0x984B88)
    guest_origin = g.guest_field(0x98F960)
    render = g.arena + 0x33000
    seen = []
    def floats(address, *values):
        g.cpu.mem_write(address, struct.pack("<" + "f" * len(values), *values))
    def publish(time, x, height, movement=0):
        g.put(g.source, time)
        g.put(g.source + 4, movement)
        g.put(g.source + 0x104, 1)
        floats(g.source + 0x1c, x, 2, 3)
        floats(g.source + 0x11c, height)
        g.op(0, g.source)
    def camera(cpu, pc, size, user):
        pose = struct.unpack("<3f",cpu.mem_read(guest_origin,12))
        angles = struct.unpack("<3f",cpu.mem_read(guest_ps+0x10c,12))
        assert struct.unpack("<3f",cpu.mem_read(g.guest_field(0x98F994),12)) == (1700.,-850.,72.)
        seen.append((pose,angles))
    floats(0x98F994, 1700, -850, 72)
    g.cpu.mem_write(0x575830,b"\xc3")
    g.cpu.hook_add(UC_HOOK_CODE,camera,begin=0x575830,end=0x575830)
    floats(g.source+0x10c,12,31,0)
    publish(100,0,60)
    publish(150,50,40)
    publish(150,50,45) # refresh without adding a zero-duration sample
    publish(200,100,30)
    g.put(render+176,2)
    floats(guest_ps+0x10c,12,31,0)
    g.put(0x984b78,233)
    assert g.op(1)==1
    g.call(g.target(0x42C87F),0)
    assert all(abs(a-b)<0.001 for a,b in zip(seen[-1][0],(73.,2.,41.1))) and seen[-1][1]==(12.,31.,0.)
    assert struct.unpack("<3f",g.cpu.mem_read(guest_ps+0x1c,12))==(100.,2.,3.)
    assert struct.unpack("<f",g.cpu.mem_read(guest_ps+0x11c,4))[0]==30.
    g.put(g.guest_field(0x984b78),500)
    g.call(g.target(0x42C87F),0)
    assert seen[-1][0]==(100.,2.,33.) # stall holds the latest known pose
    g.op(2)
    publish(250,600,60)
    g.put(0x984b78,251)
    assert g.op(1)==1
    g.call(g.target(0x42C87F),0)
    assert seen[-1][0]==(600.,2.,63.) # teleport immediately resets history
    g.op(2)
    g.op(3)
    publish(60,8,60)
    g.put(0x984b78,61)
    assert g.op(1)==1
    g.call(g.target(0x42C87F),0)
    assert seen[-1][0]==(8.,2.,63.)
    g.op(2)
    print("PASS: guest view interpolation, duplicate times, raw-state restore, stall and teleport")



def verify_direct_local_seats(path):
    g = Game(path)
    # The entity projection and camera finish in map-dependent engine services.
    # Intercept those leaves. Executing movement again is a test failure.
    observed = []
    for pc in (0x517EF0, 0x465090, 0x430050, 0x43D4E0, 0x575830):
        g.cpu.mem_write(pc,b"\xc3")
    for pc in (0x56B960, 0x42EED0):
        g.cpu.mem_write(pc,b"\xcc")
    def submitted(cpu,pc,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        observed.append((g.word(sp+4),g.word(sp+8)))
    g.cpu.hook_add(UC_HOOK_CODE,submitted,begin=0x43D4E0,end=0x43D4E0)
    for time,seat in ((100,1),(105,0),(150,1),(160,0)):
        g.put(g.source,time)
        g.put(g.source+0x104,seat)
        g.put(g.source+0x108,9+seat)
        assert g.op(18,g.source)==1
        ps=0x984B88 if seat==0 else g.guest_field(0x984B88)
        assert observed[-1]==(seat,ps) and g.word(ps)==time
        assert g.word(ps+0x108)==9+seat and g.call(0x4647A0)==CG
    assert g.word(g.guest_field(0x984B88))==150 and g.word(0x984B88)==160
    assert bytes(g.cpu.mem_read(0x6528c7,5))==bytes.fromhex("3b c5 0f 9c c1")
    print("PASS: authoritative seats, native world entity projection and snapshot exclusion")


def verify_world_body_motion(path):
    g = Game(path)
    for pc in (0x517EF0, 0x465090, 0x430050, 0x43D4E0):
        g.cpu.mem_write(pc, b"\xc3")

    def project(seat, tick, now, x, yaw):
        entity = 0x9AC010 + seat * 0x194
        g.put(g.source, tick)
        g.put(g.source + 0x104, seat)
        g.put(0x984B78, now)
        g.cpu.mem_write(g.source + 0x1C, struct.pack("<3f", x, 8, 10))
        g.cpu.mem_write(g.source + 0x10C, struct.pack("<3f", 45, yaw, 0))
        # The stock projector supplies the body's orientation independently of aim.
        g.cpu.mem_write(entity + 0x10, struct.pack("<6f", x, 8, 10, 0, yaw, 0))
        assert g.op(18, g.source)
        assert struct.unpack("<f", g.cpu.mem_read(g.source + 0x1C, 4))[0] == x
        return struct.unpack("<6f", g.cpu.mem_read(entity + 0x10, 24))

    for seat, offset in ((0, 1000), (1, 400)):
        project(seat, 100, 120, offset, 170)
        project(seat, 150, 165, offset + 50, -170)
        smooth = project(seat, 150, 185, offset + 50, -170)
        assert smooth == (offset + 25, 8, 10, 0, 180, 0)
        assert project(seat, 200, 220, offset + 500, 0)[0] == offset + 500
    assert struct.unpack("<f",g.cpu.mem_read(0x9AC020,4))[0] == 1500
    g.op(3)
    assert project(1, 10, 11, 70, 90)[0] == 70
    # The visible body is projected before the camera. For two parallel
    # walks at a fixed separation, timing jitter must not change that gap.
    g.op(3)
    g.cpu.mem_write(0x575830,b"\xc3")
    eyes=[]
    def camera(cpu,pc,size,user):
        k=g.word(cpu.reg_read(UC_X86_REG_ESP)+4)
        origin=g.guest_field(0x984BA4) if k else 0x984BA4
        eyes.append(struct.unpack("<f",cpu.mem_read(origin,4))[0])
    g.cpu.hook_add(UC_HOOK_CODE,camera,begin=0x575830,end=0x575830)
    for tick in (800,850,900):
        for k in (0,1):
            project(k,tick,900,100*k+tick-800,0)
    now=900
    for frame,dt in enumerate([5,5,7,7]*14):
        now+=dt
        tick=now//50*50
        body=[project(k,tick,now,100*k+tick-800,0)[0] for k in (0,1)]
        viewer=frame%2
        g.put(g.model,viewer)
        if viewer: assert g.op(1)
        g.op(17,g.model)
        if viewer: g.op(2)
        assert abs(abs(body[1-viewer]-eyes[-1])-100)<0.001
    print("PASS: walking teammate and viewer share interpolation phase across alternating passes")
    print("PASS: both world bodies between physics ticks, wrapped yaw, teleport and level restart")


def verify_private_scene_submissions(path):
    g = Game(path)
    rd = g.arena + 0x33000
    observed = []
    def submit(cpu,pc,size,user):
        sp = cpu.reg_read(UC_X86_REG_ESP)
        owner, view, flags = (g.word(sp+i) for i in (4,8,12))
        observed.append((owner,view,g.word(view+12),g.word(view+24),flags))
    g.cpu.mem_write(0x492e00,b"\xc3")
    g.cpu.hook_add(UC_HOOK_CODE,submit,begin=0x492e00,end=0x492e00)
    for seat, original in ((0,0x98F948),(1,g.guest_field(0x98F948))):
        g.put(rd+176,seat+1)
        g.put(original+8,1920)
        g.put(original+12,1081)
        g.put(original+24,444+seat)
        g.call(g.target(0x44CADE),seat,original,7)
        owned = rd+0x400+seat*0x4B40
        assert observed[-1]==(seat,owned,540+seat,444+seat,7)
        assert g.word(original+12)==1081
        g.put(original+24,0)
        assert g.word(owned+24)==444+seat
    assert g.word(rd+0x400+24)==444
    g.put(rd+176,0)
    g.call(g.target(0x44CADE),0,0x98F948,7)
    assert observed[-1]==(0,0x98F948,1081,0,7)
    print("PASS: persistent private scene submissions, logical owner, odd viewport split and solo path")


def verify_hand_callback_lifetime(path):
    g = Game(path)
    g.put(g.source + 0x104, 1)
    g.put(g.source, 123)
    g.op(0, g.source)
    host = g.equip(0, 0)
    assert g.op(1)
    guest = g.equip(1, 0)
    g.op(2)
    for seat, site in ((0, 0x538064), (1, 0x52DF27), (1, 0x538064)):
        g.call(g.target(site), seat)
        assert g.word(g.guest + 0x388D8) and g.word(g.guest_field(0x984B88)) == 123
        assert host[1] not in g.live
        assert (guest[1] in g.live) == (seat == 0)
    assert not g.live
    g.op(3)
    print("PASS: native hand teardown preserves the other seat and the guest simulation")


def verify_camera_cadence(path):
    g = Game(path)
    times = []
    for pc in (0x517EF0, 0x465090, 0x430050, 0x43D4E0, 0x575830):
        g.cpu.mem_write(pc,b"\xc3")
    seen = []
    def sample(cpu, pc, size, user):
        seat = g.word(cpu.reg_read(UC_X86_REG_ESP) + 4)
        ps = g.guest_field(0x984B88) if seat else 0x984B88
        times.append((g.word(ps-20),g.word(ps-12)))
        seen.append(struct.unpack("<If8xf12x", cpu.mem_read(ps+0x18,32)) +
                    struct.unpack("<2f", cpu.mem_read(ps+0x10C,8)))
    g.cpu.hook_add(UC_HOOK_CODE,sample,begin=0x575830,end=0x575830)
    for seat in (0, 1):
        direction = 1 if seat else -1
        client = g.arena + 0x9000 + seat * 0xBE5C
        ps = g.guest_field(0x984B88) if seat else 0x984B88
        g.put(g.source+0x104, seat)
        for tick, x, v, cycle in ((950,0,60,250),(1000,5,140,6)):
            g.put(g.source, tick)
            g.put(g.source+0x18,0x1200 | cycle)
            g.cpu.mem_write(g.source+0x1c,struct.pack("<f",x))
            g.cpu.mem_write(g.source+0x28,struct.pack("<f",v))
            g.cpu.mem_write(g.source+0x10c,struct.pack("<2f",10,179*direction))
            assert g.op(18,g.source)
        # The acknowledged and most recent commands straddle the ring boundary.
        g.put(client+0x1070,64)
        accepted = client+0x70+63*64
        current = client+0x70
        g.put(accepted,1000)
        g.put(accepted+12,65530)
        g.put(current+8,182)
        g.put(current+12,(65530+direction*364)&65535)
        g.put(g.model,seat)
        before = bytes(g.cpu.mem_read(ps,0x120))
        for now in (1020,1035,1049):
            g.put(0x984B78,now)
            g.put(current,now)
            if seat: assert g.op(1)
            g.op(17,g.model)
            if seat: g.op(2)
            assert bytes(g.cpu.mem_read(ps,0x120)) == before
        a,b,c=seen[-3:]
        assert a[0] == 0x12FC and b[0] == 0x1200 and c[0] == 0x1203
        assert 0 < a[1] < b[1] < c[1] < 5 and abs(b[1]-2)<0.001
        assert abs(b[2]-100)<0.001 and abs(b[3]-11)<0.01 and abs(b[4]+179*direction)<0.01
        # Missing acknowledgments must never borrow the other client's input.
        g.put(accepted,999)
        if seat: assert g.op(1)
        g.op(17,g.model)
        if seat: g.op(2)
        assert seen[-1][3:] == (10.,179.*direction)
        g.put(accepted,1000)
        g.put(0x1C00ED4,1)
        if seat: assert g.op(1)
        g.op(17,g.model)
        if seat: g.op(2)
        assert seen[-1][3:] == (10.,179.*direction)
        g.put(0x1C00ED4,0)

        # Run a 20 Hz simulation against three presentation rates. The
        # client should track the current command, while the eye remains
        # strictly between confirmed positions even on the tick boundary.
        for fps in (60, 90, 120):
            start = 2000 + fps * 100
            g.cpu.mem_write(g.source+0x28,struct.pack("<f",100.0))
            for ms in range(0, 650, 50):
                g.put(g.source,start+ms)
                g.cpu.mem_write(g.source+0x1C,struct.pack("<f",ms*0.1))
                g.cpu.mem_write(g.source+0x10C,struct.pack("<2f",0,direction*ms*360/65536))
                g.put(accepted,start+ms)
                g.put(accepted+12,(direction*ms)&65535)
                assert g.op(18,g.source)
                if ms < 100: continue
                for frame in range(ms*fps//1000, (ms+50)*fps//1000+1):
                    t = round(frame*1000/fps)
                    if not ms <= t < ms+50: continue
                    g.put(0x984B78,start+t)
                    g.put(current,start+t)
                    g.put(current+12,(direction*t)&65535)
                    if seat: assert g.op(1)
                    g.op(17,g.model)
                    if seat: g.op(2)
                    assert abs(seen[-1][1] - (t-60)*0.1) < 0.001
                    assert abs(seen[-1][4] - direction*t*360/65536) < 0.001
        # Both clients see the full interval between their own views. The
        # original per-pass time must survive even a second sample at time t.
        frames = [18000]
        for dt in [10,14]*12:
            frames.append(frames[-1]+dt)
        last = 17850
        positions = []
        for index,now in enumerate(frames):
            while last+50 <= now:
                last += 50
                g.put(g.source,last)
                g.cpu.mem_write(g.source+0x1C,struct.pack("<f",(last-17850)*0.1))
                assert g.op(18,g.source)
            g.put(0x984B74,5)
            g.put(0x984B78,now)
            g.put(0x984B7C,now-5)
            if seat: assert g.op(1)
            g.op(17,g.model)
            previous=frames[index-1] if index else now-5
            assert times[-1] == (now-previous,previous), (seat,index,times[-1])
            positions.append(seen[-1][1])
            if index==len(frames)-1:
                g.op(17,g.model)
                assert times[-1]==(0,now) and positions[-1]==seen[-1][1]
            if seat: g.op(2)
            assert (g.word(0x984B74),g.word(0x984B7C))==(5,now-5)
        steps=[b-a for a,b in zip(positions[8:],positions[9:])]
        assert all(1.05 < d < 1.35 for d in steps), steps
        assert abs(positions[-1]-(frames[-1]-17910)*0.1)<0.21
        # A pause resets both the phase and prior timestamp. Do not pay
        # back elapsed wall time when animation and gameplay resume.
        now=frames[-1]+1000
        g.put(0x984B78,now)
        if seat: assert g.op(1)
        g.op(17,g.model)
        assert times[-1]==(5,now-5)
        if seat: g.op(2)
    print("PASS: private camera intervals, alternating 10/14 ms jitter, duplicate time and clock restore")
    print("PASS: direct local look for both seats, command and gait wrap, velocity and raw pose restore")
    print("PASS: 20 Hz physics with 60/90/120 Hz camera samples, menu and missing input guards")


def verify_first_person_aim(path):
    """Check x87 blend, camera and hand pose with opposite inputs on both seats."""
    g = Game(path)
    for pc in (0x517EF0,0x465090,0x430050,0x43D4E0,0x575830,0x4C7380):
        g.cpu.mem_write(pc,b"\xc3")
    scope = g.arena+0x33000+176
    result = g.model+0x500
    # Capture ST(0) at the actual return to the native blend.
    g.cpu.mem_write(0x5774CA,b"\xd9\x1d"+struct.pack("<I",result)+b"\xc3")
    def read(addr):
        return struct.unpack("<f",g.cpu.mem_read(addr,4))[0]
    def blend():
        g.cpu.reg_write(UC_X86_REG_EBX,ps)
        g.call(0x5774C4)
        return read(result)
    samples=[]
    def observe(cpu,pc,size,user):
        samples.append((pc,read(ps+0x338)))
    for pc in (0x575830,0x4C7380):
        g.cpu.hook_add(UC_HOOK_CODE,observe,begin=pc,end=pc)
    g.put(0x96F0A0,1)
    g.put(0x984B74,5)
    prev=0
    for tick,frac in enumerate((0,.5,1,1,.5,0,0),20):
        for seat in (0,1):
            g.put(g.source+0x104,seat)
            g.put(g.source,tick*50)
            g.cpu.mem_write(g.source+0x338,struct.pack("<f",abs(seat-frac)))
            assert g.op(18,g.source)
        for dt in range(0,50,10):
            for seat in (0,1):
                ps=g.guest_field(0x984B88) if seat else 0x984B88
                g.put(scope,seat+1)
                g.put(0x984B78,tick*50+dt)
                if seat: assert g.op(1)
                raw=abs(seat-frac)
                expected=abs(seat-(prev+(frac-prev)*dt/50))
                assert read(ps+0x338)==raw
                assert abs(blend()-expected)<1e-5
                samples.clear()
                for call in (0x42C87F,0x42C890):
                    g.call(g.target(call),0)
                    assert read(ps+0x338)==raw
                assert [x[0] for x in samples]==[0x575830,0x4C7380],samples
                assert all(abs(x[1]-expected)<1e-5 for x in samples),samples
                g.put(ps+0x330,5)
                assert blend()==raw
                g.put(ps+0x330,0)
                g.put(scope,0)
                assert blend()==raw
                if seat: g.op(2)
        prev=frac
    print("PASS: opposite ADS transitions, native x87 blend, camera, hands, item switch and solo")


def verify_first_person_cadence(path):
    """Run the native 4C7380 -> 5786A0 -> 4699F0 -> 64D796 path.

    Stop the bob calculation after the engine reads its input byte. Asset,
    camera and renderer leaves have no live device in this x86 test.
    """
    g = Game(path)
    for pc in (0x517EF0,0x465090,0x430050,0x43D4E0,0x575830,0x578900,
               0x64CE90,0x64D030,0x64D560,0x64D900,0x64D9C0,0x578CC0,0x578830,0x47E800):
        g.cpu.mem_write(pc,b"\xc3")
    g.cpu.mem_write(0x4D4A70,b"\xb8\x01\0\0\0\xc3")
    g.cpu.mem_write(0x64D79E,b"\x5f\x83\xc4\x08\xc3")
    scope = g.arena+0x33000+176
    camera, hands = g.target(0x42C87F), g.target(0x42C890)
    g.put(0x96F0A0,1)
    samples=[]
    def observe(cpu,pc,size,user):
        params=cpu.reg_read(UC_X86_REG_ESI)
        ps=g.word(params)
        seconds=struct.unpack("<f",cpu.mem_read(params+8,4))[0]
        samples.append((ps,cpu.reg_read(UC_X86_REG_EAX),round(seconds*1000),
                        g.word(ps-12),struct.unpack("<f",cpu.mem_read(ps+0x1c,4))[0]))
    g.cpu.hook_add(UC_HOOK_CODE,observe,begin=0x64D79E,end=0x64D79E)
    for seat in (0,1):
        g.put(g.source+0x104,seat)
        for tick,bob in ((950,248),(1000,12)):
            g.put(g.source,tick)
            g.put(g.source+0x18,0x1200+((bob+64*seat)&255))
            g.cpu.mem_write(g.source+0x1c,struct.pack("<f",tick-950+seat*100))
            assert g.op(18,g.source)
    for now in (1010,1020,1030,1040,1050):
        for seat in (0,1):
            g.put(scope,seat+1)
            g.put(0x984B74,5)
            g.put(0x984B78,now)
            g.put(0x984B7C,now-5)
            if seat: assert g.op(1)
            ps=g.guest_field(0x984B88) if seat else 0x984B88
            before=bytes(g.cpu.mem_read(ps-20,0x134))
            g.call(camera,0)
            assert bytes(g.cpu.mem_read(ps-20,0x134))==before
            count=len(samples)
            g.call(hands,0)
            assert len(samples)==count+1
            dt=5 if now==1010 else 10
            expected=(ps,(248+64*seat+(now-1010)*2//5)&255,dt,now-dt)
            assert samples[-1][:4]==expected,(samples[-1],expected)
            assert abs(samples[-1][4]-(now-1010+100*seat))<0.0001
            assert bytes(g.cpu.mem_read(ps-20,0x134))==before
            if seat: g.op(2)
    # Consumed sample, stale timestamp and solo path must use the native pose.
    for tag,change in ((1,0),(1,1),(0,0)):
        g.put(scope,1)
        if change or not tag: g.call(camera,0)
        g.put(scope,tag)
        g.put(0x984B78,1050+change)
        g.call(hands,0)
        assert samples[-1][:3]==(0x984B88,12,5)
    print("PASS: native first-person gait, origin and elapsed time on both seats, restoration and solo")


def verify_visual_feedback(path):
    g = Game(path)
    c = g.cpu
    guest = g.guest_field
    g.put(0x9310f0, 2)
    g.put(0x984b78, 800)
    g.put(0x96f0b4, g.model)
    g.put(g.model+4, 800)
    g.put(g.source+0x104, 1)
    g.put(g.source, 790)
    g.put(g.source+0x14c, 9)
    g.op(0, g.source)
    assert g.word(guest(0x9945a4))==1 and g.word(guest(0x994518))==1
    assert g.word(guest(0x9a1a20))==9
    # A new snapshot and another backup can both precede the next P2 view.
    g.put(g.source, 800)
    c.mem_write(g.source+0x14c, struct.pack("<5I", 10, 255, 255, 6, 0))
    g.put(g.source+0x524, 0x3f800000)
    g.op(0, g.source)
    assert g.op(1)
    g.call(0x426910)
    assert g.word(guest(0x9a1a20))==9
    # Use the real transition and impulse. Stub unrelated audio/event dispatch.
    for i, (addr, value) in enumerate(((0x1d397a4,1.),(0x1d3973c,1.),(0x1d39864,10.))):
        dvar = g.model+128+i*32
        g.put(addr, dvar)
        c.mem_write(dvar+12, struct.pack("<f", value))
    c.mem_write(g.target(0x44cb7b), b"\xc3")
    c.mem_write(0x569f10, b"\xc3")
    calls = []
    def seen(cpu, pc, *args):
        calls.append((pc, g.word(cpu.reg_read(UC_X86_REG_ESP)+4)))
    for addr in (0x56a020, 0x4a0130):
        c.hook_add(UC_HOOK_CODE, seen, begin=addr, end=addr)
    for _ in range(2):
        g.call(0x44cb30, 0, guest(0x984b88), guest(0x9a1a1c))
    assert calls==[(0x56a020, 1)] and g.word(guest(0x9a1a20))==10
    assert g.word(guest(0x995004))==1300 and not g.word(0x995004)
    assert struct.unpack("<f", c.mem_read(guest(0x99500c),4))[0]==-6.
    assert not g.word(0x99500c) and not g.word(0x9a1a20)
    # Particle simulation is shared. Its rendering inputs must follow P2.
    c.reg_write(UC_X86_REG_ESP, g.stack)
    g.put(g.stack, 0x3f800000)
    g.run(0x42C8CF, 0x4C5610)
    sp = c.reg_read(UC_X86_REG_ESP)
    assert struct.unpack("<3I", c.mem_read(sp+4, 12)) == (0, guest(0x98F948), guest(0x98F958))
    c.mem_write(0x4a0130, b"\xc3")
    g.call(g.target(0x42c9a3), 0)
    assert calls[-1]==(0x4a0130, 1)
    bank = g.guest+SHAKE_OFFSET
    for site in (0x41411a, 0x4bcb85, 0x505740, 0x562f93):
        g.call(0x4e3870, 1)
        g.call(g.target(site), 0, 0x3f800000, 400, guest(0x98f960), 0)
        assert g.word(bank+0x94)==800 and not g.word(bank)
    g.op(2)
    g.call(g.target(0x42c9a3), 0)
    assert calls[-1]==(0x4a0130, 0)
    g.call(g.target(0x41411a), 0, 0x3f800000, 400, 0x98f960, 0)
    assert g.word(bank)==800
    print("PASS: P2 entry defaults, damage once after backup, four personal shakes, private projections")


def verify_entry_effects(path):
    g = Game(path)
    shake = g.guest + SHAKE_OFFSET
    blur = g.guest + BLUR_OFFSET + 28
    g.put(0x984B78, 1500)
    g.put(g.guest_field(0x984B78), 0)
    g.put(0x9310F0, 2)
    g.cpu.mem_write(g.model, struct.pack("<3f", 0, 0, 0))
    g.cpu.mem_write(g.guest_field(0x98F960), struct.pack("<3f", 50, 0, 0))
    # World event, range 100. Use the stock event bridge and attenuation.
    g.call(0x442D00, 0x3f800000, 500, g.model, 0x42c80000)
    assert g.word(shake) == g.word(shake + 0x94) == 1500
    assert g.word(shake + 0x1C) == 0x3f800000
    assert g.word(shake + 0x94 + 0x1C) == 0x3f000000
    assert g.word(g.guest_field(0x984B78)) == g.word(g.guest+0x388D4) == 0
    g.call(0x4FC4F0, 1, 300, 0x40800000, 0, 1)
    assert g.word(blur+8) == 0
    g.put(g.source+0x104, 1)
    g.put(g.source, 1500)
    g.op(0, g.source)
    assert g.word(g.guest_field(0x984B78)) == 1500
    g.cpu.mem_write(0x575830, b"\xc3")
    g.put(g.source, 1)
    for t, radius in ((1500,0.),(1650,2.),(1800,4.),(2500,4.)):
        g.put(0xA86184, t)
        g.op(17, g.source)
        assert struct.unpack("<f",g.cpu.mem_read(blur+24,4))[0] == radius
    assert g.word(blur+8) == 0
    g.op(3)
    g.put(0x9310F0, 1)
    g.call(0x442D00, 0x3f800000, 500, g.model, 0x42c80000)
    assert not any(g.cpu.mem_read(shake+0x94,0x94))
    print("PASS: positional world shake, guest pre-camera fade and solo isolation")


def verify_damage_effects(path):
    g = Game(path)
    g.put(0x9310F0, 2)
    g.put(g.source + 0x104, 1)
    g.put(g.source, 1000)
    g.op(0, g.source)
    blur = g.guest + BLUR_OFFSET
    shake = g.guest + SHAKE_OFFSET
    # A real shake origin from Resistance. Its Y component used to alias
    # the guest radius. Neither starting nor clearing a shake may change it.
    assert g.word(0x54C668) == shake and g.word(0x4240F3) == shake
    assert g.word(0x41F03B) == g.word(0x4E3880) == shake
    assert g.word(0x536A10) == blur + 24
    g.cpu.mem_write(shake + 24, struct.pack("<f", -514956.0625))
    g.cpu.mem_write(shake + 0x94, b"Q" * 0x94)
    g.put(0x984B78, 1000)
    g.put(g.guest_field(0x984B78), 1050)
    g.put(0x98F9A4, 0x40800000)  # host starts at 4
    g.put(g.guest_field(0x98F9A4), 0x40000000)  # guest starts at 2
    for seat in range(2):
        g.call(0x4FC4F0, seat, 200, 0, 0, 1)
    assert g.word(blur + 8) == 1000 and g.word(blur + 28 + 8) == 1050
    assert g.word(blur + 16) == 0x40800000 and g.word(blur + 28 + 16) == 0x40000000
    g.call(0x4E3870, 0)
    assert g.word(shake + 24) == 0 and g.word(shake + 0x94) == 0x51515151
    g.cpu.mem_write(0x575830, b"\xc3")
    for ms, expected in ((1150, 1.), (1250, 0.), (5000, 0.)):
        g.put(0xA86184, ms)
        g.put(g.source, 1)
        g.op(17, g.source)  # no input or UI tick while down
        assert struct.unpack("<f",g.cpu.mem_read(blur + 28 + 24, 4))[0] == expected
    assert g.word(blur + 8) == 1000
    g.call(0x4AD540, 1)
    assert g.word(blur + 8) == 1000 and g.word(blur + 28 + 8) == 0
    g.op(3)
    assert not any(g.cpu.mem_read(shake + 0x94, 0x94))
    print("PASS: private blur starts, shake banks, idle J2 fade to zero and map cleanup")


def verify_effect_audio(path):
    g = Game(path)
    g.put(0x9310F0, 2)
    g.put(g.source + 0x104, 1)
    g.put(g.source, 1000)
    g.op(0, g.source)
    bases = (int, g.guest_field)
    params = (0x1D37090 + 0x268, 0x1D37090 + 0x268 * 5)
    calls = []
    def observe(cpu, pc, size, user):
        seat = int(g.word(g.guest + 0x388D4) != 0)
        if pc == 0x570780:
            assert cpu.reg_read(UC_X86_REG_EAX) == params[seat]
            assert cpu.reg_read(UC_X86_REG_EBX) == g.word(0xA86184) - 1000
            assert g.word(cpu.reg_read(UC_X86_REG_ESP) + 4) == 60000
            calls.append(seat)
        else:
            calls.append(None)
    for pc in (0x570730, 0x570780):
        g.cpu.mem_write(pc, b"\xc3")
        g.cpu.hook_add(UC_HOOK_CODE, observe, begin=pc, end=pc)
    for seat, base in enumerate(bases):
        g.put(params[seat] + 0x20, 1)
        g.put(base(0x9A09DC), params[seat])
        g.put(base(0x9A09E4), 60000)
    # Alternate presentation while J2 is down, then both, then J1 alone.
    for active, expected in ((2, 1), (3, 1), (1, 0), (0, None), (1, 0), (3, 0), (2, 1)):
        for seat, base in enumerate(bases):
            g.put(base(0x9A09E0), 1000 if active & (1 << seat) else 0)
        for view in (0, 1, 0, 1):
            g.put(0xA86184, 1050 + 10 * len(calls))
            g.put(0x984B78, g.word(0xA86184))
            if view:
                assert g.op(14)
            before = g.word(g.guest + 0x388D4)
            g.call(g.target(0x42C404), 0, params[view], g.word(bases[view](0x9A09E0)), 60000)
            assert calls[-1] == expected and g.word(g.guest + 0x388D4) == before
            if view:
                g.op(15)
    g.put(0xA86184, 62000)
    g.call(g.target(0x42C404), 0, params[0], 0, 0)
    assert calls[-1] is None  # expired guest cannot pin the mix
    g.put(0x9310F0, 1)
    g.put(0xA86184, 1200)
    g.call(g.target(0x42C404), 0, params[0], 0, 0)
    g.call(g.target(0x42C404), 0, params[0], 1000, 60000)
    assert calls[-2:] == [None, 0] and len(calls) == 31
    print("PASS: shared mix continuity in both down orders, recovery, expiration and solo")


if __name__ == "__main__":
    verify(sys.argv[1])
    verify_guest_camera(sys.argv[1])
    verify_direct_local_seats(sys.argv[1])
    verify_world_body_motion(sys.argv[1])
    verify_private_scene_submissions(sys.argv[1])
    verify_hand_callback_lifetime(sys.argv[1])
    verify_command_publication(sys.argv[1])
    verify_game_entry(sys.argv[1])
    verify_camera_cadence(sys.argv[1])
    verify_first_person_cadence(sys.argv[1])
    verify_first_person_aim(sys.argv[1])
    verify_entry_effects(sys.argv[1])
    verify_visual_feedback(sys.argv[1])
    verify_damage_effects(sys.argv[1])
    verify_effect_audio(sys.argv[1])
