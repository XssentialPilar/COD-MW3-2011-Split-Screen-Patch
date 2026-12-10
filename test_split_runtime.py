"""Exercise the staged PE's presentation and native runtime adapters in x86."""
import argparse
import struct

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX,
                               UC_X86_REG_EIP, UC_X86_REG_ESI, UC_X86_REG_ESP)

from test_split_player_context import Game
from build_input_test import SPLIT_COMPOSITOR_ENTRY


class Graphics(Game):
    """Small COM device double. Each method enforces its real stdcall arity."""
    chain, device, back, atlas, state, depth = range(0x10030100, 0x100301C0, 32)
    textures = (0x100301C0, 0x100301E0)
    surfaces = (0x10030200, 0x10030220)
    trace = 0x10035000

    def __init__(self, path, samples):
        super().__init__(path)
        self.samples = samples
        self.calls = []
        self.texture = 0
        self.fail = False
        import pefile
        pe = pefile.PE(path, fast_load=True)
        self.entry = pe.OPTIONAL_HEADER.ImageBase + pe.sections[-1].VirtualAddress + SPLIT_COMPOSITOR_ENTRY
        objects = [self.chain,self.device,self.back,self.atlas,self.state,self.depth,
                   *self.textures,*self.surfaces]
        for i, obj in enumerate(objects):
            vtable = 0x10050000 + 512*i
            self.put(obj, vtable)
            for slot in range(120):
                self.put(vtable + slot*4, 0x10060000 + 512*i + slot*4)
        self.cpu.hook_add(UC_HOOK_CODE,self.com,begin=0x10060000,end=0x100615FF)

    def com(self, cpu, pc, size, user):
        esp = cpu.reg_read(UC_X86_REG_ESP)
        def arg(i): return self.word(esp + 4*i)
        obj, slot = arg(1), ((pc - 0x10060000) % 512)//4
        self.calls.append((obj, slot))
        result = 0
        if slot == 2: n = 1
        elif obj == self.chain:
            assert slot == 5
            n = 4
            self.put(arg(4),self.back)
        elif obj == self.back:
            assert slot == 12
            n = 2
            self.cpu.mem_write(arg(2),struct.pack("<8I",21,1,1,0,self.samples,0,1920,1081))
        elif obj in self.textures:
            assert slot == 18
            n = 3
            self.put(arg(3),self.surfaces[self.textures.index(obj)])
        elif obj == self.state:
            assert slot in (4,5)
            n = 1
        else:
            assert obj == self.device
            n = {23:9,28:9,34:6,37:3,38:3,39:2,40:2,41:1,42:1,47:2,57:3,59:3,
                 65:3,67:4,69:4,83:5,89:2,92:2,107:2}[slot]
            if slot == 23:
                self.put(arg(8),self.textures[self.texture])
                self.texture += 1
            if slot == 28:
                rows = arg(3)
                assert (arg(2),rows) in ((1920,540),(1920,541))
                self.put(arg(8),self.surfaces[rows-540])
            if slot == 38: self.put(arg(3),self.back)
            if slot == 40: self.put(arg(2),self.depth)
            if slot == 59: self.put(arg(3),self.state)
            if slot == 34:
                assert arg(2) != arg(4)
                if self.samples:
                    assert arg(2) == self.back and arg(4) in self.surfaces
                    assert arg(3) == arg(5) == arg(6) == 0
                elif arg(2) == self.back:
                    index=self.surfaces.index(arg(4))
                    assert arg(5)==0
                    assert struct.unpack("<4i",self.cpu.mem_read(arg(3),16))==(0,0,1920,540+index)
                else:
                    index=self.surfaces.index(arg(2))
                    assert arg(3)==0 and arg(4)==self.back
                    assert struct.unpack("<4i",self.cpu.mem_read(arg(5),16))==((0,0,1920,540),(0,540,1920,1081))[index]
                if self.fail: result = 0x88760868
            if slot == 83:
                assert arg(2) == 5 and arg(3) == 2 and arg(5) == 24
        cpu.reg_write(UC_X86_REG_EAX,result)
        cpu.reg_write(UC_X86_REG_EIP,arg(0))
        cpu.reg_write(UC_X86_REG_ESP,esp + 4*n + 4)

    def frame(self, tag):
        self.call(self.entry,self.chain,self.device,tag,self.trace)
        return self.word(self.trace)


def test_render(path):
    for msaa in (0,4):
        g = Graphics(path,msaa)
        assert g.frame(1) == 2 and g.frame(2) == 0
        assert g.calls.count((g.device,34)) == (2 if msaa else 4)
        assert g.calls.count((g.device,83)) == (2 if msaa else 0)
        assert g.calls.count((g.state,5)) == (1 if msaa else 0)
        assert g.frame(2) == 0  # Reuse the latest complete host half.
        g.fail = True
        assert g.frame(1) == 0x88760868
        g.fail = False
        assert g.frame(2) == 2  # Never present a partial split frame.
        assert g.frame(0) == 1
        assert g.word(g.trace + 20) == 0
        g.texture = 0
        assert g.frame(2) == 2  # The next split session needs a fresh host half.
    print("PASS: independent seat color targets, odd height, MSAA resolve/draw, device failure and reset")

def test_sound(path):
    from unicorn.x86_const import UC_X86_REG_EDI, UC_X86_REG_EDX, UC_X86_REG_EBP
    from iw5_player_bindings import CONTEXT_SIZE, HANDLE_MAP_SIZE
    g = Game(path)
    audio = (g.guest + CONTEXT_SIZE + HANDLE_MAP_SIZE + 15) & ~15
    predict = (0x984B88, g.guest_field(0x984B88))
    old = (0x9A1A1C, g.guest_field(0x9A1A1C))
    cent = (0x9AC010, 0x9AC1A4)
    owner = g.guest + 0x388D4
    thread = g.word(0x24)
    def write_floats(address, *values):
        g.cpu.mem_write(address, struct.pack("<" + "f"*len(values), *values))
    def read_floats(address, n):
        return struct.unpack("<" + "f"*n, g.cpu.mem_read(address, 4*n))
    g.put(g.source + 0x104, 1)
    g.put(0x98F8DC, cent[0])
    g.op(0, g.source)
    g.put(0x9310F0, 2)
    g.put(0x98F8DC, cent[0])
    for seat, ps in enumerate(predict):
        write_floats(ps+0x1c, 0, seat*100, 0)
        write_floats(ps+0x11c, 60)
    fire = 36  # EV_FIRE_WEAPON in the stock event-name table.
    visits, accepted, speakers = [], [], []
    callback = g.source + 0x10000
    # Replace effects/assets at the CG_EntityEvent boundary. Route a single
    # alias through the staged game's real SND entry and scoped mute decision.
    g.cpu.mem_write(callback, b"\x6a\x00"*13 + b"\xb8" + struct.pack("<I",0x6B2E00)
                    + b"\xff\xd0\x83\xc4\x34\xc3")
    def event(cpu, pc, size, user):
        sp = cpu.reg_read(UC_X86_REG_ESP)
        visits.append((g.word(sp+8), g.word(sp+12), g.word(sp+16)))
        cpu.reg_write(UC_X86_REG_EIP, callback)
    def play(cpu, pc, size, user):
        accepted.append(visits[-1])
        sp = cpu.reg_read(UC_X86_REG_ESP)
        cpu.reg_write(UC_X86_REG_EBX, g.word(sp))
        cpu.reg_write(UC_X86_REG_EIP, g.word(sp+0x54))
        cpu.reg_write(UC_X86_REG_ESP, sp+0x58)
    g.cpu.hook_add(UC_HOOK_CODE,event,begin=0x4351B0,end=0x4351B0)
    g.cpu.hook_add(UC_HOOK_CODE,play,begin=0x6B2E07,end=0x6B2E07)
    g.cpu.mem_write(0x414C20,b"\xc3")  # profiling marker
    g.cpu.mem_write(0x4C3010,b"\xc3")  # the fixture supplies both predicted states
    def publish_simulation():
        g.call(g.target(0x42C47D))
    def transition(which):
        publish_simulation()
        g.cpu.reg_write(UC_X86_REG_ESI,predict[which])
        g.call(g.target(0x44CB7B),0,old[which])
    def world(seat):
        g.call(0x4280B0,0,cent[seat],0)
    for seq in range(10):
        camera = seq & 1
        g.put(owner,thread if camera else 0)
        for seat, ps in enumerate(predict):
            g.put(ps+0xb0,seq+1)
            g.put(ps+0xb4+4*(seq%4),fire)
            g.put(ps+0xc4+4*(seq%4),77)
            g.call(g.target(0x42694A),ps,old[seat])
            assert g.word(old[seat]+8)==seq
            server=0x1197AD8+seat*0x270
            g.call(0x465090,ps,server)
            g.cpu.mem_write(cent[seat]+0x160,bytes(g.cpu.mem_read(server+0x94,24)))
            if camera: world(seat)
        transition(camera)
        transition(camera)
        assert g.word(owner)==(thread if camera else 0)
        for seat in range(2):
            if not camera: world(seat)
            assert g.word(old[seat]+8)==seq+1
    for ent in cent:
        assert visits.count((ent,fire,1))==10
        assert visits.count((ent,fire,0))==10
        assert accepted.count((ent,fire,1))==10
        assert (ent,fire,0) not in accepted
    # An unprojected world event with exactly the same alias/parameter is audible.
    g.put(cent[1]+0x160,9)
    g.put(cent[1]+0x184,9)
    g.call(0x45B930,fire,77,cent[1]+0xcc)
    world(1)
    assert accepted[-1]==(cent[1],fire,0)
    print("PASS: 10/10 primary and 10/10 guest fire aliases; both world effects and world-only alias preserved")

    g.put(owner,0)
    write_floats(predict[1]+0x1c,0,200,10)
    publish_simulation()  # No event transition or camera callback for either player.
    for entity in (0x802,0x803):
        g.call(0x450690,entity,g.source+0x100,g.source+0x120)
        assert read_floats(g.source+0x100,3)==(0,200,70)
        assert read_floats(g.source+0x120,9)==(1,0,0,0,1,0,0,0,1)
    for which in (0,1):
        g.put(owner,thread if which else 0)
        g.cpu.reg_write(UC_X86_REG_ESI,0)
        g.run(0x6B3449,0x6B3450)
        assert g.cpu.reg_read(UC_X86_REG_ECX)==(audio if which else audio+64)
        g.cpu.reg_write(UC_X86_REG_EDX,0)
        g.run(0x6B5FA5,0x6B5FB3)
        assert g.cpu.reg_read(UC_X86_REG_EAX)==(audio if which else audio+64)
    g.put(0x2816930,0)
    assert g.call(0x40F0C0)&255==1
    print("PASS: simulation updates both listeners without drawing; guest hand axes and local voice routing")

    handle = 0x123400
    g.put(0x1CD5BFC,handle)
    def set_levels(cpu,pc,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        assert g.word(sp+4)==handle
        speakers.append(read_floats(g.word(sp+8),g.word(sp+12)))
        cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
        cpu.reg_write(UC_X86_REG_ESP,sp+16)
    g.cpu.hook_add(UC_HOOK_CODE,set_levels,begin=0x6D0DE2,end=0x6D0DE2)
    write_floats(predict[1]+0x1c,0,100,0)
    transition(0)
    def mix(y):
        write_floats(g.source,0,y,60)
        g.call(0x4C72F0,0,g.source)
        return speakers[-1]
    sweep=[mix(y/10) for y in range(400,601)]
    assert len(speakers)==201
    assert abs(sweep[100][0]-sweep[100][1])<0.0001
    assert max(abs(b[i]-a[i]) for a,b in zip(sweep,sweep[1:]) for i in range(2))<0.002
    write_floats(predict[1]+0x10c,0,180,0)
    publish_simulation()
    changed=mix(50)
    assert max(changed)>0.99 and min(changed)<0.01
    g.put(audio+128,3)
    assert abs(mix(-100)[0]-speakers[-1][1])<0.0001
    # Reallocating a hand channel for another emitter must drop its 1P policy.
    params, voice = g.source+0x300, 0x2817F60
    for entity, expected in ((0x803,2),(0x800,1),(17,0)):
        g.put(g.stack+0x4c,0)
        g.cpu.reg_write(UC_X86_REG_ESP,g.stack)
        g.cpu.reg_write(UC_X86_REG_EDX,entity)
        g.cpu.reg_write(UC_X86_REG_ESI,voice)
        g.cpu.reg_write(UC_X86_REG_EDI,params)
        g.run(0x535211,0x535216)
        assert g.word(audio+128)==expected
        g.cpu.reg_write(UC_X86_REG_ESI,0)
        g.cpu.reg_write(UC_X86_REG_EBP,params)
        g.put(params+0x3c,0)
        g.run(0x6B22CA,0x6B2316 if expected else 0x6B22CF)
        g.put(params+0x3c,1)
        g.run(0x6B22CA,0x6B22CF)
    print("PASS: two speaker buses, continuous crossing, local voice protection and channel reuse")

    # Exercise the multichannel Miles ABI as well as the stereo fallback.
    # The sink checks both independent calls before accepting one stream mix.
    engine = audio + 2704
    calculate = g.source + 0x780
    driver, stream = 0x123800, 0x123c00
    g.put(0x1CD5BF8, driver)
    g.put(engine+244, calculate)
    g.put(engine+248, 1)
    g.put(0x1CD5BFC, stream)
    directions = []

    def miles_return(cpu, sp, n, result):
        cpu.reg_write(UC_X86_REG_EAX,result)
        cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
        cpu.reg_write(UC_X86_REG_ESP,sp+4*n+4)

    def device_call(cpu, pc, size, user):
        sp = cpu.reg_read(UC_X86_REG_ESP)
        if pc == 0x6D0DBE:
            assert g.word(sp+4) == stream
            miles_return(cpu,sp,1,handle)
        elif pc == 0x6D0E54:
            assert g.word(sp+4) == driver
            g.put(g.word(sp+12),6)
            miles_return(cpu,sp,5,0)
        else:
            assert g.word(sp+4) == driver
            direction = read_floats(g.word(sp+12),3)
            directions.append(direction)
            right = max(0, direction[0])
            left = max(0, -direction[0])
            write_floats(g.word(sp+8),left,right,0,0,0,0)
            miles_return(cpu,sp,14,6)
    for site in (0x6D0DBE, 0x6D0E54, calculate):
        g.cpu.hook_add(UC_HOOK_CODE,device_call,begin=site,end=site)
    write_floats(predict[1]+0x10c,0,0,0)
    publish_simulation()
    write_floats(g.source,0,50,60)
    before=len(speakers)
    g.call(0x47FD40,0,0,g.source)
    assert len(directions)==2 and directions[0][0]*directions[1][0]<-0.99
    assert len(speakers)==before+1 and len(speakers[-1])==6
    assert abs(speakers[-1][0]-speakers[-1][1])<0.001
    assert all(s==0 for s in speakers[-1][2:])
    print("PASS: two independent Miles calculations and one six-speaker output per stream voice")

    def clock(last,now,mix_due):
        g.put(0x2816934,last)
        g.cpu.reg_write(UC_X86_REG_EAX,now)
        g.run(0x4C4D2E,0x4C4D35 if mix_due else 0x4C4E67)
        assert g.word(0x2816934)==last  # the native body alone commits time
    clock(100,100,False)
    clock(100,107,False)
    clock(100,108,True)
    clock(0xFFFFFFFB,4,True)
    sentinel=b"0123456789abcdef"*4
    g.cpu.mem_write(0x2816934,sentinel)
    g.call(0x48F0F0,1)
    assert bytes(g.cpu.mem_read(0x2816934,len(sentinel)))==sentinel
    clock(100,100,True)
    assert g.call(0x40F0C0)&255==0
    g.put(0x9310F0,1)
    g.put(owner,0)
    g.cpu.reg_write(UC_X86_REG_ESI,0)
    g.run(0x6B3449,0x6B3450)
    assert g.cpu.reg_read(UC_X86_REG_ECX)==0x28168F8
    write_floats(0x28168F8,0,0,0,1,0,0,0,1,0,0,0,1)
    g.put(0x2816930,1)
    g.put(0x1CD5BFC,handle)
    native_positions=[]
    def native_position(cpu,pc,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        native_positions.append(read_floats(sp+8,3))
        miles_return(cpu,sp,4,0)
    g.cpu.hook_add(UC_HOOK_CODE,native_position,begin=0x6D0DB8,end=0x6D0DB8)
    before=len(speakers)
    write_floats(g.source,2,3,4)
    g.call(0x4C72F0,0,g.source)
    assert native_positions==[(-3,4,2)] and len(speakers)==before
    print("PASS: audio clock independent of present, wraparound and native one-player Miles path")

def test_hud(path):
    import pefile
    pe=pefile.PE(path,fast_load=True)
    g=Game(path)
    code=pe.sections[-1].get_data()[:0x1640]
    needle=b"\xff\x35"+struct.pack("<I",g.arena+0x33000+176)+b"\xb8"
    assert code.count(needle)==1
    entry=struct.unpack_from("<I",code,code.index(needle)+len(needle))[0]
    def pair(addr,x,y):
        g.cpu.mem_write(addr,struct.pack("<ff",x,y))
    for w,h in ((1280,960),(1280,1024),(1920,1200),(1920,1080),(3440,1440),(5120,1440),(641,481)):
        for base in (0xB4DC90,0xB4DD70):
            pair(base+32,w,h)
            pair(base+56,0.02*w,0.02*h)
            pair(base+64,0.98*w,0.98*h)
        saved=bytes(g.cpu.mem_read(0xB4DC90,108))
        views=[]
        for seat in range(2):
            g.call(entry,seat+1)
            addr=g.call(0x47A4B0)
            views.append(addr)
            sx,sy=struct.unpack("<ff",g.cpu.mem_read(addr,8))
            rows=h//2 if seat==0 else h-h//2
            assert abs(sx-sy)<0.00001
            assert struct.unpack("<2f",g.cpu.mem_read(addr+32,8))==(w,rows)
            assert abs(sx - min(w/640, 1.10 * min(w/640, rows/480))) < 0.00001
            lo, hi = [struct.unpack("<ff",g.cpu.mem_read(addr+k,8)) for k in (56,64)]
            for axis, extent in enumerate((w,rows)):
                assert abs(lo[axis] - 0.02*extent) < 0.001
                assert abs(hi[axis] - 0.98*extent) < 0.001
            assert bytes(g.cpu.mem_read(0xB4DC90,108))==saved
        assert views[0]!=views[1]
        g.put(0x24,44)
        assert g.call(0x47A4B0)==0xB4DC90
        g.put(0x24,22)
        g.call(entry,0)
        assert g.call(0x47A4B0)==0xB4DC90
    print("PASS: private HUD placement at six aspect ratios and odd height; stock layouts preserved")


def guest_input_entry(path,g):
    import pefile
    pe = pefile.PE(path, fast_load=True)
    code = pe.sections[-1].get_data()
    # The guest command producer pushes its own view, followed by its command.
    prefix = b"\x68" + struct.pack("<I",g.arena+0x14E5C+0x58) + b"\x56\xb8"
    assert code.count(prefix) == 1
    return struct.unpack_from("<I",code,code.index(prefix)+len(prefix))[0]


class GuestKeyboard(Game):
    """Feed WndProc key events and Windows' virtual-key state to the compiled guest adapter."""
    def __init__(self, path):
        super().__init__(path)
        self.entry = guest_input_entry(path, self)
        self.command = self.source + 0x400
        self.view = self.command + 0x40
        self.held = set()
        clock, key_state = self.source + 0x810, self.source + 0x820
        self.cpu.mem_write(clock, b"\xb8\x64\0\0\0\xc3")
        for offset, value in ((4, key_state), (12, 1), (96, 1), (108, clock),
                              (112, 100), (180, 100), (184, 1)):
            self.put(self.source + offset, value)

        def poll(cpu, address, size, user):
            sp = cpu.reg_read(UC_X86_REG_ESP)
            cpu.reg_write(UC_X86_REG_EAX, 0x8000 if self.word(sp + 4) in self.held else 0)
            cpu.reg_write(UC_X86_REG_EIP, self.word(sp))
            cpu.reg_write(UC_X86_REG_ESP, sp + 8)
        self.cpu.hook_add(UC_HOOK_CODE, poll, begin=key_state, end=key_state)

    def key(self, vk, scan, extended, pressed):
        flags = 0xE0000000 if pressed else 0xC0000000
        param = scan << 16 | int(extended) << 24
        return self.call(self.entry, vk, param, 0, self.source, 5, 0, flags, 0)

    def frame(self, ui=False):
        self.cpu.mem_write(self.command, bytes(0x40))
        self.cpu.reg_write(UC_X86_REG_EAX, 1)
        self.cpu.reg_write(UC_X86_REG_ESI, self.command)
        self.call(0x57DE60)  # P2's native packer runs before the input adapter.
        self.call(self.entry, self.command, self.view, self.view + 16, self.source, 5, 16, 4 | (2 if ui else 0), 0)
        return struct.unpack("<bb", self.cpu.mem_read(self.command + 0x1C, 2))


def test_short_guest_press(path):
    game = GuestKeyboard(path)
    for vk, scan, ext, mask in ((0x6e,0x53,False,1),(0x11,0x1d,True,1),(0x65,0x4c,False,0x20)):
        game.key(vk,scan,ext,True)
        game.key(vk,scan,ext,False)
        game.frame()
        assert game.word(game.command+4)==mask
        game.frame()
        assert game.word(game.command+4)==0
    print("PASS: sub-frame guest fire and use/reload taps are published once")


def test_hand_time(path):
    from unicorn.x86_const import UC_X86_REG_EDI
    g=Game(path)
    g.put(g.guest+0x388d8,1)
    g.put(g.model,123)
    g.cpu.mem_write(g.model+32,bytes.fromhex("DB 1D")+struct.pack("<I",g.source)+bytes.fromhex("C3"))
    for seat,hand,now,expected in ((0,0,10,6),(1,0,15,6),(0,0,23,13),
                                  (1,0,29,14),(1,0,29,0),(1,1,29,6)):
        g.put(g.guest+0x388d4,22 if seat else 0)
        field=g.guest_field if seat else lambda a:a
        g.put(field(0x984b74),6)
        g.put(field(0x984b78),now)
        g.cpu.reg_write(UC_X86_REG_ESP,g.stack)
        g.cpu.reg_write(UC_X86_REG_EDI,g.model)
        g.cpu.reg_write(UC_X86_REG_ESI,hand)
        g.run(0x40ce3f,0x40ce45)
        g.call(g.model+32)
        assert g.word(g.source)==expected,(seat,hand,now,g.word(g.source))
    print("PASS: per-hand animation advances by its elapsed time; repeated timestamp adds zero")


def test_idle_guest_loadout(path):
    game = GuestKeyboard(path)
    game.put(game.source + 184, 0)  # No foreground input source this frame.
    inventory = game.model + 0x200
    game.put(inventory + 4, 25)
    game.put(0x1D39E70 + 25 * 4, game.model)
    for selected, expected in ((0, 25), (41, 41)):
        game.put(game.command + 0x14, selected)
        game.call(game.entry, game.command, game.view, game.view + 16,
                  game.source, 0, 16, 0, inventory)
        assert game.word(game.command + 0x14) == expected
        assert game.word(game.command + 4) == 0 and game.word(game.command + 0x1C) == 0
    print("PASS: idle guest keeps or selects its own loadout with neutral controls")


def test_guest_queued_buttons(path):
    game = GuestKeyboard(path)
    host_client = game.arena + 0x9000
    guest_client = host_client + 0xBE5C
    game.put(host_client + 0x54, 1)
    game.put(guest_client + 0x54, 0x10)
    game.held.add(0xA3)  # Guest also fires with right Ctrl.
    game.frame()
    assert game.word(game.command + 4) == 0x11, "guest input discarded its native pending button"
    assert game.word(guest_client + 0x54) == 0 and game.word(host_client + 0x54) == 1
    game.frame()
    assert game.word(game.command + 4) == 1, "pending button replayed"
    game.put(guest_client + 0x54, 0x10)
    game.frame(ui=True)
    assert game.word(game.command + 4) == 0, "gameplay command escaped into the menu"
    print("PASS: guest publishes its own queued button once alongside physical input")


def test_use_reload(path):
    game = GuestKeyboard(path)
    binding = 11
    name = game.word(0x929FA0 + 4*binding)
    assert game.cpu.mem_read(name, 11) == b"+usereload\0"
    # Dispatch the stock +usereload binding for client 1, then pack its buttons.
    game.cpu.reg_write(UC_X86_REG_ESP, game.stack)
    game.put(game.stack + 0x14, 1)
    game.cpu.reg_write(UC_X86_REG_ESI, 1)
    game.cpu.reg_write(UC_X86_REG_EBX, binding)
    game.run(0x438746, 0x438898)
    game.cpu.reg_write(UC_X86_REG_ECX, 1)
    game.cpu.reg_write(UC_X86_REG_ESI, game.command)
    game.run(0x57DC90, 0x57DD7A)
    native = game.word(game.command + 4)
    assert native == 0x20
    game.held.add(0x65)
    for _ in range(2):
        game.frame()
        assert game.word(game.command + 4) == native, "use/reload also requested a separate reload"
    game.held.clear()
    game.frame()
    assert game.word(game.command + 4) == 0
    print("PASS: the shared use/reload control sends the native +usereload command while held")


def test_keypad_and_arrows(path):
    for numlock in (False, True):
        for num_vk, arrow, scan, motion, axis in (
                (0x64, 0x25, 0x4B, (0,-127), 1), (0x66, 0x27, 0x4D, (0,127), 1),
                (0x68, 0x26, 0x48, (127,0), 0), (0x62, 0x28, 0x50, (-127,0), 0)):
            game = GuestKeyboard(path)
            vk = num_vk if numlock else arrow
            game.held.add(vk)
            assert game.key(vk, scan, False, True) == 1
            assert game.frame() == motion
            assert game.word(game.view + axis*4) == 0, "movement turned the guest camera"
            game.held.add(arrow)
            assert game.key(arrow, scan, True, True) == 1
            assert game.frame() == motion and game.word(game.view + axis*4) != 0
            assert game.key(vk, scan, False, False) == 1
            if numlock:
                game.held.remove(vk)
            previous = game.word(game.view + axis*4)
            assert game.frame() == (0,0) and game.word(game.view + axis*4) != previous
            # Pause can stop guest frames. WndProc forwards releases to the UI.
            game.key(vk, scan, False, True)
            game.call(game.entry, 0, 0, 0, game.source, 5, 16, 0xA000000A, 0)
            game.held.clear()
            previous = game.word(game.view + axis*4)
            assert game.frame() == (0,0), "key released during pause still moved the guest"
            assert game.word(game.view + axis*4) == previous
    print("PASS: keypad movement, independent arrow aim, simultaneous keys and pause with Num Lock on/off")


def test_controllers(path):
    """Feed driver reports to the same input entry that builds the two usercmds."""
    for pid in (0x0268, 0x05C4, 0x0CE6):
        g = Game(path)
        entry = guest_input_entry(path,g)
        state, cmd = g.source, g.source+0x400
        xbox, sony, clock = g.source+0x800, g.source+0x820, g.source+0x840
        g.cpu.mem_write(clock,b"\xb8\x64\0\0\0\xc3")  # fixed 100 ms
        for offset,value in ((0,xbox),(12,1),(48,sony),(88,1),(96,1),(108,clock),
                             (112,100),(116,0x11),(128,pid),(180,100),(184,1)):
            g.put(state+offset,value)
        sony_online = True
        circle = False
        start = False
        active = False
        xbox_join = False

        def driver(cpu,addr,size,user):
            sp = cpu.reg_read(UC_X86_REG_ESP)
            assert g.word(sp+4) == 0
            out = g.word(sp+8)
            if addr == xbox:
                cpu.mem_write(out,struct.pack("<IHBBhhhh",1,0x10 if xbox_join else 0,0,255,0,32000,0,0))
                status = 0
            elif sony_online:
                assert g.word(out) == 52
                buttons = (1 << (8 if pid == 0x0268 else 6)) if active else 0
                if start:
                    buttons |= 1 << (3 if pid == 0x0268 else 9)
                if circle:
                    buttons |= 1 << (13 if pid == 0x0268 else 2)
                report = (52,255,64000 if active else 32768,32768,32768,32768,0,0,
                          buttons,0,0xFFFF,0,0)
                cpu.mem_write(out,struct.pack("<13I",*report))
                status = 0
            else:
                status = 167  # JOYERR_UNPLUGGED
            cpu.reg_write(UC_X86_REG_EAX,status)
            cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
            cpu.reg_write(UC_X86_REG_ESP,sp+12)

        for callback in (xbox,sony):
            g.cpu.hook_add(UC_HOOK_CODE,driver,begin=callback,end=callback)

        def command(seat,guest_slot,extra_flags=0):
            out = cmd + 0x80*seat
            g.cpu.mem_write(out,bytes(0x40))
            flags = 0x80000008 if seat == 0 else 4
            g.call(entry,out,out+0x40,out+0x50,state,guest_slot,16,flags|extra_flags,0)
            return (g.word(out+4),*struct.unpack("<bb",g.cpu.mem_read(out+0x1c,2)))

        xbox_join = True
        assert command(0,0) == (0,0,0) and g.word(state+56) == 0
        assert command(1,0)[0] == 1 and g.word(state+16) == 1
        assert g.word(state+216) == 0  # Admission cannot open the pause menu.
        xbox_join = False
        assert command(1,6) == (0,0,0)
        active = True
        for guest,host in ((6,1),(1,6)):
            owner = [command(0,guest),command(1,guest)]
            assert g.word(state+56) == host and g.word(state+16) == guest
            x,s = owner if host == 1 else owner[::-1]
            assert x[0] == 1 and x[1] > 100 and x[2] == 0
            assert s[0] == 0x01000800 and s[1] == 0 and s[2] > 100
        circle = True
        command(1,6)
        # The driver vanishing is not a physical Circle release.
        sony_online = False
        assert command(1,6) == (0,0,0), "guest crouched on controller disconnect"
        assert command(0,6)[0] == 1
        sony_online, circle, active = True, False, False
        g.put(state+116,0x11)  # Reattachment was discovered at the next device scan.
        assert command(1,6) == (0,0,0)
        circle = True
        command(1,6)
        assert g.word(state+24) & 0x2000
        g.put(state+184,0)
        assert command(1,6) == (0,0,0), "guest crouched when the game lost focus"
        g.put(state+184,1)
        circle = False
        assert command(1,6) == (0,0,0)
        # A queued switch belongs to the previous control context.
        g.put(state+36,17)
        g.put(state+40,400)
        command(1,6,2)
        command(1,6)
        assert g.word(cmd+0x80+0x14)==0 and g.word(state+40)==0
        events=[]
        def menu_key(cpu,addr,size,user):
            sp=cpu.reg_read(UC_X86_REG_ESP)
            events.append((g.word(sp+12),g.word(sp+16)))
            cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
            cpu.reg_write(UC_X86_REG_ESP,sp+4)
        g.cpu.hook_add(UC_HOOK_CODE,menu_key,begin=0x492e90,end=0x492e90)
        def menu(focused):
            g.put(state+164,0)
            g.put(state+184,int(focused))
            g.call(entry,0,0,0,state,0,16,0xA0000002,0)
        g.put(state+56,6)  # Xbox has stick activity but Sony owns host navigation.
        circle=True
        menu(False)
        menu(True)
        assert g.word(state+56)==6 and not events, (g.word(state+56),events)
        circle=False
        menu(True)
        circle=True
        menu(True)
        assert events==[(0x1b,1),(0x1b,0)]
        events.clear()
        g.put(state+56,1)
        def guest_menu():
            g.put(state+164,0)
            g.call(entry,0,0,0,state,6,16,0xA000001a,0)
        guest_menu()
        assert not events, "button held on entry closed the guest menu"
        circle=False
        guest_menu()
        circle=True
        guest_menu()
        assert events==[(0x1b,1),(0x1b,0)] and g.word(state+56)==1
        events.clear()
        circle=False
        command(1,6)
        start=True
        command(1,6)
        command(1,6)
        assert events==[(0x1b,1),(0x1b,0)], "Start must open pause once"
        def pause_frame():
            g.put(state+164,0)
            g.call(entry,0,0,0,state,6,16,0xA000002a,0)
        pause_frame()
        assert len(events)==2, "held Start closed pause on entry"
        start=False
        pause_frame()
        circle=True
        pause_frame()
        assert events==[(0x1b,1),(0x1b,0)]*2, "guest cannot leave its own pause menu"
        circle=False
        command(1,6)
        assert g.word(state+216)==0, "guest retained pause ownership"
    print("PASS: Xbox, DS3, DS4 and DualSense, seat reversal, unplug while holding Circle, focus and pause")


def test_guest_shop(path):
    g = Game(path)
    conn, packet, pool = g.arena+0x8000, g.source+0x2000, g.source+0x7000
    g.put(0x9310f0,2)
    g.put(conn+0x188+8,6)
    g.put(0x1e02b0c,4)
    g.put(0x196fb00,pool)
    title = b"survival_armory_weapon"
    g.cpu.mem_write(pool+16*4+4,title+b"\0")
    g.cpu.mem_write(0xb342ba+2*(0xe9f+2),struct.pack("<H",4))
    menu = g.model
    ui = 0x1c00458
    seen=[]
    def cdecl(address, body):
        def hook(cpu,pc,size,user):
            sp=cpu.reg_read(UC_X86_REG_ESP)
            result=body(lambda n:g.word(sp+4*n))
            cpu.reg_write(UC_X86_REG_EAX,result or 0)
            cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
            cpu.reg_write(UC_X86_REG_ESP,sp+4)
        g.cpu.hook_add(UC_HOOK_CODE,hook,begin=address,end=address)
    def show(arg):
        assert arg(1)==0 and arg(3)==1
        assert bytes(g.cpu.mem_read(arg(2),len(title)))==title
        seen.append("open")
        g.put(conn,0x10)
        g.put(ui+0xa7c,1)
        g.put(ui+0xa3c,menu)
        g.put(menu+0x4c,6)  # Native visible and focused window flags.
        return 1
    def close(arg):
        assert arg(1)==0
        seen.append("close")
        g.put(conn,0)
        g.put(ui+0xa7c,0)
    def nav(arg):
        if arg(7)&16: seen.append("guest controls")
    cdecl(0x486990,lambda arg:menu)
    cdecl(0x414b50,show)
    cdecl(0x52bf60,close)
    cdecl(guest_input_entry(path,g),nav)
    cdecl(0x4fe480,lambda arg:1)
    poll=0x4d01c5+struct.unpack("<i",g.cpu.mem_read(0x4d01c1,4))[0]+0x40
    def deliver(seq,text):
        g.put(packet,len(text)+1)
        g.put(packet+4,seq)
        g.put(packet+8,seq-1)
        g.cpu.mem_write(packet+12,text+b"\0")
        g.put(packet+0x140c+4*(seq&127),0)
        g.call(g.target(0x4ddad5),1,packet)
        g.call(poll,0,123)
    deliver(1,b"popupopen 2")
    assert seen==["open","guest controls"],seen
    deliver(1,b"popupopen 2")
    assert seen.count("open")==1, "repeated snapshot reopened the shop"
    reply = g.source+0x1000
    g.cpu.mem_write(reply,b"cmd mr 2 back\n\0")
    g.call(g.target(0x61cc28),0,reply)
    host_queue=g.arena+0x1000
    guest_queue=host_queue+0x3618
    assert g.word(host_queue+4)==0 and g.word(guest_queue+4)==1
    assert bytes(g.cpu.mem_read(guest_queue+12+64,10))==b"mr 2 back\0"
    deliver(2,b"popupclose")
    assert seen[-1]=="close" and not g.word(conn)&0x10 and g.word(ui+0xa7c)==0
    deliver(3,b"popupopen 2")
    g.call(g.target(0x61cc28),0,reply)
    g.put(ui+0xa3c,menu+0x100)  # Escape left a passive HUD overlay on the stack.
    g.call(poll,0,124)
    assert not g.word(conn)&0x10 and g.word(ui+0xa7c)==1
    assert g.word(guest_queue+4)==2 and g.word(host_queue+4)==0
    print("PASS: guest shop request, visible UI slot, guest controls, private reply and release")


def test_mixed_controllers(path):
    """One DS3 HID must not give a different WinMM device the DS3 mapping."""
    g=Game(path)
    entry=guest_input_entry(path,g)
    state=g.source
    clock,rawlist,rawinfo,caps,pos=(state+0x800+i*32 for i in range(5))
    g.cpu.mem_write(clock,b"\xb8\x64\0\0\0\xc3")
    for offset,value in ((12,1),(48,pos),(52,caps),(100,rawlist),(104,rawinfo),(108,clock),(180,100),(184,1)):
        g.put(state+offset,value)

    def driver(cpu,addr,size,user):
        sp=cpu.reg_read(UC_X86_REG_ESP)
        first,second=g.word(sp+4),g.word(sp+8)
        result=0
        if addr==rawlist:
            cpu.mem_write(first,struct.pack("<4I",1,2,2,2))
            g.put(second,2)
            result,nargs=2,3
        elif addr==rawinfo:
            dst=g.word(sp+12)
            if second==0x2000000B:
                vendor,product=(0x054c,0x0268) if first==1 else (0x1234,0x5678)
                cpu.mem_write(dst,struct.pack("<5I2H",32,2,vendor,product,1,1,5))
            else:
                cpu.mem_write(dst,b"HID\0")
            nargs=4
        elif addr==caps:
            if first<2:
                manufacturer,product,title=((0x054c,0x0268,b"DualShock 3") if first==0 else
                                            (0x1234,0x5678,b"Generic Gamepad"))
                cpu.mem_write(second,struct.pack("<HH32s",manufacturer,product,title))
                g.put(second+60,16)
                g.put(second+104,6)
            else:
                result=165
            nargs=3
        else:
            cpu.mem_write(second,struct.pack("<13I",52,255,*([32768]*6),0,0,65535,0,0))
            nargs=2
        cpu.reg_write(UC_X86_REG_EAX,result)
        cpu.reg_write(UC_X86_REG_EIP,g.word(sp))
        cpu.reg_write(UC_X86_REG_ESP,sp+4+4*nargs)

    for cb in (rawlist,rawinfo,caps,pos):
        g.cpu.hook_add(UC_HOOK_CODE,driver,begin=cb,end=cb)
    g.call(entry,0,0,0,state,0,16,0xA0000000,0)
    assert g.word(state+116)==0x30
    assert g.word(state+88)==1 and g.word(state+132)==0, "generic pad inherited the adjacent Sony HID"
    print("PASS: simultaneous native DS3 and generic WinMM controllers retain their own mappings")


def test_live_menu_priorities(pid):
    """Read the frontend menu registry while the Special Ops chooser is open."""
    from observe_iw5 import ProcessReader

    templates = {
        "popmenu_specialops_difficulty": (
            "profile", "join", "lobby", "survival_setup", "mission_setup",
            "prof_use", "prof_next", "prof_new", "prof_del", "mode_solo",
        ),
        "popup_modechoice_simple": ("modes",),
        "popmenu_specops_survival": ("survival",),
        "popmenu_specops_mission": ("missions",),
    }
    with ProcessReader(pid) as game:
        def word(address):
            return struct.unpack("<I", game.read(address,4))[0]

        context=0x1C00458
        count=word(context+0xA38)
        assert 0<count<=640
        menus={}
        for offset in range(count):
            menu=word(context+0x38+4*offset)
            if menu and word(menu+4):
                name=game.read(word(menu+4),64).split(b"\0")[0].decode("ascii","replace")
                menus[name]=menu
        for template,clones in templates.items():
            priority=game.read(word(menus[template])+0xD0,1)
            for suffix in clones:
                name="mw3_so_"+suffix
                assert name in menus, f"{name} has not been registered in this session"
                assert game.read(word(menus[name])+0xD0,1)==priority, name
        depth=word(context+0xA7C)
        assert depth<=16
        stack=[word(context+0xA3C+4*i) for i in range(depth)]
        if menus["mw3_so_profile"] in stack and menus["main_specops"] in stack:
            assert stack.index(menus["mw3_so_profile"])>stack.index(menus["main_specops"])
    print("PASS: all 13 Special Ops menu clones retain their native template priority")


def test_live_resistance_input(path, pid):
    """Read the actual map and both client connections after launching Resistance from the split menu."""
    import pefile
    from build_input_test import CONNECTION_OFFSET, CONNECTION_STRIDE, MENU_DATA_OFFSET
    from observe_iw5 import MAPNAME_DVAR, MENU_STACK_COUNT, ProcessReader

    pe = pefile.PE(path, fast_load=True)
    arena = pe.OPTIONAL_HEADER.ImageBase + next(
        section.VirtualAddress for section in pe.sections if section.Name.rstrip(b"\0") == b".iw5in")
    with ProcessReader(pid) as game:
        def word(address):
            return struct.unpack("<I", game.read(address, 4))[0]
        map_name = word(word(MAPNAME_DVAR) + 12)
        assert game.read(map_name, 21).split(b"\0")[0] == b"so_survival_mp_paris"
        assert word(arena + MENU_DATA_OFFSET + 64) == 1, "split menu session is inactive"
        assert word(MENU_STACK_COUNT) == 0, "a menu is open"
        for slot in range(2):
            assert word(arena + CONNECTION_OFFSET + slot * CONNECTION_STRIDE + 8) == 6
        assert not word(arena + CONNECTION_OFFSET) & 0x10, "frontend retained gameplay input"
    print("PASS: Resistance handed input to the two active clients after the launch menu closed")


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable")
    parser.add_argument("--menus-pid",type=int,help="also inspect a running local Special Ops menu")
    parser.add_argument("--resistance-pid", type=int, help="also inspect an unpaused local two-player Resistance game")
    args=parser.parse_args()
    test_render(args.executable)
    test_sound(args.executable)
    test_hud(args.executable)
    test_controllers(args.executable)
    test_short_guest_press(args.executable)
    test_hand_time(args.executable)
    test_guest_shop(args.executable)
    test_guest_queued_buttons(args.executable)
    test_idle_guest_loadout(args.executable)
    test_use_reload(args.executable)
    test_keypad_and_arrows(args.executable)
    test_mixed_controllers(args.executable)
    if args.menus_pid:
        test_live_menu_priorities(args.menus_pid)
    if args.resistance_pid:
        test_live_resistance_input(args.executable, args.resistance_pid)
